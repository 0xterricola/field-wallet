#pragma once

#include <cstdint>
#include <cstddef>
#include <utility>
#include <optional>
#include <set>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace field {

// LEZ v0.4.1, lee/program_loader/src/lib.rs and
// lee/state_machine/core/src/program/mod.rs. These are structural identity
// helpers, not a source registry, chain proof or execution authorization.
inline constexpr std::size_t kLoaderSegmentCountLimit = 20;
inline constexpr std::size_t kProgramEvidenceByteBudget = 8 * 1024 * 1024;

inline bool isProgramIdentityHex(std::string_view s, std::size_t size)
{
    if (s.size() != size) return false;
    for (char c : s)
        if (!((c >= '0' && c <= '9') || (c >= 'a' && c <= 'f'))) return false;
    return true;
}

inline std::string loaderBytesHex(std::span<const std::uint8_t> bytes)
{
    constexpr char alphabet[] = "0123456789abcdef";
    std::string out;
    out.reserve(bytes.size() * 2);
    for (auto b : bytes) {
        out += alphabet[b >> 4];
        out += alphabet[b & 15];
    }
    return out;
}

struct ProgramLoaderHeader {
    std::string image_id; // serialized little-endian words, not account ID
    std::string first_segment;
    bool immutable;
};

inline std::optional<ProgramLoaderHeader> decodeProgramLoaderHeader(std::string_view hex)
{
    // LoaderEntry::Header: 0, [u32;8], AccountId, Borsh bool.
    if (!isProgramIdentityHex(hex, 132) || hex.substr(0, 2) != "00" ||
        (hex.substr(130, 2) != "00" && hex.substr(130, 2) != "01"))
        return std::nullopt;
    return ProgramLoaderHeader{std::string(hex.substr(2, 64)),
        std::string(hex.substr(66, 64)), hex.substr(130, 2) == "01"};
}

struct ProgramLoaderSegment {
    std::span<const std::uint8_t> bytecode;
    std::optional<std::string> next;
};

// The returned span borrows the input. Do not retain it after input destruction.
inline std::optional<ProgramLoaderSegment> decodeProgramLoaderSegment(
    std::span<const std::uint8_t> bytes)
{
    if (bytes.size() < 6 || bytes[0] != 1) return std::nullopt;
    std::uint32_t n = 0;
    for (unsigned i = 0; i < 4; ++i)
        n |= std::uint32_t(bytes[1 + i]) << (8 * i);
    // Local evidence-processing budget, not an LEZ program size limit.
    if (n > kProgramEvidenceByteBudget || n > bytes.size() - 6)
        return std::nullopt;
    const std::size_t option = 5 + std::size_t(n);
    if (bytes[option] == 0 && bytes.size() == option + 1)
        return ProgramLoaderSegment{bytes.subspan(5, n), std::nullopt};
    if (bytes[option] == 1 && bytes.size() == option + 33)
        return ProgramLoaderSegment{bytes.subspan(5, n),
            loaderBytesHex(bytes.subspan(option + 1, 32))};
    return std::nullopt;
}

enum class ProgramArtifactMatch {
    ContextMismatch, MalformedHeader, ImageMismatch, EvidenceUnavailable,
    MalformedSegment, SegmentCycle, SegmentLimit, BudgetExceeded, BytecodeMismatch,
    MatchMutable, MatchImmutable
};

// All observation inputs must be obtained by a trusted caller from the
// configured, zone-checked public chain. Resolve returns optional<vector<u8>>
// for the unique loader actor of the exact requested public account. The
// rebuilt image and user ELF must come from an independently controlled
// local build pipeline, not app-supplied metadata. Even a match is only an
// artifact identity result; provenance and effect safety are separate.
template<class Resolve>
ProgramArtifactMatch compareProgramArtifact(
    std::string_view expected_zone, std::string_view observed_zone,
    std::string_view expected_program, std::string_view observed_program,
    std::string_view observed_header, std::string_view rebuilt_image,
    std::span<const std::uint8_t> rebuilt_user_elf, Resolve&& resolve)
{
    using Result = ProgramArtifactMatch;
    if (!isProgramIdentityHex(expected_zone, 64) ||
        !isProgramIdentityHex(expected_program, 64) ||
        expected_zone != observed_zone || expected_program != observed_program)
        return Result::ContextMismatch;
    auto header = decodeProgramLoaderHeader(observed_header);
    if (!header) return Result::MalformedHeader;
    if (!isProgramIdentityHex(rebuilt_image, 64) || header->image_id != rebuilt_image)
        return Result::ImageMismatch;
    if (rebuilt_user_elf.empty()) return Result::EvidenceUnavailable;
    if (rebuilt_user_elf.size() > kProgramEvidenceByteBudget) return Result::BudgetExceeded;

    std::set<std::string> seen;
    std::optional<std::string> next = header->first_segment;
    std::size_t offset = 0;
    while (next) {
        if (seen.contains(*next)) return Result::SegmentCycle;
        if (seen.size() >= kLoaderSegmentCountLimit) return Result::SegmentLimit;
        seen.insert(*next);
        auto raw = resolve(*next);
        if (!raw) return Result::EvidenceUnavailable;
        if (raw->size() > kProgramEvidenceByteBudget + 38) return Result::BudgetExceeded;
        auto segment = decodeProgramLoaderSegment(*raw);
        if (!segment) return Result::MalformedSegment;
        if (segment->bytecode.size() > kProgramEvidenceByteBudget - offset)
            return Result::BudgetExceeded;
        if (segment->bytecode.size() > rebuilt_user_elf.size() - offset)
            return Result::BytecodeMismatch;
        for (auto b : segment->bytecode)
            if (b != rebuilt_user_elf[offset++]) return Result::BytecodeMismatch;
        next = std::move(segment->next);
    }
    if (offset != rebuilt_user_elf.size()) return Result::BytecodeMismatch;
    return header->immutable ? Result::MatchImmutable : Result::MatchMutable;
}


// LEZ Program Registry, schema 1 (jefdiesel/lez-program-registry at
// 094d1f293861254552f0c20f894bf8f7fa0ca13e: crates/types/src/records.rs,
// lib.rs limits and validate.rs). A registry Entry is a CLAIM made by its
// author: source location and build configuration. Decoding one proves only
// that the bytes are a well-formed schema-1 record; it is never a rebuild, a
// source verification or an execution authorization.
//
// Every field limit below is the registry's own write-validation rule, so the
// largest valid record is exactly kRegistryEntryMaxBytes. The decoder bounds
// every length before reading it, requires exact Option and enum tags, valid
// UTF-8, and consumes the input completely.
inline constexpr std::size_t kRegistryEntryMaxBytes = 2400;

struct RegistryContentRef {
    std::string cid_hex;
    std::string sha256;
    std::uint32_t size = 0;
    std::optional<std::string> peer_hint_hex;
};

struct RegistrySourceRef {
    std::string repo;
    std::string commit; // hex, 40 (sha1) or 64 (sha256) chars, or empty
    std::string docker_root;
    std::optional<RegistryContentRef> archive;
};

struct RegistryEnvVar {
    std::string key;
    std::string value;
};

struct RegistryBuildConfig {
    std::string image_digest;
    std::string image_tag;
    std::string risc0_build;
    std::string host_risc0_rust;
    std::string manifest_path;
    std::string binary;
    std::vector<std::string> features;
    std::string lock_sha256;
    std::vector<RegistryEnvVar> docker_env;
};

struct RegistryEntry {
    std::uint8_t kind = 0;
    std::uint8_t flags = 0;
    std::string program;
    std::string author;
    std::string registrant;
    std::string name;
    std::string version;
    std::string author_label;
    std::string description;
    std::vector<std::string> tags;
    RegistryContentRef idl;
    RegistrySourceRef source;
    RegistryBuildConfig build;
    std::string image_id; // claimed loader image, same encoding as the header
    std::uint64_t registered_at = 0;
    std::uint64_t updated_at = 0;
    std::uint32_t revision = 0;
};

enum class RegistryDecodeError {
    None, TooLarge, Truncated, UnknownSchema, BadTag, BadLength, BadText, BadField,
    TrailingBytes
};

inline const char* registryDecodeErrorCode(RegistryDecodeError e)
{
    using E = RegistryDecodeError;
    switch (e) {
    case E::None: return "";
    case E::TooLarge: return "record_too_large";
    case E::Truncated: return "record_truncated";
    case E::UnknownSchema: return "record_unknown_schema";
    case E::BadTag: return "record_bad_tag";
    case E::BadLength: return "record_bad_length";
    case E::BadText: return "record_bad_text";
    case E::BadField: return "record_bad_field";
    case E::TrailingBytes: return "record_trailing_bytes";
    }
    return "record_malformed";
}

namespace registry_detail {

inline constexpr std::uint8_t kSchema = 1;
inline constexpr std::uint8_t kKindDeployer = 0;
inline constexpr std::uint8_t kKindThirdParty = 1;
inline constexpr std::uint8_t kFlagsMask = 0x03; // bit0 frozen, bit1 born_with_deploy
inline constexpr std::uint8_t kBuilderRisc0Docker = 1;

struct Failure {
    RegistryDecodeError error;
};

// Strict UTF-8 (no overlongs, surrogates or code points above U+10FFFF).
// `text` additionally refuses Rust char::is_control (C0, DEL and C1).
inline bool validUtf8(std::string_view s, bool refuse_controls)
{
    std::size_t i = 0;
    while (i < s.size()) {
        const auto c = static_cast<unsigned char>(s[i]);
        std::uint32_t cp = 0;
        std::size_t n = 0;
        if (c < 0x80) { cp = c; n = 1; }
        else if (c >= 0xc2 && c <= 0xdf) { cp = c & 0x1f; n = 2; }
        else if (c >= 0xe0 && c <= 0xef) { cp = c & 0x0f; n = 3; }
        else if (c >= 0xf0 && c <= 0xf4) { cp = c & 0x07; n = 4; }
        else return false;
        if (i + n > s.size()) return false;
        for (std::size_t k = 1; k < n; ++k) {
            const auto d = static_cast<unsigned char>(s[i + k]);
            if ((d & 0xc0) != 0x80) return false;
            cp = (cp << 6) | (d & 0x3f);
        }
        if ((n == 3 && (cp < 0x800 || (cp >= 0xd800 && cp <= 0xdfff))) ||
            (n == 4 && (cp < 0x10000 || cp > 0x10ffff)))
            return false;
        if (refuse_controls && (cp < 0x20 || (cp >= 0x7f && cp <= 0x9f)))
            return false;
        i += n;
    }
    return true;
}

// validate.rs is_token: printable ASCII without spaces.
inline bool isToken(std::string_view s)
{
    for (char c : s)
        if (static_cast<unsigned char>(c) < 0x21 || static_cast<unsigned char>(c) > 0x7e)
            return false;
    return true;
}

class Reader {
public:
    explicit Reader(std::span<const std::uint8_t> b) : bytes_(b) {}

    std::uint8_t u8()
    {
        need(1);
        return bytes_[at_++];
    }
    std::uint32_t u32()
    {
        need(4);
        std::uint32_t v = 0;
        for (unsigned i = 0; i < 4; ++i) v |= std::uint32_t(bytes_[at_ + i]) << (8 * i);
        at_ += 4;
        return v;
    }
    std::uint64_t u64()
    {
        need(8);
        std::uint64_t v = 0;
        for (unsigned i = 0; i < 8; ++i) v |= std::uint64_t(bytes_[at_ + i]) << (8 * i);
        at_ += 8;
        return v;
    }
    std::span<const std::uint8_t> fixed(std::size_t n)
    {
        need(n);
        auto out = bytes_.subspan(at_, n);
        at_ += n;
        return out;
    }
    std::string hex32() { return loaderBytesHex(fixed(32)); }
    // Borsh Vec<u8>: bounded before reading.
    std::span<const std::uint8_t> bytes(std::size_t max)
    {
        const auto n = u32();
        if (n > max) throw Failure{RegistryDecodeError::BadLength};
        return fixed(n);
    }
    // Borsh String: bounded, then strict UTF-8.
    std::string string(std::size_t max, bool refuse_controls = false)
    {
        const auto raw = bytes(max);
        std::string s(reinterpret_cast<const char*>(raw.data()), raw.size());
        if (!validUtf8(s, refuse_controls)) throw Failure{RegistryDecodeError::BadText};
        return s;
    }
    // Borsh Vec length, bounded before any element is read.
    std::size_t count(std::size_t max)
    {
        const auto n = u32();
        if (n > max) throw Failure{RegistryDecodeError::BadLength};
        return n;
    }
    // Borsh Option tag: exactly 0 or 1.
    bool option()
    {
        const auto t = u8();
        if (t > 1) throw Failure{RegistryDecodeError::BadTag};
        return t == 1;
    }
    bool done() const { return at_ == bytes_.size(); }

private:
    void need(std::size_t n)
    {
        if (n > bytes_.size() - at_) throw Failure{RegistryDecodeError::Truncated};
    }
    std::span<const std::uint8_t> bytes_;
    std::size_t at_ = 0;
};

inline void require(bool ok, RegistryDecodeError e = RegistryDecodeError::BadField)
{
    if (!ok) throw Failure{e};
}

// validate.rs content_ref: cid 1..=64 bytes, peer_hint 1..=48 bytes if present.
inline RegistryContentRef contentRef(Reader& r)
{
    RegistryContentRef c;
    const auto cid = r.bytes(64);
    require(!cid.empty(), RegistryDecodeError::BadLength);
    c.cid_hex = loaderBytesHex(cid);
    c.sha256 = r.hex32();
    c.size = r.u32();
    if (r.option()) {
        const auto hint = r.bytes(48);
        require(!hint.empty(), RegistryDecodeError::BadLength);
        c.peer_hint_hex = loaderBytesHex(hint);
    }
    return c;
}

} // namespace registry_detail

struct RegistryDecodeResult {
    RegistryDecodeError error = RegistryDecodeError::None;
    std::optional<RegistryEntry> entry;
};

inline RegistryDecodeResult decodeRegistryEntryV1(std::span<const std::uint8_t> bytes)
{
    using namespace registry_detail;
    using E = RegistryDecodeError;
    if (bytes.size() > kRegistryEntryMaxBytes) return {E::TooLarge, std::nullopt};
    try {
        Reader r(bytes);
        RegistryEntry e;
        require(r.u8() == kSchema, E::UnknownSchema);
        e.kind = r.u8();
        require(e.kind == kKindDeployer || e.kind == kKindThirdParty, E::BadTag);
        e.flags = r.u8();
        require((e.flags & ~kFlagsMask) == 0);
        e.program = r.hex32();
        e.author = r.hex32();
        e.registrant = r.hex32();

        // name: [a-z0-9][a-z0-9._-]*, 1..=32 bytes.
        e.name = r.string(32);
        require(!e.name.empty(), E::BadLength);
        for (std::size_t i = 0; i < e.name.size(); ++i) {
            const char c = e.name[i];
            const bool alnum = (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9');
            require(alnum || (i > 0 && (c == '.' || c == '_' || c == '-')));
        }
        e.version = r.string(32);
        require(!e.version.empty(), E::BadLength);
        require(isToken(e.version));
        e.author_label = r.string(64, true);
        e.description = r.string(512, true);
        const auto tags = r.count(8);
        for (std::size_t i = 0; i < tags; ++i) {
            auto t = r.string(24);
            require(!t.empty(), E::BadLength);
            for (char c : t)
                require((c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '-');
            e.tags.push_back(std::move(t));
        }
        e.idl = contentRef(r);

        // SourceRef: repo <=160 token; commit 0, 20 or 32 bytes, required with
        // a repo; docker_root <=96 token; a repo or an archive.
        e.source.repo = r.string(160);
        require(isToken(e.source.repo));
        const auto commit = r.bytes(32);
        require(commit.empty() || commit.size() == 20 || commit.size() == 32, E::BadLength);
        e.source.commit = loaderBytesHex(commit);
        e.source.docker_root = r.string(96);
        require(isToken(e.source.docker_root));
        if (r.option()) e.source.archive = contentRef(r);
        require(e.source.repo.empty() || !commit.empty());
        require(!e.source.repo.empty() || e.source.archive.has_value());

        // BuildConfig: schema 1, builder 1 (risc0-build Docker).
        require(r.u8() == kSchema, E::UnknownSchema);
        require(r.u8() == kBuilderRisc0Docker);
        auto& b = e.build;
        b.image_digest = r.hex32();
        const auto token = [&](std::size_t max) {
            auto s = r.string(max);
            require(isToken(s));
            return s;
        };
        b.image_tag = token(48);
        b.risc0_build = token(16);
        b.host_risc0_rust = token(16);
        b.manifest_path = token(96);
        b.binary = token(48);
        require(!b.binary.empty() && !b.manifest_path.empty(), E::BadLength);
        const auto features = r.count(4);
        for (std::size_t i = 0; i < features; ++i) {
            auto f = token(32);
            require(!f.empty(), E::BadLength);
            b.features.push_back(std::move(f));
        }
        b.lock_sha256 = r.hex32();
        const auto env = r.count(4);
        for (std::size_t i = 0; i < env; ++i) {
            RegistryEnvVar v;
            v.key = r.string(64);
            v.value = r.string(64, true);
            require(!v.key.empty() && v.key.size() + v.value.size() <= 64, E::BadLength);
            require(isToken(v.key));
            b.docker_env.push_back(std::move(v));
        }

        e.image_id = r.hex32();
        e.registered_at = r.u64();
        e.updated_at = r.u64();
        e.revision = r.u32();
        if (!r.done()) return {E::TrailingBytes, std::nullopt};
        return {E::None, std::move(e)};
    } catch (const Failure& f) {
        return {f.error, std::nullopt};
    }
}

} // namespace field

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

} // namespace field

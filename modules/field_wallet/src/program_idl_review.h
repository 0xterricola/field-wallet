#pragma once

// Registry-verified IDL review of one app-origin program call (app-neutral).
//
// The LEZ Program Registry entry of the called program names its IDL by
// content: sha256 and size of the canonical JSON bytes (RFC 8785). Field
// accepts IDL bytes from any source (the proposing app supplies them; nothing
// here fetches) and treats them as untrusted until their sha256 and size equal
// that on-chain reference of a FRESH deployer entry (claimed image == live
// image). Only then are the exact instruction bytes decoded, generically, by
// the IDL's own field list. Nothing here names or special-cases a program.
//
// The wire rules are those of the registry's own codec (lezreg 0.2.1,
// sdk/rust/src/idl_codec.rs): a one-byte message tag (a v2 message's `tag`,
// else its list index; a v1 instruction's single-byte `discriminator`), then
// Borsh fields in IDL order; every byte must be consumed. This decoder is
// stricter where Borsh is: a bool must be 0 or 1, and a string must be strict
// UTF-8. Anything it cannot decode exactly is reported, never guessed.
//
// A verified IDL describes data. It never authorizes execution: the generic
// execution gate (generic_execution_gate.h) is unchanged.

#include "program_registry_evidence.h"
#include "zone_binding.h"

#include <nlohmann/json.hpp>

#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace field {

// The registry's own IDL size limit (lezreg storage.rs MAX_IDL).
inline constexpr std::size_t kProgramIdlMaxBytes = 120 * 1024;
// The registry codec's nesting limit (idl_codec.rs MAX_DEPTH); JSON nesting
// is bounded by the same number before the document is parsed.
inline constexpr std::size_t kProgramIdlMaxDepth = 64;
// Decoded rows shown for one instruction. A call with more is not decoded.
inline constexpr std::size_t kProgramIdlMaxRows = 128;
// One displayed value (escaped) and one field path, in bytes.
inline constexpr std::size_t kProgramIdlMaxValueBytes = 4096;
inline constexpr std::size_t kProgramIdlMaxPathBytes = 1024;

namespace idl_detail {

inline bool lowerHexByte(std::string_view s)
{
    if (s.size() % 2) return false;
    for (const char c : s)
        if (!((c >= '0' && c <= '9') || (c >= 'a' && c <= 'f'))) return false;
    return true;
}

inline std::optional<std::vector<std::uint8_t>> fromHex(std::string_view s)
{
    if (!lowerHexByte(s)) return std::nullopt;
    auto nibble = [](char c) { return c <= '9' ? c - '0' : c - 'a' + 10; };
    std::vector<std::uint8_t> out;
    out.reserve(s.size() / 2);
    for (std::size_t i = 0; i < s.size(); i += 2)
        out.push_back(static_cast<std::uint8_t>((nibble(s[i]) << 4) | nibble(s[i + 1])));
    return out;
}

inline std::string toHex(const std::uint8_t* data, std::size_t n)
{
    static constexpr char digits[] = "0123456789abcdef";
    std::string out;
    out.reserve(n * 2);
    for (std::size_t i = 0; i < n; ++i) {
        out += digits[data[i] >> 4];
        out += digits[data[i] & 15];
    }
    return out;
}

inline std::string base58(const std::uint8_t* data, std::size_t n)
{
    static constexpr char alphabet[] =
        "123456789ABCDEFGHJKLMNPQRSTUVWXYZabcdefghijkmnopqrstuvwxyz";
    std::size_t zeros = 0;
    while (zeros < n && data[zeros] == 0) ++zeros;
    std::vector<std::uint8_t> digits;   // base58, little-endian
    for (std::size_t i = zeros; i < n; ++i) {
        unsigned carry = data[i];
        for (auto& d : digits) {
            carry += unsigned(d) << 8;
            d = static_cast<std::uint8_t>(carry % 58);
            carry /= 58;
        }
        while (carry) {
            digits.push_back(static_cast<std::uint8_t>(carry % 58));
            carry /= 58;
        }
    }
    std::string out(zeros, '1');
    for (auto it = digits.rbegin(); it != digits.rend(); ++it) out += alphabet[*it];
    return out;
}

// Decimal of an unsigned little-endian integer of up to 16 bytes.
inline std::string decimalLe(const std::uint8_t* le, std::size_t n, bool negate_twos = false)
{
    std::vector<std::uint8_t> v(le, le + n);
    bool negative = false;
    if (negate_twos && (v.back() & 0x80)) {
        negative = true;
        unsigned carry = 1;
        for (auto& b : v) {
            const unsigned x = unsigned(std::uint8_t(~b)) + carry;
            b = static_cast<std::uint8_t>(x);
            carry = x >> 8;
        }
    }
    std::string out;
    bool nonzero = true;
    while (nonzero) {
        nonzero = false;
        unsigned rem = 0;
        for (auto it = v.rbegin(); it != v.rend(); ++it) {
            const unsigned cur = (rem << 8) | *it;
            *it = static_cast<std::uint8_t>(cur / 10);
            rem = cur % 10;
            nonzero |= *it != 0;
        }
        out.insert(out.begin(), char('0' + rem));
    }
    return negative ? "-" + out : out;
}

// Strict UTF-8 code points, or nullopt.
inline std::optional<std::vector<std::uint32_t>> codePoints(std::string_view s)
{
    std::vector<std::uint32_t> out;
    for (std::size_t i = 0; i < s.size();) {
        const auto lead = static_cast<std::uint8_t>(s[i++]);
        std::uint32_t c = lead, minimum = 0;
        std::size_t trailing = 0;
        if (lead < 0x80) {}
        else if (lead >= 0xc2 && lead <= 0xdf) { c &= 0x1f; minimum = 0x80; trailing = 1; }
        else if (lead >= 0xe0 && lead <= 0xef) { c &= 0x0f; minimum = 0x800; trailing = 2; }
        else if (lead >= 0xf0 && lead <= 0xf4) { c &= 0x07; minimum = 0x10000; trailing = 3; }
        else return std::nullopt;
        if (trailing > s.size() - i) return std::nullopt;
        while (trailing--) {
            const auto next = static_cast<std::uint8_t>(s[i++]);
            if ((next & 0xc0) != 0x80) return std::nullopt;
            c = (c << 6) | (next & 0x3f);
        }
        if (c < minimum || c > 0x10ffff || (c >= 0xd800 && c <= 0xdfff)) return std::nullopt;
        out.push_back(c);
    }
    return out;
}

// Characters a reviewer could not see or that reorder text: shown escaped.
inline bool invisibleOrReordering(std::uint32_t c)
{
    return c <= 0x1f || (c >= 0x7f && c <= 0x9f) || c == 0xad ||
           (c >= 0x200b && c <= 0x200f) || (c >= 0x2028 && c <= 0x202e) ||
           (c >= 0x2060 && c <= 0x2069) || c == 0xfeff || c == 0x061c;
}

inline void appendUtf8(std::string& out, std::uint32_t c)
{
    if (c < 0x80) out += char(c);
    else if (c < 0x800) { out += char(0xc0 | (c >> 6)); out += char(0x80 | (c & 0x3f)); }
    else if (c < 0x10000) {
        out += char(0xe0 | (c >> 12)); out += char(0x80 | ((c >> 6) & 0x3f));
        out += char(0x80 | (c & 0x3f));
    } else {
        out += char(0xf0 | (c >> 18)); out += char(0x80 | ((c >> 12) & 0x3f));
        out += char(0x80 | ((c >> 6) & 0x3f)); out += char(0x80 | (c & 0x3f));
    }
}

// Display text for a decoded string: invisible or reordering characters and
// backslashes become \u{...} escapes, so what the reviewer reads is what the
// program receives.
inline std::string displayString(const std::vector<std::uint32_t>& cps, bool& escaped)
{
    std::string out;
    for (const auto c : cps) {
        if (c == '\\') { out += "\\\\"; escaped = true; continue; }
        if (invisibleOrReordering(c)) {
            static constexpr char digits[] = "0123456789abcdef";
            std::string h;
            for (std::uint32_t v = c; ; v >>= 4) { h.insert(h.begin(), digits[v & 15]); if (v < 16) break; }
            out += "\\u{" + h + "}";
            escaped = true;
            continue;
        }
        appendUtf8(out, c);
    }
    return out;
}

// JSON nesting depth of raw text (strings skipped), as lezreg idl.rs does.
inline std::size_t jsonDepth(std::string_view text)
{
    std::size_t depth = 0, max = 0;
    bool in_string = false, escape = false;
    for (const char c : text) {
        if (in_string) {
            if (escape) escape = false;
            else if (c == '\\') escape = true;
            else if (c == '"') in_string = false;
            continue;
        }
        if (c == '"') in_string = true;
        else if (c == '{' || c == '[') max = std::max(max, ++depth);
        else if ((c == '}' || c == ']') && depth) --depth;
    }
    return max;
}

struct Failure {
    std::string status;   // decodeStatus
    std::string reason;   // detail for diagnostics and the reviewer
};

struct Row {
    std::string path;
    std::string type;
    std::string value;
    bool escaped = false;
};

using Json = nlohmann::json;

inline std::string typeLabel(const Json& ty, std::size_t depth = 0)
{
    if (depth > kProgramIdlMaxDepth) return "?";
    if (ty.is_string()) return ty.get<std::string>();
    if (!ty.is_object()) return "?";
    if (ty.contains("option")) return "option<" + typeLabel(ty["option"], depth + 1) + ">";
    if (ty.contains("vec")) return "vec<" + typeLabel(ty["vec"], depth + 1) + ">";
    if (ty.contains("array") && ty["array"].is_array() && ty["array"].size() == 2 &&
        ty["array"][1].is_number_unsigned())
        return "[" + typeLabel(ty["array"][0], depth + 1) + "; " +
               std::to_string(ty["array"][1].get<std::uint64_t>()) + "]";
    if (ty.contains("defined") && ty["defined"].is_string()) return ty["defined"].get<std::string>();
    return "?";
}

struct Message {
    std::string name;
    std::uint8_t tag = 0;
    std::vector<std::pair<std::string, const Json*>> fields;
};

// Every message of a SPEL v2 or v1 IDL, in list order (idl_codec.rs messages()).
inline std::optional<std::vector<Message>> messagesOf(const Json& root, Failure& failure)
{
    const bool v2 = root.contains("version") && root["version"] == "2";
    const char* list = v2 ? "messages" : "instructions";
    if (!root.contains(list) || !root[list].is_array()) {
        failure = {"idl_format_unsupported", "no message list"};
        return std::nullopt;
    }
    std::vector<Message> out;
    std::size_t index = 0;
    for (const auto& item : root[list]) {
        Message m;
        if (!item.is_object() || !item.contains("name") || !item["name"].is_string()) {
            failure = {"idl_malformed", "unnamed message"};
            return std::nullopt;
        }
        m.name = item["name"].get<std::string>();
        std::uint64_t tag = index;
        if (v2) {
            if (item.contains("tag")) {
                if (!item["tag"].is_number_unsigned()) {
                    failure = {"idl_malformed", m.name + ": tag is not a number"};
                    return std::nullopt;
                }
                tag = item["tag"].get<std::uint64_t>();
            }
        } else if (item.contains("discriminator")) {
            const auto& d = item["discriminator"];
            if (!d.is_array() || d.size() != 1 || !d[0].is_number_unsigned()) {
                failure = {"idl_format_unsupported", m.name + ": discriminator is not one byte"};
                return std::nullopt;
            }
            tag = d[0].get<std::uint64_t>();
        }
        if (tag > 255) {
            failure = {"idl_malformed", m.name + ": tag does not fit a byte"};
            return std::nullopt;
        }
        m.tag = static_cast<std::uint8_t>(tag);
        const char* field_key = v2 ? "fields" : "args";
        if (item.contains(field_key)) {
            if (!item[field_key].is_array()) {
                failure = {"idl_malformed", m.name + ": fields are not a list"};
                return std::nullopt;
            }
            for (const auto& f : item[field_key]) {
                if (!f.is_object() || !f.contains("name") || !f["name"].is_string() ||
                    !f.contains("type")) {
                    failure = {"idl_malformed", m.name + ": unnamed or untyped field"};
                    return std::nullopt;
                }
                m.fields.emplace_back(f["name"].get<std::string>(), &f["type"]);
            }
        }
        out.push_back(std::move(m));
        ++index;
    }
    return out;
}

// Format of an IDL document (lezreg idl_format.rs claims()).
inline std::string formatOf(const Json& root)
{
    const auto named = [](const Json& list, const char* fields_key, bool v2) {
        if (!list.is_array()) return false;
        for (const auto& m : list) {
            if (!m.is_object() || !m.contains("name") || !m["name"].is_string()) return false;
            if (v2 && m.contains("tag") && !m["tag"].is_number_unsigned()) return false;
            if (m.contains(fields_key)) {
                if (!m[fields_key].is_array()) return false;
                for (const auto& f : m[fields_key])
                    if (!f.is_object() || !f.contains("name") || !f["name"].is_string() ||
                        !f.contains("type"))
                        return false;
            }
        }
        return true;
    };
    if (root.contains("instructions") && named(root["instructions"], "args", false))
        return "spel-v1";
    if (root.contains("version") && root["version"] == "2" && root.contains("messages") &&
        named(root["messages"], "fields", true))
        return "spel-v2";
    return "unknown";
}

class Decoder {
public:
    Decoder(const Json& root, const std::uint8_t* data, std::size_t size)
        : root_(root), data_(data), left_(size) {}

    bool decode(const Json& ty, const std::string& path, std::size_t depth)
    {
        if (depth > kProgramIdlMaxDepth)
            return fail("idl_malformed", "types nest more than 64 deep");
        if (path.size() > kProgramIdlMaxPathBytes)
            return fail("instruction_too_complex", "field path too long");
        if (ty.is_string()) return primitive(ty.get<std::string>(), path);
        if (!ty.is_object())
            return fail("idl_type_unsupported", "unsupported type " + ty.dump());
        if (ty.contains("option")) {
            const std::uint8_t* tag = take(1);
            if (!tag) return false;
            if (*tag == 0) return row(path, typeLabel(ty), "none");
            if (*tag != 1) return fail("instruction_malformed", path + ": bad option tag");
            // A present value that fills one row keeps the option's type label.
            const auto& inner = ty["option"];
            if (inner.is_string() || (inner.is_object() &&
                    ((inner.contains("vec") && inner["vec"] == "u8") ||
                     (inner.contains("array") && inner["array"].is_array() &&
                      !inner["array"].empty() && inner["array"][0] == "u8"))))
                label_override_ = typeLabel(ty);
            const bool decoded = decode(inner, path, depth + 1);
            label_override_.reset();
            return decoded;
        }
        if (ty.contains("vec")) {
            const std::uint8_t* n = take(4);
            if (!n) return false;
            const std::uint64_t count = std::uint64_t(n[0]) | std::uint64_t(n[1]) << 8 |
                                        std::uint64_t(n[2]) << 16 | std::uint64_t(n[3]) << 24;
            if (ty["vec"] == "u8") return bytesRow(path, typeLabel(ty), count);
            return items(ty["vec"], path, count, depth, typeLabel(ty));
        }
        if (ty.contains("array")) {
            const auto& a = ty["array"];
            if (!a.is_array() || a.size() != 2 || !a[1].is_number_unsigned())
                return fail("idl_malformed", path + ": array length");
            const auto count = a[1].get<std::uint64_t>();
            if (a[0] == "u8") return bytesRow(path, typeLabel(ty), count);
            return items(a[0], path, count, depth, typeLabel(ty));
        }
        if (ty.contains("defined") && ty["defined"].is_string())
            return defined(ty["defined"].get<std::string>(), path, depth + 1);
        return fail("idl_type_unsupported", "unsupported type " + ty.dump());
    }

    bool finish()
    {
        if (left_ != 0)
            return fail("instruction_malformed", std::to_string(left_) + " trailing bytes");
        return true;
    }
    const std::uint8_t* take(std::size_t n)
    {
        if (left_ < n) {
            fail("instruction_malformed", "not enough bytes");
            return nullptr;
        }
        const std::uint8_t* at = data_;
        data_ += n;
        left_ -= n;
        return at;
    }

    std::vector<Row> rows;
    Failure failure;

private:
    bool fail(const char* status, std::string reason)
    {
        if (failure.status.empty()) failure = {status, std::move(reason)};
        return false;
    }
    bool row(const std::string& path, std::string type, std::string value, bool escaped = false)
    {
        if (rows.size() >= kProgramIdlMaxRows)
            return fail("instruction_too_complex", "more than 128 decoded values");
        if (value.size() > kProgramIdlMaxValueBytes)
            return fail("instruction_too_complex", path + ": value too long to display");
        if (label_override_) type = *label_override_;
        label_override_.reset();
        rows.push_back({path, std::move(type), std::move(value), escaped});
        return true;
    }
    bool bytesRow(const std::string& path, std::string type, std::uint64_t n)
    {
        if (n > left_) return fail("instruction_malformed", path + ": not enough bytes");
        const std::uint8_t* at = take(static_cast<std::size_t>(n));
        return at && row(path, std::move(type), toHex(at, static_cast<std::size_t>(n)));
    }
    bool items(const Json& inner, const std::string& path, std::uint64_t n, std::size_t depth,
               std::string label)
    {
        for (std::uint64_t i = 0; i < n; ++i) {
            const std::size_t before = left_;
            if (!decode(inner, path + "[" + std::to_string(i) + "]", depth + 1)) return false;
            if (left_ == before)
                return fail("instruction_malformed", "a collection of items that take no bytes");
        }
        if (n == 0) return row(path, std::move(label), "[]");
        return true;
    }
    const Json* typedef_(const std::string& name) const
    {
        if (root_.contains("types") && root_["types"].is_array())
            for (const auto& t : root_["types"])
                if (t.is_object() && t.contains("name") && t["name"] == name)
                    return t.contains("type") && !t.contains("kind") ? &t["type"] : &t;
        if (root_.contains("accounts") && root_["accounts"].is_array())
            for (const auto& t : root_["accounts"])
                if (t.is_object() && t.contains("name") && t["name"] == name && t.contains("type"))
                    return &t["type"];
        return nullptr;
    }
    bool defined(const std::string& name, const std::string& path, std::size_t depth)
    {
        if (depth > kProgramIdlMaxDepth)
            return fail("idl_malformed", "types nest more than 64 deep");
        const Json* def = typedef_(name);
        if (!def || !def->is_object() || !def->contains("kind"))
            return fail("idl_malformed", "type " + name + " is not defined");
        const auto fieldsOf = [](const Json& j) -> const Json* {
            return j.contains("fields") && j["fields"].is_array() ? &j["fields"] : nullptr;
        };
        const auto decodeFields = [&](const Json* fields, const std::string& prefix) {
            if (!fields) return true;
            for (const auto& f : *fields) {
                if (!f.is_object() || !f.contains("name") || !f["name"].is_string() ||
                    !f.contains("type"))
                    return fail("idl_malformed", name + ": field name");
                const auto sub = prefix.empty() ? f["name"].get<std::string>()
                                                : prefix + "." + f["name"].get<std::string>();
                if (!decode(f["type"], sub, depth)) return false;
            }
            return true;
        };
        if ((*def)["kind"] == "struct") return decodeFields(fieldsOf(*def), path);
        if ((*def)["kind"] == "enum") {
            if (!def->contains("variants") || !(*def)["variants"].is_array())
                return fail("idl_malformed", name + ": variants");
            const std::uint8_t* index = take(1);
            if (!index) return false;
            const auto& variants = (*def)["variants"];
            if (*index >= variants.size())
                return fail("instruction_malformed", path + ": variant index out of range");
            const auto& variant = variants[*index];
            if (!variant.is_object() || !variant.contains("name") || !variant["name"].is_string())
                return fail("idl_malformed", name + ": variant name");
            const auto vname = variant["name"].get<std::string>();
            if (!row(path, name, vname)) return false;
            return decodeFields(fieldsOf(variant), path + "." + vname);
        }
        return fail("idl_type_unsupported", "type " + name + ": unsupported kind");
    }
    bool primitive(const std::string& p, const std::string& path)
    {
        const auto le = [&](std::size_t n, bool is_signed) -> bool {
            const std::uint8_t* at = take(n);
            return at && row(path, p, decimalLe(at, n, is_signed));
        };
        if (p == "u8") return le(1, false);
        if (p == "u16") return le(2, false);
        if (p == "u32") return le(4, false);
        if (p == "u64") return le(8, false);
        if (p == "u128") return le(16, false);
        if (p == "i8") return le(1, true);
        if (p == "i16") return le(2, true);
        if (p == "i32") return le(4, true);
        if (p == "i64") return le(8, true);
        if (p == "i128") return le(16, true);
        if (p == "bool") {
            const std::uint8_t* at = take(1);
            if (!at) return false;
            if (*at > 1) return fail("instruction_malformed", path + ": bool is not 0 or 1");
            return row(path, p, *at ? "true" : "false");
        }
        if (p == "string") {
            const std::uint8_t* n = take(4);
            if (!n) return false;
            const std::uint64_t len = std::uint64_t(n[0]) | std::uint64_t(n[1]) << 8 |
                                      std::uint64_t(n[2]) << 16 | std::uint64_t(n[3]) << 24;
            if (len > left_) return fail("instruction_malformed", path + ": not enough bytes");
            const std::uint8_t* at = take(static_cast<std::size_t>(len));
            if (!at) return false;
            const auto cps = codePoints(std::string_view(
                reinterpret_cast<const char*>(at), static_cast<std::size_t>(len)));
            if (!cps) return fail("instruction_malformed", path + ": string is not UTF-8");
            bool escaped = false;
            auto shown = displayString(*cps, escaped);
            return row(path, p, std::move(shown), escaped);
        }
        if (p == "account_id" || p == "program_id") {
            const std::uint8_t* at = take(32);
            return at && row(path, p, base58(at, 32));
        }
        return fail("idl_type_unsupported", "unsupported primitive " + p);
    }

    const Json& root_;
    std::optional<std::string> label_override_;
    const std::uint8_t* data_;
    std::size_t left_;
};

} // namespace idl_detail

// nullptr when `bytes` are exactly the IDL `ref` names; otherwise the status.
inline const char* registeredIdlRefusal(const RegistryContentRef& ref, const std::string& bytes)
{
    if (ref.size > kProgramIdlMaxBytes || bytes.size() > kProgramIdlMaxBytes)
        return "idl_too_large";
    if (bytes.size() != ref.size) return "idl_size_mismatch";
    if (sha256Hex(bytes) != ref.sha256) return "idl_hash_mismatch";
    return nullptr;
}

// The review preview of one instruction. `lookup` is the registry lookup of the
// program, made in the same review; `idl` the attached bytes for its IDL
// reference, if any. The instruction bytes are always shown exactly; decoded
// fields only with decodeStatus "decoded", which requires a fresh deployer
// entry and bytes that hash to its IDL reference.
inline nlohmann::json programIdlPreview(const ProgramRegistryLookup& lookup,
                                        const std::optional<std::string>& idl,
                                        const std::string& instruction_hex,
                                        const RegistryContentRef* field_attested_idl = nullptr)
{
    using namespace idl_detail;
    nlohmann::json out{{"kind", "raw_instruction"}, {"instructionHex", instruction_hex},
        {"instructionBytes", instruction_hex.size() / 2}, {"adapter", nullptr},
        {"decoder", field_attested_idl ? "field_token_idl" : "registry_idl"}, {"decodeStatus", "registry_not_fresh"},
        {"decodeReason", ""}, {"idlVerified", false}, {"idl", nullptr},
        {"decoded", nullptr}, {"executionAuthorized", false}};
    const auto stop = [&](const std::string& status, const std::string& reason) {
        out["decodeStatus"] = status;
        out["decodeReason"] = reason.substr(0, 200);
        return out;
    };
    try {
        if (!field_attested_idl && (std::string_view(lookup.status) != "fresh" || !lookup.entry))
            return stop("registry_not_fresh", lookup.status);
        // The only alternative caller is the exact canonical token source
        // attestation. This does not synthesize a registry claim.
        const auto& ref = field_attested_idl ? *field_attested_idl : lookup.entry->idl;
        out["idl"] = {{"sha256", ref.sha256}, {"size", ref.size}, {"format", nullptr}};
        if (!idl) return stop("idl_not_attached", "");
        if (const char* refused = registeredIdlRefusal(ref, *idl)) return stop(refused, "");
        out["idlVerified"] = true;

        if (jsonDepth(*idl) > kProgramIdlMaxDepth)
            return stop("idl_malformed", "JSON nests more than 64 deep");
        const auto root = nlohmann::json::parse(*idl, nullptr, false);
        if (root.is_discarded() || !root.is_object()) return stop("idl_malformed", "not a JSON object");
        const auto format = formatOf(root);
        out["idl"]["format"] = format;
        if (format == "unknown") return stop("idl_format_unsupported", "format not recognised");

        const auto bytes = fromHex(instruction_hex);
        if (!bytes || bytes->empty()) return stop("instruction_malformed", "empty message");
        Failure failure;
        const auto messages = messagesOf(root, failure);
        if (!messages) return stop(failure.status, failure.reason);
        const Message* message = nullptr;
        for (const auto& m : *messages)
            if (m.tag == (*bytes)[0]) { message = &m; break; }
        if (!message)
            return stop("instruction_unknown_message",
                        "unknown message tag " + std::to_string((*bytes)[0]));

        Decoder decoder(root, bytes->data() + 1, bytes->size() - 1);
        for (const auto& [name, ty] : message->fields)
            if (!decoder.decode(*ty, name, 0))
                return stop(decoder.failure.status, decoder.failure.reason);
        if (!decoder.finish()) return stop(decoder.failure.status, decoder.failure.reason);

        nlohmann::json rows = nlohmann::json::array();
        for (const auto& r : decoder.rows)
            rows.push_back({{"path", r.path}, {"type", r.type}, {"value", r.value},
                            {"escaped", r.escaped}});
        out["decoded"] = {{"message", message->name}, {"tag", message->tag}, {"fields", rows}};
        out["decodeStatus"] = "decoded";
        return out;
    } catch (const std::exception&) {
        out["decoded"] = nullptr;
        return stop("idl_malformed", "decoder error");
    }
}

} // namespace field

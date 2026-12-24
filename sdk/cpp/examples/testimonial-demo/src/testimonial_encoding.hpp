#pragma once

// Testimonial V2 message encoding, owned by the Testimonial app.
//
// Field Wallet's SDK is app-neutral: an app sends Field a public program call
// as the exact instruction bytes it encoded (field::provider::ProgramIntent),
// and Field reviews those bytes without rewriting them. This header is the
// Testimonial app's own encoder for its program; nothing here is part of the
// SDK or of Field.
//
// Instruction layout: the registered SPEL v2 IDL's `publish` message
// (programs/testimonial-v2/idl.json), standard Borsh: tag 2, submission_id
// [u8; 32], timestamp_ms u64 LE, text string (u32 LE length + UTF-8),
// username option<string> (0, or 1 + u32 LE length + UTF-8). Byte for byte
// the registry codec's encoding (lezreg 0.2.1 `idl encode`, checked by
// programs/testimonial-v2/check-registry-codec.py) and what the deployed
// guest (programs/testimonial-v2/protocol.rs) parses.

#include <array>
#include <cstdint>
#include <limits>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace field::testimonial {

// The LEZ testnet zone and the deployed, registered Testimonial V2 program
// (6styXkgQQfpLAMsdXUheLntaMGvmbMRSjVv7SmLB5d23, immutable; registry revision 1;
// programs/testimonial-v2/deployments/lez-testnet/RECEIPT.json).
inline constexpr std::string_view kTestnetZoneId =
    "52a0e23142834d7fd34215a14622015982d3c0b2e5c0252a74addf9bb6671bcb";
inline constexpr std::string_view kProgramId =
    "57543e368ce8040ed1f93a10ab6f66e852b8cf8529e252f83d96ffe1e257d0ec";

// LP-0021 submission identifier: SHA-256("LP-0021:github.com/0xterricola/field-wallet").
inline constexpr std::size_t kTextMaxBytes = 512;
inline constexpr std::size_t kUsernameMaxBytes = 64;
inline constexpr std::array<std::uint8_t, 32> kSubmissionId{
    0xf0, 0xb5, 0x2a, 0x48, 0x8c, 0xa9, 0x29, 0xb0, 0xf4, 0xaf, 0x04, 0xf2, 0x9b, 0xa8,
    0x7b, 0xa2, 0xee, 0xa4, 0xe4, 0x39, 0x0a, 0x2d, 0x3d, 0x88, 0x52, 0xf2, 0x00, 0x08,
    0xdf, 0xd8, 0xc0, 0xfc,
};

namespace detail {
inline bool whitespace(std::uint32_t c)
{
    // Unicode White_Space, matching Rust str::trim (the program's rule).
    return (c >= 0x09 && c <= 0x0d) || c == 0x20 || c == 0x85 || c == 0xa0 || c == 0x1680 ||
           (c >= 0x2000 && c <= 0x200a) || c == 0x2028 || c == 0x2029 || c == 0x202f ||
           c == 0x205f || c == 0x3000;
}

// Well-formed UTF-8, no control or bidi-override characters, not blank.
inline bool validText(std::span<const std::uint8_t> bytes)
{
    bool nonblank = false;
    for (std::size_t i = 0; i < bytes.size();) {
        const auto lead = bytes[i++];
        std::uint32_t c = lead, minimum = 0;
        std::size_t trailing = 0;
        if (lead < 0x80) {}
        else if (lead >= 0xc2 && lead <= 0xdf) { c &= 0x1f; minimum = 0x80; trailing = 1; }
        else if (lead >= 0xe0 && lead <= 0xef) { c &= 0x0f; minimum = 0x800; trailing = 2; }
        else if (lead >= 0xf0 && lead <= 0xf4) { c &= 0x07; minimum = 0x10000; trailing = 3; }
        else return false;
        if (trailing > bytes.size() - i) return false;
        while (trailing > 0) {
            --trailing;
            const auto continuation = bytes[i++];
            if ((continuation & 0xc0) != 0x80) return false;
            c = (c << 6) | (continuation & 0x3f);
        }
        if (c < minimum || c > 0x10ffff || (c >= 0xd800 && c <= 0xdfff) || c <= 0x1f ||
            (c >= 0x7f && c <= 0x9f) || (c >= 0x202a && c <= 0x202e) || (c >= 0x2066 && c <= 0x2069))
            return false;
        nonblank |= !whitespace(c);
    }
    return nonblank;
}

inline std::span<const std::uint8_t> bytesOf(const std::string& s)
{
    return {reinterpret_cast<const std::uint8_t*>(s.data()), s.size()};
}
} // namespace detail

// nullptr when the text and optional username can be published as given;
// otherwise the reason, so the composer can say exactly what to change.
inline const char* inputRefusal(const std::string& text, const std::string& username)
{
    if (text.empty()) return "testimonial_text_empty";
    if (text.size() > kTextMaxBytes) return "testimonial_text_too_long";
    if (!detail::validText(detail::bytesOf(text))) return "testimonial_text_invalid";
    if (username.size() > kUsernameMaxBytes) return "testimonial_username_too_long";
    if (!username.empty() && !detail::validText(detail::bytesOf(username)))
        return "testimonial_username_invalid";
    return nullptr;
}

// Lowercase hex instruction bytes, or nullopt when the input is refused.
inline std::optional<std::string> encodeInstruction(const std::string& text,
                                                    const std::string& username,
                                                    std::uint64_t timestamp_ms)
{
    if (inputRefusal(text, username) || timestamp_ms == 0 ||
        timestamp_ms > std::numeric_limits<std::uint64_t>::max() - 3600000ULL)
        return std::nullopt;
    std::vector<std::uint8_t> bytes{2};
    bytes.insert(bytes.end(), kSubmissionId.begin(), kSubmissionId.end());
    for (unsigned i = 0; i != 8; ++i)
        bytes.push_back(static_cast<std::uint8_t>(timestamp_ms >> (8 * i)));
    const auto add = [&bytes](const std::string& value) {
        for (unsigned i = 0; i < 4; ++i)
            bytes.push_back(static_cast<std::uint8_t>(value.size() >> (8 * i)));
        bytes.insert(bytes.end(), value.begin(), value.end());
    };
    add(text);
    bytes.push_back(username.empty() ? 0 : 1);
    if (!username.empty())
        add(username);
    constexpr char hex[] = "0123456789abcdef";
    std::string out;
    out.reserve(bytes.size() * 2);
    for (const auto byte : bytes) {
        out += hex[byte >> 4];
        out += hex[byte & 15];
    }
    return out;
}

} // namespace field::testimonial

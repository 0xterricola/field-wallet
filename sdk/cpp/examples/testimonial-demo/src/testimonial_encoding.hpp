#pragma once

// Testimonial v1 message encoding, owned by the Testimonial reference app.
//
// Field Wallet's SDK is app-neutral: an app sends Field a public program call
// as the exact instruction bytes it encoded (field::provider::ProgramIntent),
// and Field reviews those bytes without rewriting them. This header is the
// Testimonial app's own encoder for its program; nothing here is part of the
// SDK. Field ships a separate, independent reference decoder for this program
// (modules/field_wallet/src/testimonial_effect.h, an evidence adapter), and a
// source-tree test checks that the two agree.
//
// Instruction layout (program protocol v1): version byte 1, the 32-byte
// submission identifier, u64 LE timestamp in milliseconds, u16 LE length +
// UTF-8 text, a username tag (0 none, 1 present) and, when present, u16 LE
// length + UTF-8 username.

#include <array>
#include <cstdint>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace field::testimonial {

// The deployed Testimonial v1 program on the LEZ testnet zone.
inline constexpr std::string_view kTestnetZoneId =
    "52a0e23142834d7fd34215a14622015982d3c0b2e5c0252a74addf9bb6671bcb";
inline constexpr std::string_view kProgramId =
    "7977543bb29c3b2fe7c6b89b4968c88b82a4e741af72cc874af47cc09ec45779";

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
    if (inputRefusal(text, username) || timestamp_ms == 0)
        return std::nullopt;
    std::vector<std::uint8_t> bytes{1};
    bytes.insert(bytes.end(), kSubmissionId.begin(), kSubmissionId.end());
    for (unsigned i = 0; i != 8; ++i)
        bytes.push_back(static_cast<std::uint8_t>(timestamp_ms >> (8 * i)));
    const auto add = [&bytes](const std::string& value) {
        bytes.push_back(static_cast<std::uint8_t>(value.size()));
        bytes.push_back(static_cast<std::uint8_t>(value.size() >> 8));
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

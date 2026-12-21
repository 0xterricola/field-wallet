#pragma once

#include <array>
#include <cstdint>
#include <limits>
#include <optional>
#include <span>
#include <string>
#include <utility>

namespace field {

// Read-only description of an instruction. No authorization or state claim.
struct TestimonialPublicationEffect {
    std::uint64_t timestamp_ms;
    std::uint64_t expires_ms;
    std::string text;
    std::optional<std::string> username;
};

namespace testimonial_effect_detail {
inline constexpr std::array<std::uint8_t, 32> submission_id{
    0xf0, 0xb5, 0x2a, 0x48, 0x8c, 0xa9, 0x29, 0xb0, 0xf4, 0xaf, 0x04, 0xf2, 0x9b, 0xa8,
    0x7b, 0xa2, 0xee, 0xa4, 0xe4, 0x39, 0x0a, 0x2d, 0x3d, 0x88, 0x52, 0xf2, 0x00, 0x08,
    0xdf, 0xd8, 0xc0, 0xfc,
};
inline constexpr std::uint64_t window_ms = 3'600'000;

inline bool whitespace(std::uint32_t c)
{
    // Unicode White_Space, matching Rust str::trim for protocol v1.
    return (c >= 0x09 && c <= 0x0d) || c == 0x20 || c == 0x85 ||
           c == 0xa0 || c == 0x1680 || (c >= 0x2000 && c <= 0x200a) ||
           c == 0x2028 || c == 0x2029 || c == 0x202f ||
           c == 0x205f || c == 0x3000;
}

inline bool valid_text(std::span<const std::uint8_t> bytes)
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
        if (c < minimum || c > 0x10ffff || (c >= 0xd800 && c <= 0xdfff) ||
            c <= 0x1f || (c >= 0x7f && c <= 0x9f) ||
            (c >= 0x202a && c <= 0x202e) || (c >= 0x2066 && c <= 0x2069))
            return false;
        nonblank |= !whitespace(c);
    }
    return nonblank;
}

inline std::optional<std::string> read_text(
    std::span<const std::uint8_t>& rest, std::size_t max)
{
    if (rest.size() < 2) return std::nullopt;
    const auto n = std::size_t{rest[0]} | (std::size_t{rest[1]} << 8);
    rest = rest.subspan(2);
    if (!n || n > max || n > rest.size()) return std::nullopt;
    const auto bytes = rest.first(n);
    if (!valid_text(bytes)) return std::nullopt;
    rest = rest.subspan(n);
    return std::string(reinterpret_cast<const char*>(bytes.data()), n);
}
} // namespace testimonial_effect_detail

inline std::optional<TestimonialPublicationEffect> decodeTestimonialPublicationEffect(
    std::span<const std::uint8_t> bytes)
{
    using namespace testimonial_effect_detail;
    constexpr std::size_t prefix = 1 + submission_id.size() + 8;
    if (bytes.size() < prefix || bytes[0] != 1) return std::nullopt;
    for (std::size_t i = 0; i < submission_id.size(); ++i)
        if (bytes[1 + i] != submission_id[i]) return std::nullopt;
    std::uint64_t timestamp = 0;
    for (std::size_t i = 0; i < 8; ++i)
        timestamp |= std::uint64_t{bytes[1 + submission_id.size() + i]} << (8 * i);
    if (!timestamp || timestamp > std::numeric_limits<std::uint64_t>::max() - window_ms)
        return std::nullopt;
    auto rest = bytes.subspan(prefix);
    auto text = read_text(rest, 512);
    if (!text || rest.empty()) return std::nullopt;
    const auto tag = rest.front();
    rest = rest.subspan(1);
    std::optional<std::string> username;
    if (tag == 1) {
        username = read_text(rest, 64);
        if (!username) return std::nullopt;
    } else if (tag != 0) {
        return std::nullopt;
    }
    if (!rest.empty()) return std::nullopt;
    return TestimonialPublicationEffect{timestamp, timestamp + window_ms,
                                        std::move(*text), std::move(username)};
}
} // namespace field

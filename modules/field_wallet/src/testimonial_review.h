#pragma once

#include "testimonial_effect.h"

#include <cstdint>
#include <optional>
#include <span>
#include <string>
#include <vector>

namespace field {

// Testimonial v1 field limits, in UTF-8 bytes (the program's own bounds).
inline constexpr std::size_t kTestimonialTextMaxBytes = 512;
inline constexpr std::size_t kTestimonialUsernameMaxBytes = 64;

// nullptr when the text and optional username are publishable as given;
// otherwise the reason, so the composer can say exactly what to change.
inline const char* testimonialInputRefusal(const std::string& text, const std::string& username)
{
    using testimonial_effect_detail::valid_text;
    const auto bytes = [](const std::string& s) {
        return std::span<const std::uint8_t>(
            reinterpret_cast<const std::uint8_t*>(s.data()), s.size());
    };
    if (text.empty())
        return "testimonial_text_empty";
    if (text.size() > kTestimonialTextMaxBytes)
        return "testimonial_text_too_long";
    if (!valid_text(bytes(text)))
        return "testimonial_text_invalid";
    if (username.size() > kTestimonialUsernameMaxBytes)
        return "testimonial_username_too_long";
    if (!username.empty() && !valid_text(bytes(username)))
        return "testimonial_username_invalid";
    return nullptr;
}

// Instruction bytes for Testimonial v1, hex-encoded: version 1, submission
// identifier, u64 LE timestamp (ms), u16 LE length + text, username tag
// (0 none, 1 present) and u16 LE length + username. The result always
// decodes with decodeTestimonialPublicationEffect, or nullopt is returned.
inline std::optional<std::string> encodeTestimonialInstruction(
    const std::string& text, const std::string& username, std::uint64_t timestamp_ms)
{
    if (testimonialInputRefusal(text, username))
        return std::nullopt;
    std::vector<std::uint8_t> bytes{1};
    const auto& submission = testimonial_effect_detail::submission_id;
    bytes.insert(bytes.end(), submission.begin(), submission.end());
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
    const auto effect = decodeTestimonialPublicationEffect(bytes);
    if (!effect || effect->text != text ||
        effect->username.value_or(std::string()) != username)
        return std::nullopt;
    constexpr char hex[] = "0123456789abcdef";
    std::string out;
    out.reserve(bytes.size() * 2);
    for (const auto byte : bytes) {
        out += hex[byte >> 4];
        out += hex[byte & 15];
    }
    return out;
}

// The effect a stored instruction describes, or nullopt when it is not a
// Testimonial v1 instruction.
inline std::optional<TestimonialPublicationEffect> testimonialEffectOf(
    const std::string& instruction_hex)
{
    if (instruction_hex.size() % 2 != 0 || instruction_hex.size() > 1244)
        return std::nullopt;
    std::vector<std::uint8_t> bytes;
    bytes.reserve(instruction_hex.size() / 2);
    const auto nibble = [](char c) -> int {
        if (c >= '0' && c <= '9') return c - '0';
        if (c >= 'a' && c <= 'f') return c - 'a' + 10;
        return -1;
    };
    for (std::size_t i = 0; i < instruction_hex.size(); i += 2) {
        const int hi = nibble(instruction_hex[i]), lo = nibble(instruction_hex[i + 1]);
        if (hi < 0 || lo < 0)
            return std::nullopt;
        bytes.push_back(static_cast<std::uint8_t>(hi * 16 + lo));
    }
    return decodeTestimonialPublicationEffect(bytes);
}

} // namespace field

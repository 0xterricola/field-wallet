#pragma once

// Evidence adapters for reviewing app-origin public program calls.
//
// The general review path is app-neutral: it always shows the program, the
// zone, the exact instruction bytes and their size, and it reports program
// evidence (pinned bytecode, registry entry, recorded source rebuild) as
// separate statuses. An adapter only adds a human-readable decoding for one
// specific (zone, program) pair that Field ships a reference decoder for.
// An adapter never authorizes anything, never changes the bytes, and a
// failed decoding is shown as such; it is not a refusal of the request.
//
// Adapters shipped in this build:
//   - Testimonial v1 on LEZ testnet (reference app): testimonial_effect.h.

#include "builtin_program_artifacts.h"
#include "testimonial_effect.h"

#include <cstdint>
#include <optional>
#include <string>
#include <vector>

#include <nlohmann/json.hpp>

namespace field {

namespace program_review_detail {
inline std::optional<std::vector<std::uint8_t>> bytesOf(const std::string& hex)
{
    if (hex.size() % 2 != 0)
        return std::nullopt;
    std::vector<std::uint8_t> bytes;
    bytes.reserve(hex.size() / 2);
    const auto nibble = [](char c) -> int {
        if (c >= '0' && c <= '9') return c - '0';
        if (c >= 'a' && c <= 'f') return c - 'a' + 10;
        return -1;
    };
    for (std::size_t i = 0; i < hex.size(); i += 2) {
        const int hi = nibble(hex[i]), lo = nibble(hex[i + 1]);
        if (hi < 0 || lo < 0)
            return std::nullopt;
        bytes.push_back(static_cast<std::uint8_t>(hi * 16 + lo));
    }
    return bytes;
}
} // namespace program_review_detail

// The adapter name for a (zone, program) pair, or nullptr when Field ships
// no reference decoder for it.
inline const char* programReviewAdapterName(const std::string& zone_id,
                                            const std::string& program_id)
{
    if (zone_id == kTestimonialTestnetV1.zone && program_id == kTestimonialTestnetV1.program)
        return "testimonial_v1_reference";
    return nullptr;
}

// What the review shows for one instruction: always the raw bytes; plus a
// decoding when an adapter knows the program and the bytes decode.
//   {"kind": "raw_instruction", "instructionHex", "instructionBytes",
//    "adapter": null | name, "decoded": null | {...}, "decodeStatus":
//    "no_adapter" | "decoded" | "undecodable"}
inline nlohmann::json programEffectPreview(const std::string& zone_id,
                                           const std::string& program_id,
                                           const std::string& instruction_hex)
{
    nlohmann::json out{
        {"kind", "raw_instruction"},
        {"instructionHex", instruction_hex},
        {"instructionBytes", instruction_hex.size() / 2},
        {"adapter", nullptr},
        {"decoded", nullptr},
        {"decodeStatus", "no_adapter"},
    };
    const char* adapter = programReviewAdapterName(zone_id, program_id);
    if (!adapter)
        return out;
    out["adapter"] = adapter;
    out["decodeStatus"] = "undecodable";
    const auto bytes = program_review_detail::bytesOf(instruction_hex);
    if (!bytes)
        return out;
    const auto effect = decodeTestimonialPublicationEffect(*bytes);
    if (!effect)
        return out;
    out["decodeStatus"] = "decoded";
    out["decoded"] = {
        {"kind", "testimonial_publication"},
        {"text", effect->text},
        {"username", effect->username ? nlohmann::json(*effect->username) : nlohmann::json(nullptr)},
        {"timestampMs", effect->timestamp_ms},
        {"expiresMs", effect->expires_ms},
    };
    return out;
}

} // namespace field

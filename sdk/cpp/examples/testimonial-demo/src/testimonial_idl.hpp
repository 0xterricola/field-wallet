#pragma once

// The Testimonial V2 program's registered IDL: the exact canonical (RFC 8785)
// bytes of programs/testimonial-v2/idl.json that its LEZ Program Registry
// deployer entry names (808 bytes, sha256 5900a0d8...71eb, Storage CID
// zDvZRwzm75VqgGGEYM6irAn37xkaj37iUHzrJ4SkrujeMoKzhtLu).
//
// The app attaches these bytes to its own review request so Field can decode
// the instruction for the user. Field never trusts this copy: it keeps the
// bytes only if they hash to the program's fresh registry entry.

#include <cstddef>
#include <string_view>

namespace field::testimonial {

inline constexpr std::string_view kRegisteredIdl =
    R"~({"description":"Field Testimonial v2. Standard Borsh-compatible message. Program requires an authorized root call, one immutable record per receiver; validates submission identifier, timestamp and text. IDL does not authorize execution.","messages":[{"fields":[{"name":"submission_id","type":{"array":["u8",32]}},{"name":"timestamp_ms","type":"u64"},{"name":"text","type":"string"},{"name":"username","type":{"option":"string"}}],"name":"publish","tag":2}],"name":"field_testimonial","state":{"defined":"TestimonialRecord"},"types":[{"name":"TestimonialRecord","type":{"fields":[{"name":"tag","type":"u8"},{"name":"submission_id","type":{"array":["u8",32]}},{"name":"timestamp_ms","type":"u64"},{"name":"text","type":"string"},{"name":"username","type":{"option":"string"}}],"kind":"struct"}}],"version":"2"})~";
inline constexpr std::string_view kRegisteredIdlSha256 =
    "5900a0d8d26da5fa0df757cbcef70489dc273fe8e70de3fed5236d2ab8d271eb";
inline constexpr std::size_t kRegisteredIdlBytes = 808;
static_assert(kRegisteredIdl.size() == kRegisteredIdlBytes);

} // namespace field::testimonial

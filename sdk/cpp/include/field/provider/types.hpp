#pragma once

#include <array>
#include <charconv>
#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <system_error>

namespace field::provider {

inline constexpr unsigned api_version = 1;

inline bool canonicalDecimal(std::string_view value)
{
    if (value.empty() ||
        (value.size() > 1 && value.front() == '0'))
        return false;

    for (const char c : value)
        if (c < '0' || c > '9')
            return false;

    return true;
}

inline std::optional<std::uint64_t>
parseRequestId(std::string_view value)
{
    if (!canonicalDecimal(value) || value.size() > 20)
        return std::nullopt;

    std::uint64_t result = 0;
    const auto parsed = std::from_chars(
        value.data(), value.data() + value.size(), result);

    if (parsed.ec != std::errc{} ||
        parsed.ptr != value.data() + value.size())
        return std::nullopt;

    return result;
}

inline std::optional<std::string>
encodeAmountLe16Hex(std::string_view value)
{
    if (!canonicalDecimal(value) || value.size() > 39)
        return std::nullopt;

    std::array<std::uint8_t, 16> bytes{};

    for (const char digit : value) {
        unsigned carry = static_cast<unsigned>(digit - '0');

        for (auto& byte : bytes) {
            const unsigned next =
                static_cast<unsigned>(byte) * 10u + carry;

            byte = static_cast<std::uint8_t>(next & 255u);
            carry = next >> 8u;
        }

        if (carry != 0)
            return std::nullopt;
    }

    constexpr char hex[] = "0123456789abcdef";

    std::string encoded;
    encoded.reserve(32);

    for (const auto byte : bytes) {
        encoded.push_back(hex[byte >> 4u]);
        encoded.push_back(hex[byte & 15u]);
    }

    return encoded;
}

inline std::optional<std::string>
encodeTransferAmount(std::string_view value)
{
    if (value == "0")
        return std::nullopt;

    return encodeAmountLe16Hex(value);
}

} // namespace field::provider

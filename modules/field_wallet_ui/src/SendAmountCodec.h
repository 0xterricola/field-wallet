#ifndef FIELD_WALLET_SEND_AMOUNT_CODEC_H
#define FIELD_WALLET_SEND_AMOUNT_CODEC_H

#include <QString>

#include <array>
#include <cstdint>
#include <optional>

namespace field_wallet_ui {

// Convert positive decimal u128 to exactly 16 little-endian bytes,
// represented as 32 lowercase hexadecimal characters.
//
// Rejects zero, invalid characters and values above UINT128_MAX.
// Uses integer arithmetic only.
inline std::optional<QString> decimalToLe16Hex(
    const QString& input)
{
    if (input.isEmpty())
        return std::nullopt;

    std::array<std::uint8_t, 16> bytes{};
    bool nonzero = false;

    for (const QChar character : input) {
        const ushort code = character.unicode();

        if (code < '0' || code > '9')
            return std::nullopt;

        int carry = code - '0';

        if (carry != 0)
            nonzero = true;

        for (auto& byte : bytes) {
            const int value =
                static_cast<int>(byte) * 10 + carry;

            byte = static_cast<std::uint8_t>(value & 0xff);
            carry = value >> 8;
        }

        if (carry != 0)
            return std::nullopt;
    }

    if (!nonzero)
        return std::nullopt;

    static constexpr char hex[] =
        "0123456789abcdef";

    QString result;
    result.reserve(32);

    for (const auto byte : bytes) {
        result.append(QChar(hex[byte >> 4]));
        result.append(QChar(hex[byte & 15]));
    }

    return result;
}

} // namespace field_wallet_ui

#endif

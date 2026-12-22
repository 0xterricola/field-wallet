#ifndef FIELD_WALLET_ACCOUNT_ADDRESS_CODEC_H
#define FIELD_WALLET_ACCOUNT_ADDRESS_CODEC_H

#include <QString>

#include <array>
#include <cstdint>
#include <optional>
#include <vector>

namespace field_wallet_ui {

// LEZ account address text (LEZ v0.4.1, lee/state_machine/core/src/account.rs:
// AccountId Display / FromStr): Base58 with the Bitcoin alphabet, one '1' per
// leading zero byte, and exactly 32 decoded bytes. Field's internal account
// identifier stays 64 lowercase hexadecimal characters; these helpers only
// convert at the display and input boundary.

inline constexpr char kBase58Alphabet[] =
    "123456789ABCDEFGHJKLMNPQRSTUVWXYZabcdefghijkmnopqrstuvwxyz";

namespace detail {

inline int base58Digit(const ushort c)
{
    for (int i = 0; i < 58; ++i) {
        if (static_cast<ushort>(kBase58Alphabet[i]) == c)
            return i;
    }
    return -1;
}

inline int hexDigit(const ushort c)
{
    if (c >= '0' && c <= '9') return c - '0';
    if (c >= 'a' && c <= 'f') return c - 'a' + 10;
    if (c >= 'A' && c <= 'F') return c - 'A' + 10;
    return -1;
}

inline std::optional<std::array<std::uint8_t, 32>> bytesFromHex64(
    const QString& hex)
{
    if (hex.size() != 64)
        return std::nullopt;
    std::array<std::uint8_t, 32> bytes{};
    for (int i = 0; i < 32; ++i) {
        const int high = hexDigit(hex[2 * i].unicode());
        const int low = hexDigit(hex[2 * i + 1].unicode());
        if (high < 0 || low < 0)
            return std::nullopt;
        bytes[static_cast<std::size_t>(i)] =
            static_cast<std::uint8_t>(high * 16 + low);
    }
    return bytes;
}

inline QString encodeBase58(const std::array<std::uint8_t, 32>& bytes)
{
    std::size_t zeros = 0;
    while (zeros < bytes.size() && bytes[zeros] == 0)
        ++zeros;
    std::vector<std::uint8_t> digits;   // base 58, least significant first
    for (const std::uint8_t b : bytes) {
        unsigned carry = b;
        for (auto& d : digits) {
            carry += static_cast<unsigned>(d) * 256;
            d = static_cast<std::uint8_t>(carry % 58);
            carry /= 58;
        }
        while (carry > 0) {
            digits.push_back(static_cast<std::uint8_t>(carry % 58));
            carry /= 58;
        }
    }
    QString out(static_cast<int>(zeros), QLatin1Char('1'));
    for (auto it = digits.rbegin(); it != digits.rend(); ++it)
        out += QLatin1Char(kBase58Alphabet[*it]);
    return out;
}

} // namespace detail

// Canonical Base58 text of a 64-character hexadecimal account identifier.
inline std::optional<QString> base58FromAccountIdHex(const QString& hex)
{
    const auto bytes = detail::bytesFromHex64(hex);
    if (!bytes.has_value())
        return std::nullopt;
    return detail::encodeBase58(*bytes);
}

// The 32 account bytes as 64 lowercase hexadecimal characters, from a
// Base58 address. Rejects characters outside the alphabet and any decoded
// length other than 32 bytes (a 32-byte value never needs more than 44).
inline std::optional<QString> accountIdHexFromBase58(const QString& text)
{
    if (text.isEmpty() || text.size() > 44)
        return std::nullopt;
    std::vector<std::uint8_t> number;   // base 256, least significant first
    int zeros = 0;
    bool leading = true;
    for (const QChar character : text) {
        const int value = detail::base58Digit(character.unicode());
        if (value < 0)
            return std::nullopt;
        if (leading && value == 0) {
            ++zeros;
            continue;
        }
        leading = false;
        unsigned carry = static_cast<unsigned>(value);
        for (auto& byte : number) {
            carry += static_cast<unsigned>(byte) * 58;
            byte = static_cast<std::uint8_t>(carry & 0xff);
            carry >>= 8;
        }
        while (carry > 0) {
            number.push_back(static_cast<std::uint8_t>(carry & 0xff));
            carry >>= 8;
        }
    }
    if (static_cast<std::size_t>(zeros) + number.size() != 32)
        return std::nullopt;
    std::array<std::uint8_t, 32> bytes{};
    for (std::size_t i = 0; i < number.size(); ++i)
        bytes[31 - i] = number[i];
    static const char kHex[] = "0123456789abcdef";
    QString hex;
    hex.reserve(64);
    for (const std::uint8_t b : bytes) {
        hex += QLatin1Char(kHex[b >> 4]);
        hex += QLatin1Char(kHex[b & 0x0f]);
    }
    return hex;
}

// A public transfer recipient as typed or pasted, after trimming
// surrounding whitespace: 64 hexadecimal characters (either case), a Base58
// address, or the upstream CLI's "Public/<base58>" form (LEZ v0.4.1
// lez/wallet/src/account.rs AccountIdWithPrivacy, case-sensitive prefix).
// "Private/..." and any other prefix are refused: a public transfer never
// targets a private account. Returns the internal form, 64 lowercase
// hexadecimal characters. Hex and Base58 cannot be confused: a 32-byte
// Base58 address is at most 44 characters long.
inline std::optional<QString> accountIdHexFromAddress(const QString& input)
{
    const QString text = input.trimmed();
    static const QString kPublicPrefix = QStringLiteral("Public/");
    if (text.startsWith(kPublicPrefix))
        return accountIdHexFromBase58(text.mid(kPublicPrefix.size()));
    if (text.size() == 64) {
        if (!detail::bytesFromHex64(text).has_value())
            return std::nullopt;
        return text.toLower();
    }
    return accountIdHexFromBase58(text);
}

} // namespace field_wallet_ui

#endif

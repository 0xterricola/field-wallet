#ifndef FIELD_PRIVATE_RECIPIENT_KEYS_H
#define FIELD_PRIVATE_RECIPIENT_KEYS_H

// Receive keys of a private account, as another user's wallet needs them to
// send to it (LEZ Core 0.8.1 transfer_private / transfer_shielded `to_keys`).
//
// They are PUBLIC keys only: the nullifier public key (32 bytes) and the
// ML-KEM-768 viewing public key (1184 bytes). No secret, seed or account
// metadata is part of them.
//
// Field reads and writes the share format of the official LEZ CLI
// (`wallet account show-keys`, read by `--to-keys <file>`): two lines, the
// npk in hex, then the vpk in hex. It also accepts LEZ Core's own JSON
// object (get_private_account_keys:
// {"nullifier_public_key": hex32, "viewing_public_key": hex}), so a sender
// can paste either. Parsing is strict: exact lengths, hex only, nothing else
// in the text.

#include <nlohmann/json.hpp>

#include <cctype>
#include <optional>
#include <string>

namespace field {

inline constexpr std::size_t kNullifierPublicKeyHexLength = 64;   // 32 bytes
inline constexpr std::size_t kViewingPublicKeyHexLength = 2368;   // 1184 bytes

struct PrivateRecipientKeys {
    std::string npk_hex; // lowercase, 64 hex
    std::string vpk_hex; // lowercase, 2368 hex

    bool operator==(const PrivateRecipientKeys& other) const
    {
        return npk_hex == other.npk_hex && vpk_hex == other.vpk_hex;
    }
};

namespace detail {

inline std::optional<std::string> canonicalHex(const std::string& value,
                                               std::size_t length)
{
    if (value.size() != length)
        return std::nullopt;
    std::string out;
    out.reserve(length);
    for (const unsigned char c : value) {
        if (!std::isxdigit(c))
            return std::nullopt;
        out.push_back(static_cast<char>(std::tolower(c)));
    }
    return out;
}

inline std::string trimAscii(const std::string& value)
{
    std::size_t begin = 0;
    std::size_t end = value.size();
    while (begin < end && std::isspace(static_cast<unsigned char>(value[begin])))
        ++begin;
    while (end > begin && std::isspace(static_cast<unsigned char>(value[end - 1])))
        --end;
    return value.substr(begin, end - begin);
}

} // namespace detail

inline bool isNullifierPublicKeyHex(const std::string& value)
{
    return detail::canonicalHex(value, kNullifierPublicKeyHexLength).has_value();
}

inline bool isViewingPublicKeyHex(const std::string& value)
{
    return detail::canonicalHex(value, kViewingPublicKeyHexLength).has_value();
}

// FIPS 203 encapsulation-key check for ML-KEM-768 (k = 3): the first
// 3 * 384 bytes are ByteEncode12 of 768 coefficients, each of which must be
// below q = 3329; the last 32 bytes are the seed rho. A key that fails this
// is not a valid public key, whatever its length.
inline bool isWellFormedMlKem768EncapsulationKeyHex(const std::string& vpk_hex)
{
    if (vpk_hex.size() != kViewingPublicKeyHexLength)
        return false;
    const auto byteAt = [&](std::size_t i) -> int {
        const auto nibble = [](char c) -> int {
            if (c >= '0' && c <= '9') return c - '0';
            if (c >= 'a' && c <= 'f') return c - 'a' + 10;
            if (c >= 'A' && c <= 'F') return c - 'A' + 10;
            return -1;
        };
        const int hi = nibble(vpk_hex[2 * i]), lo = nibble(vpk_hex[2 * i + 1]);
        return hi < 0 || lo < 0 ? -1 : hi * 16 + lo;
    };
    constexpr std::size_t kEncodedPolynomials = 3 * 384;
    for (std::size_t i = 0; i < kEncodedPolynomials; i += 3) {
        const int b0 = byteAt(i), b1 = byteAt(i + 1), b2 = byteAt(i + 2);
        if (b0 < 0 || b1 < 0 || b2 < 0)
            return false;
        const int c0 = b0 | ((b1 & 0x0f) << 8);
        const int c1 = (b1 >> 4) | (b2 << 4);
        if (c0 >= 3329 || c1 >= 3329)
            return false;
    }
    for (std::size_t i = kEncodedPolynomials; i < kViewingPublicKeyHexLength / 2; ++i)
        if (byteAt(i) < 0)
            return false;
    return true;
}

inline std::optional<PrivateRecipientKeys> makePrivateRecipientKeys(
    const std::string& npk_hex, const std::string& vpk_hex)
{
    auto npk = detail::canonicalHex(npk_hex, kNullifierPublicKeyHexLength);
    auto vpk = detail::canonicalHex(vpk_hex, kViewingPublicKeyHexLength);
    if (!npk || !vpk || !isWellFormedMlKem768EncapsulationKeyHex(*vpk))
        return std::nullopt;
    // An all-zero npk is never a derived key; refuse it rather than send
    // to an unspendable note.
    if (npk->find_first_not_of('0') == std::string::npos ||
        vpk->find_first_not_of('0') == std::string::npos)
        return std::nullopt;
    return PrivateRecipientKeys{std::move(*npk), std::move(*vpk)};
}

// LEZ Core's JSON (get_private_account_keys output, transfer_private input).
inline std::optional<PrivateRecipientKeys> privateRecipientKeysFromCoreJson(
    const std::string& raw)
{
    const auto doc = nlohmann::json::parse(raw, nullptr, false);
    if (doc.is_discarded() || !doc.is_object() || doc.size() != 2)
        return std::nullopt;
    const auto npk = doc.find("nullifier_public_key");
    const auto vpk = doc.find("viewing_public_key");
    if (npk == doc.end() || vpk == doc.end() ||
        !npk->is_string() || !vpk->is_string())
        return std::nullopt;
    return makePrivateRecipientKeys(npk->get<std::string>(), vpk->get<std::string>());
}

inline std::string privateRecipientKeysToCoreJson(const PrivateRecipientKeys& keys)
{
    nlohmann::json doc = nlohmann::json::object();
    doc["nullifier_public_key"] = keys.npk_hex;
    doc["viewing_public_key"] = keys.vpk_hex;
    return doc.dump();
}

// The LEZ CLI share format: "<npk hex>\n<vpk hex>\n".
inline std::string privateRecipientKeysToShareText(const PrivateRecipientKeys& keys)
{
    return keys.npk_hex + "\n" + keys.vpk_hex + "\n";
}

// Accepts the share text (two non-empty lines, surrounding blank lines and
// whitespace ignored) or LEZ Core's JSON object. Anything else is refused.
inline std::optional<PrivateRecipientKeys> parsePrivateRecipientKeys(
    const std::string& text)
{
    const std::string trimmed = detail::trimAscii(text);
    if (trimmed.empty())
        return std::nullopt;
    if (trimmed.front() == '{')
        return privateRecipientKeysFromCoreJson(trimmed);

    std::string lines[3];
    std::size_t count = 0;
    std::size_t start = 0;
    while (start <= trimmed.size()) {
        std::size_t end = trimmed.find('\n', start);
        if (end == std::string::npos)
            end = trimmed.size();
        const std::string line = detail::trimAscii(trimmed.substr(start, end - start));
        if (!line.empty()) {
            if (count == 2)
                return std::nullopt;
            lines[count++] = line;
        }
        start = end + 1;
    }
    if (count != 2)
        return std::nullopt;
    return makePrivateRecipientKeys(lines[0], lines[1]);
}

} // namespace field

#endif

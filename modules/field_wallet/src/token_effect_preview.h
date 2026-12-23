#pragma once

// Human-readable effect of a token transfer, for review and approval
// previews. It names the asset (the definition's own name when it decodes,
// and always the definition ID), the exact amount in raw units, the
// recipient and the token program, and states whether that program is the
// verified deployment for the wallet's zone. Display only: token writes stay
// unavailable on official Core 0.8.1 (the holder's actor authorization is not
// preserved; upstream c4a403de), and this preview never enables them.

#include <nlohmann/json.hpp>

#include <cstdint>
#include <string>

namespace field {

inline constexpr const char* kTokenWriteBlocker = "official_core_actor_authorization_unavailable";

namespace detail {
// LE u128 hex (32 chars) to a decimal string; "" when malformed.
inline std::string le16HexToDecimal(const std::string& hex)
{
    if (hex.size() != 32)
        return {};
    unsigned __int128 value = 0;
    for (int i = 15; i >= 0; --i) {
        const auto byte = hex.substr(static_cast<std::size_t>(2 * i), 2);
        if (byte.find_first_not_of("0123456789abcdef") != std::string::npos)
            return {};
        value = (value << 8) | static_cast<unsigned>(std::stoul(byte, nullptr, 16));
    }
    if (value == 0)
        return "0";
    std::string out;
    while (value) {
        out.insert(out.begin(), static_cast<char>('0' + static_cast<int>(value % 10)));
        value /= 10;
    }
    return out;
}

// A token name is shown only if it is short printable ASCII; anything else
// (including bidi or control characters) is dropped, never shown.
inline std::string displayableTokenName(const std::string& name)
{
    if (name.empty() || name.size() > 32)
        return {};
    for (const unsigned char c : name)
        if (c < 0x20 || c > 0x7e)
            return {};
    return name;
}

inline std::string shortId(const std::string& id)
{
    return id.size() > 12 ? id.substr(0, 6) + "…" + id.substr(id.size() - 4) : id;
}
} // namespace detail

inline nlohmann::json tokenTransferEffectPreview(const std::string& token_name,
    const std::string& definition_id, const std::string& program_id,
    const std::string& zone_id, const std::string& amount_le16_hex,
    const std::string& recipient, bool program_verified)
{
    const std::string amount = detail::le16HexToDecimal(amount_le16_hex);
    const std::string name = detail::displayableTokenName(token_name);
    const std::string asset = name.empty()
        ? "token " + detail::shortId(definition_id)
        : name + " (" + detail::shortId(definition_id) + ")";
    nlohmann::json out{
        {"kind", "token_transfer"},
        {"asset", {{"name", name}, {"definitionId", definition_id}}},
        {"amountRaw", amount},
        {"recipient", recipient},
        {"programId", program_id},
        {"programVerified", program_verified},
        {"zoneId", zone_id},
        {"writeAvailable", false},
        {"blocker", kTokenWriteBlocker},
    };
    out["summary"] = "Transfer " + (amount.empty() ? std::string("?") : amount) +
        " raw units of " + asset + " to " + detail::shortId(recipient) + " with " +
        (program_verified ? "the verified token program " : "an UNVERIFIED program ") +
        detail::shortId(program_id) + ". Review only: token transfers cannot be sent on "
        "official LEZ Core 0.8.1.";
    return out;
}

} // namespace field

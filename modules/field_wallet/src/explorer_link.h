#pragma once

// Explorer links for transaction hashes. Only the verified official LEZ
// testnet zone has a reviewed explorer; any other zone (a local devnet, an
// unpinned or unverified zone) gets none, so its hashes are never linked to
// the official explorer. Field never opens or fetches the link itself.

#include <optional>
#include <string>
#include <string_view>

#include "zone_binding.h"

namespace field {

inline constexpr std::string_view kOfficialTestnetNetwork = "lez-testnet";
inline constexpr std::string_view kOfficialTestnetExplorerTransactionPrefix =
    "https://explorer.testnet.lez.logos.co/transaction/";

// Exactly 64 lowercase hex characters, no 0x prefix.
inline bool isExplorerTxHash(std::string_view hash)
{
    if (hash.size() != 64)
        return false;
    for (const char c : hash)
        if (!((c >= '0' && c <= '9') || (c >= 'a' && c <= 'f')))
            return false;
    return true;
}

// `verified_zone_id` is set only after the runtime proved the zone.
inline std::optional<std::string> explorerTransactionPrefix(const std::string& verified_zone_id)
{
    if (!isZoneIdHex(verified_zone_id))
        return std::nullopt;
    for (const auto& pin : kZonePins)
        if (pin.network == kOfficialTestnetNetwork && isValidZonePin(pin) &&
            pin.zone_id == verified_zone_id)
            return std::string(kOfficialTestnetExplorerTransactionPrefix);
    return std::nullopt;
}

inline std::optional<std::string> explorerTransactionUrl(const std::string& verified_zone_id,
                                                         std::string_view hash)
{
    const auto prefix = explorerTransactionPrefix(verified_zone_id);
    if (!prefix || !isExplorerTxHash(hash))
        return std::nullopt;
    return *prefix + std::string(hash);
}

} // namespace field

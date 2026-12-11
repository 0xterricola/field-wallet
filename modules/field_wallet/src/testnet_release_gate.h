#pragma once

// Ordinary-package public testnet release gate.
//
// This gate does not establish exclusive LEZ session ownership.
// Caller authorization, execution eligibility, fee review, journal,
// balance and duplicate-transfer checks remain independently required.

#include "zone_binding.h"

#include <optional>
#include <string_view>

namespace field {

inline constexpr std::string_view kTestnetNetwork = "lez-testnet";

// The reviewed testnet pin, if it is present and valid.
inline std::optional<ZonePin> testnetZonePin()
{
    for (const ZonePin& pin : kZonePins) {
        if (pin.network == kTestnetNetwork && isValidZonePin(pin))
            return pin;
    }
    return std::nullopt;
}

// Consistency check only: never establish a new verified binding.
// The wallet must already have been verified at open.
inline bool releaseZoneStillMatches(
    std::string_view verified_zone_id,
    std::string_view loaded_sequencer,
    const nlohmann::json& config)
{
    const auto pin = testnetZonePin();
    if (!pin || verified_zone_id != pin->zone_id)
        return false;

    // Rust URL serialization can append the root-path slash.
    // Accept only these two representations of the pinned endpoint.
    const std::string canonical(pin->sequencer);
    if (loaded_sequencer != canonical &&
        loaded_sequencer != canonical + "/")
        return false;

    const auto sequencer = config.find("sequencer");
    if (!config.is_object() || sequencer == config.end() ||
        !sequencer->is_object())
        return false;

    const auto endpoint = sequencer->find("sequencer_addr");
    if (endpoint == sequencer->end() || !endpoint->is_string() ||
        endpoint->get<std::string>() != pin->sequencer)
        return false;

    return evaluateZoneBinding(pin, config, std::nullopt).binding ==
           ZoneBinding::Verified;
}

// Requires an open wallet bound to the exact reviewed testnet pin.
// Ordinary Basecamp launches need no external activation monitor.
inline const char* testnetReleaseRefusal(
    bool wallet_open,
    std::string_view config_path,
    std::string_view storage_path,
    std::string_view verified_zone_id)
{
    const auto pin = testnetZonePin();
    if (!pin.has_value())
        return "testnet_pin_unavailable";

    if (!wallet_open || config_path.empty() || storage_path.empty())
        return "testnet_wallet_not_open";

    if (verified_zone_id != pin->zone_id)
        return "testnet_zone_unverified";

    return nullptr;
}

} // namespace field

#pragma once

// Explicit, user-confirmed zone binding for existing v0.4 wallets.
//
// A wallet created before its network had a reviewed zone pin has no
// zone_id in config.json, so lez_core trusts whatever zone its sequencer
// reports. Binding writes the reviewed zone into that config, and only:
//   - for a config whose sequencer endpoint exactly matches a reviewed pin;
//   - when the user confirmed the very zone ID the pin carries;
//   - when the config has no zone_id yet (an existing zone_id, even an
//     unparseable one, is never replaced);
//   - through a durable atomic write, re-read afterwards.
// Encrypted wallet storage is never opened. lez_core reads zone_id when a
// wallet opens, so a binding takes effect after the wallet is reopened.

#include <filesystem>
#include <fstream>
#include <functional>
#include <optional>
#include <string>
#include <string_view>

#include <nlohmann/json.hpp>

#include "durable_file.h"
#include "wallet_config_schema.h"
#include "zone_binding.h"

namespace field {

using ZonePinLookup = std::function<std::optional<ZonePin>(std::string_view)>;

inline ZonePinLookup shippedZonePins()
{
    return [](std::string_view sequencer) { return zonePinForSequencer(sequencer); };
}

struct ZoneBindingPlan {
    std::string code;              // "zone_bindable", "zone_already_bound" or an error code
    std::optional<ZonePin> pin;    // set when the endpoint has a reviewed pin
    nlohmann::json bound_config;   // set only for "zone_bindable"
};

inline std::optional<nlohmann::json> readWalletConfig(const std::filesystem::path& path)
{
    std::ifstream input(path);
    if (!input)
        return std::nullopt;
    const nlohmann::json parsed = nlohmann::json::parse(input, nullptr, false);
    if (parsed.is_discarded() || !parsed.is_object())
        return std::nullopt;
    return parsed;
}

inline std::string walletConfigSequencer(const nlohmann::json& config)
{
    const auto seq = config.find("sequencer");
    if (seq == config.end() || !seq->is_object())
        return {};
    const auto addr = seq->find("sequencer_addr");
    return addr != seq->end() && addr->is_string() ? addr->get<std::string>() : std::string();
}

inline ZoneBindingPlan planZoneBinding(const nlohmann::json& config, const ZonePinLookup& pin_for)
{
    ZoneBindingPlan plan;
    if (!config.is_object()) {
        plan.code = "wallet_config_unreadable";
        return plan;
    }
    if (isLegacyV03WalletConfig(config)) {
        plan.code = "legacy_wallet_unsupported";
        return plan;
    }
    const std::string sequencer = walletConfigSequencer(config);
    if (sequencer.empty()) {
        plan.code = "wallet_config_unreadable";
        return plan;
    }
    plan.pin = pin_for(sequencer);
    if (!plan.pin.has_value() || !isValidZonePin(*plan.pin)) {
        plan.pin.reset();
        plan.code = "zone_pin_missing";   // unknown endpoint: nothing reviewed to bind to
        return plan;
    }
    const auto existing = config.find("zone_id");
    if (existing != config.end() && !existing->is_null()) {
        plan.code = existing->is_string() && existing->get<std::string>() == plan.pin->zone_id
            ? "zone_already_bound"
            : "wallet_zone_conflict";
        return plan;
    }
    auto bound = walletConfigWithZonePin(config, *plan.pin);
    if (!bound.has_value()) {
        plan.code = "wallet_zone_conflict";
        return plan;
    }
    plan.code = "zone_bindable";
    plan.bound_config = std::move(*bound);
    return plan;
}

inline nlohmann::json zoneBindingPreviewJson(const ZoneBindingPlan& plan)
{
    nlohmann::json out;
    out["code"] = plan.code;
    if (plan.pin.has_value()) {
        out["network"] = std::string(plan.pin->network);
        out["sequencer"] = std::string(plan.pin->sequencer);
        out["channelId"] = std::string(plan.pin->channel_id);
        out["genesisHash"] = std::string(plan.pin->genesis_hash);
        out["zoneId"] = std::string(plan.pin->zone_id);
        out["source"] = std::string(plan.pin->source);
    }
    return out;
}

// Binds `config_path` (strictly inside the canonical folder `anchor`) to its
// endpoint's reviewed zone. `confirmed_zone_id` is
// the zone the user was shown and accepted; it must equal the pin exactly.
// Returns "zone_bound" on success, otherwise the reason nothing was written
// (or, for "config_verify_failed", why a written config could not be confirmed).
inline std::string bindWalletConfigZone(
    const std::filesystem::path& anchor,
    const std::filesystem::path& config_path,
    const std::string& confirmed_zone_id,
    const ZonePinLookup& pin_for)
{
    const auto config = readWalletConfig(config_path);
    if (!config.has_value())
        return "wallet_config_unreadable";

    const ZoneBindingPlan plan = planZoneBinding(*config, pin_for);
    if (plan.code != "zone_bindable")
        return plan.code;

    if (!isZoneIdHex(confirmed_zone_id) || confirmed_zone_id != plan.pin->zone_id)
        return "zone_confirmation_mismatch";

    // Anchored: a symlink anywhere below the verified wallet folder makes the
    // write fail instead of redirecting it.
    if (!writeFileDurablyUnder(anchor, config_path, plan.bound_config.dump(2) + "\n", false))
        return "config_write_failed";

    const auto reread = readWalletConfig(config_path);
    if (!reread.has_value() || *reread != plan.bound_config ||
        planZoneBinding(*reread, pin_for).code != "zone_already_bound")
        return "config_verify_failed";

    return "zone_bound";
}

} // namespace field

#pragma once

// Testnet-only submission activation (fail closed).
//
// Every ordinary build keeps the master switch closed (submission_gate.h).
// Only the explicitly enabled testnet build configuration
// (CMake -DFIELD_WALLET_TESTNET_SUBMISSION=ON, which defines
// FIELD_WALLET_TESTNET_SUBMISSION_BUILD) opens it, and even that build
// refuses submission unless, at every execution:
//   1. the operator opted in for this run by setting
//      FIELD_WALLET_TESTNET_SUBMISSION_ZONE to the reviewed testnet zone id;
//   2. a valid disposable wallet environment is configured
//      (FIELD_WALLET_V04_DISPOSABLE_ROOT with its marker file,
//      wallet_lifecycle_gate.h);
//   3. the open wallet's config and storage both resolve inside it;
//   4. the open wallet is bound to the reviewed testnet zone pin
//      (zone_binding.h), not merely to some verified zone.
// It adds conditions only: eligibility, fee policy, journal, barrier and
// duplicate-transfer safeguards all still apply after this gate.

#include "wallet_lifecycle_gate.h"
#include "zone_binding.h"

#include <filesystem>
#include <optional>
#include <string>
#include <string_view>

namespace field {

inline constexpr const char* kTestnetSubmissionEnv =
    "FIELD_WALLET_TESTNET_SUBMISSION_ZONE";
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

struct TestnetSubmissionEnvironment {
    const char* opt_in = nullptr;                        // kTestnetSubmissionEnv
    std::optional<std::filesystem::path> disposable_root; // resolved, marker checked
    bool wallet_open = false;
    std::string config_path;
    std::string storage_path;
    std::string verified_zone_id;                        // empty unless verified
};

// nullptr when submission may proceed to the remaining checks; otherwise the
// first unmet condition. `build_enabled` is the master switch.
inline const char* testnetSubmissionRefusal(
    bool build_enabled,
    const TestnetSubmissionEnvironment& env)
{
    if (!build_enabled)
        return "submission_disabled";

    const auto pin = testnetZonePin();
    if (!pin.has_value())
        return "testnet_pin_unavailable";

    if (env.opt_in == nullptr || std::string_view(env.opt_in) != pin->zone_id)
        return "testnet_submission_not_requested";

    if (!env.disposable_root.has_value())
        return "testnet_disposable_root_required";

    if (!env.wallet_open || env.config_path.empty() || env.storage_path.empty())
        return "testnet_wallet_not_open";

    if (!isWithinDisposableRoot(*env.disposable_root, env.config_path) ||
        !isWithinDisposableRoot(*env.disposable_root, env.storage_path))
        return "testnet_wallet_outside_disposable_root";

    if (env.verified_zone_id != pin->zone_id)
        return "testnet_zone_unverified";

    return nullptr;
}

} // namespace field

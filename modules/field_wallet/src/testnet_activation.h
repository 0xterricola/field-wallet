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
//      (zone_binding.h), not merely to some verified zone;
//   5. a live isolation checkpoint for this very session holds: the
//      activation monitor (scripts/basecamp/sandbox.sh) wrote, inside the
//      disposable root, an owner-only authorization naming this session's
//      nonce (FIELD_WALLET_TESTNET_SESSION, generated per Basecamp launch),
//      in state "authorized", refreshed within the last
//      kTestnetAuthorizationMaxAgeSeconds, by a monitor process that is
//      still running. The monitor writes it only after its live checks pass
//      in the running session, rewrites it on every check, and revokes it
//      (permanently for the session) on any violation or when it exits.
// It adds conditions only: eligibility, fee policy, journal, barrier and
// duplicate-transfer safeguards all still apply after this gate.

#include "wallet_lifecycle_gate.h"
#include "zone_binding.h"

#include <cerrno>
#include <filesystem>
#include <fstream>
#include <functional>
#include <iterator>
#include <optional>
#include <string>
#include <string_view>

#include <signal.h>
#include <sys/stat.h>
#include <unistd.h>

#include <nlohmann/json.hpp>

namespace field {

inline constexpr const char* kTestnetSubmissionEnv =
    "FIELD_WALLET_TESTNET_SUBMISSION_ZONE";
inline constexpr std::string_view kTestnetNetwork = "lez-testnet";
inline constexpr const char* kTestnetSessionEnv = "FIELD_WALLET_TESTNET_SESSION";
inline constexpr const char* kTestnetAuthorizationFile =
    ".field-wallet-testnet-authorization";
// The monitor rewrites the authorization every check (about every 5 s).
inline constexpr long long kTestnetAuthorizationMaxAgeSeconds = 15;
// Tolerated clock difference for a heartbeat that appears to be in the future.
inline constexpr long long kTestnetAuthorizationFutureSkewSeconds = 2;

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
    // Live isolation checkpoint (condition 5).
    std::string session_nonce;                           // kTestnetSessionEnv
    std::optional<std::string> authorization;            // owner-only file content
    long long now_epoch_seconds = 0;
    std::function<bool(long long)> process_alive;        // pid -> running
};

// 32 lowercase hex characters, as the monitor generates.
inline bool isTestnetSessionNonce(std::string_view value)
{
    if (value.size() != 32)
        return false;
    for (const char c : value) {
        if (!((c >= '0' && c <= '9') || (c >= 'a' && c <= 'f')))
            return false;
    }
    return true;
}

// The authorization file's content, only if it is a regular file (not a
// symlink) owned by this user and writable by nobody else.
inline std::optional<std::string> readTestnetAuthorization(
    const std::filesystem::path& disposable_root)
{
    const std::filesystem::path file = disposable_root / kTestnetAuthorizationFile;
    struct stat st {};
    if (::lstat(file.c_str(), &st) != 0 || !S_ISREG(st.st_mode) ||
        st.st_uid != ::geteuid() || (st.st_mode & (S_IWGRP | S_IWOTH)) != 0 ||
        st.st_size <= 0 || st.st_size > 4096)
        return std::nullopt;
    std::ifstream input(file, std::ios::binary);
    if (!input)
        return std::nullopt;
    return std::string(std::istreambuf_iterator<char>(input), std::istreambuf_iterator<char>());
}

inline bool processAlive(long long pid)
{
    return pid > 1 && ::kill(static_cast<pid_t>(pid), 0) == 0;
}

// nullptr when the live isolation checkpoint authorizes this session now.
inline const char* testnetAuthorizationRefusal(const TestnetSubmissionEnvironment& env)
{
    if (!isTestnetSessionNonce(env.session_nonce))
        return "testnet_session_unbound";
    if (!env.authorization.has_value())
        return "testnet_isolation_unverified";

    const auto doc = nlohmann::json::parse(*env.authorization, nullptr, false);
    if (!doc.is_object() || !doc.contains("version") ||
        !doc["version"].is_number_integer() || doc["version"].get<long long>() != 1 ||
        !doc.contains("session") || !doc["session"].is_string() ||
        !doc.contains("state") || !doc["state"].is_string() ||
        !doc.contains("heartbeat") || !doc["heartbeat"].is_number_integer() ||
        !doc.contains("monitorPid") || !doc["monitorPid"].is_number_integer())
        return "testnet_isolation_unverified";

    // Another session's checkpoint is never reused, whatever it says.
    if (doc["session"].get<std::string>() != env.session_nonce)
        return "testnet_isolation_unverified";
    if (doc["state"].get<std::string>() != "authorized")
        return "testnet_isolation_revoked";

    const long long heartbeat = doc["heartbeat"].get<long long>();
    if (heartbeat > env.now_epoch_seconds + kTestnetAuthorizationFutureSkewSeconds ||
        env.now_epoch_seconds - heartbeat > kTestnetAuthorizationMaxAgeSeconds)
        return "testnet_isolation_stale";

    if (!env.process_alive || !env.process_alive(doc["monitorPid"].get<long long>()))
        return "testnet_isolation_monitor_lost";

    return nullptr;
}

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

    return testnetAuthorizationRefusal(env);
}

} // namespace field

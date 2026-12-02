#pragma once

// Wallet lifecycle gate for the LEZ v0.4 migration.
//
// Gate 3 (approved 2026-12-02) verified the lifecycle of fresh v0.4 software
// wallets: create, restore, open, reopen and switch. With
// kWalletLifecycleVerified set, those operations work on wallet paths
// outside a disposable root. Before verification, an operator could run them
// only against disposable wallet data: a directory named by
// FIELD_WALLET_V04_DISPOSABLE_ROOT that also contains a marker file, with
// every config and storage path resolving inside it. That mode remains
// available when the switch is off.
//
// Legacy v0.3 wallets stay refused regardless of this switch (open, switch,
// and create over an existing legacy config all report
// legacy_wallet_unsupported). This gate does not enable transaction
// submission, which has its own master switch (submission_gate.h).

#include <algorithm>
#include <filesystem>
#include <fstream>
#include <optional>
#include <string>
#include <system_error>
#include <vector>

namespace field {

// Reviewed switch: fresh v0.4 software-wallet lifecycle is verified (Gate 3).
inline constexpr bool kWalletLifecycleVerified = true;

inline constexpr const char* kDisposableRootEnv =
    "FIELD_WALLET_V04_DISPOSABLE_ROOT";
inline constexpr const char* kDisposableRootMarkerFile =
    ".field-wallet-v04-disposable";
inline constexpr const char* kDisposableRootMarkerContent =
    "field-wallet-v04-disposable";

enum class WalletLifecycleMode {
    Closed,
    DisposableValidation,
    Verified,
};

inline const char* walletLifecycleModeName(WalletLifecycleMode mode)
{
    switch (mode) {
    case WalletLifecycleMode::Verified:
        return "verified";
    case WalletLifecycleMode::DisposableValidation:
        return "disposable_validation";
    case WalletLifecycleMode::Closed:
    default:
        return "closed";
    }
}

// Returns the canonical disposable root, or nullopt unless every condition
// holds: the configured value is a nonempty absolute path to a real directory
// (not a symlink, not the filesystem root) containing a regular marker file
// (not a symlink) whose first line is kDisposableRootMarkerContent.
inline std::optional<std::filesystem::path> resolveDisposableValidationRoot(
    const char* configured)
{
    namespace fs = std::filesystem;

    if (configured == nullptr || *configured == '\0')
        return std::nullopt;

    const fs::path raw(configured);

    if (!raw.is_absolute())
        return std::nullopt;

    std::error_code ec;
    const fs::file_status root_status = fs::symlink_status(raw, ec);

    if (ec || !fs::is_directory(root_status))
        return std::nullopt;

    const fs::path root = fs::canonical(raw, ec);

    if (ec || !root.has_relative_path())
        return std::nullopt;

    const fs::path marker = root / kDisposableRootMarkerFile;
    const fs::file_status marker_status = fs::symlink_status(marker, ec);

    if (ec || !fs::is_regular_file(marker_status))
        return std::nullopt;

    std::ifstream input(marker);
    std::string line;

    if (!input || !std::getline(input, line))
        return std::nullopt;

    if (!line.empty() && line.back() == '\r')
        line.pop_back();

    if (line != kDisposableRootMarkerContent)
        return std::nullopt;

    return root;
}

// True only when candidate is absolute and its resolved location (existing
// symlinks followed, `..` removed) lies strictly below root.
inline bool isWithinDisposableRoot(
    const std::filesystem::path& root,
    const std::filesystem::path& candidate)
{
    namespace fs = std::filesystem;

    if (root.empty() || candidate.empty() || !candidate.is_absolute())
        return false;

    std::error_code ec;
    const fs::path resolved = fs::weakly_canonical(candidate, ec);

    if (ec)
        return false;

    auto root_it = root.begin();
    auto path_it = resolved.begin();

    for (; root_it != root.end(); ++root_it, ++path_it) {
        if (path_it == resolved.end() || *path_it != *root_it)
            return false;
    }

    // Require at least one component below root, ignoring a trailing
    // empty component from a path ending in a separator.
    for (; path_it != resolved.end(); ++path_it) {
        if (!path_it->empty())
            return true;
    }

    return false;
}

// A configured disposable root always confines lifecycle operations, even
// when the lifecycle is verified: the operator asked for isolation (the
// tester release launcher sets one). A root that is configured but invalid
// closes the lifecycle instead of silently dropping the confinement.
inline WalletLifecycleMode walletLifecycleMode(
    bool lifecycle_verified,
    bool root_requested,
    const std::optional<std::filesystem::path>& disposable_root)
{
    if (disposable_root.has_value())
        return WalletLifecycleMode::DisposableValidation;

    if (root_requested)
        return WalletLifecycleMode::Closed;

    if (lifecycle_verified)
        return WalletLifecycleMode::Verified;

    return WalletLifecycleMode::Closed;
}

inline WalletLifecycleMode walletLifecycleMode(
    bool lifecycle_verified,
    const std::optional<std::filesystem::path>& disposable_root)
{
    return walletLifecycleMode(
        lifecycle_verified, disposable_root.has_value(), disposable_root);
}

struct WalletLifecycleDecision {
    bool allowed = false;
    std::string code;
};

inline WalletLifecycleDecision evaluateWalletLifecyclePaths(
    bool lifecycle_verified,
    bool root_requested,
    const std::optional<std::filesystem::path>& disposable_root,
    const std::vector<std::string>& wallet_paths)
{
    if (root_requested && !disposable_root.has_value())
        return {false, "disposable_root_invalid"};

    if (!disposable_root.has_value()) {
        if (lifecycle_verified)
            return {true, ""};
        return {false, "wallet_migration_review_required"};
    }

    if (wallet_paths.empty())
        return {false, "wallet_outside_disposable_root"};

    const bool all_inside = std::all_of(
        wallet_paths.begin(),
        wallet_paths.end(),
        [&](const std::string& value) {
            return isWithinDisposableRoot(
                *disposable_root,
                std::filesystem::path(value));
        });

    if (!all_inside)
        return {false, "wallet_outside_disposable_root"};

    return {true, ""};
}

inline WalletLifecycleDecision evaluateWalletLifecyclePaths(
    bool lifecycle_verified,
    const std::optional<std::filesystem::path>& disposable_root,
    const std::vector<std::string>& wallet_paths)
{
    return evaluateWalletLifecyclePaths(
        lifecycle_verified, disposable_root.has_value(), disposable_root, wallet_paths);
}

} // namespace field

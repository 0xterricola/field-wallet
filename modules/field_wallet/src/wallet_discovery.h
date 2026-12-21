// Wallet discovery without following symlinks (from PR #7's storage work).
// Used to list the shared default wallet and to refuse creating a wallet
// where any part of one already exists; nothing here writes or removes.
#pragma once

#include <filesystem>
#include <string>
#include <system_error>

#include "recovery_backup.h"

namespace field {

enum class WalletEntryState {
    Absent,
    Regular,
    Unsafe
};

// A wallet file's state, never following a symlink at it.
inline WalletEntryState walletEntryState(const std::filesystem::path& file)
{
    std::error_code ec;
    const auto status = std::filesystem::symlink_status(file, ec);

    if (ec == std::errc::no_such_file_or_directory)
        return WalletEntryState::Absent;
    if (ec)
        return WalletEntryState::Unsafe;
    if (status.type() == std::filesystem::file_type::not_found)
        return WalletEntryState::Absent;
    if (std::filesystem::is_regular_file(status))
        return WalletEntryState::Regular;

    return WalletEntryState::Unsafe;
}

// The shared default wallet: "available" (config and storage are regular
// files), "absent" (nothing of a wallet there, including LEZ's spent-nullifier
// cache and a pending recovery marker), "error" (a symlink or other unsafe
// entry) or "incomplete" (anything else, e.g. after an interrupted creation).
inline std::string sharedWalletState(const std::string& config_path,
                                     const std::string& storage_path)
{
    const auto config = walletEntryState(config_path);
    const auto storage = walletEntryState(storage_path);
    auto nullifier_path = std::filesystem::path(storage_path);
    nullifier_path.replace_extension("nullifiers");
    const auto nullifiers = walletEntryState(nullifier_path);

    if (config == WalletEntryState::Unsafe ||
        storage == WalletEntryState::Unsafe ||
        nullifiers == WalletEntryState::Unsafe)
        return "error";

    if (config == WalletEntryState::Regular &&
        storage == WalletEntryState::Regular)
        return "available";

    if (config == WalletEntryState::Absent &&
        storage == WalletEntryState::Absent &&
        nullifiers == WalletEntryState::Absent &&
        !recoveryBackupPendingAt(storage_path))
        return "absent";

    return "incomplete";
}

} // namespace field

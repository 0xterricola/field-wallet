#pragma once

// Recovery-phrase backup confirmation, scoped to one wallet.
//
// Creating a wallet writes a marker next to its storage. Until the user
// confirms they backed up the phrase, that wallet cannot be opened or
// switched to. Confirmation always names the wallet it applies to: the live
// wallet right after creation, or, after a restart, a wallet the user picked
// from the managed list. It is never redirected to the default wallet.

#include <algorithm>
#include <filesystem>
#include <string>
#include <system_error>
#include <vector>

#include "durable_file.h"

namespace field {

inline constexpr const char* kRecoveryBackupPendingFile =
    ".field-recovery-backup-pending";

inline std::filesystem::path recoveryMarkerPath(const std::string& storage_path)
{
    return std::filesystem::path(storage_path).parent_path() / kRecoveryBackupPendingFile;
}

// Any directory entry at the marker path counts as pending (fails closed:
// a symlink or directory there still blocks opening).
inline bool recoveryBackupPendingAt(const std::string& storage_path)
{
    std::error_code ec;
    const auto status = std::filesystem::symlink_status(recoveryMarkerPath(storage_path), ec);
    if (ec)
        return ec != std::errc::no_such_file_or_directory;
    return status.type() != std::filesystem::file_type::not_found;
}

// `anchor` is the verified folder the wallet lives in (the testnet data
// folder or the wallet directory); nothing below it is followed if it is a
// symlink.
inline bool writeRecoveryMarker(const std::filesystem::path& anchor,
                                const std::string& storage_path)
{
    return createFileDurablyUnder(anchor, recoveryMarkerPath(storage_path), "pending\n");
}

// Removes the marker if it is a regular file (absent is fine) and makes the
// removal durable. A symlink or directory there is never removed.
inline bool clearRecoveryMarker(const std::filesystem::path& anchor,
                                const std::string& storage_path,
                                bool& removed)
{
    return removeRegularFileUnder(anchor, recoveryMarkerPath(storage_path), removed);
}

struct RecoveryConfirmTarget {
    std::string code;      // empty on success
    std::string storage;   // the wallet the confirmation applies to
};

// `requested` empty means "the live wallet" and is only valid while a wallet
// is open. Anything else must be exactly one of the managed wallets.
inline RecoveryConfirmTarget resolveRecoveryConfirmTarget(
    const std::string& requested,
    bool wallet_open,
    const std::string& live_storage,
    const std::vector<std::string>& managed_storages)
{
    if (requested.empty()) {
        if (wallet_open && !live_storage.empty())
            return {"", live_storage};
        return {"wallet_required", ""};
    }
    if (std::find(managed_storages.begin(), managed_storages.end(), requested) ==
        managed_storages.end())
        return {"wallet_not_managed", ""};
    return {"", requested};
}

} // namespace field

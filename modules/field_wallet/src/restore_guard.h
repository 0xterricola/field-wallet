#pragma once

// Restoring a wallet from a recovery phrase.
//
// Upstream LEZ (wallet_ffi_restore_data -> restore_keys) rebuilds the key
// trees, syncs the whole chain from genesis and only then writes storage, in
// one blocking call that cannot be split or cancelled. Before it runs, Field
// creates the destination vault with create_new, whose storage holds a
// random seed nobody has seen. So a restore that has not finished must never
// become a usable wallet, and its files must not be removed while LEZ may
// still be writing them.
//
//  - RestoreGate: while a restore runs every other entry point is refused
//    (restore_in_progress). A restore whose outcome is not proven latches the
//    process (wallet_restore_unfinished, restart required).
//  - A marker in the wallet's own folder is written before LEZ is called and
//    removed only after restore, save and directory sync succeed. A marked
//    wallet is never listed or opened.
//  - At the first wallet operation after a restart (LEZ no longer holds the
//    old handle) marked wallet folders are removed, anchored and without
//    following symlinks.

#include <atomic>
#include <cstdint>
#include <filesystem>
#include <string>
#include <system_error>
#include <vector>

#include "durable_file.h"

namespace field {

inline constexpr const char* kRestorePendingFile = ".field-restore-pending";

// Field's own bounds on the long LEZ calls of a restore. The full-chain scan
// took about three minutes on testnet at block 3695 (2026-12-03); the
// previous two-minute bound cut it off while LEZ kept running.
inline constexpr int kRestoreCallTimeoutMs = 20 * 60 * 1000;
inline constexpr int kPostRestoreSyncTimeoutMs = 10 * 60 * 1000;

inline std::filesystem::path restorePendingMarkerPath(const std::string& storage_path)
{
    return std::filesystem::path(storage_path).parent_path() / kRestorePendingFile;
}

// Any entry at the marker path counts (fails closed: a symlink or directory
// there still blocks the wallet).
inline bool restorePendingAt(const std::string& storage_path)
{
    std::error_code ec;
    const auto status =
        std::filesystem::symlink_status(restorePendingMarkerPath(storage_path), ec);
    if (ec)
        return ec != std::errc::no_such_file_or_directory;
    return status.type() != std::filesystem::file_type::not_found;
}

class RestoreGate {
public:
    enum class Status { Idle, Running, Unfinished };

    [[nodiscard]] Status status() const { return static_cast<Status>(state_.load()); }

    // Idle -> Running. Fails if a restore runs or one is unfinished.
    [[nodiscard]] bool begin()
    {
        int expected = static_cast<int>(Status::Idle);
        return state_.compare_exchange_strong(expected, static_cast<int>(Status::Running));
    }

    // Nothing reached LEZ: back to Idle.
    void abandonBeforeLez() { finishFrom(Status::Idle); }
    // Restore, save, sync and marker removal all succeeded.
    void succeed() { finishFrom(Status::Idle); }
    // Outcome not proven: latch until restart.
    void markUnfinished() { state_.store(static_cast<int>(Status::Unfinished)); }

private:
    void finishFrom(Status next)
    {
        int expected = static_cast<int>(Status::Running);
        state_.compare_exchange_strong(expected, static_cast<int>(next));
    }
    std::atomic<int> state_{static_cast<int>(Status::Idle)};
};

struct RestoreSweepResult {
    bool ok = true;                    // every marked folder fully removed
    std::vector<std::string> removed;  // wallet folder names removed
};

// Removes every wallet folder directly under `wallets_root` that carries the
// restore marker. `anchor` is the verified folder all wallet writes are
// anchored to; `wallets_root` must lie inside it. Only regular files are
// removed, the marker last and the folder only once empty, so anything
// unexpected leaves the folder marked (still blocked) and reports !ok.
inline RestoreSweepResult sweepUnfinishedRestoresUnder(
    const std::filesystem::path& anchor,
    const std::filesystem::path& wallets_root)
{
    namespace fs = std::filesystem;
    RestoreSweepResult result;
    std::error_code ec;
    const fs::file_status root_status = fs::symlink_status(wallets_root, ec);
    if (ec)
        return result;  // no wallets folder yet
    if (!fs::is_directory(root_status) || fs::is_symlink(root_status)) {
        result.ok = false;
        return result;
    }

    std::vector<fs::path> marked;
    fs::directory_iterator it(wallets_root, ec);
    const fs::directory_iterator end;
    while (!ec && it != end) {
        std::error_code status_error;
        const fs::file_status status = it->symlink_status(status_error);
        if (!status_error && fs::is_directory(status) && !fs::is_symlink(status) &&
            restorePendingAt((it->path() / "storage.json").string())) {
            // Only a marker Field wrote (a regular file) authorizes removal.
            // Anything else at the marker path keeps the folder blocked.
            std::error_code marker_error;
            const fs::file_status marker =
                fs::symlink_status(it->path() / kRestorePendingFile, marker_error);
            if (!marker_error && fs::is_regular_file(marker))
                marked.push_back(it->path());
            else
                result.ok = false;
        }
        it.increment(ec);
    }
    if (ec) {
        result.ok = false;
        return result;
    }

    for (const fs::path& folder : marked) {
        bool folder_ok = true;
        std::vector<fs::path> entries;
        std::error_code list_error;
        fs::directory_iterator files(folder, list_error);
        while (!list_error && files != end) {
            if (files->path().filename() != kRestorePendingFile)
                entries.push_back(files->path());
            files.increment(list_error);
        }
        if (list_error)
            folder_ok = false;

        for (const fs::path& entry : entries) {
            std::error_code status_error;
            const fs::file_status status = fs::symlink_status(entry, status_error);
            bool removed = false;
            if (status_error || !fs::is_regular_file(status) ||
                !removeRegularFileUnder(anchor, entry, removed))
                folder_ok = false;
        }

        bool removed = false;
        if (folder_ok &&
            removeRegularFileUnder(anchor, folder / kRestorePendingFile, removed) &&
            removeEmptyDirectoryUnder(anchor, folder, removed)) {
            result.removed.push_back(folder.filename().string());
        } else {
            result.ok = false;
        }
    }
    return result;
}

} // namespace field

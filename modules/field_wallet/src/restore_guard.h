#pragma once

// Restoring a wallet from a recovery phrase, without ever losing wallet data.
//
// Upstream LEZ (wallet_ffi_restore_data -> restore_keys) rebuilds the key
// trees, syncs the whole chain from genesis and only then writes storage, in
// one blocking call that cannot be split or cancelled. Before it runs, Field
// creates the destination vault with create_new, whose storage holds a
// random seed nobody has seen. So:
//
//  - a restore whose outcome is not proven must never become a usable
//    wallet, and
//  - encrypted wallet storage is never deleted on the strength of a marker:
//    a crash after a successful save, or a marker planted in a valid wallet,
//    must not cost a wallet.
//
// The wallet folder carries a marker naming the last phase the restore
// proved. It is replaced atomically at each boundary. A marked folder is
// classified, preserved in place and never listed as openable, opened,
// switched to or reused. Nothing removes it automatically.
//
// A marker is not proof. It is an unauthenticated file beside the vault:
// stale, copied or forged, it cannot show that the encrypted storage next to
// it is the intended recovery rather than create_new's random-seed vault, and
// a hash stored beside it would not either (whoever can write one can write
// both). So no marker phase ever makes a quarantined wallet usable; the
// phases only explain the state to the user. Nor does any marker phase
// authorize removing anything: a marker copied into an unrelated folder
// would make that folder look like Field's own interrupted restore. Field
// therefore offers no recovery action at all. Every quarantined folder stays
// exactly as it is, the user restores again under a new name, and the
// folder is handed to the user for manual handling.

#include <atomic>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <functional>
#include <optional>
#include <string>
#include <system_error>
#include <vector>

#include "durable_file.h"

namespace field {

inline constexpr const char* kRestorePendingFile = ".field-restore-pending";
inline constexpr const char* kSyncIncompleteFile = ".field-sync-incomplete";

// Field's own bounds on the long LEZ calls of a restore. The full-chain scan
// took 75 s to three minutes on testnet around block 3,700 (2026-12-03); a
// two-minute bound cut it off while LEZ kept running.
inline constexpr int kRestoreCallTimeoutMs = 20 * 60 * 1000;
inline constexpr int kPostRestoreSyncTimeoutMs = 10 * 60 * 1000;

enum class RestorePhase {
    Prepared,   // marker written; LEZ not called (no encrypted storage expected)
    Lez,        // create_new / restore_storage called; outcome unknown
    Persisted,  // restored storage saved and synced to disk
    Synced,     // ...and the chain sync after it succeeded and was saved
};

inline const char* restorePhaseName(RestorePhase phase)
{
    switch (phase) {
    case RestorePhase::Prepared: return "prepared";
    case RestorePhase::Lez: return "lez";
    case RestorePhase::Persisted: return "persisted";
    case RestorePhase::Synced: return "synced";
    }
    return "invalid";
}

inline std::string restoreMarkerContents(RestorePhase phase)
{
    return std::string("field-restore-v1\nphase=") + restorePhaseName(phase) + "\n";
}

inline std::optional<RestorePhase> parseRestoreMarker(const std::string& contents)
{
    for (RestorePhase phase : {RestorePhase::Prepared, RestorePhase::Lez,
                               RestorePhase::Persisted, RestorePhase::Synced})
        if (contents == restoreMarkerContents(phase))
            return phase;
    return std::nullopt;
}

inline std::filesystem::path restorePendingMarkerPath(const std::string& storage_path)
{
    return std::filesystem::path(storage_path).parent_path() / kRestorePendingFile;
}

inline std::filesystem::path syncIncompleteMarkerPath(const std::string& storage_path)
{
    return std::filesystem::path(storage_path).parent_path() / kSyncIncompleteFile;
}

namespace restore_detail {
// Any directory entry at `path` (fails closed: an unreadable status counts).
inline bool entryPresent(const std::filesystem::path& path)
{
    std::error_code ec;
    const auto status = std::filesystem::symlink_status(path, ec);
    if (ec)
        return ec != std::errc::no_such_file_or_directory;
    return status.type() != std::filesystem::file_type::not_found;
}
} // namespace restore_detail

// Any entry at the marker path blocks the wallet (fails closed).
inline bool restorePendingAt(const std::string& storage_path)
{
    return restore_detail::entryPresent(restorePendingMarkerPath(storage_path));
}

// Any entry at the sync marker path means the chain sync is not proven.
inline bool syncIncompleteAt(const std::string& storage_path)
{
    return restore_detail::entryPresent(syncIncompleteMarkerPath(storage_path));
}

// Upstream lez_core returns 0 from get_current_block_height when it cannot
// reach the chain, and sync_to_block(0) is a successful no-op. A chain sync
// is therefore proven only by a positive tip height, a successful sync and
// a last synced block read back at or beyond that tip.
inline bool chainSyncProven(bool height_call_ok, int64_t tip,
                            bool sync_call_ok, int64_t sync_result, int64_t success_code,
                            bool last_call_ok, int64_t last_synced)
{
    return height_call_ok && tip > 0 &&
        sync_call_ok && sync_result == success_code &&
        last_call_ok && last_synced >= tip;
}

// Private-source sends prove against the wallet's synchronized private
// state. This bound is a synchronization requirement, independent of fee
// review (which has no age limit): a proof built from state that trails the
// chain tip may spend notes that are already spent or miss credits, and is
// then rejected. Two blocks absorbs a block produced between LEZ Core's tip
// and cursor reads without letting the wallet build on visibly old state.
inline constexpr int64_t kPrivateSyncMaxLagBlocks = 2;

// Current only when LEZ Core reports a last synced block within `max_lag`
// blocks of the chain tip it reports now; an unreachable chain (no tip) or a
// cursor ahead of the tip never counts. Separate from the restore marker.
inline bool privateSyncCurrent(bool tip_call_ok, int64_t tip,
                               bool last_call_ok, int64_t last_synced,
                               int64_t max_lag)
{
    return tip_call_ok && tip > 0 && last_call_ok && last_synced >= 0 &&
        last_synced <= tip && tip - last_synced <= max_lag;
}

// Receive-link capture must also have scanned the actual initialization
// block. The ordinary two-block freshness allowance alone is insufficient.
inline bool receiveLinkPrivateSyncCurrent(bool tip_ok, int64_t tip,
    bool cursor_ok, int64_t cursor, uint64_t minimum_block)
{
    return privateSyncCurrent(tip_ok,tip,cursor_ok,cursor,kPrivateSyncMaxLagBlocks)&&
        static_cast<uint64_t>(cursor)>=minimum_block;
}

enum class RestoreState {
    None,                  // no marker: a normal wallet
    Interrupted,           // stopped before LEZ was called; no encrypted storage
    Incomplete,            // LEZ was called and the outcome is not proven
    CompletedUnconfirmed,  // the save was proven; only the marker remains
    Unreadable,            // marker is not a file Field wrote, or says nothing known
};

inline const char* restoreStateName(RestoreState state)
{
    switch (state) {
    case RestoreState::None: return "";
    case RestoreState::Interrupted: return "interrupted";
    case RestoreState::Incomplete: return "incomplete";
    case RestoreState::CompletedUnconfirmed: return "completed_unconfirmed";
    case RestoreState::Unreadable: return "unreadable";
    }
    return "unreadable";
}

struct RestoreInspection {
    RestoreState state = RestoreState::None;
    std::optional<RestorePhase> phase;
    bool storage_present = false;
};

// Classifies a wallet folder. Reads only; never changes anything.
inline RestoreInspection inspectRestore(const std::filesystem::path& folder)
{
    namespace fs = std::filesystem;
    RestoreInspection result;
    const fs::path marker = folder / kRestorePendingFile;
    if (!restore_detail::entryPresent(marker))
        return result;
    result.storage_present = restore_detail::entryPresent(folder / "storage.json");

    std::error_code ec;
    const fs::file_status status = fs::symlink_status(marker, ec);
    if (ec || !fs::is_regular_file(status)) {
        result.state = RestoreState::Unreadable;
        return result;
    }
    const auto size = fs::file_size(marker, ec);
    if (ec || size > 64) {
        result.state = RestoreState::Unreadable;
        return result;
    }
    std::ifstream in(marker, std::ios::binary);
    std::string contents((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
    result.phase = parseRestoreMarker(contents);
    if (!result.phase.has_value()) {
        result.state = RestoreState::Unreadable;
        return result;
    }

    switch (*result.phase) {
    case RestorePhase::Prepared:
        // Storage beside a "prepared" marker was not written by this restore
        // before LEZ: its origin is unknown, so it is never treated as empty.
        result.state = result.storage_present ? RestoreState::Incomplete
                                              : RestoreState::Interrupted;
        break;
    case RestorePhase::Lez:
        result.state = RestoreState::Incomplete;
        break;
    case RestorePhase::Persisted:
    case RestorePhase::Synced: {
        const fs::file_status storage = fs::symlink_status(folder / "storage.json", ec);
        const bool usable = !ec && fs::is_regular_file(storage) &&
            fs::file_size(folder / "storage.json", ec) > 0 && !ec;
        result.state = usable ? RestoreState::CompletedUnconfirmed : RestoreState::Incomplete;
        break;
    }
    }
    return result;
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
    // The restored wallet is proven saved and its marker is gone.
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

// The boundaries of one restore, for crash-injection tests. A hook that
// throws at a boundary leaves the files exactly as a crash there would.
enum class RestoreBoundary {
    MarkerPrepared,   // marker written, config not yet
    ConfigWritten,    // config written, marker still "prepared"
    BeforeLez,        // marker now "lez", nothing called yet
    VaultCreated,     // create_new returned (random-seed storage exists)
    KeysRestored,     // restore_storage returned
    Saved,            // save + storage sync succeeded, marker still "lez"
    MarkedPersisted,  // marker now "persisted"
    ChainSynced,      // chain sync attempted (and saved if it succeeded)
    BeforeUnmark,     // marker final ("persisted" or "synced"), about to clear
    AfterUnmark,      // marker removed
};

struct RestoreSteps {
    std::function<bool()> writeConfig;
    std::function<bool()> createVault;
    std::function<bool()> restoreKeys;
    std::function<bool()> saveStorage;   // save + anchored storage sync
    std::function<bool()> syncChain;     // height + sync_to_block
    std::function<void(RestoreBoundary)> boundary;  // tests only; may throw
};

enum class RestoreOutcome {
    NotStarted,            // nothing written (marker could not be created)
    Interrupted,           // stopped before LEZ; folder marked "prepared"
    Unfinished,            // LEZ was called; outcome not proven; folder marked
    Completed,             // saved, chain synced, marker removed
    CompletedSyncIncomplete,  // saved, chain sync not proven, marker removed
};

struct RestoreRun {
    RestoreOutcome outcome = RestoreOutcome::NotStarted;
    const char* code = "";  // failure code for the caller's response
};

// Runs one restore into `folder` (strictly inside `anchor`). Never removes
// anything except, at the very end, its own marker once the save is proven.
inline RestoreRun runRestoreProcedure(const std::filesystem::path& anchor,
                                      const std::filesystem::path& folder,
                                      const RestoreSteps& steps)
{
    const auto at = [&](RestoreBoundary b) { if (steps.boundary) steps.boundary(b); };
    const std::filesystem::path marker = folder / kRestorePendingFile;
    const auto mark = [&](RestorePhase phase) {
        return writeFileDurablyUnder(anchor, marker, restoreMarkerContents(phase));
    };

    if (!mark(RestorePhase::Prepared))
        return {RestoreOutcome::NotStarted, "restore_marker_write_failed"};
    at(RestoreBoundary::MarkerPrepared);
    if (!steps.writeConfig())
        return {RestoreOutcome::Interrupted, "config_write_failed"};
    at(RestoreBoundary::ConfigWritten);
    if (!mark(RestorePhase::Lez))
        return {RestoreOutcome::Interrupted, "restore_marker_write_failed"};
    at(RestoreBoundary::BeforeLez);

    if (!steps.createVault())
        return {RestoreOutcome::Unfinished, "wallet_create_failed"};
    at(RestoreBoundary::VaultCreated);
    if (!steps.restoreKeys())
        return {RestoreOutcome::Unfinished, "wallet_restore_failed"};
    at(RestoreBoundary::KeysRestored);
    if (!steps.saveStorage())
        return {RestoreOutcome::Unfinished, "wallet_save_failed"};
    at(RestoreBoundary::Saved);
    if (!mark(RestorePhase::Persisted))
        return {RestoreOutcome::Unfinished, "restore_marker_write_failed"};
    at(RestoreBoundary::MarkedPersisted);

    // The wallet is recovered. Chain sync is separate: a failure here is
    // recorded, never hidden.
    bool synced = steps.syncChain() && steps.saveStorage();
    at(RestoreBoundary::ChainSynced);
    if (synced && !mark(RestorePhase::Synced))
        synced = false;  // marker stays "persisted": finish will mark sync-incomplete
    if (!synced &&
        !writeFileDurablyUnder(anchor, folder / kSyncIncompleteFile, "sync-incomplete\n"))
        return {RestoreOutcome::Unfinished, "sync_state_write_failed"};
    at(RestoreBoundary::BeforeUnmark);

    bool removed = false;
    if (!removeRegularFileUnder(anchor, marker, removed))
        return {RestoreOutcome::Unfinished, "restore_finalize_failed"};
    at(RestoreBoundary::AfterUnmark);
    return {synced ? RestoreOutcome::Completed : RestoreOutcome::CompletedSyncIncomplete, ""};
}

// Settles the gate and the session's sync flag after one restore attempt.
// The restore sets the flag when it takes the gate (sync_before is its value
// just before). Where LEZ demonstrably never ran, the previous state is put
// back before the gate reopens, so a wallet created next in the same process
// does not inherit it. Every outcome after LEZ was called keeps the
// conservative state: an unfinished one stays incomplete and latched until
// restart.
inline void settleRestore(RestoreGate& gate, bool& sync_incomplete, bool sync_before,
                          RestoreOutcome outcome)
{
    switch (outcome) {
    case RestoreOutcome::NotStarted:
    case RestoreOutcome::Interrupted:
        sync_incomplete = sync_before;
        gate.abandonBeforeLez();
        return;
    case RestoreOutcome::Unfinished:
        sync_incomplete = true;
        gate.markUnfinished();
        return;
    case RestoreOutcome::Completed:
        sync_incomplete = false;
        gate.succeed();
        return;
    case RestoreOutcome::CompletedSyncIncomplete:
        sync_incomplete = true;
        gate.succeed();
        return;
    }
}

} // namespace field

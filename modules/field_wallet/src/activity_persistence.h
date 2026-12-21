#include "activity_rescan_policy.h"
#pragma once

#include "activity_reconciliation.h"
#include "activity_scan_cursor.h"
#include "durable_file.h"

#include <nlohmann/json.hpp>
#include <stdexcept>
#include <utility>

namespace field {

// Resource bounds for this snapshot format, not transaction limits.
// Capacity exhaustion must be reported, never silently truncated.
inline constexpr std::size_t kActivityMaxObservations = 4096;
inline constexpr std::size_t kActivityMaxBytes = 8 * 1024 * 1024;
// Stable filename: the internal schema version controls migration.
inline constexpr const char* kActivitySnapshotFile =
    "activity-observations-v1.json";

inline bool activityValidText(const std::string& value,
                              std::size_t maximum)
{
    return !value.empty() && value.size() <= maximum &&
        std::all_of(value.begin(), value.end(), [](unsigned char c) {
            return c >= 32 && c != 127;
        });
}

inline bool activityValidScope(const ActivityScope& scope)
{
    return activityValidText(scope.wallet, 4096) &&
           activityValidText(scope.zone, 256);
}

using ActivityObservations = std::vector<ActivityObservation>;

inline std::optional<ActivityObservations> mergeActivityObservations(
    const ActivityScope& scope,
    const ActivityObservations& existing,
    const ActivityObservations& incoming)
{
    if (!activityValidScope(scope) ||
        existing.size() > kActivityMaxObservations ||
        incoming.size() > kActivityMaxObservations)
        return std::nullopt;

    ActivityObservations merged;

    for (const auto* batch : {&existing, &incoming}) {
        for (auto item : *batch) {
            if (!(item.scope == scope) ||
                !activityValidText(item.endpoint_id, 256) ||
                !normalizeActivityObservation(item))
                return std::nullopt;

            if (std::find(merged.begin(), merged.end(), item)
                    != merged.end())
                continue;

            if (merged.size() == kActivityMaxObservations)
                return std::nullopt;

            merged.push_back(std::move(item));
        }
    }

    return merged;
}

// Tuple-based schema prevents ambiguous duplicate object keys.
// Block IDs and indexes remain exact unsigned 64-bit integers.
// Fee values remain canonical decimal strings.
inline std::optional<std::string> encodeActivitySnapshot(
    const ActivityScope& scope,
    const ActivityObservations& observations,
    const std::optional<ActivityScanCursor>& cursor = std::nullopt)
{
    using nlohmann::json;

    if (cursor && !validActivityScanCursor(*cursor))
        return std::nullopt;

    const auto normalized =
        mergeActivityObservations(scope, {}, observations);

    if (!normalized)
        return std::nullopt;

    json entries = json::array();

    for (const auto& item : *normalized) {
        json inclusion = nullptr;
        json receipt = nullptr;

        if (item.inclusion) {
            inclusion = json::array({
                item.inclusion->block_id,
                item.inclusion->block_hash,
                item.inclusion->transaction_index
            });
        }

        if (item.receipt) {
            receipt = json::array({
                item.receipt->tx_hash,
                item.receipt->outcome == ActivityReceiptOutcome::Applied
                    ? "applied" : "reverted",
                item.receipt->charged_fee
            });
        }

        json transfer = nullptr;

        if (item.native_transfer) {
            const auto& t = *item.native_transfer;

            transfer = json::array({
                t.sender,
                t.recipient,
                t.amount_le16_hex,
                t.fee_payer ? json(*t.fee_payer) : json(nullptr)
            });
        }

        entries.push_back(json::array({
            item.tx_hash, item.endpoint_id, inclusion, receipt, transfer
        }));
    }

    try {
        auto root = json::array({
            "field-activity-observations",
            cursor ? 3 : 2,
            json::array({scope.wallet, scope.zone}),
            entries
        });

        if (cursor)
            root.push_back(activityScanCursorToJson(*cursor));

        const auto encoded = root.dump();

        if (encoded.size() > kActivityMaxBytes)
            return std::nullopt;

        return encoded;
    } catch (const json::exception&) {
        return std::nullopt;
    }
}

inline std::optional<ActivityObservations> decodeActivitySnapshot(
    const ActivityScope& scope,
    const std::string& encoded,
    std::optional<ActivityScanCursor>* cursor_out = nullptr)
{
    using nlohmann::json;

    if (!activityValidScope(scope) ||
        encoded.empty() || encoded.size() > kActivityMaxBytes)
        return std::nullopt;

    try {
        const auto root = json::parse(
            encoded,
            [](int depth, json::parse_event_t, json&) {
                if (depth > 8)
                    throw std::invalid_argument("snapshot depth");
                return true;
            },
            false
        );

        if (!root.is_array() || root.size() < 4 || root.size() > 5 ||
            root[0] != "field-activity-observations" ||
            !root[1].is_number_unsigned() ||
            (root[1] != 1 && root[1] != 2 && root[1] != 3) ||
            root.size() != (root[1] == 3 ? 5 : 4) ||
            root[2] != json::array({scope.wallet, scope.zone}) ||
            !root[3].is_array() ||
            root[3].size() > kActivityMaxObservations)
            return std::nullopt;

        std::optional<ActivityScanCursor> cursor;

        if (root[1] == 3) {
            // An observation-only reader must not discard a scan cursor.
            if (!cursor_out)
                return std::nullopt;

            cursor = activityScanCursorFromJson(root[4]);

            if (!cursor)
                return std::nullopt;
        }

        const bool v2 = root[1] != 1;
        ActivityObservations observations;

        for (const auto& row : root[3]) {
            if (!row.is_array() || row.size() != (v2 ? 5 : 4))
                return std::nullopt;

            ActivityObservation item{
                scope,
                row[0].get<std::string>(),
                row[1].get<std::string>(),
                std::nullopt,
                std::nullopt
            };

            if (!row[2].is_null()) {
                const auto& v = row[2];

                if (!v.is_array() || v.size() != 3 ||
                    !v[0].is_number_unsigned() ||
                    !v[2].is_number_unsigned())
                    return std::nullopt;

                item.inclusion = ActivityInclusion{
                    v[0].get<std::uint64_t>(),
                    v[1].get<std::string>(),
                    v[2].get<std::uint64_t>()
                };
            }

            if (!row[3].is_null()) {
                const auto& v = row[3];

                if (!v.is_array() || v.size() != 3 ||
                    (v[1] != "applied" && v[1] != "reverted"))
                    return std::nullopt;

                item.receipt = ActivityReceipt{
                    v[0].get<std::string>(),
                    v[1] == "applied"
                        ? ActivityReceiptOutcome::Applied
                        : ActivityReceiptOutcome::Reverted,
                    v[2].get<std::string>()
                };
            }

            if (v2 && !row[4].is_null()) {
                const auto& v = row[4];

                if (!v.is_array() || v.size() != 4)
                    return std::nullopt;

                ActivityNativeTransfer transfer{
                    v[0].get<std::string>(),
                    v[1].get<std::string>(),
                    v[2].get<std::string>(),
                    std::nullopt
                };

                if (!v[3].is_null())
                    transfer.fee_payer = v[3].get<std::string>();

                item.native_transfer = std::move(transfer);
            }

            observations.push_back(std::move(item));
        }

        auto merged = mergeActivityObservations(
            scope, {}, observations);

        if (merged && cursor_out)
            *cursor_out = cursor;

        return merged;
    } catch (const std::exception&) {
        return std::nullopt;
    }
}

enum class ActivityLoadStatus {
    Missing,
    Ready,
    Invalid,
    Unavailable
};

struct ActivityLoadResult {
    ActivityLoadStatus status;
    ActivityObservations observations;
    std::optional<ActivityScanCursor> cursor = std::nullopt;
    std::string original_bytes;
};

// The anchor must be an existing canonical, module-private directory
// reserved for this wallet/zone. Callers must hold the process lock
// and serialize writers. The persisted data is evidence, not authority.

inline bool activitySnapshotNameValid(const std::string& name)
{
    if (name == kActivitySnapshotFile)
        return true;

    for (const std::string prefix : {
            "activity-rescan-candidate-",
            "activity-rescan-archive-"}) {

        if (name.starts_with(prefix) &&
            name.ends_with(".json") &&
            name.size() == prefix.size() + 64 + 5 &&
            activityCanonicalId(
                name.substr(prefix.size(), 64)))
            return true;
    }

    return false;
}

inline ActivityLoadResult loadActivitySnapshot(
    const std::filesystem::path& anchor,
    const ActivityScope& scope,
    const std::string& name = kActivitySnapshotFile)
{
    using namespace durable_detail;

    if (!activityValidScope(scope) ||
        !activitySnapshotNameValid(name))
        return {ActivityLoadStatus::Invalid, {}};

    const auto dir = openAnchor(anchor);

    if (!dir.ok())
        return {ActivityLoadStatus::Unavailable, {}};

    const Fd file(::openat(
        dir.get(), name.c_str(),
        O_RDONLY | O_NOFOLLOW | O_NONBLOCK | O_CLOEXEC));

    if (!file.ok())
        return {
            errno == ENOENT
                ? ActivityLoadStatus::Missing
                : ActivityLoadStatus::Unavailable,
            {}
        };

    struct stat st {};

    if (::fstat(file.get(), &st) != 0 ||
        !S_ISREG(st.st_mode) ||
        st.st_uid != ::geteuid() ||
        st.st_nlink != 1 ||
        (st.st_mode & 0077) != 0 ||
        st.st_size <= 0 ||
        static_cast<std::uint64_t>(st.st_size) > kActivityMaxBytes)
        return {ActivityLoadStatus::Invalid, {}};

    std::string contents;
    char buffer[8192];

    for (;;) {
        const auto count = ::read(file.get(), buffer, sizeof(buffer));

        if (count < 0 && errno == EINTR)
            continue;

        if (count < 0)
            return {ActivityLoadStatus::Unavailable, {}};

        if (count == 0)
            break;

        if (contents.size() + static_cast<std::size_t>(count)
                > kActivityMaxBytes)
            return {ActivityLoadStatus::Invalid, {}};

        contents.append(buffer, static_cast<std::size_t>(count));
    }

    struct stat named {};

    if (::fstatat(dir.get(), name.c_str(), &named,
                  AT_SYMLINK_NOFOLLOW) != 0 ||
        named.st_dev != st.st_dev || named.st_ino != st.st_ino)
        return {ActivityLoadStatus::Unavailable, {}};

    std::optional<ActivityScanCursor> cursor;
    auto decoded = decodeActivitySnapshot(scope, contents, &cursor);

    if (!decoded)
        return {ActivityLoadStatus::Invalid, {}};

    return {
        ActivityLoadStatus::Ready,
        std::move(*decoded),
        std::move(cursor),
        std::move(contents)
    };
}

enum class ActivitySaveStatus {
    Saved,
    InvalidInput,
    ExistingSnapshotUnavailable,
    ScanActive,
    ScanDiscontinuity,
    WriteFailed
};

// Additive persistence: never replace corrupt or foreign snapshots,
// and never discard previous conflicting evidence.
inline ActivitySaveStatus appendActivitySnapshot(
    const std::filesystem::path& anchor,
    const ActivityScope& scope,
    const ActivityObservations& incoming)
{
    const auto previous = loadActivitySnapshot(anchor, scope);

    if (previous.status != ActivityLoadStatus::Missing &&
        previous.status != ActivityLoadStatus::Ready)
        return ActivitySaveStatus::ExistingSnapshotUnavailable;

    if (previous.cursor)
        return ActivitySaveStatus::ScanActive;

    const auto merged = mergeActivityObservations(
        scope, previous.observations, incoming);

    if (!merged)
        return ActivitySaveStatus::InvalidInput;

    const auto encoded = encodeActivitySnapshot(scope, *merged);

    if (!encoded)
        return ActivitySaveStatus::InvalidInput;

    const bool saved = writeFileDurablyUnder(
        anchor,
        anchor / kActivitySnapshotFile,
        *encoded,
        false,
        previous.status == ActivityLoadStatus::Missing
    );

    // A failed directory flush can leave the new file present.
    // The caller must reload before retrying.
    return saved ? ActivitySaveStatus::Saved
                 : ActivitySaveStatus::WriteFailed;
}

// Atomically publish observations and contiguous scan coverage.
// The caller must hold the process lock and serialize writers.
inline ActivitySaveStatus appendActivityScanBatch(
    const std::filesystem::path& anchor,
    const ActivityScope& scope,
    const std::string& endpoint,
    const std::vector<OwnedAccount>& accounts,
    std::uint64_t first_block,
    const ActivityBlockBatch& batch,
    const std::string& name = kActivitySnapshotFile)
{
    if (!activitySnapshotNameValid(name) ||
        name.starts_with("activity-rescan-archive-"))
        return ActivitySaveStatus::InvalidInput;

    const auto previous =
        loadActivitySnapshot(anchor, scope, name);

    if (previous.status != ActivityLoadStatus::Missing &&
        previous.status != ActivityLoadStatus::Ready)
        return ActivitySaveStatus::ExistingSnapshotUnavailable;

    const auto cursor = nextActivityScanCursor(
        scope, endpoint, accounts, first_block,
        previous.cursor, batch);

    if (!cursor)
        return ActivitySaveStatus::ScanDiscontinuity;

    ActivityObservations incoming;

    for (const auto& item : batch.transfers) {
        // The same transaction cannot occupy two blocks within
        // this contiguous scan. Retain previous evidence on conflict.
        if (previous.cursor) {
            for (const auto& old : previous.observations) {
                if (old.endpoint_id == endpoint &&
                    old.tx_hash == item.observation.tx_hash &&
                    old.inclusion &&
                    old.inclusion->block_id >= first_block &&
                    old.inclusion->block_id <= previous.cursor->last_block)
                    return ActivitySaveStatus::ScanDiscontinuity;
            }
        }

        incoming.push_back(item.observation);
    }

    const auto merged = mergeActivityObservations(
        scope, previous.observations, incoming);

    if (!merged)
        return ActivitySaveStatus::InvalidInput;

    const auto encoded = encodeActivitySnapshot(
        scope, *merged, cursor);

    if (!encoded)
        return ActivitySaveStatus::InvalidInput;

    const bool saved = writeFileDurablyUnder(
        anchor, anchor / name,
        *encoded, false,
        previous.status == ActivityLoadStatus::Missing);

    // A failed directory flush may leave the replacement present.
    // Reload before deciding whether to retry the block.
    return saved ? ActivitySaveStatus::Saved
                 : ActivitySaveStatus::WriteFailed;
}


// Called under the same wallet lock and exclusive-operation guard
// used by normal synchronization. Archive before replacing active
// coverage; never overwrite an invalid or foreign file.
inline ActivitySaveStatus promoteActivityRescan(
    const std::filesystem::path& anchor,
    const ActivityScope& scope,
    const ActivityRescanPlan& plan,
    const std::string& baseline_bytes,
    const std::string& candidate_name,
    const std::string& archive_name,
    const std::string& target_hash,
    std::uint64_t observed_head)
{
    if (!activitySnapshotNameValid(candidate_name) ||
        !activitySnapshotNameValid(archive_name) ||
        !candidate_name.starts_with(
            "activity-rescan-candidate-") ||
        !archive_name.starts_with(
            "activity-rescan-archive-") ||
        !activityCanonicalId(target_hash))
        return ActivitySaveStatus::InvalidInput;

    const auto active =
        loadActivitySnapshot(anchor, scope);

    const auto candidate =
        loadActivitySnapshot(anchor, scope, candidate_name);

    if (active.status != ActivityLoadStatus::Ready ||
        candidate.status != ActivityLoadStatus::Ready ||
        !active.cursor || !candidate.cursor ||
        active.original_bytes != baseline_bytes)
        return ActivitySaveStatus::ExistingSnapshotUnavailable;

    if (!activityRescanCanPromote(
            plan, *active.cursor, *candidate.cursor,
            observed_head) ||
        candidate.cursor->last_block != plan.target_block ||
        candidate.cursor->last_hash != target_hash)
        return ActivitySaveStatus::ScanDiscontinuity;

    const auto archive =
        loadActivitySnapshot(anchor, scope, archive_name);

    if (archive.status == ActivityLoadStatus::Missing) {
        if (!writeFileDurablyUnder(
                anchor, anchor / archive_name,
                baseline_bytes, false, true))
            return ActivitySaveStatus::WriteFailed;

    } else if (
        archive.status != ActivityLoadStatus::Ready ||
        archive.original_bytes != baseline_bytes) {

        return ActivitySaveStatus::ExistingSnapshotUnavailable;
    }

    // A prior archive write may have published its directory entry
    // without successfully flushing it. Establish durability before
    // replacing the active snapshot, including on retries.
    const auto archive_dir = durable_detail::openAnchor(anchor);

    if (!archive_dir.ok() ||
        !durable_detail::flushFd(archive_dir.get()))
        return ActivitySaveStatus::WriteFailed;

    // Re-read both the archive and active baseline before publication.
    const auto archived =
        loadActivitySnapshot(anchor, scope, archive_name);

    const auto current =
        loadActivitySnapshot(anchor, scope);

    if (archived.status != ActivityLoadStatus::Ready ||
        archived.original_bytes != baseline_bytes ||
        current.status != ActivityLoadStatus::Ready ||
        current.original_bytes != baseline_bytes)
        return ActivitySaveStatus::ExistingSnapshotUnavailable;

    const bool saved = writeFileDurablyUnder(
        anchor,
        anchor / kActivitySnapshotFile,
        candidate.original_bytes,
        false,
        false
    );

    return saved ? ActivitySaveStatus::Saved
                 : ActivitySaveStatus::WriteFailed;
}

} // namespace field

#include "activity_rescan_policy.h"
#include <logos_test.h>

#include "activity_block_ingestion.h"

namespace {

using namespace field;
using nlohmann::json;

const ActivityScope scope{
    "/wallet/a", std::string(64, 'a')
};

const std::string endpoint(64, 'b');
const std::string recipient = std::string(62, '0') + "02";
const std::string payer = std::string(62, '0') + "03";
const std::string prefix(31, '1');

const std::vector<OwnedAccount> inventory{
    {recipient, AccountKind::Public}
};

json blockResponse()
{
    const json receipt{
        {"success", true},
        {"gas_exec", "100"},
        {"gas_stor", "0"},
        {"fee_base", "9007199254740993"},
        {"tip", "7"},
        {"refund", "0"},
        {"charged", "9007199254741000"}
    };

    const json transfer{
        {"position", "0"},
        {"role", "user"},
        {"type", "Public"},
        {"hash", std::string(64, 'c')},
        {"program_account_id", std::string(32, '1')},
        {"root_account_id", prefix + "2"},
        {"message", "00" + recipient +
                    "01000000000000000000000000000000"},
        {"fee", {{"payer", prefix + "4"}}},
        {"receipt", receipt}
    };

    return {
        {"status", "found"},
        {"reported_by", "sequencer"},
        {"finality", "unproven"},
        {"finality_source", "sequencer_reported"},
        {"error", nullptr},
        {"block_id", "42"},
        {"provenance", {
            {"endpoint_kind", "http"},
            {"endpoint_id", endpoint},
            {"endpoint_zone_id", scope.zone},
            {"endpoint_zone_verification", "wallet_resolved"},
            {"block_zone_binding", "unbound"}
        }},
        {"block", {
            {"block_id", "42"},
            {"hash", std::string(64, 'd')},
            {"prev_block_hash", std::string(64, 'e')},
            {"timestamp", "123"},
            {"bedrock_status", "finalized"},
            {"transaction_count", "3"},
            {"receipt_count", "1"},
            {"transactions", json::array({
                transfer,
                {{"position", "1"}, {"role", "fee"},
                 {"hash", std::string(64, 'f')},
                 {"receipt", nullptr}},
                {{"position", "2"}, {"role", "clock"},
                 {"hash", std::string(64, '1')},
                 {"receipt", nullptr}}
            })}
        }}
    };
}

auto decode(const json& response)
{
    return decodeActivityBlock(
        scope, endpoint, 42, inventory, response);
}

} // namespace

LOGOS_TEST(activity_block_discovers_exact_incoming_intent)
{
    const auto batch = decode(blockResponse());

    LOGOS_ASSERT_TRUE(batch.has_value());
    LOGOS_ASSERT_EQ(batch->transfers.size(), std::size_t(1));

    const auto& item = batch->transfers.front();

    LOGOS_ASSERT_TRUE(
        item.direction == NativeTransferDisposition::Incoming);

    LOGOS_ASSERT_TRUE(item.observation.native_transfer.has_value());
    const auto& transfer = *item.observation.native_transfer;

    LOGOS_ASSERT_EQ(transfer.recipient, recipient);
    LOGOS_ASSERT_EQ(*transfer.fee_payer, payer);
    LOGOS_ASSERT_EQ(
        transfer.amount_le16_hex,
        std::string("01000000000000000000000000000000"));

    LOGOS_ASSERT_EQ(
        item.observation.receipt->charged_fee,
        std::string("9007199254741000"));

    LOGOS_ASSERT_TRUE(
        item.observation.receipt->outcome ==
        ActivityReceiptOutcome::Applied);
}

LOGOS_TEST(activity_block_retains_reverted_transfer_and_fee)
{
    auto response = blockResponse();
    response["block"]["transactions"][0]["receipt"]["success"] = false;

    const auto batch = decode(response);

    LOGOS_ASSERT_TRUE(batch.has_value());

    const auto& receipt =
        *batch->transfers.front().observation.receipt;

    LOGOS_ASSERT_TRUE(
        receipt.outcome == ActivityReceiptOutcome::Reverted);

    LOGOS_ASSERT_EQ(
        receipt.charged_fee,
        std::string("9007199254741000"));
}

LOGOS_TEST(activity_block_rejects_wrong_context)
{
    for (const auto* key : {
        "endpoint_id", "endpoint_zone_id"}) {
        auto response = blockResponse();
        response["provenance"][key] = std::string(64, '9');

        LOGOS_ASSERT_FALSE(decode(response).has_value());
    }

    auto response = blockResponse();
    response["provenance"]["endpoint_zone_verification"] =
        "unverified";

    LOGOS_ASSERT_FALSE(decode(response).has_value());
}

LOGOS_TEST(activity_block_never_promotes_reported_finality)
{
    auto response = blockResponse();
    response["finality"] = "confirmed";

    LOGOS_ASSERT_FALSE(decode(response).has_value());

    response = blockResponse();
    response["provenance"]["block_zone_binding"] = "bound";

    LOGOS_ASSERT_FALSE(decode(response).has_value());
}

LOGOS_TEST(activity_block_rejects_incomplete_and_duplicate_rows)
{
    auto response = blockResponse();
    response["block"]["transactions"][1]["hash"] =
        response["block"]["transactions"][0]["hash"];

    LOGOS_ASSERT_FALSE(decode(response).has_value());

    response = blockResponse();
    response["block"]["transactions"][0]["position"] = "1";

    LOGOS_ASSERT_FALSE(decode(response).has_value());

    response = blockResponse();
    response["block"]["transactions"].erase(1);

    LOGOS_ASSERT_FALSE(decode(response).has_value());
}

LOGOS_TEST(activity_block_rejects_receipt_arithmetic_errors)
{
    auto response = blockResponse();
    auto& receipt =
        response["block"]["transactions"][0]["receipt"];

    receipt["charged"] = "1";
    LOGOS_ASSERT_FALSE(decode(response).has_value());

    receipt["fee_base"] =
        "340282366920938463463374607431768211455";

    LOGOS_ASSERT_FALSE(decode(response).has_value());

    receipt = nullptr;
    LOGOS_ASSERT_FALSE(decode(response).has_value());
}

LOGOS_TEST(activity_block_unsupported_is_not_incoming)
{
    auto response = blockResponse();
    response["block"]["transactions"][0]["type"] =
        "PrivacyPreserving";

    const auto batch = decode(response);

    LOGOS_ASSERT_TRUE(batch.has_value());
    LOGOS_ASSERT_TRUE(batch->transfers.empty());

    LOGOS_ASSERT_EQ(
        batch->unsupported_user_transactions, std::size_t(1));
}

LOGOS_TEST(activity_block_fee_payer_does_not_establish_transfer)
{
    const auto batch = decodeActivityBlock(
        scope, endpoint, 42,
        {{payer, AccountKind::Public}}, blockResponse());

    LOGOS_ASSERT_TRUE(batch.has_value());
    LOGOS_ASSERT_TRUE(batch->transfers.empty());
}

LOGOS_TEST(activity_block_unsettled_never_becomes_empty_success)
{
    for (const auto* status : {
        "unsettled", "not_found", "error"}) {
        auto response = blockResponse();
        response["status"] = status;

        LOGOS_ASSERT_FALSE(decode(response).has_value());
    }
}

#include "activity_persistence.h"
#include <cstdlib>
#include <limits>
#include <stdexcept>

namespace {

struct ScanDirectory {
    std::filesystem::path path;

    ScanDirectory()
    {
        auto pattern = (
            std::filesystem::temp_directory_path() /
            "field-scan-XXXXXX").string();

        const char* created = ::mkdtemp(pattern.data());

        if (!created)
            throw std::runtime_error("mkdtemp failed");

        path = std::filesystem::canonical(created);
    }

    ~ScanDirectory()
    {
        std::error_code error;
        std::filesystem::remove_all(path, error);
    }
};

ActivityBlockBatch firstBatch()
{
    return decode(blockResponse()).value();
}

ActivityBlockBatch secondBatch()
{
    auto response = blockResponse();

    response["block_id"] = "43";
    auto& block = response["block"];
    block["block_id"] = "43";
    block["prev_block_hash"] = block["hash"];
    block["hash"] = std::string(64, '9');
    block["transactions"][0]["hash"] = std::string(64, '8');

    return decodeActivityBlock(
        scope, endpoint, 43, inventory, response).value();
}

ActivitySaveStatus save(
    const ScanDirectory& dir,
    const ActivityBlockBatch& batch)
{
    return appendActivityScanBatch(
        dir.path, scope, endpoint, inventory, 42, batch);
}

} // namespace

LOGOS_TEST(activity_scan_atomic_contiguous_resume)
{
    ScanDirectory dir;

    LOGOS_ASSERT_TRUE(
        save(dir, firstBatch()) == ActivitySaveStatus::Saved);

    auto loaded = loadActivitySnapshot(dir.path, scope);

    LOGOS_ASSERT_TRUE(loaded.cursor.has_value());
    LOGOS_ASSERT_EQ(loaded.cursor->last_block, std::uint64_t(42));
    LOGOS_ASSERT_EQ(loaded.observations.size(), std::size_t(1));

    auto next = secondBatch();

    // Empty supported coverage still advances atomically.
    next.transfers.clear();
    next.unsupported_user_transactions = 1;

    LOGOS_ASSERT_TRUE(
        save(dir, next) == ActivitySaveStatus::Saved);

    loaded = loadActivitySnapshot(dir.path, scope);

    LOGOS_ASSERT_TRUE(loaded.cursor.has_value());
    LOGOS_ASSERT_EQ(loaded.cursor->first_block, std::uint64_t(42));
    LOGOS_ASSERT_EQ(loaded.cursor->last_block, std::uint64_t(43));
    LOGOS_ASSERT_EQ(loaded.cursor->last_hash, next.block_hash);
    LOGOS_ASSERT_EQ(
        loaded.cursor->unsupported_user_transactions,
        std::uint64_t(1));

    LOGOS_ASSERT_EQ(loaded.observations.size(), std::size_t(1));
}

LOGOS_TEST(activity_scan_refuses_gaps_replays_and_forks)
{
    ScanDirectory dir;

    LOGOS_ASSERT_TRUE(
        save(dir, firstBatch()) == ActivitySaveStatus::Saved);

    const auto before = loadActivitySnapshot(dir.path, scope);

    auto gap = secondBatch();
    gap.block_id = 44;

    auto fork = secondBatch();
    fork.previous_hash = std::string(64, '7');

    for (const auto& batch : {gap, fork, firstBatch()}) {
        LOGOS_ASSERT_TRUE(
            save(dir, batch) ==
            ActivitySaveStatus::ScanDiscontinuity);
    }

    const auto after = loadActivitySnapshot(dir.path, scope);

    LOGOS_ASSERT_TRUE(after.cursor == before.cursor);
    LOGOS_ASSERT_TRUE(after.observations == before.observations);
}

LOGOS_TEST(activity_scan_refuses_changed_context)
{
    ScanDirectory dir;

    LOGOS_ASSERT_TRUE(
        save(dir, firstBatch()) == ActivitySaveStatus::Saved);

    const auto next = secondBatch();

    LOGOS_ASSERT_TRUE(
        appendActivityScanBatch(
            dir.path, scope, std::string(64, '9'),
            inventory, 42, next) ==
        ActivitySaveStatus::ScanDiscontinuity);

    auto expanded = inventory;

    expanded.push_back({
        std::string(64, 'a'), AccountKind::Public
    });

    LOGOS_ASSERT_TRUE(
        appendActivityScanBatch(
            dir.path, scope, endpoint, expanded, 42, next) ==
        ActivitySaveStatus::ScanDiscontinuity);

    LOGOS_ASSERT_TRUE(
        appendActivityScanBatch(
            dir.path, scope, endpoint, inventory, 41, next) ==
        ActivitySaveStatus::ScanDiscontinuity);

    auto foreign = next;
    foreign.scope.wallet = "/wallet/other";

    LOGOS_ASSERT_TRUE(
        save(dir, foreign) ==
        ActivitySaveStatus::ScanDiscontinuity);
}

LOGOS_TEST(activity_scan_preserves_v2_observations)
{
    ScanDirectory dir;

    const auto first = firstBatch();
    const auto observation = first.transfers.front().observation;

    LOGOS_ASSERT_TRUE(
        appendActivitySnapshot(dir.path, scope, {observation}) ==
        ActivitySaveStatus::Saved);

    LOGOS_ASSERT_FALSE(
        loadActivitySnapshot(dir.path, scope).cursor.has_value());

    LOGOS_ASSERT_TRUE(
        save(dir, first) == ActivitySaveStatus::Saved);

    const auto loaded = loadActivitySnapshot(dir.path, scope);

    LOGOS_ASSERT_TRUE(loaded.cursor.has_value());
    LOGOS_ASSERT_EQ(loaded.observations.size(), std::size_t(1));
    LOGOS_ASSERT_TRUE(loaded.observations.front() == observation);

    LOGOS_ASSERT_TRUE(
        appendActivitySnapshot(dir.path, scope, {}) ==
        ActivitySaveStatus::ScanActive);
}

LOGOS_TEST(activity_scan_revalidates_typed_evidence)
{
    ScanDirectory dir;

    auto foreign = firstBatch();
    foreign.transfers[0].observation.scope.wallet = "/wallet/b";

    auto misplaced = firstBatch();
    misplaced.transfers[0].observation.inclusion->block_id = 99;

    auto duplicate = firstBatch();
    duplicate.transfers.push_back(duplicate.transfers.front());

    auto unrelated = firstBatch();
    unrelated.transfers[0].observation.native_transfer->recipient =
        std::string(64, '9');

    for (const auto& batch : {
            foreign, misplaced, duplicate, unrelated}) {
        LOGOS_ASSERT_TRUE(
            save(dir, batch) ==
            ActivitySaveStatus::ScanDiscontinuity);
    }

    LOGOS_ASSERT_TRUE(
        loadActivitySnapshot(dir.path, scope).status ==
        ActivityLoadStatus::Missing);
}

LOGOS_TEST(activity_scan_rejects_invalid_cursor_encoding)
{
    ScanDirectory dir;

    LOGOS_ASSERT_TRUE(
        save(dir, firstBatch()) == ActivitySaveStatus::Saved);

    const auto loaded = loadActivitySnapshot(dir.path, scope);

    const auto encoded = encodeActivitySnapshot(
        scope, loaded.observations, loaded.cursor);

    LOGOS_ASSERT_TRUE(encoded.has_value());

    // Legacy observation-only callers cannot discard a cursor.
    LOGOS_ASSERT_FALSE(
        decodeActivitySnapshot(scope, *encoded).has_value());

    auto root = json::parse(*encoded);
    root[4][3] = 41;

    LOGOS_ASSERT_TRUE(writeFileDurablyUnder(
        dir.path, dir.path / kActivitySnapshotFile, root.dump()));

    LOGOS_ASSERT_TRUE(
        loadActivitySnapshot(dir.path, scope).status ==
        ActivityLoadStatus::Invalid);

    LOGOS_ASSERT_TRUE(
        save(dir, secondBatch()) ==
        ActivitySaveStatus::ExistingSnapshotUnavailable);
}

LOGOS_TEST(activity_scan_refuses_cursor_overflow)
{
    auto previous = nextActivityScanCursor(
        scope, endpoint, inventory, 42,
        std::nullopt, firstBatch());

    LOGOS_ASSERT_TRUE(previous.has_value());

    previous->unsupported_user_transactions =
        std::numeric_limits<std::uint64_t>::max();

    auto next = secondBatch();
    next.unsupported_user_transactions = 1;

    LOGOS_ASSERT_FALSE(nextActivityScanCursor(
        scope, endpoint, inventory, 42,
        previous, next).has_value());

    previous->last_block =
        std::numeric_limits<std::uint64_t>::max();

    LOGOS_ASSERT_FALSE(nextActivityScanCursor(
        scope, endpoint, inventory, 42,
        previous, next).has_value());
}

LOGOS_TEST(activity_scan_refuses_duplicate_hash_across_blocks)
{
    ScanDirectory dir;

    const auto first = firstBatch();

    LOGOS_ASSERT_TRUE(
        save(dir, first) == ActivitySaveStatus::Saved);

    auto duplicate = secondBatch();

    auto& evidence = duplicate.transfers.front().observation;

    evidence.tx_hash =
        first.transfers.front().observation.tx_hash;

    evidence.receipt->tx_hash = evidence.tx_hash;

    LOGOS_ASSERT_TRUE(
        save(dir, duplicate) ==
        ActivitySaveStatus::ScanDiscontinuity);

    const auto loaded = loadActivitySnapshot(dir.path, scope);

    LOGOS_ASSERT_EQ(loaded.cursor->last_block, std::uint64_t(42));
    LOGOS_ASSERT_EQ(loaded.observations.size(), std::size_t(1));
}

#include "activity_sync_policy.h"

namespace {

struct ActivityTestError {
    bool ok() const { return true; }
};

struct LegacyActivityCore {};

struct DiscoveryActivityCore {
    std::string get_chain_head(ActivityTestError*) {
        return "head";
    }

    std::string get_block_header(
        const std::string& id, ActivityTestError*) {
        return id;
    }

    std::string get_block(
        const std::string& id, ActivityTestError*) {
        return id;
    }
};

} // namespace

LOGOS_TEST(activity_runtime_legacy_sdk_fails_closed)
{
    LegacyActivityCore legacy;
    DiscoveryActivityCore discovery;
    ActivityTestError error;

    LOGOS_ASSERT_FALSE(
        activityDiscoveryAvailable(legacy, error));

    LOGOS_ASSERT_FALSE(activityRemoteRead(
        legacy, error, ActivityRemoteMethod::Head).has_value());

    LOGOS_ASSERT_TRUE(
        activityDiscoveryAvailable(discovery, error));

    const auto result = activityRemoteRead(
        discovery, error, ActivityRemoteMethod::Head);

    LOGOS_ASSERT_TRUE(result.has_value());
    LOGOS_ASSERT_EQ(*result, std::string("head"));
}

LOGOS_TEST(activity_runtime_head_requires_consistent_provenance)
{
    auto response = blockResponse();

    response["status"] = "present";
    response["head"] = response["block"];

    const auto head =
        activityRemoteHeader(scope, response, true);

    LOGOS_ASSERT_TRUE(head.has_value());
    LOGOS_ASSERT_EQ(head->block_id, std::uint64_t(42));

    response["provenance"]["endpoint_zone_id"] =
        std::string(64, '9');

    LOGOS_ASSERT_FALSE(
        activityRemoteHeader(scope, response, true).has_value());
}

LOGOS_TEST(activity_runtime_pin_requires_reviewed_endpoint)
{
    const auto& pin = kZonePins[0];

    LOGOS_ASSERT_TRUE(activityRuntimePin(
        std::string(pin.zone_id),
        std::string(pin.sequencer)).has_value());

    LOGOS_ASSERT_TRUE(activityRuntimePin(
        std::string(pin.zone_id),
        std::string(pin.sequencer) + "/").has_value());

    LOGOS_ASSERT_FALSE(activityRuntimePin(
        std::string(pin.zone_id),
        "https://unreviewed.example").has_value());

    LOGOS_ASSERT_FALSE(activityRuntimePin(
        std::string(64, '0'),
        std::string(pin.sequencer)).has_value());
}

LOGOS_TEST(activity_runtime_directory_isolates_wallet_and_zone)
{
    ScanDirectory dir;

    const ActivityScope a{
        (dir.path / "wallet-a.json").string(),
        scope.zone
    };

    const ActivityScope b{
        (dir.path / "wallet-b.json").string(),
        scope.zone
    };

    const ActivityScope other_zone{
        a.wallet, std::string(64, '9')
    };

    const auto first = activityRuntimeDirectory(a);
    const auto second = activityRuntimeDirectory(b);
    const auto third = activityRuntimeDirectory(other_zone);

    LOGOS_ASSERT_TRUE(first && second && third);
    LOGOS_ASSERT_TRUE(*first != *second);
    LOGOS_ASSERT_TRUE(*first != *third);

    LOGOS_ASSERT_TRUE(activityRuntimeDirectory(a) == first);

    std::filesystem::remove(*first);
    std::filesystem::create_directory_symlink(*second, *first);

    LOGOS_ASSERT_FALSE(activityRuntimeDirectory(a).has_value());
}

LOGOS_TEST(activity_runtime_rejects_invalid_remote_json)
{
    LOGOS_ASSERT_FALSE(
        parseActivityRemoteJson(std::nullopt).has_value());

    LOGOS_ASSERT_FALSE(
        parseActivityRemoteJson(std::string("[]")).has_value());

    LOGOS_ASSERT_FALSE(
        parseActivityRemoteJson(std::string("{broken")).has_value());

    LOGOS_ASSERT_FALSE(parseActivityRemoteJson(
        std::string(100, '[') + std::string(100, ']')).has_value());

    LOGOS_ASSERT_TRUE(
        parseActivityRemoteJson(std::string("{}")).has_value());
}

#include "activity_read_view.h"

LOGOS_TEST(activity_read_preserves_exact_evidence)
{
    const auto batch = firstBatch();

    const auto cursor = nextActivityScanCursor(
        scope, endpoint, inventory, 42, std::nullopt, batch);

    LOGOS_ASSERT_TRUE(cursor.has_value());

    const auto view = activityReadView(
        scope, inventory,
        {batch.transfers.front().observation}, cursor);

    LOGOS_ASSERT_TRUE(view.has_value());
    LOGOS_ASSERT_EQ((*view)["transactions"].size(), std::size_t(1));

    const auto& row = (*view)["transactions"][0];
    const auto& evidence = row["observations"][0];

    LOGOS_ASSERT_TRUE(row["creditDelivery"] == "unverified");
    LOGOS_ASSERT_TRUE((*view)["finality"] == "unproven");
    LOGOS_ASSERT_TRUE((*view)["completeHistory"] == false);

    LOGOS_ASSERT_TRUE(
        evidence["receipt"]["chargedFee"] == "9007199254741000");

    LOGOS_ASSERT_TRUE(
        evidence["nativeTransfer"]["direction"] == "incoming");

    LOGOS_ASSERT_TRUE(
        evidence["nativeTransfer"]["feePayerOwned"] == false);

    LOGOS_ASSERT_TRUE(
        (*view)["coverage"]["inventoryMatches"] == true);
}

LOGOS_TEST(activity_read_does_not_hide_conflicting_evidence)
{
    const auto item = firstBatch().transfers.front().observation;
    auto conflicting = item;

    conflicting.native_transfer->amount_le16_hex =
        std::string(32, 'f');

    conflicting.receipt->outcome =
        ActivityReceiptOutcome::Reverted;

    const auto view = activityReadView(
        scope, inventory, {item, conflicting}, std::nullopt);

    LOGOS_ASSERT_TRUE(view.has_value());

    const auto& row = (*view)["transactions"][0];

    LOGOS_ASSERT_TRUE(row["receiptConflict"] == true);
    LOGOS_ASSERT_TRUE(row["transferConflict"] == true);
    LOGOS_ASSERT_EQ(row["observations"].size(), std::size_t(2));
    LOGOS_ASSERT_TRUE(row["creditDelivery"] == "unverified");
}

LOGOS_TEST(activity_read_rechecks_current_account_relevance)
{
    const auto batch = firstBatch();

    const auto cursor = nextActivityScanCursor(
        scope, endpoint, inventory, 42, std::nullopt, batch);

    LOGOS_ASSERT_TRUE(cursor.has_value());

    const auto view = activityReadView(
        scope, {{payer, AccountKind::Public}},
        {batch.transfers.front().observation}, cursor);

    LOGOS_ASSERT_TRUE(view.has_value());
    LOGOS_ASSERT_TRUE((*view)["transactions"].empty());
    LOGOS_ASSERT_TRUE(
        (*view)["coverage"]["inventoryMatches"] == false);

    const auto empty = activityReadView(
        scope, inventory, {}, std::nullopt);

    LOGOS_ASSERT_TRUE(empty.has_value());
    LOGOS_ASSERT_TRUE((*empty)["coverage"].is_null());
    LOGOS_ASSERT_TRUE((*empty)["completeHistory"] == false);
}

LOGOS_TEST(activity_read_never_creates_missing_storage)
{
    ScanDirectory dir;

    const ActivityScope local{
        (dir.path / "wallet.json").string(), scope.zone
    };

    bool absent = false;

    LOGOS_ASSERT_FALSE(
        activityRuntimeDirectory(local, false, &absent).has_value());

    LOGOS_ASSERT_TRUE(absent);
    LOGOS_ASSERT_TRUE(std::filesystem::is_empty(dir.path));

    const auto created = activityRuntimeDirectory(local);

    LOGOS_ASSERT_TRUE(created.has_value());

    LOGOS_ASSERT_TRUE(
        activityRuntimeDirectory(local, false, &absent) == created);

    LOGOS_ASSERT_FALSE(absent);

    std::filesystem::remove(*created);
    std::filesystem::create_directory_symlink(dir.path, *created);

    LOGOS_ASSERT_FALSE(
        activityRuntimeDirectory(local, false, &absent).has_value());

    LOGOS_ASSERT_FALSE(absent);
}

LOGOS_TEST(activity_batch_enforces_processing_bounds)
{
    LOGOS_ASSERT_TRUE(
        activityScanBatchLimit("1").has_value());

    LOGOS_ASSERT_TRUE(
        activityScanBatchLimit("32").has_value());

    for (const auto* invalid : {
        "0", "33", "-1", "01", "1.5",
        "18446744073709551616"}) {
        LOGOS_ASSERT_FALSE(
            activityScanBatchLimit(invalid).has_value());
    }
}

LOGOS_TEST(activity_batch_stops_at_budget_limit_or_head)
{
    using namespace std::chrono;

    LOGOS_ASSERT_TRUE(activityScanBatchContinue(
        1, 32, milliseconds(100), 2, 100));

    LOGOS_ASSERT_FALSE(activityScanBatchContinue(
        1, 1, milliseconds(100), 2, 100));

    LOGOS_ASSERT_FALSE(activityScanBatchContinue(
        1, 32, seconds(10), 2, 100));

    LOGOS_ASSERT_FALSE(activityScanBatchContinue(
        1, 32, milliseconds(100), 100, 100));
}


LOGOS_TEST(activity_rescan_requires_replacement_coverage)
{
    using namespace field;

    const ActivityScanCursor old{
        std::string(64, 'a'),
        {std::string(64, 'b')},
        1, 35, std::string(64, 'c'), 4
    };

    const std::vector<std::string> inventory{
        std::string(64, 'b'),
        std::string(64, 'd')
    };

    const auto plan = makeActivityRescanPlan(
        old, old.endpoint_id, inventory, 100);

    LOGOS_ASSERT_TRUE(plan.has_value());
    LOGOS_ASSERT_TRUE(plan->target_block == 35);

    ActivityScanCursor candidate{
        old.endpoint_id, inventory,
        1, 34, std::string(64, 'e'), 3
    };

    LOGOS_ASSERT_FALSE(activityRescanCanPromote(
        *plan, old, candidate, 100));

    candidate.last_block = 35;

    LOGOS_ASSERT_TRUE(activityRescanCanPromote(
        *plan, old, candidate, 100));
}

LOGOS_TEST(activity_rescan_refuses_changed_baseline)
{
    using namespace field;

    const ActivityScanCursor old{
        std::string(64, 'a'),
        {std::string(64, 'b')},
        1, 35, std::string(64, 'c'), 0
    };

    const auto plan = makeActivityRescanPlan(
        old, old.endpoint_id, old.public_accounts, 100);

    LOGOS_ASSERT_TRUE(plan.has_value());

    auto changed = old;
    changed.last_hash = std::string(64, 'd');

    LOGOS_ASSERT_FALSE(activityRescanCanPromote(
        *plan, changed, old, 100));

    changed = old;
    changed.unsupported_user_transactions = 1;

    LOGOS_ASSERT_FALSE(activityRescanCanPromote(
        *plan, changed, old, 100));
}

LOGOS_TEST(activity_rescan_rejects_foreign_candidate)
{
    using namespace field;

    const ActivityScanCursor old{
        std::string(64, 'a'),
        {std::string(64, 'b')},
        1, 35, std::string(64, 'c'), 0
    };

    const auto plan = makeActivityRescanPlan(
        old, old.endpoint_id, old.public_accounts, 100);

    LOGOS_ASSERT_TRUE(plan.has_value());

    auto candidate = old;
    candidate.endpoint_id = std::string(64, 'd');

    LOGOS_ASSERT_FALSE(activityRescanCanPromote(
        *plan, old, candidate, 100));

    candidate = old;
    candidate.public_accounts = {std::string(64, 'e')};

    LOGOS_ASSERT_FALSE(activityRescanCanPromote(
        *plan, old, candidate, 100));

    candidate = old;
    candidate.first_block = 2;

    LOGOS_ASSERT_FALSE(activityRescanCanPromote(
        *plan, old, candidate, 100));

    candidate = old;

    LOGOS_ASSERT_FALSE(activityRescanCanPromote(
        *plan, old, candidate, 34));
}

LOGOS_TEST(activity_rescan_handles_shorter_reported_chain)
{
    using namespace field;

    const ActivityScanCursor old{
        std::string(64, 'a'),
        {std::string(64, 'b')},
        10, 35, std::string(64, 'c'), 0
    };

    const auto plan = makeActivityRescanPlan(
        old, old.endpoint_id, old.public_accounts, 20);

    LOGOS_ASSERT_TRUE(plan.has_value());
    LOGOS_ASSERT_TRUE(plan->target_block == 20);

    auto candidate = old;
    candidate.last_block = 20;
    candidate.last_hash = std::string(64, 'd');

    LOGOS_ASSERT_TRUE(activityRescanCanPromote(
        *plan, old, candidate, 20));

    LOGOS_ASSERT_FALSE(makeActivityRescanPlan(
        old, old.endpoint_id, old.public_accounts, 9
    ).has_value());

    auto modified = *plan;
    modified.target_block = 10;

    LOGOS_ASSERT_FALSE(validActivityRescanPlan(modified));

    LOGOS_ASSERT_FALSE(activityRescanCanPromote(
        modified, old, candidate, 20));
}

LOGOS_TEST(activity_rescan_snapshot_names_are_restricted)
{
    using namespace field;

    LOGOS_ASSERT_TRUE(
        activitySnapshotNameValid(kActivitySnapshotFile));

    LOGOS_ASSERT_TRUE(activitySnapshotNameValid(
        "activity-rescan-candidate-" +
        std::string(64, 'a') + ".json"));

    LOGOS_ASSERT_TRUE(activitySnapshotNameValid(
        "activity-rescan-archive-" +
        std::string(64, 'b') + ".json"));

    LOGOS_ASSERT_FALSE(activitySnapshotNameValid("../wallet.json"));
    LOGOS_ASSERT_FALSE(activitySnapshotNameValid("/tmp/wallet.json"));
    LOGOS_ASSERT_FALSE(activitySnapshotNameValid("unknown.json"));

    LOGOS_ASSERT_FALSE(activitySnapshotNameValid(
        "activity-rescan-candidate-" +
        std::string(64, 'G') + ".json"));
}

LOGOS_TEST(activity_rescan_preserves_exact_baseline_on_promotion)
{
    using namespace field;
    namespace fs = std::filesystem;

    auto pattern = (
        fs::temp_directory_path() /
        "field-rescan-test-XXXXXX").string();

    char* created = ::mkdtemp(pattern.data());
    LOGOS_ASSERT_TRUE(created != nullptr);

    const auto root = fs::canonical(created);

    struct Cleanup {
        fs::path path;

        ~Cleanup()
        {
            std::error_code ec;
            fs::remove_all(path, ec);
        }
    } cleanup{root};

    const ActivityScope scope{
        (root / "wallet").string(),
        std::string(64, 'a')
    };

    const ActivityScanCursor baseline{
        std::string(64, 'b'),
        {std::string(64, 'c')},
        1, 35, std::string(64, 'd'), 0
    };

    auto replacement = baseline;
    replacement.public_accounts.push_back(
        std::string(64, 'e'));

    const auto plan = makeActivityRescanPlan(
        baseline,
        replacement.endpoint_id,
        replacement.public_accounts,
        100);

    LOGOS_ASSERT_TRUE(plan.has_value());

    const auto old_bytes =
        encodeActivitySnapshot(scope, {}, baseline);

    LOGOS_ASSERT_TRUE(old_bytes.has_value());

    const std::string candidate =
        "activity-rescan-candidate-" +
        std::string(64, 'f') + ".json";

    const std::string archive =
        "activity-rescan-archive-" +
        std::string(64, 'a') + ".json";

    LOGOS_ASSERT_TRUE(writeFileDurablyUnder(
        root, root / kActivitySnapshotFile,
        *old_bytes, false, true));

    replacement.last_block = 34;

    auto candidate_bytes =
        encodeActivitySnapshot(scope, {}, replacement);

    LOGOS_ASSERT_TRUE(candidate_bytes.has_value());

    LOGOS_ASSERT_TRUE(writeFileDurablyUnder(
        root, root / candidate,
        *candidate_bytes, false, true));

    LOGOS_ASSERT_TRUE(promoteActivityRescan(
        root, scope, *plan, *old_bytes,
        candidate, archive, replacement.last_hash,
        100) != ActivitySaveStatus::Saved);

    LOGOS_ASSERT_TRUE(
        loadActivitySnapshot(root, scope).original_bytes ==
        *old_bytes);

    replacement.last_block = 35;

    candidate_bytes =
        encodeActivitySnapshot(scope, {}, replacement);

    LOGOS_ASSERT_TRUE(candidate_bytes.has_value());

    LOGOS_ASSERT_TRUE(writeFileDurablyUnder(
        root, root / candidate,
        *candidate_bytes, false, false));

    LOGOS_ASSERT_TRUE(promoteActivityRescan(
        root, scope, *plan, "wrong baseline",
        candidate, archive, replacement.last_hash,
        100) != ActivitySaveStatus::Saved);

    LOGOS_ASSERT_TRUE(promoteActivityRescan(
        root, scope, *plan, *old_bytes,
        candidate, archive, std::string(64, '9'),
        100) != ActivitySaveStatus::Saved);

    LOGOS_ASSERT_TRUE(promoteActivityRescan(
        root, scope, *plan, *old_bytes,
        candidate, archive, replacement.last_hash,
        100) == ActivitySaveStatus::Saved);

    LOGOS_ASSERT_TRUE(
        loadActivitySnapshot(root, scope).original_bytes ==
        *candidate_bytes);

    LOGOS_ASSERT_TRUE(
        loadActivitySnapshot(root, scope, archive).original_bytes ==
        *old_bytes);
}

LOGOS_TEST(activity_scan_rejects_zero_height_cursor)
{
    using namespace field;

    const ActivityScanCursor cursor{
        std::string(64, 'a'),
        {std::string(64, 'b')},
        0, 35, std::string(64, 'c'), 0
    };

    LOGOS_ASSERT_FALSE(validActivityScanCursor(cursor));

    LOGOS_ASSERT_FALSE(activityScanCursorFromJson(
        activityScanCursorToJson(cursor)).has_value());
}

#include <logos_test.h>

#include "activity_persistence.h"

#include <cstdlib>
#include <fstream>
#include <limits>

namespace {

using namespace field;

const ActivityScope scope{"/wallet/a", "zone-a"};
const std::string hash(64, 'a');

ActivityObservation observation()
{
    return {
        scope,
        hash,
        "endpoint-a",
        ActivityInclusion{
            std::numeric_limits<std::uint64_t>::max(),
            std::string(64, 'b'),
            std::numeric_limits<std::uint64_t>::max()
        },
        ActivityReceipt{
            hash,
            ActivityReceiptOutcome::Applied,
            "340282366920938463463374607431768211455"
        }
    };
}

struct TempDirectory {
    std::filesystem::path path;

    TempDirectory()
    {
        auto pattern = (
            std::filesystem::temp_directory_path() /
            "field-activity-XXXXXX").string();

        const char* created = ::mkdtemp(pattern.data());

        if (!created)
            throw std::runtime_error("mkdtemp failed");

        path = std::filesystem::canonical(created);
    }

    ~TempDirectory()
    {
        std::error_code error;
        std::filesystem::remove_all(path, error);
    }
};

} // namespace

LOGOS_TEST(activity_persistence_exact_roundtrip)
{
    const auto original = observation();
    const auto encoded = encodeActivitySnapshot(scope, {original});

    LOGOS_ASSERT_TRUE(encoded.has_value());

    const auto loaded = decodeActivitySnapshot(scope, *encoded);

    LOGOS_ASSERT_TRUE(loaded.has_value());
    LOGOS_ASSERT_EQ(loaded->size(), std::size_t(1));
    LOGOS_ASSERT_TRUE(loaded->front() == original);
}

LOGOS_TEST(activity_persistence_preserves_missing_receipt)
{
    auto item = observation();
    item.receipt.reset();

    const auto encoded = encodeActivitySnapshot(scope, {item});
    LOGOS_ASSERT_TRUE(encoded.has_value());

    const auto decoded = decodeActivitySnapshot(scope, *encoded);
    LOGOS_ASSERT_TRUE(decoded.has_value());
    LOGOS_ASSERT_FALSE(decoded->front().receipt.has_value());
}

LOGOS_TEST(activity_persistence_rejects_foreign_scope)
{
    const auto encoded = encodeActivitySnapshot(scope, {observation()});

    LOGOS_ASSERT_TRUE(encoded.has_value());
    LOGOS_ASSERT_FALSE(decodeActivitySnapshot(
        {"/wallet/b", scope.zone}, *encoded).has_value());

    LOGOS_ASSERT_FALSE(decodeActivitySnapshot(
        {scope.wallet, "zone-b"}, *encoded).has_value());

    auto foreign = observation();
    foreign.scope.zone = "zone-b";

    LOGOS_ASSERT_FALSE(
        encodeActivitySnapshot(scope, {foreign}).has_value());
}

LOGOS_TEST(activity_persistence_rejects_malformed_schema)
{
    const auto encoded = encodeActivitySnapshot(scope, {observation()});
    LOGOS_ASSERT_TRUE(encoded.has_value());

    auto root = nlohmann::json::parse(*encoded);

    root[1] = 3;
    LOGOS_ASSERT_FALSE(
        decodeActivitySnapshot(scope, root.dump()).has_value());

    root[1] = 2;
    root[3][0][2][0] = 1.5;
    LOGOS_ASSERT_FALSE(
        decodeActivitySnapshot(scope, root.dump()).has_value());

    root = nlohmann::json::parse(*encoded);
    root[3][0][3][2] = 100;
    LOGOS_ASSERT_FALSE(
        decodeActivitySnapshot(scope, root.dump()).has_value());

    LOGOS_ASSERT_FALSE(
        decodeActivitySnapshot(scope, "{broken").has_value());

    LOGOS_ASSERT_FALSE(
        decodeActivitySnapshot(scope,
            std::string(100, '[') + std::string(100, ']'))
            .has_value());
}

LOGOS_TEST(activity_persistence_durable_additive_merge)
{
    TempDirectory dir;
    auto initial = observation();

    LOGOS_ASSERT_TRUE(
        loadActivitySnapshot(dir.path, scope).status ==
        ActivityLoadStatus::Missing);

    LOGOS_ASSERT_TRUE(
        appendActivitySnapshot(dir.path, scope, {initial, initial}) ==
        ActivitySaveStatus::Saved);

    auto conflict = initial;
    conflict.receipt->outcome = ActivityReceiptOutcome::Reverted;
    conflict.receipt->charged_fee = "9007199254740993";

    LOGOS_ASSERT_TRUE(
        appendActivitySnapshot(dir.path, scope, {initial, conflict}) ==
        ActivitySaveStatus::Saved);

    const auto loaded = loadActivitySnapshot(dir.path, scope);

    LOGOS_ASSERT_TRUE(loaded.status == ActivityLoadStatus::Ready);
    LOGOS_ASSERT_EQ(loaded.observations.size(), std::size_t(2));

    const auto projected =
        reconcileActivity(scope, {}, loaded.observations);

    LOGOS_ASSERT_TRUE(projected.has_value());
    LOGOS_ASSERT_TRUE(
        projected->transactions.at(hash).receipt_conflict);
}

LOGOS_TEST(activity_persistence_never_replaces_corrupt_snapshot)
{
    TempDirectory dir;
    const auto path = dir.path / kActivitySnapshotFile;

    LOGOS_ASSERT_TRUE(
        writeFileDurablyUnder(dir.path, path, "broken"));

    LOGOS_ASSERT_TRUE(
        appendActivitySnapshot(dir.path, scope, {observation()}) ==
        ActivitySaveStatus::ExistingSnapshotUnavailable);

    std::ifstream input(path);
    std::string contents;
    input >> contents;

    LOGOS_ASSERT_EQ(contents, std::string("broken"));
}

LOGOS_TEST(activity_persistence_never_replaces_foreign_snapshot)
{
    TempDirectory dir;

    LOGOS_ASSERT_TRUE(
        appendActivitySnapshot(dir.path, scope, {observation()}) ==
        ActivitySaveStatus::Saved);

    const ActivityScope foreign{scope.wallet, "zone-b"};

    LOGOS_ASSERT_TRUE(
        appendActivitySnapshot(dir.path, foreign, {}) ==
        ActivitySaveStatus::ExistingSnapshotUnavailable);

    LOGOS_ASSERT_TRUE(
        loadActivitySnapshot(dir.path, scope).status ==
        ActivityLoadStatus::Ready);
}

LOGOS_TEST(activity_persistence_refuses_symlinks)
{
    TempDirectory dir;

    const auto target = dir.path / "unrelated.json";
    const auto link = dir.path / kActivitySnapshotFile;

    LOGOS_ASSERT_TRUE(
        writeFileDurablyUnder(dir.path, target, "untouched"));

    std::filesystem::create_symlink(target, link);

    LOGOS_ASSERT_TRUE(
        appendActivitySnapshot(dir.path, scope, {observation()}) ==
        ActivitySaveStatus::ExistingSnapshotUnavailable);

    LOGOS_ASSERT_TRUE(std::filesystem::is_symlink(link));

    std::ifstream input(target);
    std::string contents;
    input >> contents;

    LOGOS_ASSERT_EQ(contents, std::string("untouched"));
}

LOGOS_TEST(activity_persistence_enforces_resource_bounds)
{
    const ActivityObservations oversized(
        kActivityMaxObservations + 1, observation());

    LOGOS_ASSERT_FALSE(
        encodeActivitySnapshot(scope, oversized).has_value());

    LOGOS_ASSERT_FALSE(
        decodeActivitySnapshot(scope,
            std::string(kActivityMaxBytes + 1, ' '))
            .has_value());
}

namespace {

ActivityObservation transferObservation()
{
    auto item = observation();

    item.native_transfer = ActivityNativeTransfer{
        std::string(64, '1'),
        std::string(64, '2'),
        std::string(32, 'f'),
        std::string(64, '3')
    };

    return item;
}

} // namespace

LOGOS_TEST(activity_persistence_v2_transfer_roundtrip)
{
    const auto item = transferObservation();
    const auto encoded = encodeActivitySnapshot(scope, {item});

    LOGOS_ASSERT_TRUE(encoded.has_value());

    const auto root = nlohmann::json::parse(*encoded);
    LOGOS_ASSERT_EQ(root[1].get<int>(), 2);

    const auto decoded = decodeActivitySnapshot(scope, *encoded);

    LOGOS_ASSERT_TRUE(decoded.has_value());
    LOGOS_ASSERT_EQ(decoded->size(), std::size_t(1));
    LOGOS_ASSERT_TRUE(decoded->front() == item);
}

LOGOS_TEST(activity_persistence_v1_additive_migration)
{
    TempDirectory dir;

    const auto encoded = encodeActivitySnapshot(
        scope, {observation()});

    LOGOS_ASSERT_TRUE(encoded.has_value());

    auto legacy = nlohmann::json::parse(*encoded);
    legacy[1] = 1;
    legacy[3][0].erase(4);

    LOGOS_ASSERT_TRUE(writeFileDurablyUnder(
        dir.path,
        dir.path / kActivitySnapshotFile,
        legacy.dump()));

    const auto before = loadActivitySnapshot(dir.path, scope);

    LOGOS_ASSERT_TRUE(before.status == ActivityLoadStatus::Ready);
    LOGOS_ASSERT_EQ(before.observations.size(), std::size_t(1));
    LOGOS_ASSERT_FALSE(
        before.observations.front().native_transfer.has_value());

    const auto enriched = transferObservation();

    LOGOS_ASSERT_TRUE(
        appendActivitySnapshot(dir.path, scope, {enriched}) ==
        ActivitySaveStatus::Saved);

    const auto after = loadActivitySnapshot(dir.path, scope);

    LOGOS_ASSERT_TRUE(after.status == ActivityLoadStatus::Ready);
    LOGOS_ASSERT_EQ(after.observations.size(), std::size_t(2));
    LOGOS_ASSERT_TRUE(after.observations.front() == observation());
    LOGOS_ASSERT_TRUE(after.observations.back() == enriched);

    const auto projected =
        reconcileActivity(scope, {}, after.observations);

    LOGOS_ASSERT_TRUE(projected.has_value());
    LOGOS_ASSERT_FALSE(
        projected->transactions.at(hash).native_transfer_conflict);
}

LOGOS_TEST(activity_persistence_preserves_transfer_conflicts)
{
    TempDirectory dir;

    const auto original = transferObservation();
    auto conflicting = original;

    conflicting.native_transfer->amount_le16_hex =
        "01000000000000000000000000000000";

    LOGOS_ASSERT_TRUE(
        appendActivitySnapshot(
            dir.path, scope, {original, conflicting}) ==
        ActivitySaveStatus::Saved);

    const auto loaded = loadActivitySnapshot(dir.path, scope);

    LOGOS_ASSERT_TRUE(loaded.status == ActivityLoadStatus::Ready);
    LOGOS_ASSERT_EQ(loaded.observations.size(), std::size_t(2));

    const auto projected =
        reconcileActivity(scope, {}, loaded.observations);

    LOGOS_ASSERT_TRUE(projected.has_value());
    LOGOS_ASSERT_TRUE(
        projected->transactions.at(hash).native_transfer_conflict);
}

LOGOS_TEST(activity_persistence_rejects_invalid_transfer_metadata)
{
    auto item = transferObservation();
    item.native_transfer->amount_le16_hex = "123";

    LOGOS_ASSERT_FALSE(
        encodeActivitySnapshot(scope, {item}).has_value());

    item = transferObservation();
    item.native_transfer->fee_payer = "invalid";

    LOGOS_ASSERT_FALSE(
        encodeActivitySnapshot(scope, {item}).has_value());

    item = transferObservation();
    item.native_transfer->recipient = "invalid";

    LOGOS_ASSERT_FALSE(
        encodeActivitySnapshot(scope, {item}).has_value());
}

LOGOS_TEST(activity_persistence_transfer_requires_block_evidence)
{
    auto item = transferObservation();
    item.receipt.reset();

    LOGOS_ASSERT_FALSE(
        encodeActivitySnapshot(scope, {item}).has_value());

    item = transferObservation();
    item.inclusion.reset();

    LOGOS_ASSERT_FALSE(
        encodeActivitySnapshot(scope, {item}).has_value());

    item = transferObservation();
    item.native_transfer->fee_payer.reset();

    const auto encoded = encodeActivitySnapshot(scope, {item});

    LOGOS_ASSERT_TRUE(encoded.has_value());

    const auto decoded = decodeActivitySnapshot(scope, *encoded);

    LOGOS_ASSERT_TRUE(decoded.has_value());
    LOGOS_ASSERT_FALSE(
        decoded->front().native_transfer->fee_payer.has_value());
}

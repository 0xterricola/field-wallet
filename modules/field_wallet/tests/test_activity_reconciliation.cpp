#include <logos_test.h>

#include "activity_reconciliation.h"

namespace {

using namespace field;

const ActivityScope scope{"/wallet/a", "zone-a"};
const std::string hash(64, 'a');
const std::string block(64, 'b');

ActivityObservation observation()
{
    return {
        scope,
        hash,
        "endpoint-a",
        ActivityInclusion{42, block, 1},
        ActivityReceipt{
            hash,
            ActivityReceiptOutcome::Applied,
            "340282366920938463463374607431768211455"
        }
    };
}

ActivityLocalRef local()
{
    return {
        scope.wallet,
        1,
        scope.zone,
        hash,
        TransactionRequestStatus::Succeeded,
        false
    };
}

} // namespace

LOGOS_TEST(activity_exact_u128_fee_validation)
{
    LOGOS_ASSERT_TRUE(activityValidU128("0"));
    LOGOS_ASSERT_TRUE(activityValidU128("9007199254740993"));
    LOGOS_ASSERT_TRUE(activityValidU128(
        "340282366920938463463374607431768211455"));

    for (const auto* invalid : {
        "", "00", "-1", "+1", "1.0", "1e9",
        "340282366920938463463374607431768211456"})
        LOGOS_ASSERT_FALSE(activityValidU128(invalid));
}

LOGOS_TEST(activity_deduplicates_exact_hash_and_observation)
{
    auto uppercase = observation();
    uppercase.tx_hash = std::string(64, 'A');
    uppercase.receipt->tx_hash = uppercase.tx_hash;

    const auto result = reconcileActivity(
        scope, {local(), local()},
        {observation(), uppercase});

    LOGOS_ASSERT_TRUE(result.has_value());
    LOGOS_ASSERT_EQ(result->transactions.size(), std::size_t(1));

    const auto& record = result->transactions.at(hash);

    LOGOS_ASSERT_EQ(record.observations.size(), std::size_t(1));
    LOGOS_ASSERT_EQ(record.local_requests.size(), std::size_t(1));
    LOGOS_ASSERT_TRUE(result->unlinked_requests.empty());
    LOGOS_ASSERT_FALSE(record.ambiguous_local_link);

    LOGOS_ASSERT_EQ(
        record.observations.front().receipt->charged_fee,
        std::string("340282366920938463463374607431768211455"));
}

LOGOS_TEST(activity_never_infers_historical_zone)
{
    auto historical = local();
    historical.zone.reset();

    const auto result = reconcileActivity(
        scope, {historical}, {observation()});

    LOGOS_ASSERT_TRUE(result.has_value());
    LOGOS_ASSERT_EQ(result->unlinked_requests.size(), std::size_t(1));
    LOGOS_ASSERT_TRUE(
        result->transactions.at(hash).local_requests.empty());
    LOGOS_ASSERT_FALSE(
        result->unlinked_requests.front().zone.has_value());
}

LOGOS_TEST(activity_isolates_wallets_and_zones)
{
    auto foreign_wallet = observation();
    foreign_wallet.scope.wallet = "/wallet/b";

    auto foreign_zone = observation();
    foreign_zone.scope.zone = "zone-b";

    auto foreign_local = local();
    foreign_local.wallet = "/wallet/b";

    auto other_zone_local = local();
    other_zone_local.zone = "zone-b";

    const auto result = reconcileActivity(
        scope,
        {foreign_local, other_zone_local},
        {foreign_wallet, foreign_zone});

    LOGOS_ASSERT_TRUE(result.has_value());
    LOGOS_ASSERT_TRUE(result->transactions.empty());
    LOGOS_ASSERT_TRUE(result->unlinked_requests.empty());
}

LOGOS_TEST(activity_preserves_quarantined_and_pending_requests)
{
    auto quarantined = local();
    quarantined.quarantined = true;

    auto pending = local();
    pending.request_id = 2;
    pending.status = TransactionRequestStatus::Pending;

    const auto result = reconcileActivity(
        scope, {quarantined, pending}, {observation()});

    LOGOS_ASSERT_TRUE(result.has_value());
    LOGOS_ASSERT_EQ(result->unlinked_requests.size(), std::size_t(2));
    LOGOS_ASSERT_TRUE(result->unlinked_requests.front().quarantined);
    LOGOS_ASSERT_TRUE(
        result->transactions.at(hash).local_requests.empty());
}

LOGOS_TEST(activity_conflicting_observations_are_not_overwritten)
{
    auto conflicting = observation();
    conflicting.inclusion->block_id = 43;
    conflicting.receipt->outcome =
        ActivityReceiptOutcome::Reverted;
    conflicting.receipt->charged_fee = "123";

    const auto result = reconcileActivity(
        scope, {}, {observation(), conflicting});

    LOGOS_ASSERT_TRUE(result.has_value());
    const auto& record = result->transactions.at(hash);

    LOGOS_ASSERT_TRUE(record.inclusion_conflict);
    LOGOS_ASSERT_TRUE(record.receipt_conflict);
    LOGOS_ASSERT_EQ(record.observations.size(), std::size_t(2));
}

LOGOS_TEST(activity_missing_receipt_is_not_zero_fee_or_success)
{
    auto included = observation();
    included.receipt.reset();

    const auto result = reconcileActivity(
        scope, {}, {included});

    LOGOS_ASSERT_TRUE(result.has_value());
    const auto& record = result->transactions.at(hash);

    LOGOS_ASSERT_TRUE(record.observations.front().inclusion.has_value());
    LOGOS_ASSERT_FALSE(record.observations.front().receipt.has_value());
}

LOGOS_TEST(activity_rejects_mismatched_receipt_and_overflow)
{
    auto mismatch = observation();
    mismatch.receipt->tx_hash = std::string(64, 'c');

    auto overflow = observation();
    overflow.receipt->charged_fee =
        "340282366920938463463374607431768211456";

    const auto result = reconcileActivity(
        scope, {local()}, {mismatch, overflow});

    LOGOS_ASSERT_TRUE(result.has_value());
    LOGOS_ASSERT_EQ(result->rejected_observations, std::size_t(2));
    LOGOS_ASSERT_TRUE(result->transactions.empty());
    LOGOS_ASSERT_EQ(result->unlinked_requests.size(), std::size_t(1));
}

LOGOS_TEST(activity_preserves_multiple_local_requests_for_same_hash)
{
    auto second = local();
    second.request_id = 2;

    const auto result = reconcileActivity(
        scope, {local(), second}, {observation()});

    LOGOS_ASSERT_TRUE(result.has_value());
    const auto& record = result->transactions.at(hash);

    LOGOS_ASSERT_TRUE(record.ambiguous_local_link);
    LOGOS_ASSERT_EQ(record.local_requests.size(), std::size_t(2));
}

LOGOS_TEST(activity_conflicting_local_identity_fails_projection)
{
    auto conflicting = local();
    conflicting.quarantined = true;

    LOGOS_ASSERT_FALSE(reconcileActivity(
        scope, {local(), conflicting},
        {observation()}).has_value());
}

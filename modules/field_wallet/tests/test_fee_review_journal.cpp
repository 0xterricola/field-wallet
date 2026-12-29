#include <logos_test.h>

#include <functional>
#include <string>
#include <vector>

#include <nlohmann/json.hpp>

#include "transaction_request_persistence.h"
#include "transaction_request_store.h"

namespace {

using nlohmann::json;

const std::string kWallet = "/disposable/wallet/storage.json";
const std::string kFrom(64, 'a');
const std::string kTo(64, 'b');
const std::string kAmount = "01000000000000000000000000000000";

field::FeeReview publicReview(const char* max_fee = "1200")
{
    const json doc = {
        {"success", true}, {"tx_hash", ""}, {"error", ""}, {"is_dry_run", true},
        {"dry_run", {{"fee_state", {{"height", "1667"}}}, {"cycles", "10"},
                     {"fee_at_head", "900"}, {"reserve_at_head", "1000"},
                     {"wire_bytes", "100"}, {"revert_reason", nullptr},
                     {"headroom_blocks", "0"}, {"headroom_reserve", "0"}}},
        {"fee", {{"kind", "public"}, {"payer", "Payer1111"}, {"gas_limit", "50000"},
                 {"tip", "1"}, {"max_fee", max_fee}}}};
    return *field::parseFeeReview(doc.dump()).review;
}

field::FeeReview privateReview()
{
    const json doc = {
        {"success", true}, {"tx_hash", ""}, {"error", ""}, {"is_dry_run", true},
        {"dry_run", {{"fee_state", {{"height", "1700"}}}, {"cycles", "10"},
                     {"fee_at_head", "0"}, {"reserve_at_head", "0"},
                     {"wire_bytes", "100"}, {"revert_reason", nullptr},
                     {"headroom_blocks", "4"}, {"headroom_reserve", "3000"}}},
        {"fee", {{"kind", "private"}, {"payer", "Payer2222"}, {"reserve", "3000"},
                 {"tip", "2"}, {"refund_to", "Refund333"}}}};
    return *field::parseFeeReview(doc.dump()).review;
}

std::uint64_t walletRequest(field::TransactionRequestStore& store)
{
    return *store.createWalletPublicTransfer(
        kFrom, kTo, kAmount, field::SigningSource::Software, kWallet);
}

} // namespace

LOGOS_TEST(fee_review_attaches_only_to_pending_requests_of_the_open_wallet)
{
    field::TransactionRequestStore store;
    const auto id = walletRequest(store);

    LOGOS_ASSERT_FALSE(store.find(id)->fee_review.has_value());
    LOGOS_ASSERT_FALSE(store.attachFeeReview(id, "", publicReview()));
    LOGOS_ASSERT_FALSE(store.attachFeeReview(id, "/other/wallet/storage.json", publicReview()));
    LOGOS_ASSERT_FALSE(store.attachFeeReview(id + 99, kWallet, publicReview()));

    LOGOS_ASSERT_TRUE(store.attachFeeReview(id, kWallet, publicReview()));
    LOGOS_ASSERT_EQ(field::maxCharge(*store.find(id)->fee_review), std::string("1200"));

    // Re-review replaces while pending.
    LOGOS_ASSERT_TRUE(store.attachFeeReview(id, kWallet, publicReview("1300")));
    LOGOS_ASSERT_EQ(field::maxCharge(*store.find(id)->fee_review), std::string("1300"));

    // Once executing, the review it runs with can no longer be swapped.
    LOGOS_ASSERT_TRUE(store.beginExecution(id));
    LOGOS_ASSERT_FALSE(store.attachFeeReview(id, kWallet, publicReview("1")));
    LOGOS_ASSERT_EQ(field::maxCharge(*store.find(id)->fee_review), std::string("1300"));

    LOGOS_ASSERT_TRUE(field::transferRouteFor(field::TransactionRequestKind::PublicNativeTransfer) ==
                      field::TransferRoute::PublicTransaction);
    LOGOS_ASSERT_TRUE(field::transferRouteFor(field::TransactionRequestKind::PrivateToPublicNativeTransfer) ==
                      field::TransferRoute::PrivacyPreserving);
}

LOGOS_TEST(journal_v5_round_trips_fee_reviews)
{
    field::TransactionRequestStore store;
    const auto reviewed = walletRequest(store);
    const auto unreviewed = walletRequest(store);
    const auto privateOne = walletRequest(store);
    LOGOS_ASSERT_TRUE(store.attachFeeReview(reviewed, kWallet, publicReview()));
    LOGOS_ASSERT_TRUE(store.attachFeeReview(privateOne, kWallet, privateReview()));

    const std::string raw = field::transactionStoreToJsonString(store);
    const json doc = json::parse(raw);
    LOGOS_ASSERT_EQ(doc["version"].get<int>(), 8);

    const auto restored = field::transactionStoreFromJsonString(raw);
    LOGOS_ASSERT_TRUE(restored.has_value());
    const auto a = restored->find(reviewed);
    LOGOS_ASSERT_TRUE(a->fee_review.has_value());
    LOGOS_ASSERT_TRUE(field::checkFreshReview(publicReview(), *a->fee_review) == field::FeeCheck::Match);
    LOGOS_ASSERT_EQ(a->fee_review->report.fee_state_height, std::string("1667"));
    LOGOS_ASSERT_FALSE(restored->find(unreviewed)->fee_review.has_value());
    const auto c = restored->find(privateOne);
    LOGOS_ASSERT_EQ(c->fee_review->fee.refund_to, std::string("Refund333"));
    LOGOS_ASSERT_EQ(field::maxCharge(*c->fee_review), std::string("3000"));
}

LOGOS_TEST(journal_v4_requests_load_without_reviews)
{
    field::TransactionRequestStore store;
    const auto id = walletRequest(store);
    LOGOS_ASSERT_TRUE(store.attachFeeReview(id, kWallet, publicReview()));

    json doc = json::parse(field::transactionStoreToJsonString(store));
    doc["version"] = 4;
    // A v4 writer never wrote reviews; anything there is ignored.
    const auto restored = field::transactionStoreFromJsonString(doc.dump());
    LOGOS_ASSERT_TRUE(restored.has_value());
    LOGOS_ASSERT_FALSE(restored->find(id)->fee_review.has_value());
}

LOGOS_TEST(journal_v5_rejects_missing_or_tampered_reviews)
{
    field::TransactionRequestStore store;
    const auto id = walletRequest(store);
    LOGOS_ASSERT_TRUE(store.attachFeeReview(id, kWallet, publicReview()));
    const json good = json::parse(field::transactionStoreToJsonString(store));

    json missing = good;
    missing["requests"][0].erase("feeReview");
    LOGOS_ASSERT_FALSE(field::transactionStoreFromJsonString(missing.dump()).has_value());

    json lowCap = good;
    lowCap["requests"][0]["feeReview"]["fee"]["max_fee"] = "1";  // below reserve_at_head
    LOGOS_ASSERT_FALSE(field::transactionStoreFromJsonString(lowCap.dump()).has_value());

    json payer = good;
    payer["requests"][0]["feeReview"]["fee"]["payer"] = "";
    LOGOS_ASSERT_FALSE(field::transactionStoreFromJsonString(payer.dump()).has_value());

    json wrongType = good;
    wrongType["requests"][0]["feeReview"] = "reviewed";
    LOGOS_ASSERT_FALSE(field::transactionStoreFromJsonString(wrongType.dump()).has_value());

    json future = good;
    future["version"] = 9;
    LOGOS_ASSERT_FALSE(field::transactionStoreFromJsonString(future.dump()).has_value());
}

namespace {

std::string submitResult(const json& hash, bool success = true, const char* error = "")
{
    return json{{"success", success}, {"tx_hash", hash}, {"error", error},
                {"is_dry_run", false}, {"dry_run", nullptr}, {"fee", nullptr}}.dump();
}

const std::string kHash(64, 'c');

} // namespace

LOGOS_TEST(only_hashed_submitted_or_indeterminate_requests_are_pollable)
{
    field::TransactionRequestStore store;

    const auto pending = walletRequest(store);
    LOGOS_ASSERT_FALSE(field::pollableTxHash(*store.find(pending)).has_value());
    LOGOS_ASSERT_FALSE(store.markIncluded(pending));

    const auto submitted = walletRequest(store);
    LOGOS_ASSERT_TRUE(store.beginExecution(submitted));
    LOGOS_ASSERT_TRUE(store.markSucceeded(submitted, submitResult(kHash)));
    LOGOS_ASSERT_EQ(*field::pollableTxHash(*store.find(submitted)), kHash);
    LOGOS_ASSERT_TRUE(store.markIncluded(submitted));
    LOGOS_ASSERT_TRUE(store.find(submitted)->status == field::TransactionRequestStatus::Included);
    LOGOS_ASSERT_FALSE(store.markIncluded(submitted));  // already final

    const auto ambiguousWithHash = walletRequest(store);
    LOGOS_ASSERT_TRUE(store.beginExecution(ambiguousWithHash));
    LOGOS_ASSERT_TRUE(store.markIndeterminate(ambiguousWithHash, submitResult(kHash, false, "timeout")));
    LOGOS_ASSERT_TRUE(store.markIncluded(ambiguousWithHash));

    const auto ambiguousNoHash = walletRequest(store);
    LOGOS_ASSERT_TRUE(store.beginExecution(ambiguousNoHash));
    LOGOS_ASSERT_TRUE(store.markIndeterminate(ambiguousNoHash, ""));
    LOGOS_ASSERT_FALSE(store.markIncluded(ambiguousNoHash));
    LOGOS_ASSERT_TRUE(store.find(ambiguousNoHash)->status == field::TransactionRequestStatus::Indeterminate);

    for (const json& badHash : {json("abc"), json(std::string(64, 'z')), json(nullptr),
                                json(std::string(65, 'c'))}) {
        const auto id = walletRequest(store);
        LOGOS_ASSERT_TRUE(store.beginExecution(id));
        LOGOS_ASSERT_TRUE(store.markIndeterminate(id, submitResult(badHash)));
        LOGOS_ASSERT_FALSE(field::pollableTxHash(*store.find(id)).has_value());
        LOGOS_ASSERT_FALSE(store.markIncluded(id));
    }

    // A definite failure is never revived by a poll.
    const auto failed = walletRequest(store);
    LOGOS_ASSERT_TRUE(store.beginExecution(failed));
    LOGOS_ASSERT_TRUE(store.markExecutionFailed(failed, submitResult(kHash, false, "rejected")));
    LOGOS_ASSERT_FALSE(store.markIncluded(failed));
}

LOGOS_TEST(included_status_persists_only_in_journal_v5)
{
    field::TransactionRequestStore store;
    const auto id = walletRequest(store);
    LOGOS_ASSERT_TRUE(store.beginExecution(id));
    LOGOS_ASSERT_TRUE(store.markSucceeded(id, submitResult(kHash)));
    LOGOS_ASSERT_TRUE(store.markIncluded(id));

    json doc = json::parse(field::transactionStoreToJsonString(store));
    LOGOS_ASSERT_EQ(doc["requests"][0]["status"].get<std::string>(), std::string("included"));
    const auto restored = field::transactionStoreFromJsonString(doc.dump());
    LOGOS_ASSERT_TRUE(restored.has_value());
    LOGOS_ASSERT_TRUE(restored->find(id)->status == field::TransactionRequestStatus::Included);

    doc["version"] = 4;
    LOGOS_ASSERT_FALSE(field::transactionStoreFromJsonString(doc.dump()).has_value());
}

namespace {
field::UserMaximumReview approvedMaximum(const char* max_fee = "20001")
{
    return field::UserMaximumReview{"Payer1111", max_fee, "1667"};
}
} // namespace

LOGOS_TEST(user_maximum_attaches_only_to_pending_public_sends_of_the_open_wallet)
{
    field::TransactionRequestStore store;
    const auto id = walletRequest(store);
    LOGOS_ASSERT_FALSE(store.attachUserMaximumReview(id, "", approvedMaximum()));
    LOGOS_ASSERT_FALSE(store.attachUserMaximumReview(id, "/other/storage.json", approvedMaximum()));
    LOGOS_ASSERT_FALSE(store.attachUserMaximumReview(id, kWallet, approvedMaximum("0")));
    LOGOS_ASSERT_TRUE(store.attachUserMaximumReview(id, kWallet, approvedMaximum()));
    LOGOS_ASSERT_TRUE(store.attachUserMaximumReview(id, kWallet, approvedMaximum("30000")));
    LOGOS_ASSERT_EQ(store.find(id)->user_maximum_review->max_fee, std::string("30000"));

    // Once executing, the approved maximum can no longer be swapped.
    LOGOS_ASSERT_TRUE(store.beginExecution(id));
    LOGOS_ASSERT_FALSE(store.attachUserMaximumReview(id, kWallet, approvedMaximum("1")));
    LOGOS_ASSERT_EQ(store.find(id)->user_maximum_review->max_fee, std::string("30000"));
}

LOGOS_TEST(journal_v6_round_trips_and_rejects_tampered_user_maximums)
{
    field::TransactionRequestStore store;
    const auto id = walletRequest(store);
    const auto unreviewed = walletRequest(store);
    LOGOS_ASSERT_TRUE(store.attachUserMaximumReview(id, kWallet, approvedMaximum("8390525")));

    const std::string raw = field::transactionStoreToJsonString(store);
    const json good = json::parse(raw);
    LOGOS_ASSERT_EQ(good["version"].get<int>(), 8);
    const auto restored = field::transactionStoreFromJsonString(raw);
    LOGOS_ASSERT_TRUE(restored.has_value());
    LOGOS_ASSERT_EQ(restored->find(id)->user_maximum_review->max_fee, std::string("8390525"));
    LOGOS_ASSERT_FALSE(restored->find(unreviewed)->user_maximum_review.has_value());

    const auto index = good["requests"][0]["id"].get<std::uint64_t>() == id ? 0 : 1;
    for (const auto& tamper : std::vector<std::function<void(json&)>>{
             [](json& r) { r["userMaximumReview"]["max_fee"] = "0"; },
             [](json& r) { r["userMaximumReview"]["max_fee"] = "01"; },
             [](json& r) { r["userMaximumReview"]["extra"] = "1"; },
             [](json& r) { r["userMaximumReview"].erase("fee_state_height"); },
             [](json& r) { r.erase("userMaximumReview"); },
             [](json& r) { r["kind"] = "public_to_owned_private_native_transfer"; }}) {
        json bad = good;
        tamper(bad["requests"][index]);
        LOGOS_ASSERT_FALSE(field::transactionStoreFromJsonString(bad.dump()).has_value());
    }

    // A v5 journal (no user maximums) still loads, without one.
    json v5 = good;
    v5["version"] = 5;
    for (auto& r : v5["requests"])
        r.erase("userMaximumReview");
    const auto older = field::transactionStoreFromJsonString(v5.dump());
    LOGOS_ASSERT_TRUE(older.has_value());
    LOGOS_ASSERT_FALSE(older->find(id)->user_maximum_review.has_value());
}

LOGOS_TEST(initial_fee_check_phase_is_durable_but_confers_no_recovery)
{
    field::TransactionRequestStore store;
    const auto id = walletRequest(store);
    LOGOS_ASSERT_TRUE(store.beginExecution(id));
    LOGOS_ASSERT_TRUE(store.markIndeterminate(id, "generic FFI error 99", true));
    auto raw = json::parse(field::transactionStoreToJsonString(store));
    auto loaded = field::transactionStoreFromJsonString(raw.dump());
    LOGOS_ASSERT_TRUE(loaded.has_value());
    LOGOS_ASSERT_TRUE(loaded->find(id)->initial_fee_check_unverified);
    LOGOS_ASSERT_TRUE(loaded->find(id)->status == field::TransactionRequestStatus::Indeterminate);
    LOGOS_ASSERT_FALSE(loaded->cancelWalletPending(id));
    LOGOS_ASSERT_FALSE(loaded->beginExecution(id));
    LOGOS_ASSERT_FALSE(field::pollableTxHash(*loaded->find(id)).has_value());
    raw["requests"][0].erase("initialFeeCheckUnverified");
    loaded = field::transactionStoreFromJsonString(raw.dump());
    LOGOS_ASSERT_TRUE(loaded.has_value());
    LOGOS_ASSERT_FALSE(loaded->find(id)->initial_fee_check_unverified);
    raw["requests"][0]["initialFeeCheckUnverified"] = "true";
    LOGOS_ASSERT_FALSE(field::transactionStoreFromJsonString(raw.dump()).has_value());
    const auto hashed = walletRequest(store);
    const auto hash = std::string(64, 'c');
    LOGOS_ASSERT_TRUE(store.beginExecution(hashed));
    LOGOS_ASSERT_TRUE(store.markIndeterminate(hashed, json{{"tx_hash", hash}}.dump(), true));
    LOGOS_ASSERT_FALSE(store.find(hashed)->initial_fee_check_unverified);
    LOGOS_ASSERT_TRUE(field::pollableTxHash(*store.find(hashed)).has_value());
}

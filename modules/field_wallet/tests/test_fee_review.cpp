#include <logos_test.h>

#include <string>

#include <nlohmann/json.hpp>

#include "fee_review.h"

namespace {

using nlohmann::json;

json report()
{
    return {{"fee_state", {{"height", "1667"}, {"base_fee_exec", "10"}}},
            {"cycles", "123456"}, {"fee_at_head", "900"}, {"reserve_at_head", "1000"},
            {"wire_bytes", "512"}, {"revert_reason", nullptr}, {"headroom_blocks", "4"},
            {"exec_ceiling", "20"}, {"stor_ceiling", "20"}, {"headroom_reserve", "0"},
            {"claims", "0"}, {"swept", "0"}};
}

json publicFee()
{
    return {{"kind", "public"}, {"payer", "Payer1111"}, {"gas_limit", "200000"},
            {"tip", "5"}, {"max_fee", "1200"}};
}

json privateFee()
{
    return {{"kind", "private"}, {"payer", "Payer2222"}, {"reserve", "3000"},
            {"tip", "7"}, {"refund_to", nullptr}};
}

json privateReport()
{
    json r = report();
    r["fee_at_head"] = "0";
    r["reserve_at_head"] = "0";
    r["headroom_reserve"] = "3000";
    return r;
}

json dryRunDoc(const json& fee, const json& rep)
{
    return {{"success", true}, {"tx_hash", ""}, {"error", ""},
            {"is_dry_run", true}, {"dry_run", rep}, {"fee", fee}};
}

std::string dryRun(const json& fee, const json& rep = report())
{
    return dryRunDoc(fee, rep).dump();
}

field::FeeReviewError errorOf(const json& doc)
{
    return field::parseFeeReview(doc.dump()).error;
}

field::FeeReview reviewOf(const json& fee, const json& rep)
{
    return *field::parseFeeReview(dryRun(fee, rep)).review;
}

} // namespace

LOGOS_TEST(fee_review_parses_public_and_private_dry_runs)
{
    const auto pub = field::parseFeeReview(dryRun(publicFee()));
    LOGOS_ASSERT_TRUE(pub.error == field::FeeReviewError::None);
    LOGOS_ASSERT_EQ(field::maxCharge(*pub.review), std::string("1200"));
    LOGOS_ASSERT_EQ(pub.review->report.fee_state_height, std::string("1667"));

    const auto priv = field::parseFeeReview(dryRun(privateFee(), privateReport()));
    LOGOS_ASSERT_TRUE(priv.error == field::FeeReviewError::None);
    LOGOS_ASSERT_TRUE(priv.review->fee.kind == field::FeeKind::Private);
    LOGOS_ASSERT_EQ(field::maxCharge(*priv.review), std::string("3000"));
    LOGOS_ASSERT_TRUE(priv.review->fee.refund_to.empty());
}

LOGOS_TEST(fee_review_refuses_sent_failed_or_non_dry_run_results)
{
    json doc = dryRunDoc(publicFee(), report());
    doc["tx_hash"] = "abcd";
    LOGOS_ASSERT_TRUE(errorOf(doc) == field::FeeReviewError::CarriesTransactionHash);

    doc = dryRunDoc(publicFee(), report());
    doc["is_dry_run"] = false;
    LOGOS_ASSERT_TRUE(errorOf(doc) == field::FeeReviewError::NotDryRun);
    doc["is_dry_run"] = "true";
    LOGOS_ASSERT_TRUE(errorOf(doc) == field::FeeReviewError::NotDryRun);

    // success=false with an empty error must not pass as a review.
    doc = dryRunDoc(publicFee(), report());
    doc["success"] = false;
    LOGOS_ASSERT_TRUE(errorOf(doc) == field::FeeReviewError::DryRunFailed);
    doc = dryRunDoc(publicFee(), report());
    doc["error"] = "insufficient balance";
    LOGOS_ASSERT_TRUE(errorOf(doc) == field::FeeReviewError::DryRunFailed);

    for (const char* key : {"success", "error", "tx_hash"}) {
        doc = dryRunDoc(publicFee(), report());
        doc.erase(key);
        LOGOS_ASSERT_TRUE(errorOf(doc) == field::FeeReviewError::InvalidPayload);
    }
    LOGOS_ASSERT_TRUE(field::parseFeeReview("[]").error == field::FeeReviewError::InvalidPayload);
    LOGOS_ASSERT_TRUE(field::parseFeeReview("{").error == field::FeeReviewError::InvalidPayload);
}

LOGOS_TEST(fee_review_rejects_malformed_fees)
{
    const auto bad = [](const char* key, const json& value) {
        json fee = publicFee();
        fee[key] = value;
        return errorOf(dryRunDoc(fee, report()));
    };
    LOGOS_ASSERT_TRUE(bad("max_fee", "-1") == field::FeeReviewError::InvalidFee);
    LOGOS_ASSERT_TRUE(bad("max_fee", 1200) == field::FeeReviewError::InvalidFee);
    LOGOS_ASSERT_TRUE(bad("max_fee", "01200") == field::FeeReviewError::InvalidFee);
    LOGOS_ASSERT_TRUE(bad("max_fee", "340282366920938463463374607431768211456") ==
                      field::FeeReviewError::InvalidFee);
    LOGOS_ASSERT_TRUE(bad("gas_limit", "18446744073709551616") == field::FeeReviewError::InvalidFee);
    LOGOS_ASSERT_TRUE(bad("tip", "1e3") == field::FeeReviewError::InvalidFee);
    LOGOS_ASSERT_TRUE(bad("payer", "") == field::FeeReviewError::InvalidFee);
    LOGOS_ASSERT_TRUE(bad("payer", "has space") == field::FeeReviewError::InvalidFee);
    LOGOS_ASSERT_TRUE(bad("kind", "sponsored") == field::FeeReviewError::InvalidFee);
    LOGOS_ASSERT_TRUE(bad("kind", nullptr) == field::FeeReviewError::InvalidFee);

    json noCap = publicFee();
    noCap.erase("max_fee");
    LOGOS_ASSERT_TRUE(errorOf(dryRunDoc(noCap, report())) == field::FeeReviewError::InvalidFee);
    json privBad = privateFee();
    privBad["refund_to"] = 5;
    LOGOS_ASSERT_TRUE(errorOf(dryRunDoc(privBad, privateReport())) == field::FeeReviewError::InvalidFee);
    LOGOS_ASSERT_TRUE(errorOf(dryRunDoc(nullptr, report())) == field::FeeReviewError::MissingFee);
}

LOGOS_TEST(fee_review_rejects_reverts_bad_reports_and_low_caps)
{
    json rep = report();
    rep["revert_reason"] = "program reverted";
    LOGOS_ASSERT_TRUE(errorOf(dryRunDoc(publicFee(), rep)) == field::FeeReviewError::WouldRevert);
    // A generic revert never names a specific cause.
    LOGOS_ASSERT_EQ(field::parseFeeReview(dryRunDoc(publicFee(), rep).dump()).detail_code, std::string());
    for (const char* generic : {"not admitted", "account is declared public",
                                "A delivery named X, which is neither a declared public actor nor private"}) {
        rep["revert_reason"] = generic;
        LOGOS_ASSERT_EQ(field::parseFeeReview(dryRunDoc(publicFee(), rep).dump()).detail_code, std::string());
    }
    // Upstream UnadmittedPublicActor text, as the wallet formats it.
    rep["revert_reason"] = "Execution failed: A delivery named Actor { account_id: 7VDm, program_account_id: 4uQe }, "
                           "whose account is declared public but not admitted";
    const auto unadmitted = field::parseFeeReview(dryRunDoc(publicFee(), rep).dump());
    LOGOS_ASSERT_TRUE(unadmitted.error == field::FeeReviewError::WouldRevert);
    LOGOS_ASSERT_EQ(unadmitted.detail_code, std::string("fee_review_public_actor_not_admitted"));

    rep = report();
    rep.erase("revert_reason");
    LOGOS_ASSERT_TRUE(errorOf(dryRunDoc(publicFee(), rep)) == field::FeeReviewError::MissingReport);
    rep = report();
    rep["cycles"] = 5;
    LOGOS_ASSERT_TRUE(errorOf(dryRunDoc(publicFee(), rep)) == field::FeeReviewError::MissingReport);
    LOGOS_ASSERT_TRUE(errorOf(dryRunDoc(publicFee(), nullptr)) == field::FeeReviewError::MissingReport);

    // The sequencer rejects a public cap below reserve_at_head.
    rep = report();
    rep["reserve_at_head"] = "1201";
    LOGOS_ASSERT_TRUE(errorOf(dryRunDoc(publicFee(), rep)) == field::FeeReviewError::CapBelowReserve);
    rep["reserve_at_head"] = "1200";
    LOGOS_ASSERT_TRUE(errorOf(dryRunDoc(publicFee(), rep)) == field::FeeReviewError::None);
}

LOGOS_TEST(pinned_fee_params_follow_route_and_upstream_keys)
{
    const auto pubTx = json::parse(field::pinnedFeeParamsJson(
        reviewOf(publicFee(), report()), field::TransferRoute::PublicTransaction));
    LOGOS_ASSERT_EQ(pubTx["max_fee"].get<std::string>(), std::string("1200"));
    LOGOS_ASSERT_EQ(pubTx["gas_limit"].get<std::string>(), std::string("200000"));
    LOGOS_ASSERT_EQ(pubTx["tip"].get<std::string>(), std::string("5"));
    // A public transaction pays from its signer: no payer selection keys.
    LOGOS_ASSERT_FALSE(pubTx.contains("payer"));
    LOGOS_ASSERT_FALSE(pubTx.contains("payer_is_public"));
    LOGOS_ASSERT_FALSE(pubTx.contains("allow_revert"));

    auto proofReview = reviewOf(publicFee(), report());
    proofReview.fee.gas_limit =
        std::to_string(200000ULL + field::kPrivateVerifyGas);

    const auto ppPublicFee = json::parse(field::pinnedFeeParamsJson(
        proofReview, field::TransferRoute::PrivacyPreserving));
    LOGOS_ASSERT_EQ(ppPublicFee["gas_limit"].get<std::string>(), std::string("200000"));
    LOGOS_ASSERT_EQ(ppPublicFee["max_fee"].get<std::string>(), std::string("1200"));
    LOGOS_ASSERT_EQ(ppPublicFee["tip"].get<std::string>(), std::string("5"));
    LOGOS_ASSERT_EQ(ppPublicFee["payer"].get<std::string>(), std::string("Payer1111"));
    LOGOS_ASSERT_TRUE(ppPublicFee["payer_is_public"].get<bool>());

    json fee = privateFee();
    fee["refund_to"] = "Refund333";
    const auto ppPrivate = json::parse(field::pinnedFeeParamsJson(
        reviewOf(fee, privateReport()), field::TransferRoute::PrivacyPreserving));
    LOGOS_ASSERT_EQ(ppPrivate["headroom_blocks"].get<std::string>(), std::string("4"));
    LOGOS_ASSERT_EQ(ppPrivate["refund_to"].get<std::string>(), std::string("Refund333"));
    LOGOS_ASSERT_FALSE(ppPrivate["payer_is_public"].get<bool>());
    LOGOS_ASSERT_FALSE(ppPrivate.contains("max_fee"));

    // Every key must be one upstream's jsonToFeeParams accepts.
    for (const auto& params : {pubTx, ppPublicFee, ppPrivate}) {
        for (const auto& [key, value] : params.items()) {
            (void)value;
            LOGOS_ASSERT_TRUE(key == "gas_limit" || key == "max_fee" || key == "tip" ||
                              key == "headroom_blocks" || key == "payer" || key == "refund_to" ||
                              key == "payer_is_public");
        }
    }
}

LOGOS_TEST(submitted_fee_rejects_changed_payer_terms_and_exceeded_limits)
{
    const auto review = reviewOf(publicFee(), report());
    const auto check = [&](const char* key, const json& value) {
        json fee = publicFee();
        fee[key] = value;
        return field::checkSubmittedFee(review, fee);
    };
    LOGOS_ASSERT_TRUE(field::checkSubmittedFee(review, publicFee()) == field::FeeCheck::Match);
    LOGOS_ASSERT_TRUE(check("max_fee", "1100") == field::FeeCheck::Match);
    LOGOS_ASSERT_TRUE(check("max_fee", "1201") == field::FeeCheck::ChargeExceedsReview);
    LOGOS_ASSERT_TRUE(check("max_fee", "10000") == field::FeeCheck::ChargeExceedsReview);
    LOGOS_ASSERT_TRUE(check("payer", "Attacker9") == field::FeeCheck::PayerChanged);
    LOGOS_ASSERT_TRUE(check("tip", "6") == field::FeeCheck::TipChanged);
    LOGOS_ASSERT_TRUE(check("gas_limit", "200001") == field::FeeCheck::GasLimitChanged);
    LOGOS_ASSERT_TRUE(check("max_fee", "-5") == field::FeeCheck::MissingFee);
    LOGOS_ASSERT_TRUE(field::checkSubmittedFee(review, privateFee()) == field::FeeCheck::KindChanged);
    LOGOS_ASSERT_TRUE(field::checkSubmittedFee(review, nullptr) == field::FeeCheck::MissingFee);

    const auto priv = reviewOf(privateFee(), privateReport());
    json refund = privateFee();
    refund["refund_to"] = "Elsewhere";
    LOGOS_ASSERT_TRUE(field::checkSubmittedFee(priv, refund) == field::FeeCheck::RefundChanged);
    json reserve = privateFee();
    reserve["reserve"] = "3001";
    LOGOS_ASSERT_TRUE(field::checkSubmittedFee(priv, reserve) == field::FeeCheck::ChargeExceedsReview);
}

LOGOS_TEST(stale_or_changed_reviews_are_refused)
{
    const auto stored = reviewOf(publicFee(), report());

    json raised = publicFee();
    raised["max_fee"] = "1500";
    json raisedReport = report();
    raisedReport["reserve_at_head"] = "1400";
    LOGOS_ASSERT_TRUE(field::checkFreshReview(stored, reviewOf(raised, raisedReport)) ==
                      field::FeeCheck::ChargeExceedsReview);
    json payer = publicFee();
    payer["payer"] = "Other";
    LOGOS_ASSERT_TRUE(field::checkFreshReview(stored, reviewOf(payer, report())) ==
                      field::FeeCheck::PayerChanged);
    LOGOS_ASSERT_TRUE(field::checkFreshReview(stored, stored) == field::FeeCheck::Match);
}

LOGOS_TEST(fee_review_round_trips_through_journal_json)
{
    for (const auto& review : {reviewOf(publicFee(), report()),
                               reviewOf(privateFee(), privateReport())}) {
        const auto restored = field::feeReviewFromJson(field::feeReviewToJson(review));
        LOGOS_ASSERT_TRUE(restored.has_value());
        LOGOS_ASSERT_TRUE(field::checkFreshReview(review, *restored) == field::FeeCheck::Match);
        LOGOS_ASSERT_EQ(restored->report.fee_state_height, review.report.fee_state_height);
        LOGOS_ASSERT_EQ(field::maxCharge(*restored), field::maxCharge(review));
    }

    json tampered = field::feeReviewToJson(reviewOf(publicFee(), report()));
    tampered["report"]["reserve_at_head"] = "999999";
    LOGOS_ASSERT_FALSE(field::feeReviewFromJson(tampered).has_value());
    tampered = field::feeReviewToJson(reviewOf(publicFee(), report()));
    tampered["fee"]["max_fee"] = "lots";
    LOGOS_ASSERT_FALSE(field::feeReviewFromJson(tampered).has_value());
    tampered = field::feeReviewToJson(reviewOf(publicFee(), report()));
    tampered["report"].erase("fee_state_height");
    LOGOS_ASSERT_FALSE(field::feeReviewFromJson(tampered).has_value());
    LOGOS_ASSERT_FALSE(field::feeReviewFromJson(json::array()).has_value());
}

LOGOS_TEST(execution_outcomes_fail_toward_indeterminate)
{
    using field::ExecutionOutcome;
    const auto submit = [](const json& success, const json& hash, const json& error, const json& dry) {
        return json{{"success", success}, {"tx_hash", hash}, {"error", error},
                    {"is_dry_run", dry}, {"dry_run", nullptr}, {"fee", publicFee()}}.dump();
    };
    const auto outcome = [](bool transport, const std::string& payload) {
        return field::classifyExecutionOutcome(transport, payload).outcome;
    };

    const std::string hash = std::string(32, 'a') + std::string(32, 'B');
    const auto accepted = field::classifyExecutionOutcome(true, submit(true, hash, "", false));
    LOGOS_ASSERT_TRUE(accepted.outcome == ExecutionOutcome::Accepted);
    LOGOS_ASSERT_EQ(accepted.tx_hash, hash);

    // Only failures lez_core raises locally, before signing or sending,
    // count as not sent.
    for (const char* code : {"10", "11", "25", "26"})
        LOGOS_ASSERT_TRUE(outcome(true, submit(false, "", std::string("transfer_public: wallet FFI error ") + code,
                                              false)) == ExecutionOutcome::Rejected);
    // Network, storage, internal, unrecognised and unverified sequencer-side
    // errors (insufficient funds 12, payer cannot fund 21) may follow a send.
    for (const char* error : {"transfer_public: wallet FFI error 8", "transfer_public: wallet FFI error 99",
                              "transfer_public: wallet FFI error 12", "transfer_public: wallet FFI error 21",
                              "transfer_public: wallet FFI error 24", "rejected", "wallet FFI error 12x"}) {
        const auto maybeSent = field::classifyExecutionOutcome(true, submit(false, "", error, false));
        LOGOS_ASSERT_TRUE(maybeSent.outcome == ExecutionOutcome::Indeterminate);
        LOGOS_ASSERT_EQ(maybeSent.reason, std::string("submit_error_may_have_sent"));
    }
    LOGOS_ASSERT_TRUE(outcome(true, submit(false, "", "", true)) == ExecutionOutcome::Rejected);

    // Ambiguous: never treated as failed, never retried.
    LOGOS_ASSERT_TRUE(outcome(false, submit(true, hash, "", false)) == ExecutionOutcome::Indeterminate);
    LOGOS_ASSERT_TRUE(outcome(true, "") == ExecutionOutcome::Indeterminate);
    LOGOS_ASSERT_TRUE(outcome(true, "{oops") == ExecutionOutcome::Indeterminate);
    LOGOS_ASSERT_TRUE(outcome(true, submit(true, "", "", false)) == ExecutionOutcome::Indeterminate);
    LOGOS_ASSERT_TRUE(outcome(true, submit(false, hash, "timeout", false)) == ExecutionOutcome::Indeterminate);
    LOGOS_ASSERT_TRUE(outcome(true, submit(true, hash, "late error", false)) == ExecutionOutcome::Indeterminate);
    LOGOS_ASSERT_TRUE(outcome(true, submit(false, "", "", false)) == ExecutionOutcome::Indeterminate);
    LOGOS_ASSERT_TRUE(outcome(true, submit("true", hash, "", false)) == ExecutionOutcome::Indeterminate);
    LOGOS_ASSERT_TRUE(outcome(true, submit(true, nullptr, "", false)) == ExecutionOutcome::Indeterminate);
    // A missing or malformed flag is never an ordinary success or rejection.
    for (const json& flag : {json("yes"), json("false"), json(0), json(nullptr), json::array()}) {
        const auto malformed = field::classifyExecutionOutcome(true, submit(true, hash, "", flag));
        LOGOS_ASSERT_TRUE(malformed.outcome == ExecutionOutcome::Indeterminate);
        LOGOS_ASSERT_EQ(malformed.tx_hash, hash);
        LOGOS_ASSERT_TRUE(outcome(true, submit(false, "", "transfer_public: wallet FFI error 10", flag))
                          == ExecutionOutcome::Indeterminate);
    }
    auto missing = json::parse(submit(true, hash, "", false));
    missing.erase("is_dry_run");
    LOGOS_ASSERT_TRUE(outcome(true, missing.dump()) == ExecutionOutcome::Indeterminate);
    missing = json::parse(submit(false, "", "transfer_public: wallet FFI error 10", false));
    missing.erase("is_dry_run");
    LOGOS_ASSERT_TRUE(outcome(true, missing.dump()) == ExecutionOutcome::Indeterminate);

    // Reject short, long, prefixed and non-hex identifiers, without losing
    // the indeterminate outcome or allowing a malformed hash to be polled.
    for (const auto& bad : {std::string("ab12"), std::string(63, 'a'),
                           std::string(65, 'a'), "0x" + hash, std::string(64, 'g'),
                           std::string(63, 'a') + " "}) {
        for (const bool dry : {false, true}) {
            const auto malformed = field::classifyExecutionOutcome(true, submit(true, bad, "", dry));
            LOGOS_ASSERT_TRUE(malformed.outcome == ExecutionOutcome::Indeterminate);
            LOGOS_ASSERT_TRUE(malformed.tx_hash.empty());
        }
    }
    const auto dryHash = field::classifyExecutionOutcome(true, submit(true, hash, "", true));
    LOGOS_ASSERT_TRUE(dryHash.outcome == ExecutionOutcome::Indeterminate);
    LOGOS_ASSERT_EQ(dryHash.tx_hash, hash);
}

LOGOS_TEST(fee_review_maps_upstream_failure_shape_to_specific_codes)
{
    // lez_core transferResultToJson(nullptr, error): the real failure shape.
    const auto failure = [](const std::string& error) {
        return json{{"success", false}, {"tx_hash", ""}, {"error", error},
                    {"is_dry_run", false}, {"dry_run", nullptr}, {"fee", nullptr}}.dump();
    };

    const auto insufficient = field::parseFeeReview(failure("transfer_public: wallet FFI error 12"));
    LOGOS_ASSERT_TRUE(insufficient.error == field::FeeReviewError::DryRunFailed);
    LOGOS_ASSERT_EQ(insufficient.detail_code, std::string("fee_review_insufficient_funds"));
    LOGOS_ASSERT_FALSE(insufficient.review.has_value());

    LOGOS_ASSERT_EQ(field::parseFeeReview(failure("transfer_deshielded: wallet FFI error 21")).detail_code,
                    std::string("fee_review_payer_cannot_fund"));
    LOGOS_ASSERT_EQ(field::parseFeeReview(failure("transfer_public: wallet FFI error 26")).detail_code,
                    std::string("fee_review_would_revert"));
    LOGOS_ASSERT_EQ(field::parseFeeReview(failure("transfer_public: wallet FFI error 8")).detail_code,
                    std::string("fee_review_network_error"));
    LOGOS_ASSERT_EQ(field::parseFeeReview(failure("transfer_public: wallet FFI error 99")).detail_code,
                    std::string("fee_review_dry_run_failed"));
    LOGOS_ASSERT_EQ(field::parseFeeReview(failure("transfer_public: invalid account id hex")).detail_code,
                    std::string("fee_review_dry_run_failed"));
    LOGOS_ASSERT_EQ(field::parseFeeReview(failure("wallet FFI error 12345")).detail_code,
                    std::string("fee_review_dry_run_failed"));
    LOGOS_ASSERT_EQ(field::parseFeeReview(failure("wallet FFI error 1x")).detail_code,
                    std::string("fee_review_dry_run_failed"));

    // A failure that carries a hash is still treated as possibly sent.
    auto hashed = json::parse(failure("transfer_public: wallet FFI error 12"));
    hashed["tx_hash"] = std::string(64, 'a');
    LOGOS_ASSERT_TRUE(field::parseFeeReview(hashed.dump()).error ==
                      field::FeeReviewError::CarriesTransactionHash);

    LOGOS_ASSERT_FALSE(field::lezFfiErrorNumber("no number").has_value());
    LOGOS_ASSERT_EQ(*field::lezFfiErrorNumber("x: wallet FFI error 25"), 25);
}

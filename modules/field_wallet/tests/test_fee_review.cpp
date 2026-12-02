#include <logos_test.h>

#include <string>

#include <nlohmann/json.hpp>

#include "fee_review.h"

namespace {

nlohmann::json report()
{
    return {
        {"fee_state", {{"height", "1667"}, {"base_fee_exec", "10"}}},
        {"cycles", "123456"},
        {"fee_at_head", "900"},
        {"reserve_at_head", "0"},
        {"wire_bytes", "512"},
        {"revert_reason", nullptr},
        {"headroom_blocks", "4"},
        {"exec_ceiling", "20"},
        {"stor_ceiling", "20"},
        {"headroom_reserve", "0"},
        {"claims", "0"},
        {"swept", "0"},
    };
}

nlohmann::json publicFee()
{
    return {{"kind", "public"}, {"payer", "Payer1111"}, {"gas_limit", "200000"},
            {"tip", "5"}, {"max_fee", "1200"}};
}

nlohmann::json privateFee()
{
    return {{"kind", "private"}, {"payer", "Payer2222"}, {"reserve", "3000"},
            {"tip", "7"}, {"refund_to", nullptr}};
}

std::string dryRun(const nlohmann::json& fee, const nlohmann::json& rep = report())
{
    return nlohmann::json{{"success", true}, {"tx_hash", ""}, {"error", ""},
                          {"is_dry_run", true}, {"dry_run", rep}, {"fee", fee}}
        .dump();
}

} // namespace

LOGOS_TEST(fee_review_parses_public_dry_run)
{
    const auto result = field::parseFeeReview(dryRun(publicFee()));
    LOGOS_ASSERT_TRUE(result.error == field::FeeReviewError::None);
    LOGOS_ASSERT_TRUE(result.review.has_value());
    const auto& review = *result.review;
    LOGOS_ASSERT_TRUE(review.fee.kind == field::FeeKind::Public);
    LOGOS_ASSERT_EQ(review.fee.gas_limit, std::string("200000"));
    LOGOS_ASSERT_EQ(field::maxCharge(review), std::string("1200"));
    LOGOS_ASSERT_EQ(review.report.fee_at_head, std::string("900"));
    LOGOS_ASSERT_EQ(review.report.fee_state_height, std::string("1667"));
    LOGOS_ASSERT_FALSE(review.report.revert_reason.has_value());
}

LOGOS_TEST(fee_review_parses_private_dry_run)
{
    const auto result = field::parseFeeReview(dryRun(privateFee()));
    LOGOS_ASSERT_TRUE(result.review.has_value());
    LOGOS_ASSERT_TRUE(result.review->fee.kind == field::FeeKind::Private);
    LOGOS_ASSERT_EQ(field::maxCharge(*result.review), std::string("3000"));
    LOGOS_ASSERT_TRUE(result.review->fee.refund_to.empty());
}

LOGOS_TEST(fee_review_refuses_anything_that_was_sent_or_not_a_dry_run)
{
    auto sent = nlohmann::json::parse(dryRun(publicFee()));
    sent["tx_hash"] = "abcd";
    LOGOS_ASSERT_TRUE(field::parseFeeReview(sent.dump()).error ==
                      field::FeeReviewError::CarriesTransactionHash);

    auto real = nlohmann::json::parse(dryRun(publicFee()));
    real["is_dry_run"] = false;
    LOGOS_ASSERT_TRUE(field::parseFeeReview(real.dump()).error ==
                      field::FeeReviewError::NotDryRun);

    real.erase("is_dry_run");
    LOGOS_ASSERT_TRUE(field::parseFeeReview(real.dump()).error ==
                      field::FeeReviewError::NotDryRun);

    LOGOS_ASSERT_TRUE(field::parseFeeReview("not json").error ==
                      field::FeeReviewError::InvalidPayload);
}

LOGOS_TEST(fee_review_rejects_failed_reverting_or_malformed_results)
{
    auto failed = nlohmann::json::parse(dryRun(publicFee()));
    failed["error"] = "insufficient balance";
    LOGOS_ASSERT_TRUE(field::parseFeeReview(failed.dump()).error ==
                      field::FeeReviewError::DryRunFailed);

    auto rep = report();
    rep["revert_reason"] = "program reverted";
    LOGOS_ASSERT_TRUE(field::parseFeeReview(dryRun(publicFee(), rep)).error ==
                      field::FeeReviewError::WouldRevert);

    LOGOS_ASSERT_TRUE(field::parseFeeReview(dryRun(nullptr)).error ==
                      field::FeeReviewError::MissingFee);

    auto badFee = publicFee();
    badFee["max_fee"] = "-1";
    LOGOS_ASSERT_TRUE(field::parseFeeReview(dryRun(badFee)).error ==
                      field::FeeReviewError::InvalidFee);
    badFee = publicFee();
    badFee["kind"] = "sponsored";
    LOGOS_ASSERT_TRUE(field::parseFeeReview(dryRun(badFee)).error ==
                      field::FeeReviewError::InvalidFee);

    auto noReport = nlohmann::json::parse(dryRun(publicFee()));
    noReport["dry_run"] = nullptr;
    LOGOS_ASSERT_TRUE(field::parseFeeReview(noReport.dump()).error ==
                      field::FeeReviewError::MissingReport);
}

LOGOS_TEST(fee_amounts_are_bounded_u128_decimals)
{
    LOGOS_ASSERT_TRUE(field::isDecimalAmount("0"));
    LOGOS_ASSERT_TRUE(field::isDecimalAmount("340282366920938463463374607431768211455"));
    LOGOS_ASSERT_FALSE(field::isDecimalAmount("340282366920938463463374607431768211456"));
    LOGOS_ASSERT_FALSE(field::isDecimalAmount(""));
    LOGOS_ASSERT_FALSE(field::isDecimalAmount("+5"));
    LOGOS_ASSERT_FALSE(field::isDecimalAmount("1.5"));
    LOGOS_ASSERT_FALSE(field::isDecimalAmount("0x10"));
}

LOGOS_TEST(pinned_fee_params_fix_the_reviewed_fee)
{
    const auto pub = *field::parseFeeReview(dryRun(publicFee())).review;
    const auto params = nlohmann::json::parse(field::pinnedFeeParamsJson(pub));
    LOGOS_ASSERT_EQ(params["max_fee"].get<std::string>(), std::string("1200"));
    LOGOS_ASSERT_EQ(params["gas_limit"].get<std::string>(), std::string("200000"));
    LOGOS_ASSERT_EQ(params["tip"].get<std::string>(), std::string("5"));
    LOGOS_ASSERT_EQ(params["payer"].get<std::string>(), std::string("Payer1111"));
    LOGOS_ASSERT_TRUE(params["payer_is_public"].get<bool>());

    auto fee = privateFee();
    fee["refund_to"] = "Refund333";
    const auto priv = *field::parseFeeReview(dryRun(fee)).review;
    const auto pp = nlohmann::json::parse(field::pinnedFeeParamsJson(priv));
    LOGOS_ASSERT_EQ(pp["headroom_blocks"].get<std::string>(), std::string("4"));
    LOGOS_ASSERT_EQ(pp["refund_to"].get<std::string>(), std::string("Refund333"));
    LOGOS_ASSERT_FALSE(pp["payer_is_public"].get<bool>());
    LOGOS_ASSERT_FALSE(pp.contains("max_fee"));
}

LOGOS_TEST(submitted_fee_must_match_review)
{
    const auto review = *field::parseFeeReview(dryRun(publicFee())).review;
    LOGOS_ASSERT_TRUE(field::checkSubmittedFee(review, publicFee()) == field::FeeCheck::Match);

    auto lower = publicFee(); lower["max_fee"] = "1100";
    LOGOS_ASSERT_TRUE(field::checkSubmittedFee(review, lower) == field::FeeCheck::Match);

    auto higher = publicFee(); higher["max_fee"] = "1201";
    LOGOS_ASSERT_TRUE(field::checkSubmittedFee(review, higher) == field::FeeCheck::ChargeExceedsReview);
    auto longer = publicFee(); longer["max_fee"] = "10000";
    LOGOS_ASSERT_TRUE(field::checkSubmittedFee(review, longer) == field::FeeCheck::ChargeExceedsReview);

    auto payer = publicFee(); payer["payer"] = "Other";
    LOGOS_ASSERT_TRUE(field::checkSubmittedFee(review, payer) == field::FeeCheck::PayerChanged);
    auto tip = publicFee(); tip["tip"] = "6";
    LOGOS_ASSERT_TRUE(field::checkSubmittedFee(review, tip) == field::FeeCheck::TipChanged);
    auto gas = publicFee(); gas["gas_limit"] = "1";
    LOGOS_ASSERT_TRUE(field::checkSubmittedFee(review, gas) == field::FeeCheck::GasLimitChanged);
    LOGOS_ASSERT_TRUE(field::checkSubmittedFee(review, privateFee()) == field::FeeCheck::KindChanged);
    LOGOS_ASSERT_TRUE(field::checkSubmittedFee(review, nullptr) == field::FeeCheck::MissingFee);

    const auto privReview = *field::parseFeeReview(dryRun(privateFee())).review;
    auto refund = privateFee(); refund["refund_to"] = "Elsewhere";
    LOGOS_ASSERT_TRUE(field::checkSubmittedFee(privReview, refund) == field::FeeCheck::RefundChanged);
    auto reserve = privateFee(); reserve["reserve"] = "3001";
    LOGOS_ASSERT_TRUE(field::checkSubmittedFee(privReview, reserve) == field::FeeCheck::ChargeExceedsReview);
}

LOGOS_TEST(execution_outcomes_fail_toward_indeterminate)
{
    using field::ExecutionOutcome;
    const auto submit = [](bool success, const char* hash, const char* error, bool dry = false) {
        return nlohmann::json{{"success", success}, {"tx_hash", hash}, {"error", error},
                              {"is_dry_run", dry}, {"dry_run", nullptr}, {"fee", publicFee()}}
            .dump();
    };

    auto c = field::classifyExecutionOutcome(true, submit(true, "ab12", ""));
    LOGOS_ASSERT_TRUE(c.outcome == ExecutionOutcome::Accepted);
    LOGOS_ASSERT_EQ(c.tx_hash, std::string("ab12"));

    LOGOS_ASSERT_TRUE(field::classifyExecutionOutcome(true, submit(false, "", "rejected")).outcome ==
                      ExecutionOutcome::Rejected);
    LOGOS_ASSERT_TRUE(field::classifyExecutionOutcome(true, submit(false, "", "", true)).outcome ==
                      ExecutionOutcome::Rejected);

    LOGOS_ASSERT_TRUE(field::classifyExecutionOutcome(false, submit(true, "ab12", "")).outcome ==
                      ExecutionOutcome::Indeterminate);
    LOGOS_ASSERT_TRUE(field::classifyExecutionOutcome(true, "").outcome ==
                      ExecutionOutcome::Indeterminate);
    LOGOS_ASSERT_TRUE(field::classifyExecutionOutcome(true, "{oops").outcome ==
                      ExecutionOutcome::Indeterminate);
    LOGOS_ASSERT_TRUE(field::classifyExecutionOutcome(true, submit(true, "", "")).outcome ==
                      ExecutionOutcome::Indeterminate);
    LOGOS_ASSERT_TRUE(field::classifyExecutionOutcome(true, submit(false, "ab12", "timeout")).outcome ==
                      ExecutionOutcome::Indeterminate);
    LOGOS_ASSERT_TRUE(field::classifyExecutionOutcome(true, submit(false, "", "")).outcome ==
                      ExecutionOutcome::Indeterminate);
    auto dryHash = field::classifyExecutionOutcome(true, submit(true, "ab12", "", true));
    LOGOS_ASSERT_TRUE(dryHash.outcome == ExecutionOutcome::Indeterminate);
    LOGOS_ASSERT_EQ(dryHash.tx_hash, std::string("ab12"));
}

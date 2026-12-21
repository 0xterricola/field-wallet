#include <logos_test.h>

#include "execution_eligibility.h"
#include "public_fee_safety.h"

#include <string>

namespace {

using field::FeeKind;
using field::FeeReview;
using field::FeeSafetyPolicy;
using field::TransactionRequest;

const std::string kSender(64, 'a');
// LEZ Core bytes32ToBase58 of 32 bytes 0xaa (computed independently).
const std::string kSenderBase58 = "CVDFLCAjXhVWiPXH9nTCTpCgVzmDVoiPzNJYuccr1dqB";

TransactionRequest request(const std::string& amount_le16 = "e8030000000000000000000000000000")
{
    TransactionRequest r;
    r.id = 7;
    r.origin = field::TransactionOrigin::Wallet;
    r.kind = field::TransactionRequestKind::PublicNativeTransfer;
    r.account_kind = field::AccountKind::Public;
    r.signing_source = field::SigningSource::Software;
    r.account_id = kSender;
    r.destination_account_id = std::string(64, 'b');
    r.amount_le16_hex = amount_le16;   // 1000
    r.wallet_storage_path = "/w/storage.json";
    return r;
}

FeeReview review(const std::string& height = "1000", const std::string& max_fee = "1200")
{
    FeeReview v;
    v.fee.kind = FeeKind::Public;
    v.fee.payer = kSenderBase58;
    v.fee.tip = "0";
    v.fee.gas_limit = "200000";
    v.fee.max_fee = max_fee;
    v.report.fee_state_height = height;
    v.report.fee_at_head = "900";
    v.report.reserve_at_head = "1000";
    v.report.headroom_blocks = "4";
    v.report.headroom_reserve = "0";
    v.report.cycles = "1";
    v.report.wire_bytes = "1";
    return v;
}

// The public native transfer route's policy: the user's approved review only.
FeeSafetyPolicy policy()
{
    return field::executionFeeSafetyPolicy(
        field::TransactionRequestKind::PublicNativeTransfer);
}

std::string check(const FeeReview& reviewed, const FeeReview& fresh,
                  const std::string& balance = "2200",
                  const FeeSafetyPolicy& p = policy(),
                  const TransactionRequest& r = request())
{
    const char* e = field::publicFeeSafetyError(r, reviewed, fresh, balance, p);
    return e ? e : "";
}

} // namespace

LOGOS_TEST(public_send_fee_policy_is_the_users_approval_only)
{
    const auto p = policy();
    LOGOS_ASSERT_TRUE(p.user_approved_terms_only);
    LOGOS_ASSERT_TRUE(field::feeSafetyPolicyApproved(p));
}

LOGOS_TEST(unsupported_fee_policy_still_blocks)
{
    LOGOS_ASSERT_FALSE(field::feeSafetyPolicyApproved(FeeSafetyPolicy{}));
    LOGOS_ASSERT_EQ(check(review(), review("1001"), "999999", FeeSafetyPolicy{}),
                    std::string("fee_policy_unapproved"));
}

LOGOS_TEST(public_send_above_the_old_cap_works_when_the_user_approves_it)
{
    auto at = [](const std::string& max_fee, const std::string& reserve,
                 const std::string& height = "1000") {
        FeeReview v = review(height, max_fee);
        v.report.fee_at_head = "900";
        v.report.reserve_at_head = reserve;
        return v;
    };
    // The old 20000 ceiling and above: the reviewed max_fee is the user's.
    LOGOS_ASSERT_TRUE(field::reviewedFeeSafetyError(request(), at("20001", "1000"), policy()) == nullptr);
    LOGOS_ASSERT_EQ(check(at("20001", "1000"), at("20001", "1000"), "21001"), std::string());
    LOGOS_ASSERT_EQ(check(at("8390525", "8390525"), at("8390525", "8390525"), "8391525"),
                    std::string());
    const std::string u128max = "340282366920938463463374607431768211455";
    LOGOS_ASSERT_TRUE(field::reviewedFeeSafetyError(request(), at(u128max, "1000"), policy()) == nullptr);

    // Still enforced: the sender covers amount (1000) + the approved maximum...
    LOGOS_ASSERT_EQ(check(at("20001", "1000"), at("20001", "1000"), "21000"),
                    std::string("insufficient_balance_for_fee"));
    LOGOS_ASSERT_EQ(check(at(u128max, "1000"), at(u128max, "1000"), u128max),
                    std::string("amount_overflow"));
    // ...the final dry run declares exactly the approved terms...
    LOGOS_ASSERT_EQ(check(at("20001", "1000"), at("20002", "1000"), "999999"),
                    std::string("fee_review_changed"));
    // ...and a network fee now above the approval needs a fresh review.
    LOGOS_ASSERT_EQ(check(at("20001", "1000"), at("20001", "20002"), "999999"),
                    std::string("fee_exceeds_review"));
}

LOGOS_TEST(chain_regression_is_not_a_fresh_check)
{
    // Same block as the review: the fee state is current, so it confirms.
    LOGOS_ASSERT_EQ(check(review("1000"), review("1000"), "999999"), std::string());

    // The final dry run reports fee state from before the review (a lagging
    // or rolled-back node). Even with identical pinned terms and a reserve
    // that appears to fit, that data is stale: refused, nothing sent.
    LOGOS_ASSERT_EQ(check(review("1000"), review("999"), "999999"),
                    std::string("fee_state_regressed"));
    auto cheap = review("1");
    cheap.report.fee_at_head = "1";
    cheap.report.reserve_at_head = "1";
    LOGOS_ASSERT_EQ(check(review("1000"), cheap, "999999"),
                    std::string("fee_state_regressed"));

    // The regression is caught before the reserve: an older view never gets
    // to argue that the fee still fits.
    auto stale_and_high = review("999");
    stale_and_high.report.reserve_at_head = "1201";
    stale_and_high.report.fee_at_head = "1201";
    LOGOS_ASSERT_EQ(check(review("1000"), stale_and_high, "999999"),
                    std::string("fee_state_regressed"));
}

LOGOS_TEST(older_public_review_works_after_a_successful_fresh_check)
{
    // Reviewed and approved at height 1000; confirmed much later. The final
    // dry run at the pinned terms passes, so the approval still holds.
    LOGOS_ASSERT_EQ(check(review("1000"), review("1003"), "999999"), std::string());
    LOGOS_ASSERT_EQ(check(review("1000"), review("6000"), "999999"), std::string());

    // An older review never bypasses the fresh check: the pinned terms must
    // still match and the current reserve must fit under the approval.
    auto changed = review("6000");
    changed.fee.gas_limit = "200001";
    LOGOS_ASSERT_EQ(check(review("1000"), changed, "999999"), std::string("fee_review_changed"));
    auto risen = review("6000");
    risen.report.reserve_at_head = "1201";
    risen.report.fee_at_head = "1201";
    LOGOS_ASSERT_EQ(check(review("1000"), risen, "999999"), std::string("fee_exceeds_review"));
    // And the final dry run must report its fee state.
    LOGOS_ASSERT_EQ(check(review("1000"), review(""), "999999"),
                    std::string("fee_state_height_unavailable"));
}

LOGOS_TEST(fee_payer_uses_lez_core_canonical_base58)
{
    LOGOS_ASSERT_EQ(*field::detail::base58AccountId(kSender), kSenderBase58);
    LOGOS_ASSERT_EQ(*field::detail::base58AccountId(std::string(62, '0') + "01"),
                    std::string("11111111111111111111111111111112"));
    LOGOS_ASSERT_EQ(*field::detail::base58AccountId(std::string(64, 'f')),
                    std::string("JEKNVnkbo3jma5nREBBJCDoXFVeKkD56V3xKrvRmWxFG"));
    // One leading zero byte gives one leading '1'.
    std::string zero_led = "00";
    for (int i = 0; i < 31; ++i)
        zero_led += "ab";
    LOGOS_ASSERT_EQ(*field::detail::base58AccountId(zero_led),
                    std::string("13cpvoZKJ28f1CDBboEmfEXMVVMcSQzBhTEMtecGWQ6v"));
    LOGOS_ASSERT_FALSE(field::detail::base58AccountId("zz").has_value());
}

LOGOS_TEST(public_fee_with_zero_tip_and_sender_payer_passes)
{
    LOGOS_ASSERT_EQ(check(review(), review("1005")), std::string());
}

LOGOS_TEST(non_public_fee_nonzero_tip_or_foreign_payer_is_refused)
{
    auto priv = review();
    priv.fee.kind = FeeKind::Private;
    LOGOS_ASSERT_EQ(check(priv, review()), std::string("fee_kind_unsupported"));

    auto tipped = review();
    tipped.fee.tip = "1";
    LOGOS_ASSERT_EQ(check(tipped, review()), std::string("fee_tip_unsupported"));

    auto other = review();
    other.fee.payer = *field::detail::base58AccountId(std::string(64, 'c'));
    LOGOS_ASSERT_EQ(check(other, review()), std::string("fee_payer_mismatch"));
    // The sender in hex is not LEZ Core's canonical text: refused.
    auto hex_payer = review();
    hex_payer.fee.payer = kSender;
    LOGOS_ASSERT_EQ(check(hex_payer, review()), std::string("fee_payer_mismatch"));
    // The final dry run must declare the same payer and a zero tip.
    auto fresh_other = review();
    fresh_other.fee.payer = other.fee.payer;
    LOGOS_ASSERT_EQ(check(review(), fresh_other), std::string("fee_payer_mismatch"));
    auto fresh_tip = review();
    fresh_tip.fee.tip = "5";
    LOGOS_ASSERT_EQ(check(review(), fresh_tip), std::string("fee_review_changed"));
}

LOGOS_TEST(review_freshness_uses_verified_heights_and_fails_closed)
{
    // No age limit: the final dry run is the fresh check.
    LOGOS_ASSERT_EQ(check(review("1000"), review("1010")), std::string());
    LOGOS_ASSERT_EQ(check(review("1000"), review("1011")), std::string());
    // A final dry run older than the review is not fresh.
    LOGOS_ASSERT_EQ(check(review("1020"), review("1010")), std::string("fee_state_regressed"));
    // No height in the review or in the final dry run: refused.
    LOGOS_ASSERT_EQ(check(review(""), review("1010")), std::string("fee_state_height_unavailable"));
    LOGOS_ASSERT_EQ(check(review("1000"), review("")), std::string("fee_state_height_unavailable"));
    // Malformed heights never reach std::stoull.
    LOGOS_ASSERT_EQ(check(review("1000"), review("1e3")), std::string("fee_state_height_unavailable"));
    LOGOS_ASSERT_EQ(check(review("10x"), review("1000")), std::string("fee_state_height_unavailable"));
    LOGOS_ASSERT_EQ(check(review("1000"), review("18446744073709551616")),
                    std::string("fee_state_height_unavailable"));
}

LOGOS_TEST(final_dry_run_must_declare_exactly_the_pinned_fee)
{
    auto gas = review("1005");
    gas.fee.gas_limit = "200001";
    LOGOS_ASSERT_EQ(check(review(), gas), std::string("fee_review_changed"));
    // Higher or lower: the pinned fee is declared verbatim, anything else changed.
    LOGOS_ASSERT_EQ(check(review(), review("1005", "1300")), std::string("fee_review_changed"));
    LOGOS_ASSERT_EQ(check(review(), review("1005", "1100")), std::string("fee_review_changed"));
    auto kind = review("1005");
    kind.fee.kind = FeeKind::Private;
    LOGOS_ASSERT_EQ(check(review(), kind), std::string("fee_review_changed"));
}

LOGOS_TEST(reserve_must_fit_under_the_reviewed_maximum)
{
    auto high_reserve = review("1005");
    high_reserve.report.reserve_at_head = "1201";
    // The current fee is above what was reviewed and approved.
    LOGOS_ASSERT_EQ(check(review(), high_reserve), std::string("fee_exceeds_review"));
    auto head_over_reserve = review("1005");
    head_over_reserve.report.fee_at_head = "1001";
    LOGOS_ASSERT_EQ(check(review(), head_over_reserve), std::string("fee_reserve_inconsistent"));
    // The stored review itself must be consistent too.
    auto bad_review = review();
    bad_review.report.reserve_at_head = "1300";
    LOGOS_ASSERT_EQ(check(bad_review, review("1005")), std::string("fee_reserve_inconsistent"));
    // Reserve exactly at the maximum is admissible.
    auto at_max = review("1005");
    at_max.report.reserve_at_head = "1200";
    LOGOS_ASSERT_EQ(check(review(), at_max), std::string());
}

LOGOS_TEST(sender_balance_covers_amount_plus_maximum_fee_without_overflow)
{
    // amount 1000 + max_fee 1200 = 2200.
    LOGOS_ASSERT_EQ(check(review(), review("1005"), "2200"), std::string());
    LOGOS_ASSERT_EQ(check(review(), review("1005"), "2199"),
                    std::string("insufficient_balance_for_fee"));
    LOGOS_ASSERT_EQ(check(review(), review("1005"), ""), std::string("balance_unavailable"));
    LOGOS_ASSERT_EQ(check(review(), review("1005"), "-1"), std::string("balance_unavailable"));
    LOGOS_ASSERT_EQ(check(review(), review("1005"), "340282366920938463463374607431768211456"),
                    std::string("balance_unavailable"));
    // amount = u128::MAX: amount + max_fee would wrap; refused, not wrapped.
    const auto max_amount = request(std::string(32, 'f'));
    LOGOS_ASSERT_EQ(check(review(), review("1005"), "340282366920938463463374607431768211455",
                          policy(), max_amount),
                    std::string("amount_overflow"));
    // A large amount that does fit is compared exactly.
    LOGOS_ASSERT_TRUE(*field::detail::parseAmountLe16Hex("e8030000000000000000000000000000") ==
                      static_cast<field::detail::u128>(1000));
    LOGOS_ASSERT_FALSE(field::detail::parseAmountLe16Hex("zz").has_value());
}

LOGOS_TEST(execution_request_revalidation_detects_any_change)
{
    auto r = request();
    r.fee_review = review();
    LOGOS_ASSERT_TRUE(field::executionRequestUnchanged(r, r));
    auto amount = r;
    amount.amount_le16_hex = "e9030000000000000000000000000000";
    LOGOS_ASSERT_FALSE(field::executionRequestUnchanged(r, amount));
    auto status = r;
    status.status = field::TransactionRequestStatus::Rejected;
    LOGOS_ASSERT_FALSE(field::executionRequestUnchanged(r, status));
    auto rereviewed = r;
    rereviewed.fee_review = review("1001");
    LOGOS_ASSERT_FALSE(field::executionRequestUnchanged(r, rereviewed));
    auto wallet = r;
    wallet.wallet_storage_path = "/other/storage.json";
    LOGOS_ASSERT_FALSE(field::executionRequestUnchanged(r, wallet));
    auto unreviewed = r;
    unreviewed.fee_review.reset();
    LOGOS_ASSERT_FALSE(field::executionRequestUnchanged(r, unreviewed));
}

LOGOS_TEST(shielding_fee_policy_has_no_wallet_chosen_limits) {
    const auto ordinary = field::executionFeeSafetyPolicy(
        field::TransactionRequestKind::PublicNativeTransfer);
    const auto shielding = field::executionFeeSafetyPolicy(
        field::TransactionRequestKind::PublicToOwnedPrivateNativeTransfer);

    LOGOS_ASSERT_TRUE(field::feeSafetyPolicyApproved(ordinary));
    LOGOS_ASSERT_TRUE(field::feeSafetyPolicyApproved(shielding));

    // Both routes: only the user's approved review.
    LOGOS_ASSERT_TRUE(shielding.user_approved_terms_only);
    LOGOS_ASSERT_TRUE(ordinary.user_approved_terms_only);
}

LOGOS_TEST(shielding_fee_policy_refuses_unsupported_routes) {
    using Kind = field::TransactionRequestKind;

    LOGOS_ASSERT_FALSE(field::feeSafetyPolicyApproved(
        field::executionFeeSafetyPolicy(static_cast<Kind>(999))));
    // The private-sender routes take only the user's approved review too.
    for (const auto kind : {
            Kind::PrivateToPublicNativeTransfer,
            Kind::PrivateToOwnedPrivateNativeTransfer}) {
        const auto policy = field::executionFeeSafetyPolicy(kind);
        LOGOS_ASSERT_TRUE(field::feeSafetyPolicyApproved(policy));
        LOGOS_ASSERT_TRUE(policy.user_approved_terms_only);
        LOGOS_ASSERT_TRUE(field::usesPrivateSenderFee(kind));
    }
    LOGOS_ASSERT_FALSE(field::usesPrivateSenderFee(Kind::PublicNativeTransfer));
    LOGOS_ASSERT_FALSE(field::usesPrivateSenderFee(Kind::PublicToOwnedPrivateNativeTransfer));
}

namespace {

field::TransactionRequest shieldingRequest()
{
    field::TransactionRequest request;
    request.kind =
        field::TransactionRequestKind::PublicToOwnedPrivateNativeTransfer;
    request.account_id = std::string(64, 'a');
    request.destination_account_id = std::string(64, 'b');
    request.amount_le16_hex = "10270000000000000000000000000000";   // 10000
    return request;
}

field::FeeReview shieldingReview(const std::string& height = "100")
{
    field::FeeReview review;
    review.fee.kind = field::FeeKind::Public;
    review.fee.payer =
        *field::detail::base58AccountId(std::string(64, 'a'));
    review.fee.tip = "0";
    review.fee.gas_limit = "10000000";
    review.fee.max_fee = "8390525";
    review.report.fee_state_height = height;
    review.report.fee_at_head = "5163400";
    review.report.reserve_at_head = "8390525";
    return review;
}

} // namespace

LOGOS_TEST(shielding_accepts_any_approved_fee_the_sender_can_pay) {
    const auto request = shieldingRequest();
    const auto shielding = field::executionFeeSafetyPolicy(request.kind);
    const auto ordinary = field::executionFeeSafetyPolicy(
        field::TransactionRequestKind::PublicNativeTransfer);

    // The reviewed fee is the user's decision, however large.
    auto review = shieldingReview();
    LOGOS_ASSERT_TRUE(
        field::reviewedFeeSafetyError(request, review, shielding) == nullptr);
    review.fee.max_fee = "340282366920938463463374607431768211455";
    review.report.reserve_at_head = "8390525";
    LOGOS_ASSERT_TRUE(
        field::reviewedFeeSafetyError(request, review, shielding) == nullptr);

    // The public route has no ceiling either.
    LOGOS_ASSERT_TRUE(
        field::reviewedFeeSafetyError(request, shieldingReview(), ordinary) == nullptr);

    // Protocol validity: the sender must cover amount + approved max_fee.
    const auto approved = shieldingReview();
    LOGOS_ASSERT_TRUE(
        std::string(field::publicFeeSafetyError(
            request, approved, approved, "8400524", shielding)) ==
            "insufficient_balance_for_fee");
    LOGOS_ASSERT_TRUE(
        field::publicFeeSafetyError(
            request, approved, approved, "8400525", shielding) == nullptr);

    // Protocol validity: public, zero-tip fee paid by the sender.
    auto tipped = shieldingReview();
    tipped.fee.tip = "1";
    LOGOS_ASSERT_TRUE(
        std::string(field::reviewedFeeSafetyError(
            request, tipped, shielding)) == "fee_tip_unsupported");
}

LOGOS_TEST(shielding_needs_fresh_approval_when_the_fee_leaves_approved_terms) {
    const auto request = shieldingRequest();
    const auto shielding = field::executionFeeSafetyPolicy(request.kind);
    const auto approved = shieldingReview();
    const std::string balance = "100000000";

    // The current network fee needs more than the approved maximum.
    auto risen = shieldingReview();
    risen.report.reserve_at_head = "8390526";
    risen.report.fee_at_head = "8390526";
    LOGOS_ASSERT_TRUE(
        std::string(field::publicFeeSafetyError(
            request, approved, risen, balance, shielding)) ==
            "fee_exceeds_review");

    // Any change to the pinned terms.
    auto changed = shieldingReview();
    changed.fee.max_fee = "8390524";
    LOGOS_ASSERT_TRUE(
        std::string(field::publicFeeSafetyError(
            request, approved, changed, balance, shielding)) ==
            "fee_review_changed");
    changed = shieldingReview();
    changed.fee.gas_limit = "10000001";
    LOGOS_ASSERT_TRUE(
        std::string(field::publicFeeSafetyError(
            request, approved, changed, balance, shielding)) ==
            "fee_review_changed");

    // A lower current fee is still within the approval.
    auto lower = shieldingReview();
    lower.report.fee_at_head = "4000000";
    lower.report.reserve_at_head = "6000000";
    LOGOS_ASSERT_TRUE(
        field::publicFeeSafetyError(
            request, approved, lower, balance, shielding) == nullptr);
}

LOGOS_TEST(shielding_has_no_wallet_chosen_review_age) {
    const auto request = shieldingRequest();
    const auto shielding = field::executionFeeSafetyPolicy(request.kind);
    const auto ordinary = field::executionFeeSafetyPolicy(
        field::TransactionRequestKind::PublicNativeTransfer);
    const auto approved = shieldingReview("100");
    const auto later = shieldingReview("5000");

    // Pinned terms unchanged and still within the approval: no age limit.
    LOGOS_ASSERT_TRUE(
        field::publicFeeSafetyError(
            request, approved, later, "100000000", shielding) == nullptr);

    // The public route has no review age either.
    LOGOS_ASSERT_TRUE(
        field::publicFeeSafetyError(
            request, approved, later, "100000000", ordinary) == nullptr);

    // Shielding shares the same fresh check: older fee data is refused.
    LOGOS_ASSERT_TRUE(
        std::string(field::publicFeeSafetyError(
            request, approved, shieldingReview("99"), "100000000", shielding)) ==
            "fee_state_regressed");

    // A missing height still fails closed.
    auto no_height = shieldingReview("");
    LOGOS_ASSERT_TRUE(
        std::string(field::publicFeeSafetyError(
            request, approved, no_height, "100000000", shielding)) ==
            "fee_state_height_unavailable");
}

LOGOS_TEST(publicly_paid_proof_pins_execution_gas_without_double_counting)
{
    field::FeeReview review;
    review.fee.kind = field::FeeKind::Public;
    review.fee.payer = std::string(32, '1');
    review.fee.tip = "0";
    review.fee.gas_limit =
        std::to_string(field::kPrivateVerifyGas + 1234ULL);
    review.fee.max_fee = "8390525";

    const auto params = nlohmann::json::parse(
        field::pinnedFeeParamsJson(
            review, field::TransferRoute::PrivacyPreserving));

    LOGOS_ASSERT_EQ(params.at("gas_limit").get<std::string>(),
                    std::string("1234"));
    LOGOS_ASSERT_EQ(params.at("max_fee").get<std::string>(),
                    review.fee.max_fee);
    LOGOS_ASSERT_EQ(params.at("payer").get<std::string>(),
                    review.fee.payer);
    LOGOS_ASSERT_TRUE(params.at("payer_is_public").get<bool>());

    // LEZ reconstructs exactly the reviewed total.
    LOGOS_ASSERT_EQ(
        std::stoull(params.at("gas_limit").get<std::string>()) +
            field::kPrivateVerifyGas,
        std::stoull(review.fee.gas_limit));
}

LOGOS_TEST(publicly_paid_proof_rejects_invalid_reviewed_gas)
{
    field::FeeReview review;
    review.fee.kind = field::FeeKind::Public;

    for (const auto& invalid : {
            std::string(""),
            std::string("-1"),
            std::string("18446744073709551616"),
            std::to_string(field::kPrivateVerifyGas - 1ULL)}) {
        review.fee.gas_limit = invalid;
        LOGOS_ASSERT_TRUE(field::pinnedFeeParamsJson(
            review, field::TransferRoute::PrivacyPreserving).empty());
    }
}

LOGOS_TEST(ordinary_public_fee_pinning_preserves_full_gas_limit)
{
    field::FeeReview review;
    review.fee.kind = field::FeeKind::Public;
    review.fee.gas_limit = "1234";
    review.fee.max_fee = "6786";
    review.fee.tip = "0";

    const auto params = nlohmann::json::parse(
        field::pinnedFeeParamsJson(
            review, field::TransferRoute::PublicTransaction));

    LOGOS_ASSERT_EQ(params.at("gas_limit").get<std::string>(),
                    review.fee.gas_limit);
    LOGOS_ASSERT_EQ(params.at("max_fee").get<std::string>(),
                    review.fee.max_fee);
    LOGOS_ASSERT_FALSE(params.contains("payer"));
}

// ---- Public Send reviewed without signing --------------------------------

namespace {

field::UserMaximumReview userMaximum(const std::string& max_fee = "20001")
{
    field::UserMaximumReview r;
    r.payer = kSenderBase58;
    r.max_fee = max_fee;
    r.fee_state_height = "1000";
    return r;
}

std::string userError(const field::UserMaximumReview& r, const std::string& balance,
                      const TransactionRequest& req = request())
{
    const char* e = field::userMaximumReviewError(req, r, balance);
    return e ? e : "";
}

} // namespace

LOGOS_TEST(unsigned_review_accepts_any_maximum_the_user_approves)
{
    // Amount 1000 + maximum: any maximum the sender covers, including far
    // above the removed 20000 limit.
    LOGOS_ASSERT_EQ(userError(userMaximum("20001"), "21001"), std::string());
    LOGOS_ASSERT_EQ(userError(userMaximum("8390525"), "8391525"), std::string());
    LOGOS_ASSERT_EQ(userError(userMaximum("1"), "1001"), std::string());
}

LOGOS_TEST(unsigned_review_enforces_balance_payer_and_a_wellformed_maximum)
{
    LOGOS_ASSERT_EQ(userError(userMaximum("20001"), "21000"),
                    std::string("insufficient_balance_for_fee"));
    const std::string u128max = "340282366920938463463374607431768211455";
    LOGOS_ASSERT_EQ(userError(userMaximum(u128max), u128max), std::string("amount_overflow"));
    LOGOS_ASSERT_EQ(userError(userMaximum("20001"), ""), std::string("balance_unavailable"));
    for (const char* bad : {"0", "", "01", "-1", "1.5", "340282366920938463463374607431768211456"})
        LOGOS_ASSERT_EQ(userError(userMaximum(bad), "999999999"),
                        std::string("fee_maximum_invalid"));

    auto other = userMaximum();
    other.payer = "SomeoneElse111";
    LOGOS_ASSERT_EQ(userError(other, "999999"), std::string("fee_payer_mismatch"));
    auto no_height = userMaximum();
    no_height.fee_state_height = "";
    LOGOS_ASSERT_EQ(userError(no_height, "999999"), std::string("fee_review_invalid"));

    auto shielding = request();
    shielding.kind = field::TransactionRequestKind::PublicToOwnedPrivateNativeTransfer;
    LOGOS_ASSERT_EQ(userError(userMaximum(), "999999", shielding),
                    std::string("fee_route_unsupported"));
}

LOGOS_TEST(unsigned_review_submission_pins_only_the_approved_maximum_and_zero_tip)
{
    // Exactly max_fee and a zero tip: no gas limit (LEZ measures it without
    // signing) and nothing else. Dropping max_fee would let LEZ choose it.
    const auto params = nlohmann::json::parse(
        field::userMaximumFeeParamsJson(userMaximum("8390525")));
    LOGOS_ASSERT_TRUE(params == nlohmann::json({{"max_fee", "8390525"}, {"tip", "0"}}));
}

LOGOS_TEST(unsigned_review_submitted_fee_must_be_the_approved_terms)
{
    const auto approved = userMaximum("20001");
    auto fee = [](const std::string& max_fee, const std::string& tip = "0",
                  const std::string& payer = kSenderBase58) {
        return nlohmann::json{{"kind", "public"}, {"payer", payer}, {"tip", tip},
                              {"gas_limit", "61234"}, {"max_fee", max_fee}};
    };
    LOGOS_ASSERT_TRUE(field::checkUserMaximumSubmittedFee(approved, fee("20001")) ==
                      field::FeeCheck::Match);
    LOGOS_ASSERT_TRUE(field::checkUserMaximumSubmittedFee(approved, fee("20002")) ==
                      field::FeeCheck::ChargeExceedsReview);
    LOGOS_ASSERT_TRUE(field::checkUserMaximumSubmittedFee(approved, fee("20000")) ==
                      field::FeeCheck::ChargeExceedsReview);
    LOGOS_ASSERT_TRUE(field::checkUserMaximumSubmittedFee(approved, fee("20001", "1")) ==
                      field::FeeCheck::TipChanged);
    LOGOS_ASSERT_TRUE(field::checkUserMaximumSubmittedFee(approved, fee("20001", "0", "Other1")) ==
                      field::FeeCheck::PayerChanged);
    LOGOS_ASSERT_TRUE(field::checkUserMaximumSubmittedFee(approved, nlohmann::json()) ==
                      field::FeeCheck::MissingFee);
}

LOGOS_TEST(unsigned_review_outcomes_never_assume_non_submission)
{
    auto failed = [](int code) {
        return nlohmann::json{{"success", false}, {"tx_hash", ""}, {"is_dry_run", false},
            {"error", "transfer_public: wallet FFI error " + std::to_string(code)}}.dump();
    };
    // Fee screen refusal (21), network (8), internal (99): unknown, blocked.
    for (int code : {21, 8, 12, 99})
        LOGOS_ASSERT_TRUE(field::classifyExecutionOutcome(true, failed(code)).outcome ==
                          field::ExecutionOutcome::Indeterminate);
    // A lost transport is unknown too.
    LOGOS_ASSERT_TRUE(field::classifyExecutionOutcome(false, "").outcome ==
                      field::ExecutionOutcome::Indeterminate);
    // Only proven local refusals (here: the simulated revert, 26) are not sent.
    LOGOS_ASSERT_TRUE(field::classifyExecutionOutcome(true, failed(26)).outcome ==
                      field::ExecutionOutcome::Rejected);
    const auto accepted = nlohmann::json{{"success", true}, {"tx_hash", std::string(64, 'c')},
        {"is_dry_run", false}, {"error", ""}}.dump();
    LOGOS_ASSERT_TRUE(field::classifyExecutionOutcome(true, accepted).outcome ==
                      field::ExecutionOutcome::Accepted);
}

LOGOS_TEST(unsigned_review_change_is_detected_after_the_exclusive_slot)
{
    auto checked = request();
    checked.user_maximum_review = userMaximum("20001");
    auto now = checked;
    LOGOS_ASSERT_TRUE(field::executionRequestUnchanged(checked, now));
    now.user_maximum_review->max_fee = "20002";
    LOGOS_ASSERT_FALSE(field::executionRequestUnchanged(checked, now));
}

LOGOS_TEST(execution_binds_the_exact_approved_maximum)
{
    TransactionRequest request;
    request.kind = field::TransactionRequestKind::PublicNativeTransfer;
    const std::string approved = "8390525";
    LOGOS_ASSERT_EQ(std::string(field::approvedMaximumBindingError(request, &approved)),
                    std::string("fee_review_required"));
    request.user_maximum_review = userMaximum("8390525");
    LOGOS_ASSERT_EQ(std::string(field::approvedMaximumBindingError(request, nullptr)),
                    std::string("approved_maximum_required"));
    for (const std::string other : {"8390524", "8390526", "08390525", "", "0"}) {
        LOGOS_ASSERT_EQ(std::string(field::approvedMaximumBindingError(request, &other)),
                        std::string("approved_maximum_mismatch"));
    }
    LOGOS_ASSERT_TRUE(field::approvedMaximumBindingError(request, &approved) == nullptr);

    // Shielding keeps its own review; an approved maximum is never accepted.
    request.kind = field::TransactionRequestKind::PublicToOwnedPrivateNativeTransfer;
    LOGOS_ASSERT_EQ(std::string(field::approvedMaximumBindingError(request, &approved)),
                    std::string("execution_route_unsupported"));
    LOGOS_ASSERT_TRUE(field::approvedMaximumBindingError(request, nullptr) == nullptr);
}

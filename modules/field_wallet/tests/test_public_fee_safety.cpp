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

LOGOS_TEST(supported_routes_need_no_fee_ceiling_or_approval)
{
    using Kind = field::TransactionRequestKind;
    for (const auto kind : {Kind::PublicNativeTransfer, Kind::TokenInitializeHolding,
                            Kind::TokenTransfer,
                            Kind::PublicToOwnedPrivateNativeTransfer,
                            Kind::PrivateToOwnedPrivateNativeTransfer,
                            Kind::PrivateToPublicNativeTransfer})
        LOGOS_ASSERT_TRUE(field::feeRouteSupported(field::executionFeeSafetyPolicy(kind)));
}

LOGOS_TEST(unknown_routes_fail_closed)
{
    using Kind = field::TransactionRequestKind;
    for (const auto kind : {static_cast<Kind>(999)})
        LOGOS_ASSERT_FALSE(field::feeRouteSupported(field::executionFeeSafetyPolicy(kind)));
    LOGOS_ASSERT_FALSE(field::feeRouteSupported(FeeSafetyPolicy{}));
    LOGOS_ASSERT_EQ(check(review(), review("1001"), "999999", FeeSafetyPolicy{}),
                    std::string("fee_route_unsupported"));
    auto unknown = request();
    unknown.kind = static_cast<field::TransactionRequestKind>(999);
    LOGOS_ASSERT_EQ(std::string(field::previewFeeSafetyError(unknown, review(), "0")),
                    std::string("fee_route_unsupported"));
}

LOGOS_TEST(no_review_age_limit_and_no_backwards_height)
{
    // Any later height is accepted: the final dry run, not a block count,
    // decides whether the reviewed terms still hold.
    for (const char* height : {"1000", "1001", "1002", "1003", "50000"})
        LOGOS_ASSERT_EQ(check(review(), review(height), "999999"), std::string(""));
    // A fresh height behind the review is never accepted.
    LOGOS_ASSERT_EQ(check(review(), review("999"), "999999"),
                    std::string("fee_state_regressed"));
}

LOGOS_TEST(large_fees_are_the_users_decision)
{
    auto at = [](const std::string& max_fee) {
        FeeReview v = review("1000", max_fee);
        v.report.fee_at_head = "900";
        v.report.reserve_at_head = "1000";
        return v;
    };
    // Formerly above the 20000 ceiling: allowed when the user confirmed it
    // and the balance funds amount (1000) + max_fee.
    LOGOS_ASSERT_EQ(check(at("20001"), at("20001"), "21001"), std::string(""));
    LOGOS_ASSERT_TRUE(field::reviewedFeeSafetyError(request(), at("683124"), policy()) == nullptr);
    LOGOS_ASSERT_EQ(check(at("340282366920938463463374607431768210455"),
                          at("340282366920938463463374607431768210455"),
                          "340282366920938463463374607431768211455"),
                    std::string(""));
    // The balance check still applies: amount + max_fee.
    LOGOS_ASSERT_EQ(check(at("20001"), at("20001"), "21000"),
                    std::string("insufficient_balance_for_fee"));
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

LOGOS_TEST(user_chosen_tip_is_pinned_and_must_match_exactly)
{
    auto tipped = review();
    tipped.fee.tip = "25";
    auto fresh_tipped = review("1005");
    fresh_tipped.fee.tip = "25";
    LOGOS_ASSERT_EQ(check(tipped, fresh_tipped), std::string());
    // The review must declare exactly the tip the user chose.
    LOGOS_ASSERT_TRUE(field::previewFeeSafetyError(request(), tipped, "25") == nullptr);
    LOGOS_ASSERT_EQ(std::string(field::previewFeeSafetyError(request(), tipped, "0")),
                    std::string("fee_tip_mismatch"));
    LOGOS_ASSERT_EQ(std::string(field::previewFeeSafetyError(request(), review(), "25")),
                    std::string("fee_tip_mismatch"));
    // The final dry run must declare the reviewed tip, higher or lower.
    LOGOS_ASSERT_EQ(check(tipped, review("1005")), std::string("fee_review_changed"));
    auto fresh_more = review("1005");
    fresh_more.fee.tip = "26";
    LOGOS_ASSERT_EQ(check(tipped, fresh_more), std::string("fee_review_changed"));
    // Tips are u64 (upstream FeeParams::tip), canonical decimal.
    LOGOS_ASSERT_TRUE(field::isValidTip("0"));
    LOGOS_ASSERT_TRUE(field::isValidTip("18446744073709551615"));
    for (const char* bad : {"", "-1", "01", "1.5", "18446744073709551616", "1e3"})
        LOGOS_ASSERT_FALSE(field::isValidTip(bad));
    auto too_big = review();
    too_big.fee.tip = "18446744073709551616";
    LOGOS_ASSERT_EQ(check(too_big, too_big), std::string("fee_tip_mismatch"));
}

LOGOS_TEST(non_public_fee_or_foreign_payer_is_refused)
{
    auto priv = review();
    priv.fee.kind = FeeKind::Private;
    LOGOS_ASSERT_EQ(check(priv, review()), std::string("fee_kind_unsupported"));

    auto other = review();
    other.fee.payer = *field::detail::base58AccountId(std::string(64, 'c'));
    LOGOS_ASSERT_EQ(check(other, review()), std::string("fee_payer_mismatch"));
    // The sender in hex is not LEZ Core's canonical text: refused.
    auto hex_payer = review();
    hex_payer.fee.payer = kSender;
    LOGOS_ASSERT_EQ(check(hex_payer, review()), std::string("fee_payer_mismatch"));
    // The final dry run must declare the same payer.
    auto fresh_other = review();
    fresh_other.fee.payer = other.fee.payer;
    LOGOS_ASSERT_EQ(check(review(), fresh_other), std::string("fee_payer_mismatch"));
}

LOGOS_TEST(fee_state_heights_are_required_and_fail_closed)
{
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
    LOGOS_ASSERT_EQ(check(review(), high_reserve), std::string("fee_reserve_inconsistent"));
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

LOGOS_TEST(token_initialization_requires_only_native_fee)
{
    field::TransactionRequestStore store;

    const auto id = store.createWalletTokenInitializeHolding(
        request().account_id,
        std::string(64, 'd'),
        std::string(64, 'e'),
        "/wallet/token/storage.json");

    LOGOS_ASSERT_TRUE(id.has_value());

    const auto init = store.find(*id);
    LOGOS_ASSERT_TRUE(init.has_value());

    LOGOS_ASSERT_TRUE(
        field::transferRouteFor(init->kind) ==
        field::TransferRoute::PublicTransaction);

    LOGOS_ASSERT_EQ(
        check(review(), review("1005"), "1200", policy(), *init),
        std::string());

    LOGOS_ASSERT_EQ(
        check(review(), review("1005"), "1199", policy(), *init),
        std::string("insufficient_balance_for_fee"));

    auto malformed = *init;
    malformed.amount_le16_hex = "e8030000000000000000000000000000";

    LOGOS_ASSERT_EQ(
        check(review(), review("1005"), "999999", policy(), malformed),
        std::string("wallet_request_invalid"));
}


LOGOS_TEST(shielding_fee_policy_checks_live_preview_and_balance) {
    field::TransactionRequest request;
    request.kind =
        field::TransactionRequestKind::PublicToOwnedPrivateNativeTransfer;
    request.account_id = std::string(64, 'a');
    request.destination_account_id = std::string(64, 'b');
    request.amount_le16_hex = "10270000000000000000000000000000";

    field::FeeReview review;
    review.fee.kind = field::FeeKind::Public;
    review.fee.payer =
        *field::detail::base58AccountId(request.account_id);
    review.fee.tip = "0";
    review.fee.gas_limit = "10000000";
    review.fee.max_fee = "8390525";
    review.report.fee_state_height = "100";
    review.report.fee_at_head = "5163400";
    review.report.reserve_at_head = "8390525";

    const auto shielding = field::executionFeeSafetyPolicy(request.kind);

    LOGOS_ASSERT_TRUE(
        field::reviewedFeeSafetyError(request, review, shielding) == nullptr);

    // amount 10000 + max_fee 8390525 must be funded.
    LOGOS_ASSERT_TRUE(
        std::string(field::publicFeeSafetyError(
            request, review, review, "995824", shielding)) ==
            "insufficient_balance_for_fee");

    LOGOS_ASSERT_TRUE(
        field::publicFeeSafetyError(
            request, review, review, "8400525", shielding) == nullptr);

    // No shielding ceiling: a larger reviewed maximum is the user's call.
    review.fee.max_fee = "10000001";
    review.report.reserve_at_head = "10000001";
    LOGOS_ASSERT_TRUE(
        field::reviewedFeeSafetyError(request, review, shielding) == nullptr);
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

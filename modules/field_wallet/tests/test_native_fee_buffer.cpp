#include <logos_test.h>
#include <tuple>

#include "native_fee_buffer.h"

LOGOS_TEST(native_fee_buffer_rounds_up_without_floating_point)
{
    for (const auto& [reserve, percentage, expected] : {
        std::tuple{"0", 10U, 0U}, std::tuple{"1", 0U, 1U},
        std::tuple{"1", 10U, 2U}, std::tuple{"101", 10U, 112U},
        std::tuple{"100", 25U, 125U}, std::tuple{"101", 25U, 127U}})
        LOGOS_ASSERT_TRUE(field::bufferedNativeFeeMaximum(reserve, percentage) == expected);
}

LOGOS_TEST(native_fee_buffer_rejects_invalid_or_unrepresentable_values)
{
    constexpr auto max = "340282366920938463463374607431768211455";
    LOGOS_ASSERT_TRUE(field::bufferedNativeFeeMaximum(max, 0U).has_value());
    LOGOS_ASSERT_FALSE(field::bufferedNativeFeeMaximum(max, 1U).has_value());
    LOGOS_ASSERT_FALSE(field::bufferedNativeFeeMaximum("-1", 10U).has_value());
    LOGOS_ASSERT_FALSE(field::bufferedNativeFeeMaximum("1.5", 10U).has_value());
}

LOGOS_TEST(native_shielding_buffer_pins_only_the_chosen_maximum)
{
    field::FeeReview quoted;
    quoted.fee.kind = field::FeeKind::Public;
    quoted.fee.tip = "0";
    quoted.fee.payer = "payer";
    quoted.fee.gas_limit = "409764";
    quoted.fee.max_fee = "1000";
    quoted.report.reserve_at_head = "101";
    quoted.report.fee_state_height = "87";
    auto adjusted = field::shieldingReviewWithBuffer(quoted, 25);
    LOGOS_ASSERT_TRUE(adjusted.has_value());
    LOGOS_ASSERT_EQ(adjusted->fee.max_fee, std::string("127"));
    LOGOS_ASSERT_EQ(adjusted->fee.gas_limit, quoted.fee.gas_limit);
    LOGOS_ASSERT_EQ(adjusted->fee.payer, quoted.fee.payer);
    LOGOS_ASSERT_EQ(adjusted->report.reserve_at_head, quoted.report.reserve_at_head);
    LOGOS_ASSERT_EQ(adjusted->report.fee_state_height, quoted.report.fee_state_height);
    quoted.fee.kind = field::FeeKind::Private;
    LOGOS_ASSERT_FALSE(field::shieldingReviewWithBuffer(quoted, 25).has_value());
}

LOGOS_TEST(native_public_quote_requires_an_admitted_pair_and_counts_nonce_dependent_witness)
{
    const auto senderZero = R"({"nonce":"0","actor_states":[]})";
    const auto senderOne = R"({"nonce":"1","actor_states":[]})";
    const auto present = R"({"nonce":"7","actor_states":[]})";
    const auto fee = R"({"height":"10","base_fee_stor":"2","next_base_fee_stor_ceiling":"3","max_gas_stor":"1000000"})";
    const auto zero = field::admittedPublicFeeQuote(senderZero, present, fee);
    const auto one = field::admittedPublicFeeQuote(senderOne, present, fee);
    LOGOS_ASSERT_TRUE(zero.has_value());
    LOGOS_ASSERT_TRUE(one.has_value());
    LOGOS_ASSERT_EQ(zero->reserve, std::string("1174"));
    LOGOS_ASSERT_EQ(one->reserve, std::string("1108"));
    LOGOS_ASSERT_EQ(zero->nextCeiling, std::string("1761"));
    LOGOS_ASSERT_EQ(one->height, std::string("10"));
    LOGOS_ASSERT_FALSE(field::admittedPublicFeeQuote(senderOne, "", fee).has_value());
    LOGOS_ASSERT_FALSE(field::admittedPublicFeeQuote("", present, fee).has_value());
    LOGOS_ASSERT_FALSE(field::admittedPublicFeeQuote(senderOne, present, "{}").has_value());
    LOGOS_ASSERT_FALSE(field::admittedPublicFeeQuote(senderOne, present,
        R"({"height":"10","base_fee_stor":"2","next_base_fee_stor_ceiling":"3","max_gas_stor":"553"})").has_value());
}

LOGOS_TEST(native_public_quote_metadata_round_trips_without_authorizing_old_unverified_quotes)
{
    const field::UserMaximumReview quote{"payer", "127", "87", "0", std::string(64, 'f')};
    const auto parsed = field::userMaximumReviewFromJson(field::userMaximumReviewToJson(quote));
    LOGOS_ASSERT_TRUE(parsed.has_value());
    LOGOS_ASSERT_EQ(parsed->quote_nonce, std::string("0"));
    LOGOS_ASSERT_EQ(parsed->quote_zone, quote.quote_zone);
    auto malformed = field::userMaximumReviewToJson(quote);
    malformed["quote_nonce"] = "-1";
    LOGOS_ASSERT_FALSE(field::userMaximumReviewFromJson(malformed).has_value());
    malformed = field::userMaximumReviewToJson(quote);
    malformed.erase("quote_zone");
    LOGOS_ASSERT_FALSE(field::userMaximumReviewFromJson(malformed).has_value());
}

LOGOS_TEST(native_shielding_next_ceiling_uses_total_gas_and_signed_bytes)
{
    field::FeeReview quoted;
    quoted.fee.kind = field::FeeKind::Public;
    quoted.fee.tip = "0";
    quoted.fee.gas_limit = "409764";
    quoted.report.wire_bytes = "1000";
    quoted.report.base_fee_exec = "2";
    quoted.report.base_fee_stor = "3";
    quoted.report.next_base_fee_exec_ceiling = "4";
    quoted.report.next_base_fee_stor_ceiling = "5";
    quoted.report.reserve_at_head = "822528";
    auto next = field::shieldingNextReserveCeiling(quoted);
    LOGOS_ASSERT_TRUE(next.has_value());
    LOGOS_ASSERT_EQ(*next, std::string("1644056"));
    quoted.report.reserve_at_head = "822529";
    LOGOS_ASSERT_FALSE(field::shieldingNextReserveCeiling(quoted).has_value());
    quoted.report.reserve_at_head = "822528";
    quoted.report.next_base_fee_stor_ceiling.clear();
    LOGOS_ASSERT_FALSE(field::shieldingNextReserveCeiling(quoted).has_value());
    quoted.report.next_base_fee_stor_ceiling = "5";
    quoted.fee.gas_limit = "409763";
    LOGOS_ASSERT_FALSE(field::shieldingNextReserveCeiling(quoted).has_value());
}

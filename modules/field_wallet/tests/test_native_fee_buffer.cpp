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
    LOGOS_ASSERT_EQ(zero->storageGas, std::string("587"));
    LOGOS_ASSERT_EQ(one->storageGas, std::string("554"));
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

LOGOS_TEST(foreign_private_public_fee_models_first_and_bound_credit_without_signing)
{
    const std::string senderId(64,'1');
    const auto fees=R"({"height":"30779","base_fee_exec":"8","base_fee_stor":"8","next_base_fee_exec_ceiling":"9","next_base_fee_stor_ceiling":"9","max_gas_exec":"10000000","max_gas_stor":"1000000"})";
    for(const auto& [nonce,gas,wire,reserve] : {
        std::tuple{"1", "0", "489", "3912"},
        std::tuple{"0", "0", "522", "4176"},
        std::tuple{"1", "409764", "236752", "5172128"},
        std::tuple{"0", "409764", "236785", "5172392"}}) {
        auto q=field::foreignPrivatePublicFundingQuote(
            nlohmann::json{{"nonce",nonce},{"actor_states",nlohmann::json::array()}}.dump(),senderId,fees,std::string(gas)=="0");
        LOGOS_ASSERT_TRUE(q.has_value());
        LOGOS_ASSERT_EQ(q->fee.gas_limit,std::string(gas));
        LOGOS_ASSERT_EQ(q->report.wire_bytes,std::string(wire));
        LOGOS_ASSERT_EQ(q->report.reserve_at_head,std::string(reserve));
        LOGOS_ASSERT_TRUE(field::validForeignPrivatePublicFundingShape(*q));
        auto estimate=field::estimatedGas(q->report.cycles,q->report.wire_bytes,q->fee.gas_limit!="0");
        LOGOS_ASSERT_TRUE(estimate["execution"]==gas && estimate["storage"]==wire);
        LOGOS_ASSERT_TRUE(field::shieldingNextReserveCeiling(*q).has_value());
        const auto adjusted=field::shieldingReviewWithBuffer(*q,10);
        LOGOS_ASSERT_TRUE(adjusted.has_value());
        const auto pinned=field::pinnedFeeParamsJson(*adjusted,std::string(gas)=="0"
            ? field::TransferRoute::PublicPendingCredit:field::TransferRoute::PrivacyPreserving);
        const auto params=nlohmann::json::parse(pinned);
        LOGOS_ASSERT_EQ(params["gas_limit"].get<std::string>(),std::string("0"));
        LOGOS_ASSERT_TRUE(params["payer_is_public"]==true);
        LOGOS_ASSERT_EQ(params["payer"].get<std::string>(),q->fee.payer);
        q->report.wire_bytes="490";
        LOGOS_ASSERT_FALSE(field::validForeignPrivatePublicFundingShape(*q));
    }
    LOGOS_ASSERT_FALSE(field::foreignPrivatePublicFundingQuote("{}",senderId,fees,true).has_value());
    LOGOS_ASSERT_FALSE(field::foreignPrivatePublicFundingQuote(R"({"nonce":"1","actor_states":[]})",senderId,"{}",false).has_value());
    auto bound=field::foreignPrivatePublicFundingQuote(R"({"nonce":"1","actor_states":[]})",senderId,fees,true);
    LOGOS_ASSERT_TRUE(bound.has_value());
    LOGOS_ASSERT_EQ(field::shieldingReviewWithBuffer(*bound,10)->fee.max_fee,std::string("4304"));
    LOGOS_ASSERT_EQ(*field::shieldingNextReserveCeiling(*bound),std::string("4401"));
    auto proof=field::foreignPrivatePublicFundingQuote(R"({"nonce":"1","actor_states":[]})",senderId,fees,false);
    LOGOS_ASSERT_TRUE(proof.has_value());
    LOGOS_ASSERT_EQ(field::shieldingReviewWithBuffer(*proof,10)->fee.max_fee,std::string("5689341"));
    LOGOS_ASSERT_EQ(*field::shieldingNextReserveCeiling(*proof),std::string("5818644"));
}

LOGOS_TEST(foreign_private_account_id_derives_from_both_canonical_receive_keys)
{
    std::string npk,vpk;for(int i=0;i<32;++i)npk+="08";for(int i=0;i<1184;++i)vpk+="01";
    auto id=field::foreignPrivateRecipientIdHex(npk,vpk);
    LOGOS_ASSERT_TRUE(id.has_value());
    LOGOS_ASSERT_EQ(*id,std::string("2376f2496158ccaec452c29f4d121be3313a6a480e59aa23a4d13354ee06e6d7"));
    LOGOS_ASSERT_FALSE(field::foreignPrivateRecipientIdHex(npk,std::string(2368,'f')).has_value());
    LOGOS_ASSERT_FALSE(field::foreignPrivateRecipientIdHex("08",vpk).has_value());
}

LOGOS_TEST(gas_estimates_keep_execution_and_storage_exact)
{
    // Public and generic calls, mixed and privately paid routes, Inbox.
    LOGOS_ASSERT_TRUE(field::estimatedGas("0","554",false)["execution"]=="0");
    LOGOS_ASSERT_TRUE(field::estimatedGas("51","909",false)["execution"]=="51");
    LOGOS_ASSERT_TRUE(field::estimatedGas("51","909",true)["execution"]=="409815");
    LOGOS_ASSERT_TRUE(field::estimatedGas("0","909",true)["storage"]=="909");
    LOGOS_ASSERT_TRUE(field::estimatedGas("18446744073709551615","1",true).is_null());
    LOGOS_ASSERT_TRUE(field::estimatedGas("","1",false).is_null());
    LOGOS_ASSERT_TRUE(field::estimatedGas("0","0",false).is_null());
    LOGOS_ASSERT_TRUE(field::estimatedGas("0","-1",false).is_null());
}

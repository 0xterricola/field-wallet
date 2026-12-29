// SPDX-License-Identifier: MIT OR Apache-2.0
#pragma once
#include "generic_approval_intent.h"
#include "fee_review.h"
namespace field::token_review {
// This checks a *returned attempted submission*, never certifies that
// nothing was sent. An unverifiable declaration remains indeterminate.
// Public maximum is enforced; private reserve is an actual protocol deposit
// and is not a user-defined maximum. The actual positive canonical reserve
// is reconciled against charge+refund later, not compared to an estimate.
inline bool tokenSubmittedFeeMatchesReview(const generic_approval::Review& review,const nlohmann::json& submission){
    if(!generic_approval::reviewValid(review)||!submission.is_object()||!submission.contains("fee"))return false;
    const auto& raw=submission["fee"];const auto fee=detail::parseDeclaredFee(raw);
    const auto payer=detail::base58AccountId(review.identity.signer);
    if(!fee||!payer||raw.size()!=5||fee->payer!=*payer||fee->tip!="0")return false;
    if(review.reserve_only){
        auto actual=detail::parseU128Decimal(fee->reserve);
        return fee->kind==FeeKind::Private&&fee->refund_to.empty()&&raw.contains("refund_to")&&raw["refund_to"].is_null()&&
            generic_approval::canonicalDecimal(fee->reserve)&&actual&&*actual>0&&!raw.contains("gas_limit")&&!raw.contains("max_fee");
    }
    return fee->kind==FeeKind::Public&&fee->gas_limit==std::to_string(review.gas_limit)&&fee->max_fee==review.approved_maximum&&
        !raw.contains("reserve")&&!raw.contains("refund_to");
}
}

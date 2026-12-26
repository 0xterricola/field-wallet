// SPDX-License-Identifier: MIT OR Apache-2.0
#pragma once

#include "token_owned_private_intent.h"
#include "native_fee_buffer.h"

namespace field::token_review {

// Trusted wallet-only preparation request. Program identity is derived from
// the pinned deployment, never selected by a provider or an arbitrary caller.
struct OwnedPrivateRequest {
    uint64_t request_id=0, session_generation=0;
    std::string scope_hash, zone, source, recipient, definition, amount_le16;
    std::string caller_key="wallet:token";
    std::string route=kOwnedPrivateRoute;
};

inline std::optional<OwnedPrivateRequest> requestForReview(const OwnedPrivateIntent& reviewed)
{
    if (!canonicalTerms(reviewed)) return std::nullopt;
    const auto& id=reviewed.root.identity;
    return OwnedPrivateRequest{id.request_id,id.session_generation,id.wallet_scope_hash,
        id.zone,id.signer,reviewed.recipient,reviewed.definition,reviewed.amount_le16,id.caller_key,reviewed.route};
}

// Only a valid publicly paid, unsigned LEZ fee report can produce a review.
// The caller has already verified the actual actor/catalog observations and
// coherent fee state in its locked wallet session.
inline bool applyOwnedPrivateFeeQuote(OwnedPrivateIntent& out,
    const FeeReview& fee, const std::string& balance, unsigned buffer_percent,
    const OwnedPrivateIntent* pinned_review=nullptr,
    uint64_t native_claim_count=0, const std::string& native_claim_amount="0")
{
    const auto payer=detail::base58AccountId(out.payer);
    if(privateSourceRoute(out.route)){
        if(!payer||fee.fee.payer!=*payer||fee.fee.kind!=FeeKind::Private||
            fee.fee.tip!="0"||!fee.fee.refund_to.empty()||native_claim_count>4||
            !isU64Decimal(fee.report.fee_state_height)||!isU64Decimal(fee.report.wire_bytes)||
            !isU64Decimal(fee.report.cycles)||!generic_approval::canonicalDecimal(native_claim_amount)||
            !generic_approval::canonicalDecimal(balance)||
            !isU64Decimal(fee.report.base_fee_exec)||!isU64Decimal(fee.report.base_fee_stor))
            return false;
        const auto reserve=detail::parseU128Decimal(fee.fee.reserve);
        const auto est=detail::parseU128Decimal(fee.report.fee_at_head);
        const auto funds=detail::parseU128Decimal(balance), claims=detail::parseU128Decimal(native_claim_amount);
        const auto headroom=detail::parseU128Decimal(fee.report.headroom_reserve);
        const auto cycles=std::stoull(fee.report.cycles);
        if(!reserve||!*reserve||!est||!*est||*est>*reserve||!funds||!claims||
           *funds>~detail::u128(0)-*claims||*funds+*claims<*reserve||
           cycles>UINT64_MAX-kPrivateVerifyGas||!headroom||*headroom<*reserve)
            return false;
        out.root.height=std::stoull(fee.report.fee_state_height);
        out.root.wire_bytes=std::stoull(fee.report.wire_bytes);
        out.root.gas_limit=cycles+kPrivateVerifyGas;
        out.root.estimated_fee=fee.report.fee_at_head;out.root.reserve_at_head=fee.fee.reserve;
        out.root.approved_maximum.clear();out.root.reserve_only=true;
        out.native_claim_count=native_claim_count;out.native_claim_amount=native_claim_amount;
        out.accepts_reserve_and_claim_scope=true;
        if(pinned_review&&(pinned_review->root.reserve_at_head!=out.root.reserve_at_head||
            pinned_review->root.gas_limit!=out.root.gas_limit||
            pinned_review->root.wire_bytes!=out.root.wire_bytes||
            pinned_review->native_claim_count!=out.native_claim_count||
            pinned_review->native_claim_amount!=out.native_claim_amount))return false;
        return canonicalTerms(out).has_value();
    }
    if (!payer || fee.fee.payer!=*payer || buffer_percent>1000 || fee.fee.kind!=FeeKind::Public ||
        fee.fee.tip!="0" || !isU64Decimal(fee.report.fee_state_height) ||
        !isU64Decimal(fee.fee.gas_limit) || !isU64Decimal(fee.report.wire_bytes) ||
        !isU64Decimal(fee.report.cycles) ||
        !generic_approval::canonicalDecimal(balance) ||
        !shieldingNextReserveCeiling(fee)) return false;
    const uint64_t gas=std::stoull(fee.fee.gas_limit);
    const uint64_t wire=std::stoull(fee.report.wire_bytes);
    const uint64_t height=std::stoull(fee.report.fee_state_height);
    const uint64_t cycles=std::stoull(fee.report.cycles);
    if (gas<kPrivateVerifyGas||cycles>gas-kPrivateVerifyGas||!wire||!height||
        !isU64Decimal(fee.report.base_fee_exec)||!isU64Decimal(fee.report.base_fee_stor))
        return false;
    // Pinned public-funded privacy report's cycles exclude verification.
    // Both the estimated charge and reserve cover the verification increment.
    const detail::u128 estimate_exec=detail::u128(cycles+kPrivateVerifyGas)*
        std::stoull(fee.report.base_fee_exec);
    const detail::u128 estimate_stor=detail::u128(wire)*std::stoull(fee.report.base_fee_stor);
    if(estimate_exec>~detail::u128(0)-estimate_stor||
        nativeFeeDecimal(estimate_exec+estimate_stor)!=fee.report.fee_at_head)return false;
    const auto reserve=detail::parseU128Decimal(fee.report.reserve_at_head);
    if (!reserve||!*reserve) return false;
    std::optional<detail::u128> maximum;
    if (pinned_review) {
        if (fee.fee.max_fee!=pinned_review->root.approved_maximum ||
            gas!=pinned_review->root.gas_limit || wire!=pinned_review->root.wire_bytes ||
            height<pinned_review->root.height) return false;
        maximum=detail::parseU128Decimal(pinned_review->root.approved_maximum);
    } else maximum=bufferedNativeFeeMaximum(fee.report.reserve_at_head,buffer_percent);
    if (!maximum||*maximum<*reserve||
        *maximum>*detail::parseU128Decimal(balance)) return false;
    out.root.height=height;out.root.gas_limit=gas;out.root.wire_bytes=wire;
    out.root.estimated_fee=fee.report.fee_at_head;
    out.root.reserve_at_head=fee.report.reserve_at_head;
    out.root.approved_maximum=nativeFeeDecimal(*maximum);
    return canonicalTerms(out).has_value();
}

} // namespace field::token_review

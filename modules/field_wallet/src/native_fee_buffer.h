#pragma once

#include <optional>
#include <string>

#include "public_fee_safety.h"
#include "account_readiness.h"
#include "private_recipient_keys.h"
#include "zone_binding.h"

namespace field {

// Integer ceiling of reserve * (100 + percent) / 100. Split the reserve
// before multiplication so an intermediate cannot reject a valid result.
inline std::optional<detail::u128> bufferedNativeFeeMaximum(
    const std::string& reserveBaseUnits, unsigned percent)
{
    using detail::u128;
    const auto reserve = detail::parseU128Decimal(reserveBaseUnits);
    if (!reserve.has_value())
        return std::nullopt;
    constexpr u128 maximum = ~static_cast<u128>(0);
    const u128 whole = *reserve / 100;
    const u128 partial = ((*reserve % 100) * percent + 99) / 100;
    if (percent && whole > maximum / percent)
        return std::nullopt;
    const u128 extra = whole * percent;
    if (extra > maximum - partial || *reserve > maximum - (extra + partial))
        return std::nullopt;
    return *reserve + extra + partial;
}

inline std::string nativeFeeDecimal(detail::u128 value)
{
    std::string out;
    do {
        out.push_back(static_cast<char>('0' + value % 10));
        value /= 10;
    } while (value);
    return {out.rbegin(), out.rend()};
}

// Never modify the measured gas or the network report. The selected limit
// is journaled with the quote and is enforced in the final admission call.
inline std::optional<FeeReview> shieldingReviewWithBuffer(
    const FeeReview& quoted, unsigned percent)
{
    if (quoted.fee.kind != FeeKind::Public || quoted.fee.tip != "0")
        return std::nullopt;
    const auto cap = bufferedNativeFeeMaximum(quoted.report.reserve_at_head, percent);
    if (!cap || *cap == 0)
        return std::nullopt;
    FeeReview adjusted = quoted;
    adjusted.fee.max_fee = nativeFeeDecimal(*cap);
    return adjusted;
}

// Pinned LEZ declares gas_limit *including* the private verification gas
// for a publicly paid privacy transaction. Match the reported reserve at
// head before extrapolating this same gas/wire basis to next-block ceilings.
inline std::optional<std::string> shieldingNextReserveCeiling(const FeeReview& review)
{
    using detail::u128;
    if (review.fee.kind != FeeKind::Public || review.fee.tip != "0" ||
        !isU64Decimal(review.fee.gas_limit) || !isU64Decimal(review.report.wire_bytes))
        return std::nullopt;
    const auto gas = std::stoull(review.fee.gas_limit);
    const auto bytes = std::stoull(review.report.wire_bytes);
    if ((gas == 0 && bytes != 489 && bytes != 522) ||
        (gas != 0 && gas < kPrivateVerifyGas) || bytes == 0)
        return std::nullopt;
    const auto combine = [gas, bytes](const std::string& exec, const std::string& stor)
        -> std::optional<u128> {
        if (!isU64Decimal(exec) || !isU64Decimal(stor))
            return std::nullopt;
        const u128 compute = static_cast<u128>(gas) * std::stoull(exec);
        const u128 storage = static_cast<u128>(bytes) * std::stoull(stor);
        if (compute > ~static_cast<u128>(0) - storage)
            return std::nullopt;
        return compute + storage;
    };
    const auto head = combine(review.report.base_fee_exec, review.report.base_fee_stor);
    if (!head || nativeFeeDecimal(*head) != review.report.reserve_at_head)
        return std::nullopt;
    const auto next = combine(review.report.next_base_fee_exec_ceiling, review.report.next_base_fee_stor_ceiling);
    if (!next)
        return std::nullopt;
    return nativeFeeDecimal(*next);
}

// Pinned LEZ 3478211: native public -> regular foreign private pending credit.
// The first send includes a recovery binding and seven dummy actions; a repeat
// send to an existing binding is a one-signer public root-only transfer. Both
// wire shapes are validated with native_foreign_wire_vectors.rs, without keys
// or signing, and differ by the 33-byte initial key at sender nonce zero.
inline std::optional<std::string> foreignPrivateRecipientIdHex(
    const std::string& npk, const std::string& vpk)
{
    auto keys=makePrivateRecipientKeys(npk,vpk);
    if(!keys) return std::nullopt;
    std::string bytes("/LEE/v0.3/AccountId/Private/\0\0\0\0",32);
    auto append=[&](const std::string& hex){
        for(std::size_t i=0;i<hex.size();i+=2) {
            auto nibble=[](char c){return c<='9'?c-'0':c-'a'+10;};
            bytes.push_back(static_cast<char>((nibble(hex[i])<<4)|nibble(hex[i+1])));
        }
    };
    append(keys->npk_hex);append(keys->vpk_hex);
    return sha256Hex(bytes);
}

inline std::optional<FeeReview> foreignPrivatePublicFundingQuote(
    const std::string& sender, const std::string& senderId,
    const std::string& feeState, bool existingBinding)
{
    if(!isLezPublicAccountJson(sender)) return std::nullopt;
    const auto payer=detail::base58AccountId(senderId);
    if(!payer) return std::nullopt;
    const auto state=nlohmann::json::parse(feeState,nullptr,false);
    std::string maxExec,maxStor;
    FeeReview q;
    auto& r=q.report;
    if(!state.is_object()||
        !detail::read(state,"height",r.fee_state_height,isU64Decimal)||
        !detail::read(state,"base_fee_exec",r.base_fee_exec,isU64Decimal)||
        !detail::read(state,"base_fee_stor",r.base_fee_stor,isU64Decimal)||
        !detail::read(state,"next_base_fee_exec_ceiling",r.next_base_fee_exec_ceiling,isU64Decimal)||
        !detail::read(state,"next_base_fee_stor_ceiling",r.next_base_fee_stor_ceiling,isU64Decimal)||
        !detail::read(state,"max_gas_exec",maxExec,isU64Decimal)||
        !detail::read(state,"max_gas_stor",maxStor,isU64Decimal)) return std::nullopt;
    const auto nonce=nlohmann::json::parse(sender)["nonce"].get<std::string>();
    const std::uint64_t gas=existingBinding?0:kPrivateVerifyGas;
    const std::uint64_t wire=(existingBinding?489:236752)+(nonce=="0"?33:0);
    if(gas>std::stoull(maxExec)||wire>std::stoull(maxStor)) return std::nullopt;
    const detail::u128 compute=detail::u128(gas)*std::stoull(r.base_fee_exec);
    const detail::u128 storage=detail::u128(wire)*std::stoull(r.base_fee_stor);
    if(compute>~detail::u128(0)-storage||compute+storage==0)return std::nullopt;
    q.fee.kind=FeeKind::Public;q.fee.payer=*payer;q.fee.tip="0";
    q.fee.gas_limit=std::to_string(gas);q.fee.max_fee=nativeFeeDecimal(compute+storage);
    r.cycles="0";r.wire_bytes=std::to_string(wire);
    r.headroom_blocks="0";r.headroom_reserve="0";
    r.fee_at_head=q.fee.max_fee;r.reserve_at_head=q.fee.max_fee;
    return q;
}

// Reject unrecognized historic shapes (including a generic zero-gas report
// for another private route). The binding can appear/disappear, so the final
// review must match both wire and fee declaration before any submission.
inline bool validForeignPrivatePublicFundingShape(const FeeReview& q)
{
    return q.fee.kind==FeeKind::Public && q.report.cycles=="0" &&
        ((q.fee.gas_limit=="0"&&(q.report.wire_bytes=="489"||q.report.wire_bytes=="522"))||
         (q.fee.gas_limit==std::to_string(kPrivateVerifyGas)&&
          (q.report.wire_bytes=="236752"||q.report.wire_bytes=="236785")));
}

// LEZ 3478211: lez/programs/fee/core/src/assess.rs:35-42 and
// lez/wallet/src/lib.rs:2082,2383. Execution includes proof verification
// once for privacy-preserving transactions. Storage is signed serialized size.
// Display only. Never derive usage from a fee, a rate or a gas limit.
inline nlohmann::json estimatedGas(const std::string& cycles, const std::string& bytes,
                                   bool verifiesProof)
{
    if (!isU64Decimal(cycles) || !isU64Decimal(bytes) || bytes == "0")
        return nullptr;
    const auto cost = verifiesProof ? kPrivateVerifyGas : 0ULL;
    const auto count = std::stoull(cycles);
    if (count > UINT64_MAX - cost) return nullptr;
    return {{"execution", std::to_string(count + cost)}, {"storage", bytes}};
}

struct AdmittedPublicFeeQuote {
    std::string nonce;
    std::string height;
    std::string reserve;
    std::string nextCeiling;
    std::string storageGas;
};

inline std::optional<AdmittedPublicFeeQuote> admittedPublicFeeQuote(
    const std::string& sender, const std::string& recipient,
    const std::string& feeState)
{
    if (!isLezPublicAccountJson(sender) || !isLezPublicAccountJson(recipient))
        return std::nullopt;
    auto fee = nlohmann::json::parse(feeState, nullptr, false);
    std::string height, storage, next, max_storage;
    if (!fee.is_object() || !detail::read(fee, "height", height, isU64Decimal)
        || !detail::read(fee, "base_fee_stor", storage, isU64Decimal)
        || !detail::read(fee, "next_base_fee_stor_ceiling", next, isU64Decimal)
        || !detail::read(fee, "max_gas_stor", max_storage, isU64Decimal))
        return std::nullopt;
    const auto nonce = nlohmann::json::parse(sender)["nonce"].get<std::string>();
    // Pinned LEZ 3478211 Rust signed_wire_bytes and actual charged_bytes
    // agree for a distinct, admitted pair and exactly one Schnorr signer:
    // 178 context + 117 root + 52 nonces + 65 fee + 4 empty evidence
    // + 1 variant + 4 witness vector prefix + 133 signer entry and, at
    // nonce zero only, a 33-byte initial key. No unadmitted case is modeled.
    const auto bytes = 178U + 117U + 52U + 65U + 4U + 1U + 4U + 133U
        + (nonce == "0" ? 33U : 0U);
    if (std::stoull(max_storage) < bytes)
        return std::nullopt;
    const auto reserve = static_cast<detail::u128>(bytes) * std::stoull(storage);
    const auto ceiling = static_cast<detail::u128>(bytes) * std::stoull(next);
    return AdmittedPublicFeeQuote{nonce, height, nativeFeeDecimal(reserve), nativeFeeDecimal(ceiling), std::to_string(bytes)};
}

} // namespace field

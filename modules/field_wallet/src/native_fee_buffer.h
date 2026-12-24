#pragma once

#include <optional>
#include <string>

#include "public_fee_safety.h"
#include "account_readiness.h"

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
    if (gas < kPrivateVerifyGas || bytes == 0)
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

struct AdmittedPublicFeeQuote {
    std::string nonce;
    std::string height;
    std::string reserve;
    std::string nextCeiling;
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
    return AdmittedPublicFeeQuote{nonce, height, nativeFeeDecimal(reserve), nativeFeeDecimal(ceiling)};
}

} // namespace field

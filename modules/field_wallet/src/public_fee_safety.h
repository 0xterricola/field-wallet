#pragma once

// Fee safety for public transfers (fail closed).
//
// Checked at execution, against the stored review and the final dry run,
// which uses the same pinned fee parameters as the submission. Upstream
// contract (docs/BASECAMP_SECURITY.md, "Public transfer fees", with source
// references at LEZ Core bffb708 and LEZ 3478211):
//   - a public max_fee includes the tip;
//   - admission reserves the fee from the payer before the transfer runs,
//     and the unspent reserve is refunded to the payer;
//   - a dry run returns before broadcasting;
//   - pinning gas_limit and max_fee skips upstream simulation on submission;
//   - the public payer is implicit (the sender, as the only signer).
//
// The review age limit and the absolute fee ceiling are explicit policy
// decisions, not upstream protocol limits. An unset value blocks execution;
// the production values below are the approved experimental testnet limits
// (docs/BASECAMP_SECURITY.md, "Approved fee policy").

#include <optional>
#include <string>
#include <vector>

#include "fee_review.h"
#include "transaction_request_store.h"

namespace field {

struct FeeSafetyPolicy {
    // A review whose fee-state height is more than this many blocks behind
    // the final dry run's verified height is stale.
    std::optional<unsigned long long> max_review_age_blocks;
    // The most any public transfer may ever declare as max_fee (u128
    // decimal), independent of what a review proposes.
    std::optional<std::string> absolute_max_fee;
};

// Approved experimental testnet limits, not upstream protocol limits:
//   - a review is usable while its fee-state height is at most 2 blocks
//     behind the final dry run's verified height (0, 1 or 2 behind);
//   - no public transfer may declare a max_fee above 20000 base units,
//     whatever a review proposes.
// Execution additionally stays behind the closed submission switch
// (submission_gate.h).
inline constexpr unsigned long long kApprovedMaxReviewAgeBlocks = 2;
inline constexpr const char* kApprovedAbsoluteMaxFee = "20000";

inline FeeSafetyPolicy productionFeeSafetyPolicy()
{
    FeeSafetyPolicy policy;
    policy.max_review_age_blocks = kApprovedMaxReviewAgeBlocks;
    policy.absolute_max_fee = std::string(kApprovedAbsoluteMaxFee);
    return policy;
}

// Experimental testnet shielding ceiling: 0.01 TestToken.
// Public transfer limits remain unchanged. Unsupported routes receive
// an unapproved policy and cannot inherit either ceiling.
inline constexpr const char* kTestnetShieldingMaxFee = "10000000";

// The routes whose fee is a private fee paid inside the proof by the private
// sender: owned private -> owned private, and deshielding (owned private ->
// owned public; LEZ FFI 54e5ce95 wallet_ffi_transfer_deshielded sends
// PrivateOwned -> PublicNoSign through the same privacy-preserving path).
inline bool usesPrivateSenderFee(TransactionRequestKind kind)
{
    return kind == TransactionRequestKind::PrivateToOwnedPrivateNativeTransfer ||
           kind == TransactionRequestKind::PrivateToPublicNativeTransfer;
}

// Experimental testnet preview policy for the private-sender routes
// (private transfer and deshielding): 0.01 TestToken. Field refuses to submit when the reviewed or the
// final dry run's reserve exceeds it. It is NOT a cap on what the submission
// may hold or charge: upstream re-prices the reserve at submission and
// accepts no maximum for private fees (see privatePreviewFeeSafetyError).
inline constexpr const char* kTestnetPrivateTransferPreviewReserveLimit = "10000000";

inline FeeSafetyPolicy executionFeeSafetyPolicy(TransactionRequestKind kind)
{
    switch (kind) {
    case TransactionRequestKind::PublicNativeTransfer:
    case TransactionRequestKind::TokenInitializeHolding:
        return productionFeeSafetyPolicy();

    case TransactionRequestKind::PublicToOwnedPrivateNativeTransfer: {
        auto policy = productionFeeSafetyPolicy();
        policy.absolute_max_fee = std::string(kTestnetShieldingMaxFee);
        return policy;
    }

    // The private route's preview limit applies to the reviewed and final
    // dry-run reserves only (an experimental policy, not a submission cap).
    case TransactionRequestKind::PrivateToOwnedPrivateNativeTransfer:
    case TransactionRequestKind::PrivateToPublicNativeTransfer: {
        auto policy = productionFeeSafetyPolicy();
        policy.absolute_max_fee = std::string(kTestnetPrivateTransferPreviewReserveLimit);
        return policy;
    }

    default:
        return {};
    }
}

inline bool feeSafetyPolicyApproved(const FeeSafetyPolicy& policy)
{
    return policy.max_review_age_blocks.has_value() &&
           policy.absolute_max_fee.has_value() &&
           isU128Decimal(*policy.absolute_max_fee);
}

namespace detail {

using u128 = unsigned __int128;

inline std::optional<u128> parseU128Decimal(const std::string& value)
{
    if (!isU128Decimal(value))
        return std::nullopt;
    u128 out = 0;
    for (const char c : value)
        out = out * 10 + static_cast<u128>(c - '0');   // bounded by isU128Decimal
    return out;
}

inline std::optional<u128> parseAmountLe16Hex(const std::string& hex)
{
    if (hex.size() != 32)
        return std::nullopt;
    u128 out = 0;
    for (int byte = 15; byte >= 0; --byte) {
        unsigned value = 0;
        for (int nibble = 0; nibble < 2; ++nibble) {
            const char c = hex[static_cast<std::size_t>(byte * 2 + nibble)];
            unsigned digit;
            if (c >= '0' && c <= '9') digit = static_cast<unsigned>(c - '0');
            else if (c >= 'a' && c <= 'f') digit = static_cast<unsigned>(c - 'a' + 10);
            else if (c >= 'A' && c <= 'F') digit = static_cast<unsigned>(c - 'A' + 10);
            else return std::nullopt;
            value = value * 16 + digit;
        }
        out = (out << 8) | value;
    }
    return out;
}

// LEZ Core's canonical text for a 32-byte account id (Bitcoin alphabet,
// one '1' per leading zero byte), as it writes a declared fee's payer.
inline std::optional<std::string> base58AccountId(const std::string& hex64)
{
    static const char kAlphabet[] =
        "123456789ABCDEFGHJKLMNPQRSTUVWXYZabcdefghijkmnopqrstuvwxyz";
    if (hex64.size() != 64)
        return std::nullopt;
    std::vector<unsigned char> bytes;
    for (std::size_t i = 0; i < 64; i += 2) {
        unsigned value = 0;
        for (std::size_t j = i; j < i + 2; ++j) {
            const char c = hex64[j];
            unsigned digit;
            if (c >= '0' && c <= '9') digit = static_cast<unsigned>(c - '0');
            else if (c >= 'a' && c <= 'f') digit = static_cast<unsigned>(c - 'a' + 10);
            else if (c >= 'A' && c <= 'F') digit = static_cast<unsigned>(c - 'A' + 10);
            else return std::nullopt;
            value = value * 16 + digit;
        }
        bytes.push_back(static_cast<unsigned char>(value));
    }
    std::size_t zeros = 0;
    while (zeros < bytes.size() && bytes[zeros] == 0)
        ++zeros;
    std::vector<unsigned char> digits;   // base 58, least significant first
    for (const unsigned char b : bytes) {
        unsigned carry = b;
        for (auto& d : digits) {
            carry += static_cast<unsigned>(d) * 256;
            d = static_cast<unsigned char>(carry % 58);
            carry /= 58;
        }
        while (carry > 0) {
            digits.push_back(static_cast<unsigned char>(carry % 58));
            carry /= 58;
        }
    }
    std::string out(zeros, '1');
    for (auto it = digits.rbegin(); it != digits.rend(); ++it)
        out += kAlphabet[*it];
    return out;
}

} // namespace detail

// Checks a fee review on its own, independent of the (possibly unapproved)
// fee policy: public fee, zero tip, the sender as payer in LEZ Core's
// canonical form, a valid fee-state height, and fee at head <= reserve <=
// max_fee. Used before a preview is persisted and again at execution.
// Owned private -> owned private (LEZ FFI 54e5ce95 lez/wallet/src/lib.rs
// send_privacy_preserving_tx_with_pre_check): the fee is a PrivateFee
// {payer, reserve, tip, refund_to} paid inside the proof. Upstream prices
// the reserve at or above the head fee, capped at the payer's balance, and
// refunds the surplus privately unless refund_to names a public target.
// gas_limit and max_fee do not apply; only headroom_blocks, tip and payer
// can be pinned, and the submission prices its reserve again off a fresh
// quote. Field therefore requires: the sender pays, zero tip, no refund
// target (the surplus returns to the sender privately), the reserve within
// the ceiling, the final dry run's reserve no higher than the reviewed one,
// and a private balance covering amount + reviewed reserve.
inline const char* privatePreviewFeeSafetyError(
    const TransactionRequest& request,
    const FeeReview& review)
{
    if (review.fee.kind != FeeKind::Private)
        return "fee_kind_unsupported";
    if (review.fee.tip != "0")
        return "fee_tip_unsupported";
    if (!review.fee.refund_to.empty())
        return "fee_refund_unsupported";

    const auto sender = detail::base58AccountId(request.account_id);
    if (!sender.has_value() || review.fee.payer != *sender)
        return "fee_payer_mismatch";

    if (review.report.fee_state_height.empty() ||
        !isU64Decimal(review.report.fee_state_height))
        return "fee_state_height_unavailable";

    const auto reserve = detail::parseU128Decimal(review.fee.reserve);
    const auto at_head = detail::parseU128Decimal(review.report.fee_at_head);
    if (!reserve.has_value() || !at_head.has_value() || *reserve == 0 ||
        *at_head > *reserve)
        return "fee_reserve_inconsistent";

    return nullptr;
}

inline const char* privateReviewedFeeSafetyError(
    const TransactionRequest& request,
    const FeeReview& reviewed,
    const FeeSafetyPolicy& policy)
{
    if (!feeSafetyPolicyApproved(policy))
        return "fee_policy_unapproved";
    if (const char* error = privatePreviewFeeSafetyError(request, reviewed))
        return error;

    const auto reserve = detail::parseU128Decimal(reviewed.fee.reserve);
    const auto ceiling = detail::parseU128Decimal(*policy.absolute_max_fee);
    if (!reserve.has_value() || !ceiling.has_value())
        return "fee_invalid";
    if (*reserve > *ceiling)
        return "fee_exceeds_ceiling";
    return nullptr;
}

// After the final dry run with the pinned parameters; `sender_balance` is
// LEZ Core's decimal private balance of the sender.
inline const char* privateFeeSafetyError(
    const TransactionRequest& request,
    const FeeReview& reviewed,
    const FeeReview& fresh,
    const std::string& sender_balance,
    const FeeSafetyPolicy& policy)
{
    if (const char* error = privateReviewedFeeSafetyError(request, reviewed, policy))
        return error;

    if (fresh.fee.kind != FeeKind::Private || fresh.fee.tip != "0" ||
        !fresh.fee.refund_to.empty())
        return "fee_review_changed";
    if (fresh.fee.payer != reviewed.fee.payer)
        return "fee_payer_mismatch";

    if (fresh.report.fee_state_height.empty() ||
        !isU64Decimal(fresh.report.fee_state_height))
        return "fee_state_height_unavailable";
    if (isReviewStale(reviewed, std::stoull(fresh.report.fee_state_height),
                      *policy.max_review_age_blocks))
        return "fee_review_stale";

    const auto reviewed_reserve = detail::parseU128Decimal(reviewed.fee.reserve);
    const auto fresh_reserve = detail::parseU128Decimal(fresh.fee.reserve);
    const auto at_head = detail::parseU128Decimal(fresh.report.fee_at_head);
    if (!reviewed_reserve.has_value() || !fresh_reserve.has_value() ||
        !at_head.has_value() || *at_head > *fresh_reserve)
        return "fee_reserve_inconsistent";
    if (*fresh_reserve > *reviewed_reserve)
        return "fee_exceeds_review";

    const auto amount = detail::parseAmountLe16Hex(request.amount_le16_hex);
    const auto balance = detail::parseU128Decimal(sender_balance);
    if (!amount.has_value() || !balance.has_value())
        return "balance_unavailable";
    const detail::u128 kMax = ~static_cast<detail::u128>(0);
    if (*amount > kMax - *reviewed_reserve)
        return "amount_overflow";
    if (*amount + *reviewed_reserve > *balance)
        return "insufficient_balance_for_fee";
    return nullptr;
}

inline const char* previewFeeSafetyError(
    const TransactionRequest& request,
    const FeeReview& review)
{
    if (usesPrivateSenderFee(request.kind))
        return privatePreviewFeeSafetyError(request, review);
    if (review.fee.kind != FeeKind::Public)
        return "fee_kind_unsupported";
    if (review.fee.tip != "0")
        return "fee_tip_unsupported";

    const auto sender = detail::base58AccountId(request.account_id);
    if (!sender.has_value() || review.fee.payer != *sender)
        return "fee_payer_mismatch";

    if (review.report.fee_state_height.empty() ||
        !isU64Decimal(review.report.fee_state_height))
        return "fee_state_height_unavailable";

    const auto max_fee = detail::parseU128Decimal(review.fee.max_fee);
    const auto reserve = detail::parseU128Decimal(review.report.reserve_at_head);
    const auto at_head = detail::parseU128Decimal(review.report.fee_at_head);
    if (!max_fee.has_value() || !reserve.has_value() || !at_head.has_value() ||
        *reserve > *max_fee || *at_head > *reserve)
        return "fee_reserve_inconsistent";

    return nullptr;
}

// Checks on a stored review before the final dry run: an approved fee
// policy, the review checks above, and max_fee within the ceiling.
inline const char* reviewedFeeSafetyError(
    const TransactionRequest& request,
    const FeeReview& reviewed,
    const FeeSafetyPolicy& policy)
{
    if (usesPrivateSenderFee(request.kind))
        return privateReviewedFeeSafetyError(request, reviewed, policy);
    if (!feeSafetyPolicyApproved(policy))
        return "fee_policy_unapproved";
    if (const char* error = previewFeeSafetyError(request, reviewed))
        return error;

    const auto max_fee = detail::parseU128Decimal(reviewed.fee.max_fee);
    const auto ceiling = detail::parseU128Decimal(*policy.absolute_max_fee);
    if (!max_fee.has_value() || !ceiling.has_value())
        return "fee_invalid";
    if (*max_fee > *ceiling)
        return "fee_exceeds_ceiling";

    return nullptr;
}

// Full check after the final dry run (same pinned parameters as the
// submission) and a balance read. `sender_balance` is LEZ Core's decimal
// public balance of the sender.
inline const char* publicFeeSafetyError(
    const TransactionRequest& request,
    const FeeReview& reviewed,
    const FeeReview& fresh,
    const std::string& sender_balance,
    const FeeSafetyPolicy& policy)
{
    if (usesPrivateSenderFee(request.kind))
        return privateFeeSafetyError(request, reviewed, fresh, sender_balance, policy);
    if (const char* error = reviewedFeeSafetyError(request, reviewed, policy))
        return error;

    // The final dry run must declare exactly the pinned fee.
    if (fresh.fee.kind != FeeKind::Public || fresh.fee.tip != "0")
        return "fee_review_changed";
    if (fresh.fee.payer != reviewed.fee.payer)
        return "fee_payer_mismatch";
    if (fresh.fee.gas_limit != reviewed.fee.gas_limit ||
        fresh.fee.max_fee != reviewed.fee.max_fee)
        return "fee_review_changed";

    // Freshness against the final dry run's own fee-state height. A missing
    // height on either side fails closed (the review's was checked above).
    if (fresh.report.fee_state_height.empty() ||
        !isU64Decimal(fresh.report.fee_state_height))
        return "fee_state_height_unavailable";
    if (isReviewStale(reviewed, std::stoull(fresh.report.fee_state_height),
                      *policy.max_review_age_blocks))
        return "fee_review_stale";

    // What admission holds now must fit under the reviewed maximum.
    const auto max_fee = detail::parseU128Decimal(reviewed.fee.max_fee);
    const auto reserve = detail::parseU128Decimal(fresh.report.reserve_at_head);
    const auto at_head = detail::parseU128Decimal(fresh.report.fee_at_head);
    if (!max_fee.has_value() || !reserve.has_value() || !at_head.has_value() ||
        *reserve > *max_fee || *at_head > *reserve)
        return "fee_reserve_inconsistent";

    // The sender pays both: amount + max_fee, without overflow.
    const bool token_init =
        request.kind == TransactionRequestKind::TokenInitializeHolding;

    if (token_init && !isValidTokenInitializationRequest(request))
        return "wallet_request_invalid";

    const auto amount = token_init
        ? std::optional<detail::u128>{0}
        : detail::parseAmountLe16Hex(request.amount_le16_hex);
    const auto balance = detail::parseU128Decimal(sender_balance);
    if (!amount.has_value() || !balance.has_value())
        return "balance_unavailable";
    const detail::u128 kMax = ~static_cast<detail::u128>(0);
    if (*amount > kMax - *max_fee)
        return "amount_overflow";
    if (*amount + *max_fee > *balance)
        return "insufficient_balance_for_fee";

    return nullptr;
}

} // namespace field

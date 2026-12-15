#pragma once

// Fee safety (fail closed, consent based).
//
// Field shows the user what a transaction will cost and the user decides
// whether it is worthwhile. Field imposes no fee ceiling, reserve limit or
// review age of its own: the user's confirmation of a reviewed fee is the
// approval. What Field enforces is that the transaction it submits is the
// one the user reviewed, at no more than the reviewed terms, and that it can
// actually execute. Checked at execution against the stored review and the
// final dry run, which uses the same pinned fee parameters as the submission.
//
// Upstream contract (docs/BASECAMP_SECURITY.md, "Transaction fees"; LEZ FFI
// 54e5ce95b, LEZ Core 691c504):
//   - Public fee (public transfers, shielding, token initialization and transfer): the
//     declared max_fee includes the tip and is an enforceable cap. Admission
//     (lez/sequencer/core/src/fees.rs screen) requires only that the payer
//     can fund the fee reserve, priced at the block's opening fee state and
//     never above max_fee; the unspent reserve is refunded. An action that
//     then cannot fund its own debit reverts and still pays its fee
//     (lez/wallet/src/fees.rs DryRunReport::Public::revert_reason).
//   - Private fee (private transfer, deshielding): a reserve paid inside the
//     proof by the private sender, plus the tip. It is NOT a maximum: the
//     submission prices it again off a fresh quote as
//     min(headroom_reserve, balance).max(fee_at_head) and re-proves it if
//     the sequencer prices the head above it (lez/wallet/src/lib.rs
//     send_privacy_preserving_tx_with_pre_check); the surplus over the
//     charged fee and tip is refunded privately to the payer.
//   - Tips are u64 values on both kinds (FeeParams::tip).
//   - A dry run returns before broadcasting; pinning gas_limit and max_fee
//     skips upstream simulation on a public submission.
//
// Field therefore checks, per route:
//   - the route is one this build knows how to price (unknown kinds fail
//     closed: fee_route_unsupported);
//   - the fee kind matches the route, the sender pays (canonical id), the
//     tip is the u64 tip the user chose, a private fee has no public refund
//     target, and fee at head <= reserve (<= max_fee for a public fee);
//   - at the final dry run: the same kind, payer and tip; for a public fee
//     exactly the pinned gas_limit and max_fee; for a private fee a reserve
//     no higher than reviewed. Anything else returns the request to Pending
//     for a new review and confirmation;
//   - the fee-state height never moves backwards between review and final
//     dry run (fee_state_regressed);
//   - the sender can fund the transaction as upstream executes it:
//     public native transfer: amount + max_fee <= public balance, the only bound that rules
//     out a charged revert if base fees rise up to the reviewed maximum;
//     token operation: max_fee <= public balance; token quantity is checked
//     independently against the sender's token holding;
//     private: amount + final dry-run reserve <= private balance, because
//     upstream clamps the reserve to the balance (not to balance - amount),
//     so a larger sum fails while proving, an outcome Field cannot classify
//     as unsent.

#include <optional>
#include <string>
#include <vector>

#include "fee_review.h"
#include "transaction_request_store.h"

namespace field {

// Whether Field knows how to review and pin the fee of a route. There is no
// per-route fee ceiling or approval step: a supported route is priced by
// its dry run and approved by the user's confirmation.
struct FeeSafetyPolicy {
    bool route_supported = false;
};

// The routes whose fee is a private fee paid inside the proof by the private
// sender: owned private -> owned private, and deshielding (owned private ->
// owned public; LEZ FFI 54e5ce95 wallet_ffi_transfer_deshielded sends
// PrivateOwned -> PublicNoSign through the same privacy-preserving path).
inline bool usesPrivateSenderFee(TransactionRequestKind kind)
{
    return kind == TransactionRequestKind::PrivateToOwnedPrivateNativeTransfer ||
           kind == TransactionRequestKind::PrivateToPublicNativeTransfer;
}

inline FeeSafetyPolicy executionFeeSafetyPolicy(TransactionRequestKind kind)
{
    switch (kind) {
    case TransactionRequestKind::PublicNativeTransfer:
    case TransactionRequestKind::TokenInitializeHolding:
    case TransactionRequestKind::TokenTransfer:
    case TransactionRequestKind::PublicToOwnedPrivateNativeTransfer:
    case TransactionRequestKind::PrivateToOwnedPrivateNativeTransfer:
    case TransactionRequestKind::PrivateToPublicNativeTransfer:
        return {true};
    }
    return {};
}

inline bool feeRouteSupported(const FeeSafetyPolicy& policy)
{
    return policy.route_supported;
}

// A tip the user may choose: a canonical u64 decimal (upstream FeeParams::tip
// is a u64). Zero is the default.
inline bool isValidTip(const std::string& tip)
{
    return isU64Decimal(tip);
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

// Checks a fee review on its own, before it is persisted and again at
// execution. `requested_tip` is the tip the user chose for this review; the
// review must declare exactly it. Owned private -> owned private and
// deshielding pay a PrivateFee {payer, reserve, tip, refund_to} inside the
// proof; gas_limit and max_fee do not apply, and only headroom_blocks, tip
// and payer are pinned. Field requires the sender to pay and no public
// refund target (a public target would link the transaction to it; the
// surplus returns to the sender privately).
inline const char* privatePreviewFeeSafetyError(
    const TransactionRequest& request,
    const FeeReview& review,
    const std::string& requested_tip)
{
    if (review.fee.kind != FeeKind::Private)
        return "fee_kind_unsupported";
    if (!isValidTip(review.fee.tip) || review.fee.tip != requested_tip)
        return "fee_tip_mismatch";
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

inline const char* publicPreviewFeeSafetyError(
    const TransactionRequest& request,
    const FeeReview& review,
    const std::string& requested_tip)
{
    if (review.fee.kind != FeeKind::Public)
        return "fee_kind_unsupported";
    if (!isValidTip(review.fee.tip) || review.fee.tip != requested_tip)
        return "fee_tip_mismatch";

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

inline const char* previewFeeSafetyError(
    const TransactionRequest& request,
    const FeeReview& review,
    const std::string& requested_tip)
{
    if (!feeRouteSupported(executionFeeSafetyPolicy(request.kind)))
        return "fee_route_unsupported";
    return usesPrivateSenderFee(request.kind)
        ? privatePreviewFeeSafetyError(request, review, requested_tip)
        : publicPreviewFeeSafetyError(request, review, requested_tip);
}

// Checks on a stored review before the final dry run: a supported route and
// the review checks above, with the tip the user confirmed in the review.
inline const char* reviewedFeeSafetyError(
    const TransactionRequest& request,
    const FeeReview& reviewed,
    const FeeSafetyPolicy& policy)
{
    if (!feeRouteSupported(policy))
        return "fee_route_unsupported";
    return previewFeeSafetyError(request, reviewed, reviewed.fee.tip);
}

// The final dry run's fee state must not be older than the review's: a
// height that moved backwards means the chain view changed under the review.
// A missing height fails closed. There is no maximum age: an older review is
// still the user's approval of terms the final dry run must not exceed.
inline const char* feeStateHeightError(const FeeReview& reviewed, const FeeReview& fresh)
{
    if (fresh.report.fee_state_height.empty() ||
        !isU64Decimal(fresh.report.fee_state_height) ||
        reviewed.report.fee_state_height.empty() ||
        !isU64Decimal(reviewed.report.fee_state_height))
        return "fee_state_height_unavailable";
    if (std::stoull(fresh.report.fee_state_height) <
        std::stoull(reviewed.report.fee_state_height))
        return "fee_state_regressed";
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
    if (const char* error = reviewedFeeSafetyError(request, reviewed, policy))
        return error;

    if (fresh.fee.kind != FeeKind::Private || fresh.fee.tip != reviewed.fee.tip ||
        !fresh.fee.refund_to.empty())
        return "fee_review_changed";
    if (fresh.fee.payer != reviewed.fee.payer)
        return "fee_payer_mismatch";
    if (const char* error = feeStateHeightError(reviewed, fresh))
        return error;

    const auto reviewed_reserve = detail::parseU128Decimal(reviewed.fee.reserve);
    const auto fresh_reserve = detail::parseU128Decimal(fresh.fee.reserve);
    const auto at_head = detail::parseU128Decimal(fresh.report.fee_at_head);
    if (!reviewed_reserve.has_value() || !fresh_reserve.has_value() ||
        !at_head.has_value() || *fresh_reserve == 0 || *at_head > *fresh_reserve)
        return "fee_reserve_inconsistent";
    if (*fresh_reserve > *reviewed_reserve)
        return "fee_exceeds_review";

    // Upstream proves amount and reserve from the same private balance and
    // clamps the reserve only to the whole balance: amount + reserve above
    // it fails while proving. The final dry run's reserve is the closest
    // estimate of what the submission reserves.
    const auto amount = detail::parseAmountLe16Hex(request.amount_le16_hex);
    const auto balance = detail::parseU128Decimal(sender_balance);
    if (!amount.has_value() || !balance.has_value())
        return "balance_unavailable";
    const detail::u128 kMax = ~static_cast<detail::u128>(0);
    if (*amount > kMax - *fresh_reserve)
        return "amount_overflow";
    if (*amount + *fresh_reserve > *balance)
        return "insufficient_balance_for_fee";
    return nullptr;
}

// Full check after the final dry run (same pinned parameters as the
// submission) and a balance read. `sender_balance` is LEZ Core's decimal
// balance of the sender: private for the private-sender routes, otherwise
// public.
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
    if (fresh.fee.kind != FeeKind::Public || fresh.fee.tip != reviewed.fee.tip)
        return "fee_review_changed";
    if (fresh.fee.payer != reviewed.fee.payer)
        return "fee_payer_mismatch";
    if (fresh.fee.gas_limit != reviewed.fee.gas_limit ||
        fresh.fee.max_fee != reviewed.fee.max_fee)
        return "fee_review_changed";
    if (const char* error = feeStateHeightError(reviewed, fresh))
        return error;

    // What admission holds now must fit under the reviewed maximum.
    const auto max_fee = detail::parseU128Decimal(reviewed.fee.max_fee);
    const auto reserve = detail::parseU128Decimal(fresh.report.reserve_at_head);
    const auto at_head = detail::parseU128Decimal(fresh.report.fee_at_head);
    if (!max_fee.has_value() || !reserve.has_value() || !at_head.has_value() ||
        *reserve > *max_fee || *at_head > *reserve)
        return "fee_reserve_inconsistent";

    const bool token_init =
        request.kind == TransactionRequestKind::TokenInitializeHolding;
    if (token_init && !isValidTokenInitializationRequest(request))
        return "wallet_request_invalid";
    const bool token_transfer =
        request.kind == TransactionRequestKind::TokenTransfer;
    if (token_transfer && !isValidTokenTransferRequest(request))
        return "wallet_request_invalid";

    // Admission needs only the reserve, but a debit the balance cannot fund
    // after the fee is held reverts and still pays the fee. amount + max_fee
    // is the reviewed maximum debit; covering it rules that out.
    // A token transfer debits the token holding, not the native fee payer.
    // Its exact u128 token balance is checked separately against both
    // holdings immediately before submission.
    const auto amount = (token_init || token_transfer)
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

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
// Field sets no fee ceiling and no review age of its own. For public native
// transfers and shielding, the user's approval of the reviewed fee is the
// only fee term: execution pins that review's gas limit and max_fee, LEZ
// never charges above the declared max_fee (a publicly paid privacy
// transaction is charged like a public one), and any change, or a network
// fee now above the approved maximum, sends nothing and needs a fresh review.

#include <optional>
#include <string>
#include <vector>

#include "fee_review.h"
#include "transaction_request_store.h"

namespace field {

struct FeeSafetyPolicy {
    // True only for a route whose sole fee terms are the user's approved
    // review. There is no other kind of fee policy.
    bool user_approved_terms_only = false;
};

// Public native transfers, shielding and the wallet-owned private-sender
// routes (owned private -> owned private, deshielding): only the reviewed fee
// the user approves. Unsupported routes receive an unapproved policy.
inline FeeSafetyPolicy userApprovedFeePolicy()
{
    FeeSafetyPolicy policy;
    policy.user_approved_terms_only = true;
    return policy;
}

inline FeeSafetyPolicy executionFeeSafetyPolicy(TransactionRequestKind kind)
{
    switch (kind) {
    case TransactionRequestKind::PublicNativeTransfer:
    case TransactionRequestKind::PublicToOwnedPrivateNativeTransfer:
    case TransactionRequestKind::PrivateToOwnedPrivateNativeTransfer:
    case TransactionRequestKind::PrivateToPublicNativeTransfer:
    case TransactionRequestKind::PublicToForeignPrivateNativeTransfer:
    case TransactionRequestKind::PrivateToForeignPrivateNativeTransfer:
    case TransactionRequestKind::PrivateToForeignPublicNativeTransfer:
        return userApprovedFeePolicy();

    default:
        return {};
    }
}

inline bool feeSafetyPolicyApproved(const FeeSafetyPolicy& policy)
{
    return policy.user_approved_terms_only;
}

// The routes whose fee is a private fee paid inside the proof by the private
// sender: owned private -> owned private, and deshielding (owned private ->
// owned public; LEZ wallet_ffi_transfer_deshielded sends PrivateOwned ->
// PublicNoSign through the same privacy-preserving path).
//
// A private fee is {payer, reserve, tip, refund_to}. Its reserve is NOT a
// maximum: the submission prices it again off a fresh quote as
// min(headroom_reserve, balance).max(fee_at_head) and refunds the surplus
// over the charged fee privately to the payer (LEZ 3478211
// lez/wallet/src/lib.rs send_privacy_preserving_tx_with_pre_check). Field
// sets no ceiling of its own: the user approves the reviewed reserve, the
// final dry run must not reserve more, and the sender's private balance must
// cover amount + that reserve.
inline bool usesPrivateSenderFee(TransactionRequestKind kind)
{
    return kind == TransactionRequestKind::PrivateToOwnedPrivateNativeTransfer ||
           kind == TransactionRequestKind::PrivateToPublicNativeTransfer ||
           kind == TransactionRequestKind::PrivateToForeignPrivateNativeTransfer ||
           kind == TransactionRequestKind::PrivateToForeignPublicNativeTransfer;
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

// A private-sender review on its own: private fee, zero tip, the sender as
// payer in LEZ Core's canonical form, no public refund target (it would link
// the transaction to that account; the surplus returns to the sender
// privately), a valid fee-state height and 0 < fee at head <= reserve.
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

// Checks a fee review on its own, independent of the (possibly unapproved)
// fee policy: public fee, zero tip, the sender as payer in LEZ Core's
// canonical form, a valid fee-state height, and fee at head <= reserve <=
// max_fee. Private-sender routes are checked as private fees above. Used
// before a preview is persisted and again at execution.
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
// policy and the review checks above. The reviewed max_fee is the user's.
inline const char* reviewedFeeSafetyError(
    const TransactionRequest& request,
    const FeeReview& reviewed,
    const FeeSafetyPolicy& policy)
{
    if (!feeSafetyPolicyApproved(policy))
        return "fee_policy_unapproved";
    if (const char* error = previewFeeSafetyError(request, reviewed))
        return error;

    if (!usesPrivateSenderFee(request.kind) &&
        !detail::parseU128Decimal(reviewed.fee.max_fee).has_value())
        return "fee_invalid";

    return nullptr;
}

// Private-sender routes after the final dry run with the pinned parameters
// (headroom, zero tip, the sender as payer) and a read of the sender's
// private balance: the same fee kind, payer and tip, no refund target, a fee
// state no older than the review's, a reserve no higher than the reviewed one
// the user approved, and amount + that reserve within the private balance
// (upstream proves both from the same balance and clamps the reserve only to
// the whole balance, so a larger sum fails while proving).
inline const char* privateFeeSafetyError(
    const TransactionRequest& request,
    const FeeReview& reviewed,
    const FeeReview& fresh,
    const std::string& sender_balance,
    const FeeSafetyPolicy& policy)
{
    if (const char* error = reviewedFeeSafetyError(request, reviewed, policy))
        return error;

    if (fresh.fee.kind != FeeKind::Private || fresh.fee.tip != "0" ||
        !fresh.fee.refund_to.empty())
        return "fee_review_changed";
    if (fresh.fee.payer != reviewed.fee.payer)
        return "fee_payer_mismatch";

    if (fresh.report.fee_state_height.empty() ||
        !isU64Decimal(fresh.report.fee_state_height))
        return "fee_state_height_unavailable";
    if (std::stoull(fresh.report.fee_state_height) <
        std::stoull(reviewed.report.fee_state_height))
        return "fee_state_regressed";

    const auto reviewed_reserve = detail::parseU128Decimal(reviewed.fee.reserve);
    const auto fresh_reserve = detail::parseU128Decimal(fresh.fee.reserve);
    const auto at_head = detail::parseU128Decimal(fresh.report.fee_at_head);
    if (!reviewed_reserve.has_value() || !fresh_reserve.has_value() ||
        !at_head.has_value() || *fresh_reserve == 0 || *at_head > *fresh_reserve)
        return "fee_reserve_inconsistent";
    if (*fresh_reserve > *reviewed_reserve)
        return "fee_exceeds_review";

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

    // The final dry run must report the fee state it was priced at (the
    // review's height was checked above). There is no age limit: an older
    // review is still the user's approval of terms the final dry run must
    // not exceed. But the final dry run is only a fresh check if its fee
    // state is at least as new as the review's: a lower height means the
    // chain view went backwards (a lagging or rolled-back node, or a
    // different chain), so its reserve is not current and cannot confirm
    // the approval. Nothing is sent; the request needs a fresh review.
    if (fresh.report.fee_state_height.empty() ||
        !isU64Decimal(fresh.report.fee_state_height))
        return "fee_state_height_unavailable";
    if (std::stoull(fresh.report.fee_state_height) <
        std::stoull(reviewed.report.fee_state_height))
        return "fee_state_regressed";

    // What admission holds now must fit under the reviewed maximum; above it,
    // the current fee is outside what the user approved.
    const auto max_fee = detail::parseU128Decimal(reviewed.fee.max_fee);
    const auto reserve = detail::parseU128Decimal(fresh.report.reserve_at_head);
    const auto at_head = detail::parseU128Decimal(fresh.report.fee_at_head);
    if (!max_fee.has_value() || !reserve.has_value() || !at_head.has_value() ||
        *at_head > *reserve)
        return "fee_reserve_inconsistent";
    if (*reserve > *max_fee)
        return "fee_exceeds_review";

    // The sender pays both: amount + max_fee, without overflow.
    const auto amount = detail::parseAmountLe16Hex(request.amount_le16_hex);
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

// Execution binds the approval to the reviewed request: Public Send needs
// its unsigned review and exactly the maximum the user approved; any other
// route must not carry an approved maximum. Payer, recipient and amount are
// bound by the journaled request itself (executionRequestUnchanged).
inline const char* approvedMaximumBindingError(
    const TransactionRequest& request,
    const std::string* approved_max_fee)
{
    if (request.kind != TransactionRequestKind::PublicNativeTransfer)
        return approved_max_fee ? "execution_route_unsupported" : nullptr;
    if (!request.user_maximum_review.has_value())
        return "fee_review_required";
    if (approved_max_fee == nullptr)
        return "approved_maximum_required";
    if (*approved_max_fee != request.user_maximum_review->max_fee)
        return "approved_maximum_mismatch";
    return nullptr;
}

// Public Send reviewed without signing: the approved maximum must be a
// well-formed review of this request (sender as payer) and the sender must
// cover amount + maximum. Checked at review and again immediately before the
// single submission, from an unsigned balance read.
inline const char* userMaximumReviewError(
    const TransactionRequest& request,
    const UserMaximumReview& review,
    const std::string& sender_balance)
{
    if (request.kind != TransactionRequestKind::PublicNativeTransfer ||
        request.account_kind != AccountKind::Public)
        return "fee_route_unsupported";
    if (!isUserMaximumFee(review.max_fee))
        return "fee_maximum_invalid";
    if (!userMaximumReviewValid(review))
        return "fee_review_invalid";

    const auto sender = detail::base58AccountId(request.account_id);
    if (!sender.has_value() || review.payer != *sender)
        return "fee_payer_mismatch";

    const auto amount = detail::parseAmountLe16Hex(request.amount_le16_hex);
    const auto max_fee = detail::parseU128Decimal(review.max_fee);
    const auto balance = detail::parseU128Decimal(sender_balance);
    if (!amount.has_value() || !max_fee.has_value() || !balance.has_value())
        return "balance_unavailable";
    const detail::u128 kMax = ~static_cast<detail::u128>(0);
    if (*amount > kMax - *max_fee)
        return "amount_overflow";
    if (*amount + *max_fee > *balance)
        return "insufficient_balance_for_fee";
    return nullptr;
}

} // namespace field

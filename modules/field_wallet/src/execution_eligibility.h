#pragma once

// Execution eligibility policy (fail closed).
//
// Eligible native routes are wallet-originated software transfers from
// public accounts to public accounts or owned private accounts, and from an
// owned private account to another owned private account or (deshielding)
// to an owned public account already in the public state.
// All other native routes are refused before execution-related LEZ
// calls, including the fee re-check dry run:
//
//   - provider (dApp) execution, from either execution entry point;
//   - Keycard execution, by entry point or by persisted signing source;
//   - provider requests of the private-source kinds, which keep their
//     proposal shape and are refused by origin;
//   - any transaction kind not listed in supportedExecutionRoute(),
//     including values this build does not know.
//
// This policy only narrows what may run. It does not open submission: the
// master switch (submission_gate.h) stays closed and is checked first, and
// caller authorization, wallet and zone binding, account ownership, fee
// review, durable persistence and quarantine checks all still apply.
//
// A request passes only as an EligibleExecution, which the submit path takes
// by type, so no other code can reach the LEZ submission call.

#include <optional>

#include "submission_gate.h"
#include "transaction_request_store.h"

namespace field {

// Wallet-owned shielding is eligible for guarded testnet execution. The
// loopback devnet demo allows Public Send only.
inline constexpr bool kShieldingSubmissionEnabled = !kLocalDevnetBuild || kLocalDevnetAllRoutes;

// Wallet-owned owned-private -> owned-private transfers and deshielding
// (owned private -> owned public), with the fee paid inside the proof by the
// sender, are eligible for guarded testnet execution, behind the master
// switch and the isolated testnet authorization like every other route
// (docs/RELEASE_CAPABILITIES.md records their evidence). Like shielding,
// they stay off in the loopback devnet demo, which allows Public Send only.
inline constexpr bool kPrivateTransferSubmissionEnabled = !kLocalDevnetBuild || kLocalDevnetAllRoutes;
inline constexpr bool kDeshieldingSubmissionEnabled = !kLocalDevnetBuild || kLocalDevnetAllRoutes;

// Wallet-owned sends to another user's account (foreign_transfer.h): to a
// foreign private account by its receive keys (from public or owned private)
// and deshielding to another user's admitted public account. Same guards as
// the owned routes (user-approved fee review, one execution, unknown
// outcomes never resent); off in the loopback devnet demo like them.
inline constexpr bool kForeignPrivateSendSubmissionEnabled = !kLocalDevnetBuild || kLocalDevnetAllRoutes;
inline constexpr bool kForeignDeshieldingSubmissionEnabled = !kLocalDevnetBuild || kLocalDevnetAllRoutes;

// The explicit allowlist of execution routes. New kinds are refused until
// they are added here deliberately.
inline bool supportedExecutionRoute(TransactionRequestKind kind)
{
    switch (kind) {
    case TransactionRequestKind::PublicNativeTransfer:
        return true;
    case TransactionRequestKind::PrivateToPublicNativeTransfer:
        return kDeshieldingSubmissionEnabled;
    case TransactionRequestKind::PrivateToOwnedPrivateNativeTransfer:
        return kPrivateTransferSubmissionEnabled;
    case TransactionRequestKind::PublicToForeignPrivateNativeTransfer:
    case TransactionRequestKind::PrivateToForeignPrivateNativeTransfer:
        return kForeignPrivateSendSubmissionEnabled;
    case TransactionRequestKind::PrivateToForeignPublicNativeTransfer:
        return kForeignDeshieldingSubmissionEnabled;
    case TransactionRequestKind::PublicProgramCallReview:
        // Review only: official lez_core 0.8.1 cannot carry the signer's
        // authorization for a public program call.
        return false;
    case TransactionRequestKind::PublicToOwnedPrivateNativeTransfer:
        return kShieldingSubmissionEnabled;
    }
    return false;
}

// Refusal code, or nullptr when the request may run. `entry_origin` is the
// origin the calling entry point executes for; `keycard_entry` is true for
// the *_keycard entry points.
inline const char* executionEligibilityError(
    const TransactionRequest& request,
    TransactionOrigin entry_origin,
    bool keycard_entry)
{
    if (entry_origin != TransactionOrigin::Wallet ||
        request.origin != TransactionOrigin::Wallet)
        return "provider_execution_unsupported";

    if (keycard_entry || request.signing_source == SigningSource::Keycard)
        return "keycard_execution_unsupported";

    if (request.signing_source != SigningSource::Software)
        return "signing_source_unsupported";

    if (!supportedExecutionRoute(request.kind))
        return "execution_route_unsupported";

    // The private-source routes: owned private to owned private, and owned
    // private to owned public (deshielding).
    if (request.kind == TransactionRequestKind::PrivateToOwnedPrivateNativeTransfer)
        return isValidWalletPrivateTransferRequest(request)
            ? nullptr : "wallet_request_invalid";
    if (request.kind == TransactionRequestKind::PrivateToPublicNativeTransfer)
        return isValidWalletDeshieldingRequest(request)
            ? nullptr : "wallet_request_invalid";
    if (request.kind == TransactionRequestKind::PublicToForeignPrivateNativeTransfer ||
        request.kind == TransactionRequestKind::PrivateToForeignPrivateNativeTransfer)
        return isValidWalletForeignPrivateRequest(request)
            ? nullptr : "wallet_request_invalid";
    if (request.kind == TransactionRequestKind::PrivateToForeignPublicNativeTransfer)
        return isValidWalletForeignDeshieldingRequest(request)
            ? nullptr : "wallet_request_invalid";

    if (request.account_kind != AccountKind::Public)
        return "execution_route_unsupported";

    if (request.kind == TransactionRequestKind::PublicToOwnedPrivateNativeTransfer)
        return isValidWalletShieldingRequest(request)
            ? nullptr : "wallet_request_invalid";

    return nullptr;
}

// The account kinds a software-signed wallet request needs in the current
// owned inventory: a public sender for public sends and shielding, a private
// sender for the private-source routes, an owned private recipient for an
// owned private transfer and an owned public recipient for deshielding.
inline const char* softwareExecutionAccountKindError(
    const TransactionRequest& request,
    std::optional<AccountKind> source,
    std::optional<AccountKind> destination)
{
    // Foreign sends: the sender must be owned with the route's kind; the
    // recipient must NOT be one of this wallet's accounts (an owned
    // recipient takes the owned route). A foreign private recipient has no
    // account id here (only its keys), so `destination` is absent for it.
    if (isForeignTransferKind(request.kind)) {
        if (!(isValidWalletForeignPrivateRequest(request) ||
              isValidWalletForeignDeshieldingRequest(request)))
            return "wallet_request_invalid";
        if (!source || *source != request.account_kind)
            return "account_kind_mismatch";
        if (destination)
            return "recipient_route_mismatch";
        return nullptr;
    }

    const bool private_route =
        request.kind == TransactionRequestKind::PrivateToOwnedPrivateNativeTransfer;
    const bool deshielding =
        request.kind == TransactionRequestKind::PrivateToPublicNativeTransfer;

    if (private_route && !isValidWalletPrivateTransferRequest(request))
        return "wallet_request_invalid";
    if (deshielding && !isValidWalletDeshieldingRequest(request))
        return "wallet_request_invalid";

    const auto expected = (private_route || deshielding)
        ? AccountKind::Private : AccountKind::Public;

    if (!source || *source != expected || request.account_kind != expected)
        return "account_kind_mismatch";

    if (private_route &&
        (!destination || *destination != AccountKind::Private))
        return "recipient_route_mismatch";

    if (deshielding &&
        (!destination || *destination != AccountKind::Public))
        return "recipient_route_mismatch";

    return nullptr;
}

// Whether `now` (re-read after the exclusive slot was acquired) is still the
// request that was checked: same identity, route, amounts, signer, wallet
// scope, status and fee review. Anything else is refused as changed.
inline bool executionRequestUnchanged(
    const TransactionRequest& checked,
    const TransactionRequest& now)
{
    const auto review = [](const TransactionRequest& r) {
        return (r.fee_review.has_value() ? feeReviewToJson(*r.fee_review).dump()
                                         : std::string()) + "|" +
               (r.user_maximum_review.has_value()
                    ? userMaximumReviewToJson(*r.user_maximum_review).dump()
                    : std::string());
    };
    return now.id == checked.id &&
           now.origin == checked.origin &&
           now.kind == checked.kind &&
           now.status == checked.status &&
           now.account_id == checked.account_id &&
           now.account_kind == checked.account_kind &&
           now.destination_account_id == checked.destination_account_id &&
           now.destination_viewing_key_hex == checked.destination_viewing_key_hex &&
           now.amount_le16_hex == checked.amount_le16_hex &&
           now.signing_source == checked.signing_source &&
           now.wallet_storage_path == checked.wallet_storage_path &&
           now.caller_key == checked.caller_key &&
           now.module_name == checked.module_name &&
           now.module_instance == checked.module_instance &&
           now.app_zone_id == checked.app_zone_id &&
           now.source_request_id == checked.source_request_id &&
           now.adopted_request_id == checked.adopted_request_id &&
           review(now) == review(checked);
}

// A request that passed executionEligibilityError(). Only
// checkExecutionEligibility() can make one.
class EligibleExecution {
public:
    const TransactionRequest& request() const { return request_; }

private:
    explicit EligibleExecution(TransactionRequest request)
        : request_(std::move(request)) {}

    TransactionRequest request_;

    friend std::optional<EligibleExecution> checkExecutionEligibility(
        const TransactionRequest&, TransactionOrigin, bool, const char**);
};

inline std::optional<EligibleExecution> checkExecutionEligibility(
    const TransactionRequest& request,
    TransactionOrigin entry_origin,
    bool keycard_entry,
    const char** error)
{
    const char* refusal =
        executionEligibilityError(request, entry_origin, keycard_entry);
    if (error)
        *error = refusal;
    if (refusal)
        return std::nullopt;
    return EligibleExecution(request);
}

} // namespace field

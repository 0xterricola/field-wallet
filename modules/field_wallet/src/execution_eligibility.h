#pragma once

// Execution eligibility policy (fail closed).
//
// Eligible native routes are wallet-originated software transfers
// from public accounts to public accounts or owned private accounts.
// All other native routes are refused before execution-related LEZ
// calls, including the fee re-check dry run:
//
//   - provider (dApp) execution, from either execution entry point;
//   - Keycard execution, by entry point or by persisted signing source;
//   - private-source routes other than a wallet-owned, software-signed
//     transfer from an owned private account to another owned private
//     account or (deshielding) to an owned, already admitted public account;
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

#include "transaction_request_store.h"

namespace field {

// Wallet-owned shielding is eligible for guarded testnet execution.
inline constexpr bool kShieldingSubmissionEnabled = true;

// Wallet-owned owned-private-to-owned-private transfers (fee paid inside the
// proof by the sender) are eligible for guarded testnet execution.
inline constexpr bool kPrivateTransferSubmissionEnabled = true;

// Wallet-owned deshielding (owned private -> owned admitted public; fee paid
// inside the proof by the sender) is eligible for guarded testnet execution.
// Provider requests of the same kind stay refused by origin.
inline constexpr bool kDeshieldingSubmissionEnabled = true;

// Wallet-owned holding initialization under a locally trusted token program
// is eligible for guarded testnet execution, like every other route: behind
// the master switch and the isolated testnet submission authorization
// (submission_gate.h, testnet_activation.h), with its reviewed fee approved
// by the user. There is no token-specific fee ceiling.
inline constexpr bool kTokenInitializationPreviewEnabled = true;
inline constexpr bool kTokenInitializationSubmissionEnabled = true;
inline constexpr bool kTokenTransferPreviewEnabled = true;
inline constexpr bool kTokenTransferSubmissionEnabled = true;

// The explicit allowlist of execution routes. New kinds are refused until
// they are added here deliberately.
inline bool supportedExecutionRoute(TransactionRequestKind kind)
{
    switch (kind) {
    case TransactionRequestKind::PublicNativeTransfer:
        return true;
    case TransactionRequestKind::TokenInitializeHolding:
        return kTokenInitializationPreviewEnabled &&
               kTokenInitializationSubmissionEnabled;
    case TransactionRequestKind::TokenTransfer:
        return kTokenTransferPreviewEnabled &&
               kTokenTransferSubmissionEnabled;
    case TransactionRequestKind::PrivateToPublicNativeTransfer:
        return kDeshieldingSubmissionEnabled;
    case TransactionRequestKind::PrivateToOwnedPrivateNativeTransfer:
        return kPrivateTransferSubmissionEnabled;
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

    // The private-source routes: owned private to owned private, and
    // owned private to owned public (deshielding).
    if (request.kind == TransactionRequestKind::PrivateToOwnedPrivateNativeTransfer)
        return isValidWalletPrivateTransferRequest(request)
            ? nullptr : "wallet_request_invalid";
    if (request.kind == TransactionRequestKind::PrivateToPublicNativeTransfer)
        return isValidWalletDeshieldingRequest(request)
            ? nullptr : "wallet_request_invalid";

    if (request.account_kind != AccountKind::Public)
        return "execution_route_unsupported";

    if (request.kind == TransactionRequestKind::TokenInitializeHolding)
        return isValidTokenInitializationRequest(request)
            ? nullptr : "token_initialization_invalid";

    if (request.kind == TransactionRequestKind::TokenTransfer)
        return isValidTokenTransferRequest(request)
            ? nullptr : "token_transfer_invalid";

    if (request.kind == TransactionRequestKind::PublicToOwnedPrivateNativeTransfer)
        return isValidWalletShieldingRequest(request)
            ? nullptr : "wallet_request_invalid";

    // A first-credit key must still be canonical and derive the destination.
    if (!destinationInitialKeyValid(request.destination_initial_key,
                                    request.destination_account_id))
        return "initial_key_unverified";

    return nullptr;
}

// Validate account kinds against the current software wallet inventory.
inline const char* softwareExecutionAccountKindError(
    const TransactionRequest& request,
    std::optional<AccountKind> source,
    std::optional<AccountKind> destination)
{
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

    // Deshielding pays only an owned public account of this wallet.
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
        return r.fee_review.has_value() ? feeReviewToJson(*r.fee_review).dump()
                                        : std::string();
    };
    return now.id == checked.id &&
           now.origin == checked.origin &&
           now.kind == checked.kind &&
           now.status == checked.status &&
           now.account_id == checked.account_id &&
           now.account_kind == checked.account_kind &&
           now.destination_account_id == checked.destination_account_id &&
           now.destination_initial_key == checked.destination_initial_key &&
           now.amount_le16_hex == checked.amount_le16_hex &&
           now.token_definition_id == checked.token_definition_id &&
           now.token_program_id == checked.token_program_id &&
           now.signing_source == checked.signing_source &&
           now.wallet_storage_path == checked.wallet_storage_path &&
           now.caller_key == checked.caller_key &&
           now.module_name == checked.module_name &&
           now.module_instance == checked.module_instance &&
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

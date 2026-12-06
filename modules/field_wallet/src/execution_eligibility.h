#pragma once

// Execution eligibility policy (fail closed).
//
// The only transactions Field may ever submit are wallet-originated,
// software-signed transfers from a public account to a public account
// (lez_core transfer_public). Everything else is refused before any
// execution-related LEZ call, including the fee re-check dry run:
//
//   - provider (dApp) execution, from either execution entry point;
//   - Keycard execution, by entry point or by persisted signing source;
//   - private routes (deshielded, shielded, private-to-private);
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

// The explicit allowlist of execution routes. New kinds are refused until
// they are added here deliberately.
inline bool supportedExecutionRoute(TransactionRequestKind kind)
{
    switch (kind) {
    case TransactionRequestKind::PublicNativeTransfer:
        return true;
    case TransactionRequestKind::PrivateToPublicNativeTransfer:
    case TransactionRequestKind::PublicToOwnedPrivateNativeTransfer:
    case TransactionRequestKind::PrivateToOwnedPrivateNativeTransfer:
        return false;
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

    if (!supportedExecutionRoute(request.kind) ||
        request.account_kind != AccountKind::Public)
        return "execution_route_unsupported";

    return nullptr;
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

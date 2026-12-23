#pragma once

// App-origin native transfers (SDK-T01..T09).
//
// An app may propose any supported native route under a zone-bound
// transaction-proposal grant: public -> public, public -> owned or foreign
// private, owned private -> owned or foreign private, and owned private ->
// an admitted public account. A private source, or an owned private
// recipient, also needs the app's separate private-account approval for that
// account (provider_permissions.h). The app never executes: Field adopts the
// exact proposal into a wallet-owned Send (approval_adopt_provider_transfer),
// and that request goes through the ordinary wallet review (the route's fee
// review and consent), the user's approval, the single-use execution journal
// and unknown-outcome quarantine. Direct provider execution stays refused by
// execution_eligibility.h.
//
// Just before an adopted request executes, the app's authority is checked
// again here, with no LEZ call: the proposal must still be pending and linked
// to exactly this request with the same terms, the wallet must still be bound
// to the proposal's zone, and the app must still hold the transfer-proposal
// grant for the account in that wallet and zone. A revoked grant, a wallet,
// account or zone switch, or a changed proposal refuses execution. Nothing
// can undo a submission that already happened.

#include "provider_access.h"
#include "transaction_request_store.h"

#include <logos_caller.h>

#include <optional>
#include <string>

namespace field {

// The app caller a proposal was recorded for, rebuilt from its stored
// identity; nullopt when the stored key does not match it.
inline std::optional<logos::LogosCaller> proposalCaller(const TransactionRequest& source)
{
    logos::LogosCaller caller;
    caller.kind = logos::CallerKind::Module;
    caller.name = source.module_name;
    caller.instance = source.module_instance;
    const auto key = callerKey(caller);
    if (!key || *key != source.caller_key)
        return std::nullopt;
    return caller;
}

// The app's authority for one route, at proposal, adoption and just before
// execution: the transaction-proposal grant for the sender (for a private
// sender, that grant only counts with its private-account approval), and for
// an owned private recipient, the app's private-account approval for exactly
// that account. Refusal code or nullptr.
inline const char* appRouteAuthorityError(const logos::LogosCaller& caller,
    const PermissionStore& permissions, TransactionRequestKind proposal_kind,
    const std::string& sender, const std::string& recipient,
    const std::string& wallet_scope, const std::string& grant_zone)
{
    if (!isAppNativeTransferKind(proposal_kind))
        return "app_route_unsupported";
    const auto grant = authorizedGrant(caller, permissions, sender,
        Capability::TransactionPropose, wallet_scope, grant_zone);
    if (!grant || grant->account_kind != appSourceKind(proposal_kind))
        return "app_authority_revoked";
    if (proposal_kind == TransactionRequestKind::PublicToOwnedPrivateNativeTransfer ||
        proposal_kind == TransactionRequestKind::PrivateToOwnedPrivateNativeTransfer) {
        const auto destination = authorizedGrant(caller, permissions, recipient,
            Capability::PrivateAccountAccess, wallet_scope, grant_zone);
        if (!destination || destination->account_kind != AccountKind::Private)
            return "app_authority_revoked";
    }
    return nullptr;
}

// Refusal code, or nullptr when the adopted wallet request may proceed.
// `source` is the linked app proposal as currently journaled; `grant_zone` is
// the module's providerGrantZone() (empty while the zone awaits reopen).
inline const char* adoptedTransferAuthorityError(
    const TransactionRequest& adopted,
    const std::optional<TransactionRequest>& source,
    const PermissionStore& permissions,
    const std::string& wallet_scope,
    const std::string& grant_zone)
{
    if (adopted.source_request_id == 0)
        return nullptr;   // an ordinary wallet Send
    if (adopted.origin != TransactionOrigin::Wallet ||
        !TransactionRequestStore::validAdoptedWalletRequest(adopted))
        return "app_request_changed";
    if (!source || source->id != adopted.source_request_id ||
        source->origin != TransactionOrigin::Provider ||
        source->adopted_request_id != adopted.id ||
        !TransactionRequestStore::sameAdoptedTerms(*source, adopted))
        return "app_request_changed";
    if (source->status != TransactionRequestStatus::Pending)
        return "app_request_closed";
    if (grant_zone.empty() || adopted.app_zone_id != grant_zone ||
        adopted.wallet_storage_path != wallet_scope)
        return "app_context_changed";
    const auto caller = proposalCaller(*source);
    if (!caller)
        return "app_request_changed";
    return appRouteAuthorityError(*caller, permissions, source->kind, adopted.account_id,
        adopted.destination_account_id, wallet_scope, grant_zone);
}

// What an app is told about its proposal: the wallet request's outcome once
// adopted. "submitted" means the sequencer accepted the transaction (a hash
// is known), never that it was included; "included" means a status poll saw
// it on chain (inclusion is not proof of successful execution); "unknown"
// means the outcome could not be determined and nothing will be resent.
inline const char* appTransferStatusName(TransactionRequestStatus status, bool adopted)
{
    switch (status) {
    case TransactionRequestStatus::Pending:
        return adopted ? "in_wallet_review" : "pending";
    case TransactionRequestStatus::Executing:
        return "submitting";
    case TransactionRequestStatus::Succeeded:
        return "submitted";
    case TransactionRequestStatus::Included:
        return "included";
    case TransactionRequestStatus::Rejected:
        return "rejected";
    case TransactionRequestStatus::ExecutionFailed:
        return "failed";
    case TransactionRequestStatus::Indeterminate:
        return "unknown";
    }
    return "unknown";
}

} // namespace field

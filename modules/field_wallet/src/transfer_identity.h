#ifndef FIELD_TRANSFER_IDENTITY_H
#define FIELD_TRANSFER_IDENTITY_H

// Canonical transfer identity, for refusing a transfer equivalent to one
// whose outcome is unresolved or already submitted.
//
// Built only from existing journal fields; nothing new is persisted:
//   - wallet scope: wallet_storage_path (the canonical storage path);
//   - verified zone: not stored per request. Field binds a wallet to a zone
//     once (a bound config is never rebound, zone_binding_store.h), and
//     comparisons are only made within one wallet scope, so every request
//     of a scope takes that scope's zone. Comparing two requests of the
//     same scope therefore never separates them by zone: it fails closed.
//   - sender, recipient: account_id, destination_account_id (hex, compared
//     case-insensitively);
//   - asset: native token or the token program account;
//   - initialization reserves the holding actor independently
//     of the requested token definition;
//   - route: the request kind (public, private to public, ...), which also
//     fixes the source account kind;
//   - exact amount: amount_le16_hex (compared case-insensitively).
// Origin (wallet or provider), signing source and fee are not part of the
// identity: paying the same recipient the same amount from the same account
// twice is the duplication being prevented, whoever prepared it.

#include "transaction_request_store.h"

#include <algorithm>
#include <cctype>
#include <optional>
#include <string>

namespace field {

struct TransferIdentity {
    std::string wallet_scope;
    std::string zone_id;
    std::string sender;
    std::string recipient;
    std::string asset;
    std::string route;
    std::string amount_le16_hex;

    bool operator==(const TransferIdentity& other) const
    {
        return wallet_scope == other.wallet_scope && zone_id == other.zone_id &&
               sender == other.sender && recipient == other.recipient &&
               asset == other.asset && route == other.route &&
               amount_le16_hex == other.amount_le16_hex;
    }
};

namespace detail {

inline std::string lowerAscii(std::string value)
{
    std::transform(value.begin(), value.end(), value.begin(),
                   [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
    return value;
}

inline const char* transferRouteName(TransactionRequestKind kind)
{
    switch (kind) {
    case TransactionRequestKind::PublicNativeTransfer:
        return "public";
    case TransactionRequestKind::PrivateToPublicNativeTransfer:
        return "private_to_public";
    case TransactionRequestKind::PublicToOwnedPrivateNativeTransfer:
        return "public_to_owned_private";
    case TransactionRequestKind::PrivateToOwnedPrivateNativeTransfer:
        return "private_to_owned_private";
    case TransactionRequestKind::TokenInitializeHolding:
        return "token_initialize_holding";
    case TransactionRequestKind::TokenTransfer:
        return "token_transfer";
    }
    return "";
}

} // namespace detail

// `scope_zone_id` is the verified zone of the request's wallet scope (empty
// when unbound). A request without a wallet scope has no identity.
inline std::optional<TransferIdentity> transferIdentity(
    const TransactionRequest& request,
    const std::string& scope_zone_id)
{
    if (request.kind == TransactionRequestKind::TokenInitializeHolding) {
        if (request.wallet_storage_path.empty() ||
            !isAccountIdHex(request.account_id) ||
            !isAccountIdHex(request.token_program_id))
            return std::nullopt;

        TransferIdentity identity;
        identity.wallet_scope = request.wallet_storage_path;
        identity.zone_id = detail::lowerAscii(scope_zone_id);
        identity.sender = detail::lowerAscii(request.account_id);
        identity.asset = detail::lowerAscii(request.token_program_id);
        identity.route = "token_initialize_holding";
        return identity;
    }

    if (request.wallet_storage_path.empty() || request.account_id.empty() ||
        request.destination_account_id.empty() || request.amount_le16_hex.empty())
        return std::nullopt;

    TransferIdentity identity;
    identity.wallet_scope = request.wallet_storage_path;
    identity.zone_id = detail::lowerAscii(scope_zone_id);
    identity.sender = detail::lowerAscii(request.account_id);
    identity.recipient = detail::lowerAscii(request.destination_account_id);
    if (request.kind == TransactionRequestKind::TokenTransfer) {
        if (!isValidTokenTransferRequest(request))
            return std::nullopt;

        identity.asset = "token:" + request.token_program_id +
                         ":" + request.token_definition_id;
    } else {
        identity.asset = "native";
    }
    identity.route = detail::transferRouteName(request.kind);
    identity.amount_le16_hex = detail::lowerAscii(request.amount_le16_hex);
    return identity;
}

// Outcomes that may already have moved funds and are not resolved: a
// request journaled as executing (recovered as indeterminate on restart),
// one accepted by the sequencer (Succeeded, shown as "submitted"), and one
// whose outcome is unknown. Pending, rejected, failed (rejected before
// execution) and included requests do not block. Included is the only
// reconciled outcome the wallet can establish (a status poll found the
// transaction on chain), and it is not proof of success.
inline bool blocksEquivalentTransfer(TransactionRequestStatus status)
{
    return status == TransactionRequestStatus::Executing ||
           status == TransactionRequestStatus::Succeeded ||
           status == TransactionRequestStatus::Indeterminate;
}

} // namespace field

#endif

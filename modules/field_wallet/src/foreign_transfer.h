#pragma once

// Wallet-owned sends to another user's account, on official LEZ Core 0.8.1
// (6f12c25) over LEZ 3478211:
//
//   public -> foreign private   transfer_shielded(from, to_keys_json, ...)
//   private -> foreign private  transfer_private(from, to_keys_json, ...)
//   private -> foreign public   transfer_deshielded(from, to, ...)
//
// A foreign private recipient is named only by its public receive keys
// (private_recipient_keys.h): a 32-byte nullifier public key and a
// well-formed ML-KEM-768 viewing public key, both required. Field never asks
// for, reads or shows a viewing secret.
//
// What the sender can and cannot know. Every Core transfer answers with a
// transaction hash at most. For a foreign private recipient, LEZ delivers
// the credit as a pending message (lez/wallet/src/program_facades
// credit_destination, CreditDelivery::Automatic -> PrivateForeign): the
// recipient's wallet must receive it (LEZ CLI `wallet pending receive`;
// official lez_core 0.8.1 has no receive call, so a Field recipient cannot
// yet). The sender's request therefore never claims credit: submitted and
// included are about the sender's transaction; the recipient's receipt stays
// "pending recipient receive" from the sender's side, by construction. A
// foreign public recipient is credited by the transaction itself once it
// executes; inclusion is still not proof of successful execution.
//
// Admission: a foreign public recipient must already exist in the public
// state of the verified zone (account_readiness.h), checked at preparation,
// review and again before execution.

#include "private_recipient_keys.h"
#include "transaction_request_store.h"

#include <nlohmann/json.hpp>

#include <string>

namespace field {

inline bool isWalletShieldingRoute(const TransactionRequest& request)
{
    return isValidWalletShieldingRequest(request) ||
           (request.kind == TransactionRequestKind::PublicToForeignPrivateNativeTransfer &&
            isValidWalletForeignPrivateRequest(request));
}

inline bool isWalletDeshieldingRoute(const TransactionRequest& request)
{
    return isValidWalletDeshieldingRequest(request) ||
           isValidWalletForeignDeshieldingRequest(request);
}

// The `to_keys_json` LEZ Core takes for a foreign private recipient; empty
// when the request is not one (never a partial key set).
inline std::string foreignRecipientKeysJson(const TransactionRequest& request)
{
    if (!isValidWalletForeignPrivateRequest(request))
        return {};
    const auto keys = makePrivateRecipientKeys(request.destination_account_id,
                                               request.destination_viewing_key_hex);
    return keys ? privateRecipientKeysToCoreJson(*keys) : std::string();
}

// The recipient side of a request, as far as the sender can know it.
//   owned               - this wallet's own account; its credit shows after
//                         this wallet syncs.
//   pending_recipient_receive - a foreign private account: the credit waits
//                         as a pending message until the recipient's wallet
//                         receives it; the sender cannot observe that.
//   public_recipient    - another user's public account, credited by the
//                         transaction when it executes.
// "credit_confirmed" is never set for a foreign recipient.
inline nlohmann::json recipientReceiptJson(const TransactionRequest& request)
{
    nlohmann::json out = nlohmann::json::object();
    if(foreignPrivateTokenRequest(request)||(associatedPrivateTokenRequest(request)&&request.token_route==token_review::kAssociatedForeignPrivateRoute)){
        return nlohmann::json{{"recipient","foreign_private"},{"receipt","pending_recipient_receive"},
            {"senderCanConfirmCredit",false},{"recipientActionRequired",true}};
    }
    if(associatedPrivateTokenRequest(request)&&request.token_route==token_review::kAssociatedOwnedPrivateRoute)
        return nlohmann::json{{"recipient","owned_private"},{"receipt","owned"},{"senderCanConfirmCredit",false},{"recipientActionRequired",false}};
    switch (request.kind) {
    case TransactionRequestKind::PublicToForeignPrivateNativeTransfer:
    case TransactionRequestKind::PrivateToForeignPrivateNativeTransfer:
        out["recipient"] = "foreign_private";
        out["receipt"] = "pending_recipient_receive";
        out["senderCanConfirmCredit"] = false;
        // The recipient's wallet must receive the pending message; sender-side
        // inclusion never means it was received.
        out["recipientActionRequired"] = true;
        break;
    case TransactionRequestKind::PrivateToForeignPublicNativeTransfer:
        out["recipient"] = "foreign_public";
        out["receipt"] = "public_recipient";
        out["senderCanConfirmCredit"] = false;
        break;
    case TransactionRequestKind::PublicToOwnedPrivateNativeTransfer:
    case TransactionRequestKind::PrivateToOwnedPrivateNativeTransfer:
        out["recipient"] = "owned_private";
        out["receipt"] = "owned";
        out["senderCanConfirmCredit"] = true;
        break;
    case TransactionRequestKind::PublicNativeTransfer:
    case TransactionRequestKind::PrivateToPublicNativeTransfer:
        out["recipient"] = "public";
        out["receipt"] = "public_recipient";
        out["senderCanConfirmCredit"] = false;
        break;
    case TransactionRequestKind::PublicProgramCallReview:
        out["recipient"] = "none";
        out["receipt"] = "none";
        out["senderCanConfirmCredit"] = false;
        break;
    }
    if (!out.contains("recipientActionRequired"))
        out["recipientActionRequired"] = false;   // credited on inclusion, if at all
    return out;
}

} // namespace field

#pragma once

// What the wallet UI may show about a wallet-origin request. Outcome labels
// are deliberately narrow:
//   pending        prepared, never submitted
//   executing      submission in progress (on restart this loads as
//                  indeterminate)
//   submitted      LEZ accepted it with a transaction hash; not yet seen
//                  on chain. Not "succeeded".
//   included       seen on chain by a poll. Inclusion is not proof of
//                  successful execution (a reverted action is included).
//   failed         definitely not broadcast
//   rejected       declined before submission
//   indeterminate  may or may not be on chain; never retried automatically
// The raw LEZ result is never exposed; only a pollable hash is.

#include <nlohmann/json.hpp>

#include "transaction_request_store.h"

namespace field {

inline const char* walletOutcomeLabel(TransactionRequestStatus status)
{
    switch (status) {
    case TransactionRequestStatus::Pending: return "pending";
    case TransactionRequestStatus::Executing: return "executing";
    case TransactionRequestStatus::Succeeded: return "submitted";
    case TransactionRequestStatus::Included: return "included";
    case TransactionRequestStatus::ExecutionFailed: return "failed";
    case TransactionRequestStatus::Rejected: return "rejected";
    case TransactionRequestStatus::Indeterminate: return "indeterminate";
    }
    return "indeterminate";
}

inline nlohmann::json walletRequestSummary(const TransactionRequest& request)
{
    const auto hash = pollableTxHash(request);
    std::string included_hash;
    if (request.status == TransactionRequestStatus::Included) {
        const auto doc = nlohmann::json::parse(request.result, nullptr, false);
        if (doc.is_object() && doc.contains("tx_hash") && doc["tx_hash"].is_string())
            included_hash = doc["tx_hash"].get<std::string>();
    }

    nlohmann::json summary = {
        {"requestId", request.id},
        {"accountId", request.account_id},
        {"destinationAccountId", request.destination_account_id},
        {"amountLe16Hex", request.amount_le16_hex},
        {"outcome", walletOutcomeLabel(request.status)},
        {"txHash", hash.has_value() ? *hash : included_hash},
        {"pollable", hash.has_value()},
        {"initialFeeCheckUnverified", request.status == TransactionRequestStatus::Indeterminate &&
            !hash.has_value() && (request.initial_fee_check_unverified||request.private_token_preview)},
        {"feePayer", request.fee_review ? request.fee_review->fee.payer :
            request.user_maximum_review ? request.user_maximum_review->payer : std::string()},
        {"feeReviewed", request.fee_review.has_value() ||
                            request.user_maximum_review.has_value()},
    };
    if(request.kind==TransactionRequestKind::PublicProgramCallReview) {
        summary["moduleName"]=request.module_name;
        summary["programId"]=request.program_id;
        if (const auto a=associatedTokenCall(request)){
            const auto plan=token_review::associatedPlan(*a);
            summary["tokenRoute"]=request.token_route;summary["tokenDefinition"]=a->definition;
            summary["tokenActor"]=plan->destination_holding;summary["tokenAction"]=a->operation=="initialize"?"token_initialize":"token_transfer";
            summary["tokenAmountLe16"]=a->amount_le16;summary["sourceKind"]=a->source_kind;summary["destinationKind"]=a->destination_kind;
            summary["sourceHolding"]=plan->source_holding;summary["destinationHolding"]=plan->destination_holding;
            summary["destinationOwner"]=a->destination_kind=="holding"?"":a->destination_owner;summary["destinationInput"]=a->destination_owner;
        } else if(associatedPrivateTokenRequest(request)){
            auto presentation=token_review::associatedPrivatePresentation(request.token_route,request.account_id,request.token_private_recipient,
                request.token_definition,request.program_instruction_hex.substr(194));
            summary.update(presentation);summary["tokenActor"]=request.token_private_recipient;summary["tokenAction"]="token_transfer";
        } else if (typedPrivateDeliveryRequest(request)) {
            summary["tokenRoute"]=request.token_route;
            summary["tokenDefinition"]=request.token_definition;
            summary["tokenActor"]=request.token_private_recipient;
            summary["tokenAction"]=(token_review::privateInitializeRoute(request.token_route)||receiveLinkTokenRequest(request))?"token_initialize":"token_transfer";
            summary["tokenAmountLe16"]=request.program_instruction_hex.substr(66);
        } else if (request.token_approval) {
            const auto& token=*request.token_approval;
            summary["tokenDefinition"]=token.definition;
            summary["tokenActor"]=token.counterparty;
            summary["tokenAction"]=token.kind;
            summary["tokenAmountLe16"]=token.amount_le16;
        }
        summary["feeReviewed"]=request.program_approval.has_value();
        summary["feePayer"]=request.account_id;
    }
    return summary;
}

} // namespace field

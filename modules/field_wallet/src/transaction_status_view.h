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

#include "transaction_request_persistence.h"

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

// For a submitted private-sender transfer (private transfer or deshielding): the fee code when the fee LEZ declared at
// submission differs from the review (upstream re-prices private reserves at
// submission), derived from the journal's review and result; otherwise "".
// Tracked apart from the submission status, which stays submitted/included.
inline std::string submittedFeeDiscrepancy(const TransactionRequest& request)
{
    if (!isValidWalletPrivateSourceRequest(request) ||
        !request.fee_review.has_value() ||
        (request.status != TransactionRequestStatus::Succeeded &&
         request.status != TransactionRequestStatus::Included))
        return {};
    const auto doc = nlohmann::json::parse(request.result, nullptr, false);
    const FeeCheck check = checkSubmittedFee(
        *request.fee_review,
        doc.is_object() && doc.contains("fee") ? doc["fee"] : nlohmann::json());
    return check == FeeCheck::Match ? std::string() : std::string(feeCheckCode(check));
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

    // A hash recovered from a malformed reply: shown for manual checking,
    // never polled or treated as the transaction's hash.
    std::string unverified_hash;
    if (request.status == TransactionRequestStatus::Indeterminate) {
        const auto doc = nlohmann::json::parse(request.result, nullptr, false);
        if (doc.is_object() && doc.contains("unverified_tx_hash") &&
            doc["unverified_tx_hash"].is_string()) {
            const std::string value = doc["unverified_tx_hash"].get<std::string>();
            bool hex = value.size() == 64;
            for (const char c : value)
                hex = hex && ((c >= '0' && c <= '9') || (c >= 'a' && c <= 'f') ||
                              (c >= 'A' && c <= 'F'));
            if (hex)
                unverified_hash = value;
        }
    }

    return {
        {"requestId", request.id},
        {"kind", transactionKindName(request.kind)},
        {"accountId", request.account_id},
        {"destinationAccountId", request.destination_account_id},
        {"amountLe16Hex", request.amount_le16_hex},
        {"tokenDefinitionId", request.token_definition_id},
        {"tokenProgramId", request.token_program_id},
        {"outcome", walletOutcomeLabel(request.status)},
        {"txHash", hash.has_value() ? *hash : included_hash},
        {"pollable", hash.has_value()},
        {"unverifiedTxHash", unverified_hash},
        {"feeReviewed", request.fee_review.has_value()},
        {"feeDiscrepancy", submittedFeeDiscrepancy(request)},
    };
}

} // namespace field

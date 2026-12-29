// SPDX-License-Identifier: MIT OR Apache-2.0
#pragma once
#include "receipt_evidence.h"
#include "activity_sync_policy.h"
#include "transaction_request_store.h"
namespace field {
// Only previously recorded actual transaction hashes. Never accept an app-supplied hash.
inline std::optional<std::string> receiptLookupHash(const TransactionRequest& request) {
    if(auto h=pollableTxHash(request))return h;
    if(request.status!=TransactionRequestStatus::Included)return std::nullopt;
    auto d=nlohmann::json::parse(request.result,nullptr,false);
    if(!d.is_object()||!d.contains("tx_hash")||!d["tx_hash"].is_string())return std::nullopt;
    auto h=d["tx_hash"].get<std::string>();return isCanonicalTxHash(h)?std::optional(h):std::nullopt;
}
inline std::optional<nlohmann::json> recordedSequencerReceipt(const TransactionRequest& q,const std::string& zone) {
    if(q.status!=TransactionRequestStatus::Included)return std::nullopt;
    auto h=receiptLookupHash(q);if(!h)return std::nullopt;
    auto d=nlohmann::json::parse(q.result,nullptr,false);
    if(!d.is_object()||!d.contains("field_receipt_v1")||!validSequencerReceipt(d["field_receipt_v1"],*h,zone))return std::nullopt;
    if(ownedPrivateTokenRequest(q)&&(!q.private_token_approval||
       !token_review::ownedPrivateReceiptWithinReview(*q.private_token_approval,*h,d["field_receipt_v1"])||
       !token_review::privateSourceReceiptMatchesDispatch(*q.private_token_approval,d,d["field_receipt_v1"])))
        return std::nullopt;
    if(foreignPrivateTokenRequest(q)&&(!q.foreign_token_approval||!d.contains("field_foreign_sender_v1")||
       !foreignSenderReceiptMatches(*q.foreign_token_approval,*h,d,d["field_receipt_v1"],d["field_foreign_sender_v1"])))
        return std::nullopt;
    if(associatedPrivateTokenRequest(q)&&(!q.associated_private_approval||!d.contains("field_associated_private_v1")||
       !associatedPrivateReceiptMatches(*q.associated_private_approval,*h,d,d["field_receipt_v1"],d["field_associated_private_v1"])))return std::nullopt;
    if(associatedTokenRequest(q)&&(!q.associated_token_approval||!d.contains("field_associated_token_v1")||
       !associatedReceiptMatches(*q.associated_token_approval,*h,d,d["field_receipt_v1"],d["field_associated_token_v1"])))return std::nullopt;
    if(receiveLinkTokenRequest(q)&&(!q.token_link_approval||
       !token_review::receiveLinkReceiptWithinReview(*q.token_link_approval,*h,d["field_receipt_v1"])||
       (d["field_receipt_v1"]["success"]==true)!=q.token_link_metadata.has_value()))return std::nullopt;
    return d["field_receipt_v1"];
}
}

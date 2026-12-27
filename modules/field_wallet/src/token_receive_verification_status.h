// SPDX-License-Identifier: MIT OR Apache-2.0
#pragma once
#include <nlohmann/json.hpp>
#include <optional>
#include <string>
#include <string_view>
namespace field::token_review {
inline constexpr auto kRecipientVerificationInProgress="recipient_verification_in_progress";
// The trusted Session may return this exact marker before starting any
// preview, signing, or submission. A marker never carries recipient evidence.
inline bool recipientVerificationPending(const std::optional<nlohmann::json>& evidence){
    return evidence&&evidence->is_object()&&evidence->size()==2&&evidence->contains("code")&&
        evidence->at("code")==kRecipientVerificationInProgress&&evidence->contains("retryable")&&evidence->at("retryable")==true;
}
inline bool recipientVerificationPendingOperation(bool attempted,bool session_usable,std::string_view payload){
    if(attempted||!session_usable)return false;
    const auto j=nlohmann::json::parse(payload,nullptr,false);
    return j==nlohmann::json{{"success",false},{"tx_hash",""},{"error",kRecipientVerificationInProgress},{"is_dry_run",false}};
}
inline std::string recipientVerificationPendingResponse(){
    return nlohmann::json{{"ok",false},{"code",kRecipientVerificationInProgress},{"retryable",true}}.dump();
}
}

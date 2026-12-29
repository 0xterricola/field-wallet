// SPDX-License-Identifier: MIT OR Apache-2.0
#pragma once
#include "token_associated_proposal.h"
#include "token_foreign_private_intent.h"

namespace field::token_review {
inline constexpr auto kAssociatedOwnedPrivateRoute="public_associated_to_owned_private_token_v1";
inline constexpr auto kAssociatedForeignPrivateRoute="public_associated_to_foreign_private_token_v1";
inline constexpr auto kAssociatedPrivateAckPrefix="mutable-ata-private-v1/";
inline constexpr std::string_view kAssociatedOwnedPrivateProposal="token-associated-to-owned-private-v1/";
inline constexpr std::string_view kAssociatedForeignPrivateProposal="token-associated-to-foreign-private-v1/";

// A successful recipient verification may be newer than the fee snapshot.
// Retry only after affirmative continuity validation and exact request scope.
// This never accepts the stale snapshot; the caller discards it in full.
template<class Continuity>
bool associatedRecipientHeadAdvanced(uint64_t old_height,const std::string& old_hash,
    uint64_t evidence_height,const std::string& evidence_hash,bool exact_recipient,bool current,Continuity&& confirm){
    return current&&exact_recipient&&old_height>0&&evidence_height>old_height&&
        isProgramCallId(old_hash)&&isProgramCallId(evidence_hash)&&old_hash!=evidence_hash&&confirm();
}

struct AssociatedPrivateIntent {
    generic_approval::Review root;
    std::string route,recipient,definition,amount_le16,source_holding,source_state_hash,definition_state_hash,
        recipient_nonce,recipient_state_hash,catalog_sha256,request_hash,init_hash,init_payer,init_commitment,verified_head,history_hash,delivery;
    TokenTrust token_trust;AtaTrust ata_trust;
    bool recovery_bound=false,accepts_mutable=false,accepts_async=false;
};
inline bool associatedPrivateForeign(const AssociatedPrivateIntent& i){return i.route==kAssociatedForeignPrivateRoute;}
inline std::optional<std::string> associatedPrivateInstruction(const std::string& owner,const std::string& recipient,
    const std::string& definition,const std::string& amount){
    const auto source=associatedHoldingId(owner,definition);
    if(!source||owner==recipient||recipient==*source||recipient==definition||owner==definition||
       recipient==kAtaDeployment.program||recipient==kTokenDeployment.program||owner==kAtaDeployment.program||
       owner==kTokenDeployment.program||definition==kAtaDeployment.program||definition==kTokenDeployment.program||
       !isProgramCallId(recipient)||!detail::isLowerHexString(amount,32)||amount.find_first_not_of('0')==std::string::npos)return std::nullopt;
    return "01"+std::string(kTokenDeployment.program)+definition+recipient+amount;
}
inline std::optional<nlohmann::json> canonicalTerms(const AssociatedPrivateIntent& i){
    const auto root=generic_approval::canonicalTerms(i.root);const auto& id=i.root.identity;
    const auto source=associatedHoldingId(id.signer,i.definition);
    const auto instruction=associatedPrivateInstruction(id.signer,i.recipient,i.definition,i.amount_le16);
    const bool foreign=associatedPrivateForeign(i);
    if(!root||i.root.reserve_only||!instruction||!source||i.source_holding!=*source||id.instruction_hex!=*instruction||
       id.zone!=kAtaDeployment.zone||id.program!=kAtaDeployment.program||id.image!=kAtaDeployment.image||id.idl_sha256!=kAtaIdlSha256||
       !validOwnedPrivateCallerKey(id.caller_key)||!i.accepts_mutable||i.accepts_async!=foreign||
       (i.route!=kAssociatedOwnedPrivateRoute&&!foreign)||!validAtaTrust(i.ata_trust)||
       i.token_trust.category!=kMutableTestnet||i.token_trust.header_sha256!=ownedPrivatePinnedHeaderHash(false)||
       i.token_trust.elf_sha256!=kTokenDeployment.user_elf_sha256||!isProgramCallId(i.token_trust.registry_snapshot_sha256)||
       !isProgramCallId(i.source_state_hash)||!isProgramCallId(i.definition_state_hash))return std::nullopt;
    if(foreign){
        if(i.delivery!="clear"||!i.recipient_nonce.empty()||!i.recipient_state_hash.empty()||!i.catalog_sha256.empty())return std::nullopt;
        for(auto* h:{&i.request_hash,&i.init_hash,&i.init_payer,&i.init_commitment,&i.verified_head,&i.history_hash})
            if(!isProgramCallId(*h))return std::nullopt;
    }else{
        if(i.delivery!="atomic"||i.recovery_bound||!i.request_hash.empty()||!i.init_hash.empty()||!i.init_payer.empty()||
           !i.init_commitment.empty()||!i.verified_head.empty()||!i.history_hash.empty()||
           !generic_approval::canonicalDecimal(i.recipient_nonce)||!isProgramCallId(i.recipient_state_hash)||
           !isProgramCallId(i.catalog_sha256)||i.root.gas_limit<kPrivateVerifyGas)return std::nullopt;
    }
    return nlohmann::json{{"route",i.route},{"root",*root},{"recipient",i.recipient},{"definition",i.definition},
      {"amount_le16",i.amount_le16},{"source_holding",i.source_holding},{"source_state",i.source_state_hash},
      {"definition_state",i.definition_state_hash},{"recipient_nonce",i.recipient_nonce},{"recipient_state",i.recipient_state_hash},
      {"catalog",i.catalog_sha256},{"request_hash",i.request_hash},{"init_hash",i.init_hash},{"init_payer",i.init_payer},
      {"init_commitment",i.init_commitment},{"verified_head",i.verified_head},{"history_hash",i.history_hash},{"delivery",i.delivery},
      {"recovery_bound",i.recovery_bound},{"accepts_mutable",i.accepts_mutable},{"accepts_async",i.accepts_async},
      {"token_trust",tokenTrustJson(i.token_trust,id.zone,kTokenDeployment.program)},
      {"ata_trust",{{"program",kAtaDeployment.program},{"image",kAtaDeployment.image},{"elf",i.ata_trust.elf_sha256},
        {"header",i.ata_trust.header_sha256},{"registry",i.ata_trust.registry_snapshot_sha256},{"idl",kAtaIdlSha256},{"mutable",true}}},
      {"payer",id.signer},{"payer_kind","public"},{"ata_image_bound_at_settlement",false}};
}
inline std::optional<AssociatedPrivateIntent> parseAssociatedPrivateTerms(const nlohmann::json& j)try{
    AssociatedPrivateIntent i;auto root=generic_approval::parseTerms(j.at("root"));if(!root)return std::nullopt;i.root=*root;
    auto s=[&](const char* k){return j.at(k).get<std::string>();};
    i.route=s("route");i.recipient=s("recipient");i.definition=s("definition");i.amount_le16=s("amount_le16");i.source_holding=s("source_holding");
    i.source_state_hash=s("source_state");i.definition_state_hash=s("definition_state");i.recipient_nonce=s("recipient_nonce");
    i.recipient_state_hash=s("recipient_state");i.catalog_sha256=s("catalog");i.request_hash=s("request_hash");i.init_hash=s("init_hash");
    i.init_payer=s("init_payer");i.init_commitment=s("init_commitment");i.verified_head=s("verified_head");i.history_hash=s("history_hash");i.delivery=s("delivery");
    i.recovery_bound=j.at("recovery_bound").get<bool>();i.accepts_mutable=j.at("accepts_mutable").get<bool>();i.accepts_async=j.at("accepts_async").get<bool>();
    const auto& t=j.at("token_trust");i.token_trust={t.at("category"),t.at("registrySnapshotSha256"),t.at("headerSha256"),t.at("elfSha256")};
    const auto& a=j.at("ata_trust");i.ata_trust={a.at("header"),a.at("elf"),a.at("registry")};
    auto expected=canonicalTerms(i);return expected&&*expected==j?std::optional<AssociatedPrivateIntent>(i):std::nullopt;
}catch(...){return std::nullopt;}
inline std::optional<std::string> digest(const AssociatedPrivateIntent& i){
    auto terms=canonicalTerms(i);if(!terms)return std::nullopt;std::string domain="Field/token-associated-private/v1";domain.push_back('\0');return sha256Hex(domain+terms->dump());
}
struct AssociatedPrivateFreshQuote {
    generic_approval::FreshQuote quote;
    std::string canonical_request_bytes;
    bool public_software_source_owned=false,private_recipient_owned=false,private_recipient_synced=false,foreign_not_owned=false,
      request_decoded_and_exactly_bound=false,initialization_and_current_history_verified=false,delivery_mode_verified=false,
      sdk_source_grant_verified=false,recovery_branch_verified=false,recovery_bound=false,reviewed_prefix_verified=false;
    std::string reviewed_head,reviewed_history;uint64_t reviewed_height=0;
};
inline const char* refusal(const AssociatedPrivateIntent& review,const std::string& approved,const AssociatedPrivateIntent& fresh,
    const AssociatedPrivateFreshQuote& evidence,bool consumed,bool pending,bool deployment,bool mutable_ack){
    if(consumed||!pending||!deployment||!mutable_ack)return "ata_private_not_authorized";
    const auto d=digest(review);if(!d||*d!=approved||!canonicalTerms(fresh)||fresh.root.height<review.root.height)return "ata_private_approval_mismatch";
    auto normalized=fresh;
    if(fresh.root.height!=review.root.height&&associatedPrivateForeign(review)){
        if(!evidence.reviewed_prefix_verified||evidence.reviewed_head!=review.verified_head||evidence.reviewed_history!=review.history_hash||
           evidence.reviewed_height!=review.root.height)return "ata_private_history_unverified";
        normalized.verified_head=review.verified_head;normalized.history_hash=review.history_hash;
    }
    normalized.root=review.root;
    if(canonicalTerms(normalized)!=canonicalTerms(review)||fresh.root.identity!=review.root.identity||
       fresh.root.gas_limit!=review.root.gas_limit||fresh.root.wire_bytes!=review.root.wire_bytes||
       fresh.root.approved_maximum!=review.root.approved_maximum||
       !evidence.public_software_source_owned||(review.root.identity.caller_key!="wallet:token"&&!evidence.sdk_source_grant_verified))
        return "ata_private_context_changed";
    if(associatedPrivateForeign(review)){
        if(!evidence.foreign_not_owned||!evidence.request_decoded_and_exactly_bound||!evidence.initialization_and_current_history_verified||
           !evidence.delivery_mode_verified||!evidence.recovery_branch_verified||evidence.recovery_bound!=review.recovery_bound||
           !foreignTokenReceiveRequestSyntax(evidence.canonical_request_bytes)||sha256Hex(evidence.canonical_request_bytes)!=review.request_hash)
            return "ata_private_receiver_unverified";
    }else if(!evidence.private_recipient_owned||!evidence.private_recipient_synced)return "ata_private_receiver_unverified";
    const auto& q=evidence.quote;
    if(q.identity!=fresh.root.identity||q.height!=fresh.root.height||q.wire_bytes!=fresh.root.wire_bytes||q.reserve_at_head!=fresh.root.reserve_at_head||
       q.cycles>fresh.root.gas_limit)return "ata_private_fee_invalid";
    auto root=generic_approval::digest(review.root);return root?generic_approval::refusal(review.root,*root,q,false,true):"ata_private_fee_invalid";
}
// Recheck is permitted only for observed head changes before any attempt,
// with the same reviewed terms certified by the durable state boundary.
inline bool retryAssociatedForeignHead(bool attempted,bool certified,std::string_view reason,
                                       unsigned attempt,bool within_deadline){
    return !attempted&&certified&&reason=="token_quote_head_changed"&&attempt<2&&within_deadline;
}

inline nlohmann::json associatedPrivatePresentation(std::string_view route,const std::string& owner,
    const std::string& recipient,const std::string& definition,const std::string& amount){
    const bool foreign=route==kAssociatedForeignPrivateRoute;
    auto source=associatedHoldingId(owner,definition);
    if(!source)return nlohmann::json::object();
    return {{"tokenRoute",route},{"tokenDefinition",definition},{"tokenProgramId",kTokenDeployment.program},
        {"ataProgramId",kAtaDeployment.program},{"sourceKind","associated"},{"sourceHolding",*source},
        {"destinationKind",foreign?"foreign_private":"owned_private"},{"destinationHolding",recipient},{"destinationOwner",""},
        {"destinationInput",recipient},{"tokenPrivateRecipient",recipient},{"recipient",recipient},
        {"recipientKind",foreign?"foreign_private":"owned_private"},{"associatedOperation","transfer"},
        {"tokenAmountLe16",amount},{"tokenAmountRaw",detail::le16HexToDecimal(amount)},{"mutableProgramRisk",true},
        {"ataImageBound",false},{"tokenImageBound",!foreign},{"asyncDeliveryRisk",foreign},{"deliveryMode",foreign?"clear":"atomic"},
        {"payer",owner},{"payerKind","public"},{"publicFeePayerVisible",true}};
}
struct AssociatedPrivateProposal {std::string definition,recipient,amount_le16,link,route;};
inline bool associatedPrivateProposalPrefix(std::string_view s){return s.starts_with(kAssociatedOwnedPrivateProposal)||s.starts_with(kAssociatedForeignPrivateProposal);}
inline std::optional<AssociatedPrivateProposal> parseAssociatedPrivateProposal(std::string_view payload){
    const bool foreign=payload.starts_with(kAssociatedForeignPrivateProposal);
    if(!foreign&&!payload.starts_with(kAssociatedOwnedPrivateProposal))return std::nullopt;
    payload.remove_prefix(foreign?kAssociatedForeignPrivateProposal.size():kAssociatedOwnedPrivateProposal.size());
    if(payload.size()!=64+1+32+1+(foreign?2018:64)||payload[64]!='/'||payload[97]!='/')return std::nullopt;
    AssociatedPrivateProposal p{std::string(payload.substr(0,64)),foreign?"":std::string(payload.substr(98)),std::string(payload.substr(65,32)),
       foreign?std::string(payload.substr(98)):"",foreign?kAssociatedForeignPrivateRoute:kAssociatedOwnedPrivateRoute};
    if(!isProgramCallId(p.definition)||!detail::isLowerHexString(p.amount_le16,32)||p.amount_le16.find_first_not_of('0')==std::string::npos||
       (foreign?!foreignTokenReceiveRequestSyntax(p.link):!isProgramCallId(p.recipient)))return std::nullopt;
    return p;
}
}

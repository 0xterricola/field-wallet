// SPDX-License-Identifier: MIT OR Apache-2.0
#pragma once
#include "token_owned_private_intent.h"

namespace field::token_review {
inline constexpr auto kForeignPublicSource = "public_to_foreign_private_token_v1";
inline constexpr auto kForeignPrivateSource = "private_to_foreign_private_token_v1";
inline constexpr auto kAsyncTokenPrefix = "async-token-v1/";

inline bool foreignTokenReceiveRequestSyntax(std::string_view request) {
    constexpr std::string_view prefix="field-token-receive:v1:";
    return request.size()==2018&&request.starts_with(prefix)&&
        request.find_first_not_of("ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789-_",prefix.size())==std::string_view::npos&&
        std::string_view("AEIMQUYcgkosw048").find(request.back())!=std::string_view::npos;
}
inline std::optional<std::string> foreignExecutionDigest(std::string_view command) {
    if(!command.starts_with(kAsyncTokenPrefix))return std::nullopt;
    const std::string raw(command.substr(std::char_traits<char>::length(kAsyncTokenPrefix)));
    return isProgramCallId(raw)?std::optional<std::string>(raw):std::nullopt;
}

struct ForeignPrivateIntent {
    generic_approval::Review root;
    std::string route, recipient, definition, amount_le16;
    // Commit to the exact decoder-verified request bytes. Never store keys,
    // the clear request, a claimed recipient balance, or transfer ciphertext.
    std::string request_hash, init_hash, init_payer, init_commitment;
    std::string verified_head, history_hash, delivery;
    std::string definition_state_hash;
    TokenTrust trust;
    uint64_t native_claim_count=0;
    std::string native_claim_amount="0";
    bool accepts_async=false, accepts_mutable=false, accepts_reserve=false;
    bool recovery_bound=false; // explicit, independently verified public delivery branch
};
inline bool foreignPrivateSource(const ForeignPrivateIntent& i) {
    return i.route==kForeignPrivateSource;
}
inline std::optional<nlohmann::json> canonicalTerms(const ForeignPrivateIntent& i) {
    auto root=generic_approval::canonicalTerms(i.root);
    const auto& id=i.root.identity;
    const bool priv=foreignPrivateSource(i), mut=i.trust.category==kMutableTestnet;
    if(!root||(!priv&&i.route!=kForeignPublicSource)||i.root.reserve_only!=priv||
       // Live source grant separately verified by the state boundary.
       !validOwnedPrivateCallerKey(id.caller_key)||!i.accepts_async||i.accepts_reserve!=priv||
       i.accepts_mutable!=mut||i.delivery!=(priv?"sealed":"clear")||(priv&&i.recovery_bound)||
       (!mut&&i.trust.category!=kRegisteredImmutable)||
       id.zone!=kTokenDeployment.zone||id.program!=kTokenDeployment.program||
       id.image!=kTokenDeployment.image||id.idl_sha256!=kIdlSha256||
       i.trust.header_sha256!=ownedPrivatePinnedHeaderHash(!mut)||
       i.trust.elf_sha256!=kTokenDeployment.user_elf_sha256||
       i.recipient==id.signer||i.recipient==i.definition||
       i.native_claim_count>(priv?4:0)||
       !generic_approval::canonicalDecimal(i.native_claim_amount)||
       ((i.native_claim_count==0)!=(i.native_claim_amount=="0"))) return std::nullopt;
    for(const auto* hash:{&i.request_hash,&i.init_hash,&i.init_payer,&i.init_commitment,
                          &i.verified_head,&i.history_hash,&i.definition_state_hash,&i.trust.registry_snapshot_sha256})
        if(!isProgramCallId(*hash))return std::nullopt;
    auto plan=buildTokenTransferPlan(id.signer,i.recipient,i.definition,id.program,i.amount_le16);
    if(!plan||loaderBytesHex(plan->message)!=id.instruction_hex)return std::nullopt;
    return nlohmann::json{
        {"route",i.route},{"root",*root},{"recipient",i.recipient},{"definition",i.definition},
        {"amount_le16",i.amount_le16},{"receiveRequest",{{"hash",i.request_hash},
        {"initTx",i.init_hash},{"initPayer",i.init_payer},{"initCommitment",i.init_commitment}}},
        {"verifiedHead",i.verified_head},{"historyHash",i.history_hash},{"definitionStateHash",i.definition_state_hash},{"delivery",i.delivery},{"recoveryBound",i.recovery_bound},
        {"category",i.trust.category},{"header",i.trust.header_sha256},{"elf",i.trust.elf_sha256},
        {"registry",i.trust.registry_snapshot_sha256},{"claimCount",i.native_claim_count},
        {"claimAmount",i.native_claim_amount},{"asyncAccepted",i.accepts_async},
        {"mutableAccepted",i.accepts_mutable},{"reserveAccepted",i.accepts_reserve}};
}
inline std::optional<ForeignPrivateIntent> parseForeignPrivateTerms(const nlohmann::json& j) try {
    ForeignPrivateIntent i;
    auto root=generic_approval::parseTerms(j.at("root")); if(!root)return std::nullopt;
    i.root=*root;
    const auto& r=j.at("receiveRequest");
    auto s=[](const auto& obj,const char* k){return obj.at(k).template get<std::string>();};
    i.route=s(j,"route"); i.recipient=s(j,"recipient"); i.definition=s(j,"definition");
    i.amount_le16=s(j,"amount_le16");
    i.request_hash=s(r,"hash"); i.init_hash=s(r,"initTx"); i.init_payer=s(r,"initPayer");
    i.init_commitment=s(r,"initCommitment"); i.verified_head=s(j,"verifiedHead");
    i.history_hash=s(j,"historyHash"); i.definition_state_hash=s(j,"definitionStateHash"); i.delivery=s(j,"delivery");
    i.trust.category=s(j,"category"); i.trust.header_sha256=s(j,"header");
    i.trust.elf_sha256=s(j,"elf"); i.trust.registry_snapshot_sha256=s(j,"registry");
    if(!j.at("claimCount").is_number_unsigned())return std::nullopt;
    i.native_claim_count=j.at("claimCount").get<uint64_t>();
    i.native_claim_amount=s(j,"claimAmount"); i.accepts_async=j.at("asyncAccepted").get<bool>();
    i.accepts_mutable=j.at("mutableAccepted").get<bool>();
    i.accepts_reserve=j.at("reserveAccepted").get<bool>();
    i.recovery_bound=j.at("recoveryBound").get<bool>();
    auto expected=canonicalTerms(i);
    return expected&&*expected==j?std::optional<ForeignPrivateIntent>{i}:std::nullopt;
} catch(const nlohmann::json::exception&) { return std::nullopt; }

inline std::optional<std::string> digest(const ForeignPrivateIntent& i) {
    auto terms=canonicalTerms(i);
    if(!terms)return std::nullopt;
    return sha256Hex(std::string("Field/async-token-intent/v1\0",28)+terms->dump());
}

struct ForeignPrivateFreshQuote {
    generic_approval::FreshQuote quote;
    std::string canonical_request_bytes;
    // Must be set only by trusted Core verifiers, never request/SDK input.
    bool request_decoded_and_exactly_bound=false, foreign_not_owned=false;
    bool initialization_and_current_history_verified=false, delivery_mode_verified=false;
    bool sdk_source_grant_verified=false;
    bool recovery_branch_verified=false, recovery_bound=false;
    bool reviewed_prefix_verified=false;
    std::string reviewed_head, reviewed_history;
    uint64_t reviewed_height=0;
};
inline const char* refusal(const ForeignPrivateIntent& reviewed,const std::string& approved,
    const ForeignPrivateIntent& fresh,const ForeignPrivateFreshQuote& evidence,
    bool consumed,bool pending,bool deployment,bool mutable_ack=false) {
    if(consumed||!pending||!deployment||(reviewed.accepts_mutable&&!mutable_ack))return "async_token_not_authorized";
    const auto expected=digest(reviewed);
    if(!expected||!canonicalTerms(fresh)||*expected!=approved||fresh.root.height<reviewed.root.height)
        return "async_token_context_changed";
    auto normalized=fresh;
    if(fresh.root.height!=reviewed.root.height){
        if(!evidence.reviewed_prefix_verified||evidence.reviewed_head!=reviewed.verified_head||
           evidence.reviewed_history!=reviewed.history_hash||evidence.reviewed_height!=reviewed.root.height)
            return "async_token_history_unverified";
        normalized.verified_head=reviewed.verified_head;
        normalized.history_hash=reviewed.history_hash;normalized.root.height=reviewed.root.height;
    }
    if(!foreignPrivateSource(reviewed)){
        normalized.root.estimated_fee=reviewed.root.estimated_fee;
        normalized.root.reserve_at_head=reviewed.root.reserve_at_head;
    }
    if(canonicalTerms(normalized)!=canonicalTerms(reviewed))return "async_token_context_changed";
    const auto& q=evidence.quote;
    if((reviewed.root.identity.caller_key!="wallet:token"&&!evidence.sdk_source_grant_verified)||
       !evidence.request_decoded_and_exactly_bound||!evidence.foreign_not_owned||
       !evidence.initialization_and_current_history_verified||!evidence.delivery_mode_verified||
       (!foreignPrivateSource(reviewed)&&(!evidence.recovery_branch_verified||evidence.recovery_bound!=reviewed.recovery_bound))||
       !foreignTokenReceiveRequestSyntax(evidence.canonical_request_bytes)||
       sha256Hex(evidence.canonical_request_bytes)!=reviewed.request_hash||
       !(q.identity==fresh.root.identity)||!q.account_and_grant_verified||
       !q.program_and_idl_verified||!q.coherent_snapshot||!q.unsigned_simulation_succeeded||
       q.height!=fresh.root.height||q.cycles>fresh.root.gas_limit||
       q.wire_bytes!=fresh.root.wire_bytes||q.reserve_at_head!=fresh.root.reserve_at_head)
        return "async_token_fresh_evidence_unavailable";
    if(foreignPrivateSource(fresh))return nullptr;
    const auto root_digest=generic_approval::digest(reviewed.root);
    return root_digest?generic_approval::refusal(reviewed.root,*root_digest,q,false,true):
        "async_token_fee_invalid";
}
} // namespace field::token_review

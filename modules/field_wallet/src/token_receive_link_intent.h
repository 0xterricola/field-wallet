// SPDX-License-Identifier: MIT OR Apache-2.0
#pragma once
#include "token_foreign_private_intent.h"
namespace field::token_review {
inline constexpr auto kReceiveLinkRoute="private_token_receive_link_v1";
inline constexpr auto kTokenLinkPrefix="token-link-v1/";
inline bool retryReceiveLinkPreflight(bool attempted,bool certified,std::string_view reason,
    unsigned attempt,bool withinDeadline){
    return !attempted&&certified&&attempt<2&&withinDeadline&&
        (reason=="token_quote_head_changed"||reason=="token_quote_private_sync_needed");
}
inline std::optional<std::string> receiveLinkExecutionDigest(std::string_view command) {
    if(!command.starts_with(kTokenLinkPrefix))return std::nullopt;
    const std::string raw(command.substr(std::char_traits<char>::length(kTokenLinkPrefix)));
    return isProgramCallId(raw)?std::optional<std::string>(raw):std::nullopt;
}
struct ReceiveLinkIntent {
    generic_approval::Review root;
    std::string holder, definition, holder_default_state_hash, definition_state_hash, verified_head;
    TokenTrust trust;
    bool accepts_linkage=false, accepts_mutable=false;
};
inline std::optional<nlohmann::json> canonicalTerms(const ReceiveLinkIntent& i) {
    const auto r=generic_approval::canonicalTerms(i.root);
    const auto& id=i.root.identity;
    const bool mut=i.trust.category==kMutableTestnet;
    const auto plan=buildTokenInitializationPlan(i.holder,i.definition,id.program);
    if(!r||!plan||!i.accepts_linkage||i.accepts_mutable!=mut||i.root.reserve_only||
       id.caller_key!="wallet:token"||id.signer==i.holder||id.signer==i.definition||
       id.signer==id.program||id.zone!=kTokenDeployment.zone||id.program!=kTokenDeployment.program||
       id.image!=kTokenDeployment.image||id.idl_sha256!=kIdlSha256||
       id.instruction_hex!=loaderBytesHex(plan->message)||i.root.gas_limit<kPrivateVerifyGas||
       (!mut&&i.trust.category!=kRegisteredImmutable)||
       i.trust.header_sha256!=ownedPrivatePinnedHeaderHash(!mut)||
       i.trust.elf_sha256!=kTokenDeployment.user_elf_sha256||
       !isProgramCallId(i.trust.registry_snapshot_sha256)||!isProgramCallId(i.holder_default_state_hash)||
       !isProgramCallId(i.definition_state_hash)||!isProgramCallId(i.verified_head))return std::nullopt;
    return nlohmann::json{{"route",kReceiveLinkRoute},{"root",*r},{"holder",i.holder},
        {"definition",i.definition},{"holderDefaultStateHash",i.holder_default_state_hash},
        {"definitionStateHash",i.definition_state_hash},{"verifiedHead",i.verified_head},
        {"payerAuthority","native_fee_only"},{"holderAuthority","initialize_empty_holding_only"},
        {"tokenAmount","0"},{"category",i.trust.category},{"header",i.trust.header_sha256},
        {"elf",i.trust.elf_sha256},{"registry",i.trust.registry_snapshot_sha256},
        {"initializationPrivacyLink",i.accepts_linkage},{"mutableAccepted",i.accepts_mutable}};
}
inline std::optional<ReceiveLinkIntent> parseReceiveLinkTerms(const nlohmann::json& j) try {
    ReceiveLinkIntent i;
    auto r=generic_approval::parseTerms(j.at("root"));if(!r)return std::nullopt;i.root=*r;
    auto s=[&](const char* k){return j.at(k).get<std::string>();};
    i.holder=s("holder");i.definition=s("definition");i.holder_default_state_hash=s("holderDefaultStateHash");
    i.definition_state_hash=s("definitionStateHash");i.verified_head=s("verifiedHead");
    i.trust={s("category"),s("registry"),s("header"),s("elf")};
    i.accepts_linkage=j.at("initializationPrivacyLink").get<bool>(); i.accepts_mutable=j.at("mutableAccepted").get<bool>();
    auto c=canonicalTerms(i);return c&&*c==j?std::optional<ReceiveLinkIntent>(i):std::nullopt;
} catch(const nlohmann::json::exception&) {return std::nullopt;}
inline std::optional<std::string> digest(const ReceiveLinkIntent& i) {
    auto terms=canonicalTerms(i);if(!terms)return std::nullopt;
    std::string domain="Field/token-receive-link/v1";domain.push_back('\0');
    return sha256Hex(domain+terms->dump());
}
struct ReceiveLinkFreshQuote {
    generic_approval::FreshQuote quote;
    bool owned_public_payer=false, owned_regular_private_holder=false;
    bool fresh_default_holder_verified=false, exact_definition_and_header_verified=false;
    bool holder_only_authorizes_initialize=false, payer_only_authorizes_native_fee=false;
    bool reviewed_ancestor_verified=false;
    std::string reviewed_head;
    uint64_t reviewed_height=0;
};
inline const char* refusal(const ReceiveLinkIntent& reviewed,const std::string& approved,
    const ReceiveLinkIntent& fresh,const ReceiveLinkFreshQuote& e,bool consumed,bool pending,
    bool deployment,bool mutable_ack=false) {
    if(consumed||!pending||!deployment||(reviewed.accepts_mutable&&!mutable_ack))return "link_not_authorized";
    auto a=digest(reviewed);
    if(!a||!canonicalTerms(fresh)||*a!=approved||fresh.root.height<reviewed.root.height)return "link_context_changed";
    auto normalized=fresh;
    if(fresh.root.height!=reviewed.root.height){
        if(!e.reviewed_ancestor_verified||e.reviewed_head!=reviewed.verified_head||
           e.reviewed_height!=reviewed.root.height)return "link_ancestry_unverified";
        normalized.verified_head=reviewed.verified_head;normalized.root.height=reviewed.root.height;
    }
    normalized.root.estimated_fee=reviewed.root.estimated_fee;normalized.root.reserve_at_head=reviewed.root.reserve_at_head;
    if(canonicalTerms(normalized)!=canonicalTerms(reviewed))return "link_context_changed";
    if(!e.owned_public_payer||!e.owned_regular_private_holder||!e.fresh_default_holder_verified||
       !e.exact_definition_and_header_verified||!e.holder_only_authorizes_initialize||
       !e.payer_only_authorizes_native_fee||e.quote.height!=fresh.root.height||
       e.quote.reserve_at_head!=fresh.root.reserve_at_head)return "link_evidence_unavailable";
    const auto d=generic_approval::digest(reviewed.root);
    return d?generic_approval::refusal(reviewed.root,*d,e.quote,false,true):"link_fee_invalid";
}
// Metadata is accepted only against independently verified initialization
// capture and a successful exact receipt. No metadata is synthesized from a
// current holding, inclusion alone, or returned hash alone.
struct ReceiveLinkCapture {
    std::string tx_hash, block_hash, initial_commitment, initial_nonce;
    uint64_t block_height=0;
    bool verified_exact_private_poststate=false, verified_payer_and_receipt=false;
    std::string canonical_link;
    bool verified_encoded_link_matches_capture=false;
};
// Exact hash, pinned zone, receipt arithmetic and reviewed public payer fee
// limits apply to both success and revert. Link capture is success-only.
inline bool receiveLinkReceiptWithinReview(const ReceiveLinkIntent& i,
    const std::string& expected_hash,const nlohmann::json& receipt) {
    if(!canonicalTerms(i)||!validSequencerReceipt(receipt,expected_hash,i.root.identity.zone))return false;
    const auto charged=detail::parseU128Decimal(receipt["charged"].get<std::string>());
    const auto refund=detail::parseU128Decimal(receipt["refund"].get<std::string>());
    const auto max=detail::parseU128Decimal(i.root.approved_maximum);
    return charged&&refund&&max&&*charged&&*charged<=*max&&*refund<=*max-*charged&&receipt["tip"]=="0"&&
       std::stoull(receipt["gas_exec"].get<std::string>())>=kPrivateVerifyGas&&
       std::stoull(receipt["gas_exec"].get<std::string>())<=i.root.gas_limit&&
       std::stoull(receipt["gas_stor"].get<std::string>())==i.root.wire_bytes;
 }
inline std::optional<nlohmann::json> initializedReceiveLinkMetadata(const ReceiveLinkIntent& i,
    const std::string& expected_hash,const nlohmann::json& receipt,const ReceiveLinkCapture& c) {
    if(!receiveLinkReceiptWithinReview(i,expected_hash,receipt)||
       receipt["success"]!=true||c.tx_hash!=expected_hash||!c.verified_exact_private_poststate||
       !c.verified_payer_and_receipt||!c.verified_encoded_link_matches_capture||
       !foreignTokenReceiveRequestSyntax(c.canonical_link)||!isProgramCallId(c.block_hash)||!isProgramCallId(c.initial_commitment)||
       !generic_approval::canonicalDecimal(c.initial_nonce)||!c.block_height||
       receipt["block"]!=std::to_string(c.block_height))return std::nullopt;
    return nlohmann::json{{"version",1},{"approvalDigest",*digest(i)},{"holder",i.holder},
        {"payer",i.root.identity.signer},{"zone",i.root.identity.zone},
        {"program",i.root.identity.program},{"image",i.root.identity.image},{"definition",i.definition},
        {"initTx",c.tx_hash},{"initBlockHash",c.block_hash},{"initHeight",c.block_height},
        {"initCommitment",c.initial_commitment},{"initNonce",c.initial_nonce},
        {"tokenReceiveLink",c.canonical_link},{"tokenReceiveLinkSha256",sha256Hex(c.canonical_link)}};
}
}

// SPDX-License-Identifier: MIT OR Apache-2.0
#pragma once
#include "token_public_request.h"
#include "generic_public_plan.h"
#include "public_initial_key.h"

namespace field::token_review {
inline constexpr std::array<std::string_view,2> kAtaSegments{
    "fecb3d70bc4d5637a30ac0bca5496ebd7465fc367c2b6ab31e272f2437378717",
    "a97cdfe5ed8c5884af532d7e5ec38a9599ae18796d4a9455a9b05c199f933855"};
inline constexpr PinnedProgramArtifact kAtaDeployment{
    kTokenDeployment.zone,"b1299858809b9be2983f9bb716da31c376bcc5057fb3b6ff22a30ea6e79a5541",
    kTokenDeployment.loader,"0506eb887d8a4c2bc137ab322e98b7f5c03f24a0582ea4de62b88fc099004465",
    "f31e06c9318a556c91ab21e72bc8f38c8047001d60d2c2843af75d68f12247d9",194760,kAtaSegments};
inline constexpr auto kAtaIdlSha256="39393cdda18b7e428bedd66007b4242955ef6579d6189465636b650d6361c5f7";
inline constexpr auto kAtaRoute="public_associated_token_v1";
inline constexpr auto kAtaAckPrefix="mutable-ata-v1/";

// Pinned upstream ata_core::compute_ata_seed and pinned LEZ AccountId::for_public_pda.
// The account ID is not a signer and is not an account in the wallet's inventory.
inline std::optional<std::string> associatedHoldingId(std::string_view owner,std::string_view definition) {
    if(!isProgramCallId(std::string(owner))||!isProgramCallId(std::string(definition)))return std::nullopt;
    auto parts=decodeProgramActorHex(std::string(kTokenDeployment.program)+std::string(owner)+std::string(definition));
    if(!parts)return std::nullopt;
    const auto seed=programArtifactSha256(*parts);
    auto bytes=decodeProgramActorHex(std::string(kAtaDeployment.program)+seed);
    if(!bytes)return std::nullopt;
    std::string domain="/LEE/v0.2/AccountId/PDA/";
    domain.resize(32,'\0');
    domain.append(reinterpret_cast<const char*>(bytes->data()),bytes->size());
    return sha256Hex(domain);
}

struct AssociatedCall {
    std::string owner,definition,operation,source_kind,destination_kind,destination_owner,amount_le16;
    bool operator==(const AssociatedCall&)const=default;
};
struct AssociatedPlan {
    GenericPublicPlan call;
    std::string source_holding,destination_holding;
};

// Explicit public holding kinds only. Create is restricted to selected owner,
// even though the official program permits anyone to pay to create an ATA.
inline std::optional<AssociatedPlan> associatedPlan(const AssociatedCall& c) {
    if(!isProgramCallId(c.owner)||!isProgramCallId(c.definition)||c.owner==c.definition||
       c.owner==kAtaDeployment.program||c.owner==kTokenDeployment.program||
       c.definition==kAtaDeployment.program||c.definition==kTokenDeployment.program)return std::nullopt;
    const auto derived=associatedHoldingId(c.owner,c.definition);
    if(!derived||*derived==c.owner||*derived==c.definition)return std::nullopt;
    AssociatedPlan p;
    p.call.payer_account_id=c.owner;
    const auto token=std::string(kTokenDeployment.program),ata=std::string(kAtaDeployment.program);
    std::string hex;
    if(c.operation=="initialize"){
        if(c.source_kind!="associated"||!c.destination_kind.empty()||!c.destination_owner.empty()||!c.amount_le16.empty())return std::nullopt;
        p.source_holding=*derived;p.destination_holding=c.definition;
        p.call.account_ids={c.owner,*derived,c.definition};p.call.actor_program_ids={ata,token,token};
        p.call.signing_requirements={true,false,false};hex="00"+token+c.owner+c.definition;
    }else if(c.operation=="transfer"){
        if((c.source_kind!="associated"&&c.source_kind!="direct")||
           (c.destination_kind!="associated"&&c.destination_kind!="direct"&&c.destination_kind!="holding")||
           (c.source_kind=="direct"&&c.destination_kind=="direct")||
           !isProgramCallId(c.destination_owner)||c.destination_owner==c.definition||
           c.destination_owner==ata||c.destination_owner==token||
           !detail::isLowerHexString(c.amount_le16,32)||c.amount_le16.find_first_not_of('0')==std::string::npos)return std::nullopt;
        auto dest=c.destination_kind=="associated"?associatedHoldingId(c.destination_owner,c.definition):std::optional<std::string>(c.destination_owner);
        if(!dest)return std::nullopt;
        p.source_holding=c.source_kind=="associated"?*derived:c.owner;
        p.destination_holding=*dest;
        if(p.source_holding==*dest||*dest==c.definition||*dest==ata||*dest==token)return std::nullopt;
        if(c.source_kind=="associated"){
            // Root owner@ATA and recipient owner@token are distinct actor
            // mentions even when their account IDs match. The runtime must
            // preserve the exact actor pair; only root authorizes.
            p.call.account_ids={c.owner,*derived,*dest};p.call.actor_program_ids={ata,token,token};
            p.call.signing_requirements={true,false,false};
            hex="01"+token+c.definition+*dest+c.amount_le16;
        }else{
            auto ordinary=buildTokenTransferPlan(c.owner,*dest,c.definition,token,c.amount_le16);
            if(!ordinary)return std::nullopt;
            p.call=*ordinary;return p;
        }
    }else return std::nullopt;
    auto message=decodeProgramActorHex(hex);if(!message)return std::nullopt;p.call.message=*message;
    return p;
}

// Only exact deployed mutable bytecode is admitted. Both programs remain
// mutable at inclusion: never claim an immutable settlement guarantee.
struct AtaTrust {
    std::string header_sha256,elf_sha256,registry_snapshot_sha256;
    bool operator==(const AtaTrust&)const=default;
};
inline bool validAtaTrust(const AtaTrust& t){
    const auto header=decodeProgramActorHex("00"+std::string(kAtaDeployment.image)+std::string(kAtaSegments.front())+"00");
    return header&&t.header_sha256==programArtifactSha256(*header)&&t.elf_sha256==kAtaDeployment.user_elf_sha256&&isProgramCallId(t.registry_snapshot_sha256);
}
template<class Read,class Current>
std::optional<AtaTrust> verifyAtaTrust(Read&& read,Current&& current,std::vector<std::uint8_t>* elf_out=nullptr,ProgramRegistryLookup* checked_lookup=nullptr){
    const auto pin=activeProgramRegistryPin();const auto zone=std::string(kAtaDeployment.zone),program=std::string(kAtaDeployment.program);
    if(pin.zone!=zone||!current())return std::nullopt;
    const auto before=lookupProgramRegistry(pin,zone,program,read,current);
    const auto expected_header="00"+std::string(kAtaDeployment.image)+std::string(kAtaSegments.front())+"00";
    if(std::string_view(before.status)!="not_registered"||before.entry||before.immutable||before.live_image!=kAtaDeployment.image||
       before.target_header_hex!=expected_header||(before.registry_entry_hex&&!before.registry_entry_hex->empty()))return std::nullopt;
    std::vector<std::uint8_t> elf;
    for(size_t i=0;i<kAtaSegments.size();++i){
        if(!current())return std::nullopt;
        auto raw=read(std::string(kAtaSegments[i]));
        auto bytes=raw?selectProgramLoaderEvidence(true,*raw,std::string(kAtaDeployment.loader)):std::nullopt;
        auto seg=bytes?decodeProgramLoaderSegment(*bytes):std::nullopt;
        if(!seg||seg->bytecode.size()!=std::min(kProgramSegmentPayloadLimit,kAtaDeployment.user_elf_size-elf.size())||
           (i+1==kAtaSegments.size()?seg->next.has_value():seg->next!=kAtaSegments[i+1]))return std::nullopt;
        elf.insert(elf.end(),seg->bytecode.begin(),seg->bytecode.end());
    }
    if(elf.size()!=kAtaDeployment.user_elf_size||programArtifactSha256(elf)!=kAtaDeployment.user_elf_sha256)return std::nullopt;
    const auto after=lookupProgramRegistry(pin,zone,program,read,current);
    if(!current()||std::string_view(after.status)!=std::string_view(before.status)||after.entry||after.immutable||after.live_image!=before.live_image||
       after.target_header_hex!=before.target_header_hex||after.registry_header_hex!=before.registry_header_hex||
       after.registry_entry_hex!=before.registry_entry_hex)return std::nullopt;
    const auto bytes=decodeProgramActorHex(expected_header);
    if(elf_out)*elf_out=elf;
    if(checked_lookup)*checked_lookup=after;
    return AtaTrust{programArtifactSha256(*bytes),programArtifactSha256(elf),sha256Hex(nlohmann::json{
        {"registry",pin.program},{"header",before.registry_header_hex},{"status",before.status},
        {"entry",before.registry_entry_hex?nlohmann::json(*before.registry_entry_hex):nlohmann::json(nullptr)}}.dump())};
}

// Authoritative adapter supplies independently read source, destination,
// definition state hashes and dual trust at coherent head; caller metadata
// is not accepted as observation. This is not an executable adapter.
// LEZ 0.4.1: signature_program_id is the system-upgrader PDA whose
// seed is SHA256("/LEE/SystemUpgrader/v1/Name" padded to 32 || "signature"
// padded to 32). Its actor state is written only after authenticated signer
// verification and protected against root/chained calls. Nonzero nonce and
// canonical Schnorr state therefore attest an ordinary signer history;
// a PDA cannot acquire it through permissionless ATA creation or credits.
// Current private-key possession is not proved. At nonce zero the initial
// key must be available and derive the exact account ID independently.
inline constexpr auto kPublicSignatureProgram="3574a26c0c848e103fc49d1d17f0c4091edd31990733acddd562823b2f59874e";
struct AssociatedOwnerAuthority {
    std::string kind, evidence_sha256;
    bool operator==(const AssociatedOwnerAuthority&)const=default;
};
inline std::optional<AssociatedOwnerAuthority> localAssociatedOwnerAuthority(const std::string& owner,const std::string& commitment){
    auto initial=canonicalInitialKey(commitment,owner);
    if(!initial||initial->key_type!="schnorr")return std::nullopt;
    return AssociatedOwnerAuthority{"wallet_initial_key",sha256Hex(nlohmann::json{{"owner",owner},{"initial",initial->text}}.dump())};
}
inline std::optional<AssociatedOwnerAuthority> externalAssociatedOwnerAuthority(const std::string& owner,const std::string& raw){
    if(!isProgramCallId(owner)||!isLezPublicAccountJson(raw))return std::nullopt;
    auto j=nlohmann::json::parse(raw);auto nonce=j["nonce"].get<std::string>();
    if(!generic_approval::canonicalDecimal(nonce)||nonce=="0")return std::nullopt;
    const auto key=tokenActorData(raw,kPublicSignatureProgram);
    if(!key||key->size()!=66||!key->starts_with("00")||!detail::isLowerHexString(*key,66)||
       key->find_first_not_of('0',2)==std::string::npos)return std::nullopt;
    return AssociatedOwnerAuthority{"protected_signer_history",sha256Hex(nlohmann::json{
        {"owner",owner},{"nonce",nonce},{"signature_program",kPublicSignatureProgram},{"key_state",*key}}.dump())};
}
struct AssociatedIntent {
    generic_approval::Review root;
    AssociatedCall call;
    std::string source_state_hash,destination_state_hash,definition_state_hash;
    TokenTrust token_trust;
    AtaTrust ata_trust;
    std::optional<AssociatedOwnerAuthority> destination_owner_authority;
};
inline std::optional<nlohmann::json> canonicalTerms(const AssociatedIntent& i){
    const auto root=generic_approval::canonicalTerms(i.root);const auto p=associatedPlan(i.call);
    if(!root||!p||i.root.reserve_only||i.root.identity.zone!=kAtaDeployment.zone||
       i.root.identity.signer!=i.call.owner||i.root.identity.program!=p->call.actor_program_ids[0]||
       i.root.identity.instruction_hex!=loaderBytesHex(p->call.message)||
       i.root.identity.image!=(i.call.source_kind=="associated"?kAtaDeployment.image:kTokenDeployment.image)||
       i.root.identity.idl_sha256!=(i.call.source_kind=="associated"?kAtaIdlSha256:kIdlSha256)||
       !isProgramCallId(i.source_state_hash)||!isProgramCallId(i.destination_state_hash)||
       !isProgramCallId(i.definition_state_hash)||!validAtaTrust(i.ata_trust))return std::nullopt;
    if(i.call.destination_kind=="associated"){
        if(!i.destination_owner_authority||
           (i.destination_owner_authority->kind!="wallet_initial_key"&&i.destination_owner_authority->kind!="protected_signer_history")||
           !isProgramCallId(i.destination_owner_authority->evidence_sha256))return std::nullopt;
    }else if(i.destination_owner_authority)return std::nullopt;
    // Reuse exact token mutable trust policy, not a general mutable image.
    Intent t;t.root=i.root;t.root.identity.program=std::string(kTokenDeployment.program);
    t.root.identity.image=std::string(kTokenDeployment.image);t.root.identity.idl_sha256=kIdlSha256;
    t.trust=i.token_trust;t.header_sha256=t.trust.header_sha256;t.definition_state_hash=i.definition_state_hash;
    if(t.trust.category!=kMutableTestnet||!validTrust(t))return std::nullopt;
    return nlohmann::json{{"route",kAtaRoute},{"root",*root},{"operation",i.call.operation},{"owner",i.call.owner},
      {"definition",i.call.definition},{"source_kind",i.call.source_kind},{"destination_kind",i.call.destination_kind},
      {"destination_input",i.call.destination_owner},{"amount_le16",i.call.amount_le16},
      {"source_holding",p->source_holding},{"destination_holding",p->destination_holding},
      {"source_state",i.source_state_hash},{"destination_state",i.destination_state_hash},{"definition_state",i.definition_state_hash},
      {"destination_owner_authority",i.destination_owner_authority?nlohmann::json{{"kind",i.destination_owner_authority->kind},{"evidence",i.destination_owner_authority->evidence_sha256}}:nlohmann::json(nullptr)},
      {"actors",p->call.account_ids},{"actor_programs",p->call.actor_program_ids},{"authorizes",p->call.signing_requirements},
      {"token_trust",tokenTrustJson(i.token_trust,i.root.identity.zone,kTokenDeployment.program)},
      {"ata_trust",{{"header",i.ata_trust.header_sha256},{"elf",i.ata_trust.elf_sha256},{"registry",i.ata_trust.registry_snapshot_sha256},
                    {"program",kAtaDeployment.program},{"image",kAtaDeployment.image},{"idl",kAtaIdlSha256},{"mutable",true}}}};
}
inline std::optional<std::string> digest(const AssociatedIntent& i){
    auto terms=canonicalTerms(i);if(!terms)return std::nullopt;
    std::string domain="Field/token-associated-intent/v1";domain.push_back('\0');return sha256Hex(domain+terms->dump());
}
inline std::optional<AssociatedIntent> parseAssociatedTerms(const nlohmann::json& j)try{
    AssociatedIntent i;auto root=generic_approval::parseTerms(j.at("root"));if(!root)return std::nullopt;i.root=*root;
    auto s=[&](const char* key){return j.at(key).get<std::string>();};
    i.call={s("owner"),s("definition"),s("operation"),s("source_kind"),s("destination_kind"),s("destination_input"),s("amount_le16")};
    i.source_state_hash=s("source_state");i.destination_state_hash=s("destination_state");i.definition_state_hash=s("definition_state");
    const auto& t=j.at("token_trust");i.token_trust={t.at("category"),t.at("registrySnapshotSha256"),t.at("headerSha256"),t.at("elfSha256")};
    const auto& a=j.at("ata_trust");i.ata_trust={a.at("header"),a.at("elf"),a.at("registry")};
    const auto& auth=j.at("destination_owner_authority");
    if(!auth.is_null())i.destination_owner_authority=AssociatedOwnerAuthority{auth.at("kind"),auth.at("evidence")};
    auto terms=canonicalTerms(i);return terms&&*terms==j?std::optional<AssociatedIntent>(i):std::nullopt;
}catch(...){return std::nullopt;}
inline const char* refusal(const AssociatedIntent& review,const std::string& approved,const AssociatedIntent& fresh,
    const generic_approval::FreshQuote& quote,bool consumed,bool pending,bool deployment_verified,bool mutable_ack){
    if(!deployment_verified)return "ata_deployment_unverified";
    if(!mutable_ack)return "ata_mutable_risk_not_acknowledged";
    const auto d=digest(review);if(!d||*d!=approved)return "ata_approval_mismatch";
    auto compare=fresh;compare.root=review.root;
    // Same physical owner, selected holding, exact destination, state and both
    // bytecode observations; only the ordinary public fee quote may refresh.
    if(!canonicalTerms(fresh)||canonicalTerms(compare)!=canonicalTerms(review)||fresh.root.identity!=quote.identity)return "ata_context_changed";
    const auto r=generic_approval::digest(review.root);
    return r?generic_approval::refusal(review.root,*r,quote,consumed,pending):"ata_approval_mismatch";
}
}

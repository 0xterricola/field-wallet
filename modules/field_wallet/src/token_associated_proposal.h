// SPDX-License-Identifier: MIT OR Apache-2.0
#pragma once
#include "token_associated_intent.h"
#include "token_effect_preview.h"
#include "token_foreign_private_scope.h"

namespace field::token_review {
// Existing provider payloads are not reinterpreted. Dedicated prefix is
// reserved even when the execution adapter is unavailable; no generic fallback.
inline constexpr std::string_view kAssociatedProposalPrefix="token-associated-public-v1/";
inline bool associatedProposalPrefix(std::string_view s){return s.starts_with(kAssociatedProposalPrefix);}
inline std::optional<AssociatedCall> parseAssociatedProposal(std::string_view owner,std::string_view outer_program,std::string_view payload){
    if(!associatedProposalPrefix(payload)||payload.size()>400)return std::nullopt;
    payload.remove_prefix(kAssociatedProposalPrefix.size());
    std::array<std::string,6> f;
    for(size_t i=0;i<f.size();++i){
        const auto split=payload.find('/');
        if(i+1==f.size()){if(split!=std::string_view::npos)return std::nullopt;f[i]=payload;}
        else{if(split==std::string_view::npos)return std::nullopt;f[i]=payload.substr(0,split);payload.remove_prefix(split+1);}
    }
    AssociatedCall c{std::string(owner),f[0],f[1],f[2],f[3],f[4],f[5]};
    auto p=associatedPlan(c);
    if(!p||p->call.actor_program_ids[0]!=outer_program)return std::nullopt;
    return c;
}
inline std::optional<std::string> associatedProposal(const AssociatedCall& c){
    if(!associatedPlan(c))return std::nullopt;
    return std::string(kAssociatedProposalPrefix)+c.definition+"/"+c.operation+"/"+c.source_kind+"/"+c.destination_kind+"/"+c.destination_owner+"/"+c.amount_le16;
}
inline bool authorizedAssociatedTokenSource(const PermissionStore& store,const std::string& caller,
    const AssociatedCall& c,const std::string& scope,const std::string& zone){
    return associatedPlan(c)&&zone==kAtaDeployment.zone&&authorizedForeignPrivateTokenSource(store,caller,c.owner,scope,zone,false);
}
inline nlohmann::json associatedPresentation(const AssociatedCall& c){
    auto p=associatedPlan(c);if(!p)return nlohmann::json::object();
    return {{"tokenRoute",kAtaRoute},{"tokenDefinition",c.definition},{"tokenProgramId",kTokenDeployment.program},
      {"ataProgramId",kAtaDeployment.program},{"associatedOperation",c.operation},{"sourceKind",c.source_kind},
      {"destinationKind",c.destination_kind},{"sourceHolding",p->source_holding},{"destinationHolding",p->destination_holding},
      {"destinationOwner",c.destination_kind=="holding"?"":c.destination_owner},{"destinationInput",c.destination_owner},{"tokenAmountLe16",c.amount_le16},
      {"tokenAmountRaw",c.amount_le16.empty()?"":detail::le16HexToDecimal(c.amount_le16)},{"mutableProgramRisk",true}};
}
inline nlohmann::json ataTrustPresentation(const AtaTrust& t){
    return {{"header",t.header_sha256},{"elf",t.elf_sha256},{"registry",t.registry_snapshot_sha256},
      {"program",kAtaDeployment.program},{"image",kAtaDeployment.image},{"idl",kAtaIdlSha256},{"mutable",true},
      {"sourceRebuild","matched"},{"declaredSourceCommit",kSourceCommit},{"artifactStatus","deployment_image_verified"}};
}
// Public holdings are shown separately. A failed ATA read never turns into a
// zero balance. No special account-inventory ownership is assigned to its PDA.
template<class Read>
std::optional<nlohmann::json> publicAssociatedHoldings(const std::string& owner,const std::string& definition,Read&& read){
    auto ata=associatedHoldingId(owner,definition);if(!ata)return std::nullopt;
    nlohmann::json entries=nlohmann::json::array();
    for(const auto& [kind,id]:std::array<std::pair<std::string,std::string>,2>{{{"direct",owner},{"associated",*ata}}}){
        auto raw=read(id);auto h=inspectTokenHolding(raw.value_or(std::string{}),definition,std::string(kTokenDeployment.program));
        nlohmann::json e={{"holdingKind",kind},{"holdingAccountId",id},{"ownerAccountId",owner},{"holdingStatus",h.status}};
        if(h.balance_raw)e["balanceRaw"]=*h.balance_raw;entries.push_back(e);
    }
    return entries;
}

// Call only after coherent head and public account classification prove
// both holding types, not merely after parsing the app's proposal. Returns
// independently observed typed state; a missing or malformed read refuses.
struct AssociatedStates {std::string source,destination,definition;};
template<class Read>
std::optional<AssociatedStates> observeAssociatedStates(const AssociatedCall& c,Read&& read){
    const auto p=associatedPlan(c);if(!p)return std::nullopt;
    const auto program=std::string(kTokenDeployment.program);
    const auto def=read(c.definition),source=read(p->source_holding),destination=read(p->destination_holding);
    if(!def||!source||!destination||!discoverTokenDefinition(*def,program))return std::nullopt;
    auto sh=inspectTokenHolding(*source,c.definition,program);
    auto hash=[&](const std::string& raw)->std::optional<std::string>{
        const auto state=tokenActorData(raw,program);
        if(state){auto bytes=decodeProgramActorHex(*state);if(bytes)return programArtifactSha256(*bytes);}
        if(isLezPublicAccountJson(raw)&&inspectTokenHolding(raw,c.definition,program).status=="not_initialized")
            return sha256Hex(std::string_view{});
        return std::nullopt;
    };
    if(c.operation=="initialize"){
        // Initializing a pre-existing holding is unnecessary and cannot
        // silently overwrite it. If it initializes between review and dispatch,
        // the fresh state differs and a new review is required.
        if(sh.status!="not_initialized")return std::nullopt;
    }else{
        if(tokenTransferAccountError(*source,*destination,p->source_holding,p->destination_holding,c.definition,program,c.amount_le16))return std::nullopt;
    }
    const auto a=hash(*source),b=hash(*destination),d=hash(*def);
    if(!a||!b||!d)return std::nullopt;
    return AssociatedStates{*a,*b,*d};
}
}

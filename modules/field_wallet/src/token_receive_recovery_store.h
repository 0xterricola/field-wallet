// SPDX-License-Identifier: MIT OR Apache-2.0
#pragma once
#include "token_attempt_journal.h"

namespace field::token_review {
// A recovered link is public receive material, but storing it links a private
// account to a historical public payer. Protect it exactly like the existing
// owner-only receive-link journal. It is merely a cached candidate; every
// retrieval must be revalidated by the existing Rust owner/chain verifier.
inline std::optional<std::string> recoveredReceiveLinkFilename(const std::string& scope,
    const std::string& zone,const std::string& holder,const std::string& definition) {
    if(!isProgramCallId(scope)||zone!=kTokenDeployment.zone||
        !isProgramCallId(holder)||!isProgramCallId(definition))return std::nullopt;
    std::string domain="Field/recovered-token-receive/v1";domain.push_back('\0');
    return "field-recovered-token-receive-"+sha256Hex(domain+scope+zone+holder+definition)+".json";
}
inline nlohmann::json recoveredReceiveLinkRecord(const std::string& scope,const std::string& zone,
    const std::string& holder,const std::string& definition,const std::string& link) {
    return {{"version",1},{"walletScopeHash",scope},{"zone",zone},{"program",kTokenDeployment.program},
        {"holder",holder},{"definition",definition},{"receiveRequest",link},{"requestSha256",sha256Hex(link)}};
}
struct RecoveredLinkRead {bool safe=false;std::optional<std::string> link;};
inline RecoveredLinkRead readRecoveredReceiveLink(const std::filesystem::path& dir,const std::string& scope,
    const std::string& zone,const std::string& holder,const std::string& definition) try {
    using namespace durable_detail;
    auto name=recoveredReceiveLinkFilename(scope,zone,holder,definition);
    std::error_code ec;
    if(!name||dir!=std::filesystem::canonical(dir,ec)||ec)return {};
    auto anchor=openAnchor(dir);
    if(!ownerOnly(anchor,true))return {};
    struct stat st{};
    if(::fstatat(anchor.get(),name->c_str(),&st,AT_SYMLINK_NOFOLLOW)!=0)
        return {errno==ENOENT,std::nullopt};
    const auto bytes=readTokenRecord(anchor,*name);
    if(!bytes)return {};
    auto record=nlohmann::json::parse(*bytes,nullptr,false);
    if(!record.is_object())return {};
    auto link=record.value("receiveRequest",std::string{});
    if(!foreignTokenReceiveRequestSyntax(link)||record!=recoveredReceiveLinkRecord(scope,zone,holder,definition,link))return {};
    return {true,std::move(link)};
} catch(const nlohmann::json::exception&) {return {};}
inline bool persistRecoveredReceiveLink(const std::filesystem::path& dir,const std::string& scope,
    const std::string& zone,const std::string& holder,const std::string& definition,const std::string& link) {
    auto name=recoveredReceiveLinkFilename(scope,zone,holder,definition);
    if(!name||!foreignTokenReceiveRequestSyntax(link))return false;
    auto previous=readRecoveredReceiveLink(dir,scope,zone,holder,definition);
    if(!previous.safe)return false;
    // Never overwrite an already saved different identity/evidence; this
    // recovery file isn't a payment journal, and a conflict must be explicit.
    if(previous.link)return *previous.link==link;
    if(!writeFileDurablyUnder(dir,dir/(*name),recoveredReceiveLinkRecord(scope,zone,holder,definition,link).dump(),false))return false;
    const auto reread=readRecoveredReceiveLink(dir,scope,zone,holder,definition);
    return reread.safe&&reread.link&&*reread.link==link;
}
}

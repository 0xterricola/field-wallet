// SPDX-License-Identifier: MIT OR Apache-2.0
#pragma once

// Append-only attempt barrier for the typed public token contract. The
// caller must already hold Field's per-wallet exclusive instance lock.
// No application can directly create
// an attempt via the module interface, and no code here signs or submits.
//
// A marker is reserved atomically before any FFI dispatch. Reusing the same
// wallet/zone/signer nonce (even with a different request, token or digest)
// is impossible while this journal exists. A half-written marker, failed
// flush or crash deliberately consumes the attempt. No retry or deletion API.
#include "token_foreign_private_intent.h"
#include "token_receive_link_intent.h"
#include "token_associated_intent.h"
#include "token_associated_private_intent.h"
#include <concepts>
#include <dirent.h>
#include <map>
#include "durable_file.h"

namespace field::token_review {

inline constexpr auto kAttemptDir = "field-token-attempts";

// Both routes intentionally share the existing V1 filename namespace.
// A public source nonce is an admission resource, not a route identifier.
template<class T>
concept TokenAttemptIntent = std::same_as<T, Intent> || std::same_as<T, OwnedPrivateIntent> ||
    std::same_as<T, ForeignPrivateIntent> || std::same_as<T, ReceiveLinkIntent> || std::same_as<T, AssociatedIntent> || std::same_as<T, AssociatedPrivateIntent>;

inline std::optional<std::string> attemptNameForIdentity(const generic_approval::Identity& r)
{
    if (!generic_approval::identityValid(r)) return std::nullopt;
    const nlohmann::json nonce_key = {
        {"wallet",r.wallet_scope_hash},{"zone",r.zone},
        {"signer",r.signer},{"nonce",r.nonce}
    };
    std::string domain="Field/token-public-attempt/v1";
    domain.push_back('\0');
    return sha256Hex(domain+nonce_key.dump())+".json";
}

inline std::optional<std::string> attemptNamePrivateRequest(const generic_approval::Identity& r) {
    if(!generic_approval::identityValid(r))return std::nullopt;
    // Private account nonce is not a public admission counter. A durable per-
    // request barrier forbids retry/replay, without blocking future fresh reviews.
    const nlohmann::json key={{"wallet",r.wallet_scope_hash},{"zone",r.zone},
        {"signer",r.signer},{"request",std::to_string(r.request_id)}};
    std::string domain="Field/token-private-attempt/v1";domain.push_back('\0');
    return sha256Hex(domain+key.dump())+".json";
}
template<TokenAttemptIntent T>
inline std::optional<std::string> attemptName(const T& i)
{
    if(!canonicalTerms(i))return std::nullopt;
    if constexpr(std::same_as<T,OwnedPrivateIntent>)
        if(privateSourceRoute(i.route))return attemptNamePrivateRequest(i.root.identity);
    if constexpr(std::same_as<T,ForeignPrivateIntent>)
        if(foreignPrivateSource(i))return attemptNamePrivateRequest(i.root.identity);
    return attemptNameForIdentity(i.root.identity);
}

// Receive-link setup additionally reserves the holder independent of payer.
// Keep exactly one shared derivation for reservation and recovery inventory.
inline std::optional<std::string> receiveLinkHolderAttemptName(const ReceiveLinkIntent& i){
    if(!canonicalTerms(i))return std::nullopt;
    const auto& id=i.root.identity;
    const nlohmann::json key={{"wallet",id.wallet_scope_hash},{"zone",id.zone},{"holder",i.holder}};
    std::string domain="Field/token-receive-link-holder/v1";domain.push_back('\0');
    return sha256Hex(domain+key.dump())+".json";
}

inline bool ownerOnly(const durable_detail::Fd& fd, bool directory)
{
    struct stat st{};
    return fd.ok() && ::fstat(fd.get(),&st)==0 &&
        (directory?S_ISDIR(st.st_mode):S_ISREG(st.st_mode)) &&
        st.st_uid==::geteuid() && !(st.st_mode&0077) &&
        (directory||st.st_nlink==1);
}

// The journal is an owner-only crash barrier, not protection against another
// process with the same effective UID, deletion, filesystem rollback, or
// restored wallet snapshots. Those need independent wallet/process protection.
inline constexpr std::size_t kTokenAttemptRecordLimit=65536;
inline std::optional<std::string> tokenRecordBytes(const nlohmann::json& record)
{
    try {
        auto bytes=record.dump();
        if(bytes.empty()||bytes.size()>kTokenAttemptRecordLimit)return std::nullopt;
        return bytes;
    } catch(const std::exception&) { return std::nullopt; }
}
inline int tokenRecordOpen(int dir,const std::string& name,int flags,mode_t mode=0)
{
    int fd;
    do { fd=::openat(dir,name.c_str(),flags,mode); } while(fd<0&&errno==EINTR);
    return fd;
}
inline bool tokenRecordRegular(const struct stat& st)
{
    return S_ISREG(st.st_mode)&&st.st_uid==::geteuid()&&!(st.st_mode&0077)&&
        st.st_nlink==1&&st.st_size>0&&
        static_cast<uintmax_t>(st.st_size)<=kTokenAttemptRecordLimit;
}
inline bool tokenRecordStat(int fd,struct stat& st)
{
    int rc;
    do {rc=::fstat(fd,&st);}while(rc<0&&errno==EINTR);
    return rc==0;
}
inline std::optional<std::string> readTokenRecord(const durable_detail::Fd& dir,
                                                 const std::string& name)
{
    using namespace durable_detail;
    const Fd file(tokenRecordOpen(dir.get(),name,O_RDONLY|O_NONBLOCK|O_NOFOLLOW|O_CLOEXEC));
    struct stat before{},after{},entry{};
    if(!file.ok()||!tokenRecordStat(file.get(),before)||!tokenRecordRegular(before))
        return std::nullopt;
    std::string bytes(static_cast<std::size_t>(before.st_size),'\0');
    for(std::size_t offset=0;offset<bytes.size();){
        const auto n=::read(file.get(),bytes.data()+offset,bytes.size()-offset);
        if(n<0&&errno==EINTR)continue;
        if(n<=0)return std::nullopt;
        offset+=static_cast<std::size_t>(n);
    }
    // Initial st_size is not an EOF proof. Refuse growth/truncation or a
    // replacement directory entry during the read; never parse a prefix.
    char extra;
    ssize_t end;
    do {end=::read(file.get(),&extra,1);}while(end<0&&errno==EINTR);
    if(end!=0||!tokenRecordStat(file.get(),after)||!tokenRecordRegular(after)||
       before.st_dev!=after.st_dev||before.st_ino!=after.st_ino||before.st_size!=after.st_size)
        return std::nullopt;
    int rc;
    do {rc=::fstatat(dir.get(),name.c_str(),&entry,AT_SYMLINK_NOFOLLOW);}while(rc<0&&errno==EINTR);
    if(rc!=0||!tokenRecordRegular(entry)||after.st_dev!=entry.st_dev||
       after.st_ino!=entry.st_ino||after.st_size!=entry.st_size)return std::nullopt;
    return bytes;
}
inline bool createTokenRecord(const durable_detail::Fd& dir,const std::string& name,
                              const std::string& bytes)
{
    using namespace durable_detail;
    if(bytes.empty()||bytes.size()>kTokenAttemptRecordLimit)return false;
    const Fd file(tokenRecordOpen(dir.get(),name,
        O_WRONLY|O_CREAT|O_EXCL|O_NOFOLLOW|O_CLOEXEC,0600));
    if(!ownerOnly(file,false))return false;
    for(std::size_t offset=0;offset<bytes.size();){
        const auto n=::write(file.get(),bytes.data()+offset,bytes.size()-offset);
        if(n<0&&errno==EINTR)continue;
        if(n<=0)return false;
        offset+=static_cast<std::size_t>(n);
    }
    return flushFd(file.get())&&flushFd(dir.get());
}

// Read-only preflight to avoid even refreshing a consumed public nonce.
// Atomic O_EXCL in recordAttempt remains the actual reservation authority.
// Unknown, corrupt or unsafe filesystem state must not permit re-review.
inline bool tokenNonceAvailable(const std::filesystem::path& path,
                                const generic_approval::Identity& identity,bool private_source=false)
{
    using namespace durable_detail;
    const auto name=private_source?attemptNamePrivateRequest(identity):attemptNameForIdentity(identity);
    std::error_code ec;
    if(!name||path!=std::filesystem::canonical(path,ec)||ec)return false;
    const auto wallet=openAnchor(path);
    if(!ownerOnly(wallet,true))return false;
    struct stat st{};
    if(::fstatat(wallet.get(),kAttemptDir,&st,AT_SYMLINK_NOFOLLOW)!=0)
        return errno==ENOENT;
    const auto dir=walkNoFollow(wallet,kAttemptDir,false);
    if(!ownerOnly(dir,true))return false;
    if(::fstatat(dir.get(),name->c_str(),&st,AT_SYMLINK_NOFOLLOW)==0)return false;
    if(errno!=ENOENT)return false;
    const auto hint=*name+".tx";
    return ::fstatat(dir.get(),hint.c_str(),&st,AT_SYMLINK_NOFOLLOW)!=0&&errno==ENOENT;
}

// An old read-only preview has no approved nonce. Before recovering that
// exact request, prove absence of its ID from the append-only marker set.
// Bounded owner-only reads; unknown/malformed/orphan entries fail closed.
// Caller holds the wallet lease and the transaction state's exclusive slot.
inline bool noTokenAttemptForRequest(const std::filesystem::path& path,uint64_t request_id)try{
    using namespace durable_detail;
    std::error_code ec;
    if(!request_id||path!=std::filesystem::canonical(path,ec)||ec)return false;
    const auto wallet=openAnchor(path);
    if(!ownerOnly(wallet,true))return false;
    struct stat st{};
    if(::fstatat(wallet.get(),kAttemptDir,&st,AT_SYMLINK_NOFOLLOW)!=0)return errno==ENOENT;
    const auto dir=walkNoFollow(wallet,kAttemptDir,false);
    if(!ownerOnly(dir,true))return false;
    Fd duplicate(::dup(dir.get()));if(!duplicate.ok())return false;
    DIR* raw=::fdopendir(duplicate.get());if(!raw)return false;duplicate.release();
    struct Close{DIR* d;~Close(){::closedir(d);}} close{raw};
    std::map<std::string,std::string> markers,hints;
    std::size_t entries=0,total=0;
    for(;;){
        errno=0;auto* entry=::readdir(raw);
        if(!entry){if(errno)return false;break;}
        std::string name=entry->d_name;
        if(name=="."||name=="..")continue;
        if(++entries>1024)return false;
        const bool hint=name.size()==72&&name.ends_with(".json.tx");
        const bool marker=name.size()==69&&name.ends_with(".json");
        if((!hint&&!marker)||!isProgramCallId(name.substr(0,64)))return false;
        const auto bytes=readTokenRecord(dir,name);
        if(!bytes|| (total+=bytes->size())>16*1024*1024)return false;
        auto j=nlohmann::json::parse(*bytes,nullptr,false);
        if(!j.is_object()||j.value("version",0)!=1||!j.contains("digest")||
           !j["digest"].is_string()||!isProgramCallId(j["digest"].get<std::string>()))return false;
        auto digest=j["digest"].get<std::string>();
        if(hint){
            if(j.size()!=3||!j.contains("txHash")||!j["txHash"].is_string()||
               !isProgramCallId(j["txHash"].get<std::string>()))return false;
            hints.emplace(name.substr(0,69),digest);
        }else{
            if(j.size()!=4||j.value("status",std::string{})!="indeterminate"||
               !j.contains("review")||!j["review"].is_object()||!j["review"].contains("root"))return false;
            const auto root=generic_approval::parseTerms(j["review"]["root"]);
            if(!root||root->identity.request_id==request_id)return false;
            // Check every marker against its complete typed terms, digest and
            // canonical filename, not merely its editable root field.
            const auto matches=[&](const auto& intent) {
                return intent&&token_review::digest(*intent)==digest&&attemptName(*intent)==name;
            };
            const auto& review=j["review"];
            const auto link=parseReceiveLinkTerms(review);
            const bool validLink=matches(link)||(link&&token_review::digest(*link)==digest&&
                receiveLinkHolderAttemptName(*link)==name);
            if(!matches(parseTerms(review))&&!matches(parseOwnedPrivateTerms(review))&&
               !matches(parseForeignPrivateTerms(review))&&!validLink&&
               !matches(parseAssociatedTerms(review))&&!matches(parseAssociatedPrivateTerms(review)))return false;
            markers.emplace(name,digest);
        }
    }
    for(const auto& [name,digest]:hints){
        const auto it=markers.find(name);if(it==markers.end()||it->second!=digest)return false;
    }
    return true;
}catch(...){return false;}

template<TokenAttemptIntent T, class Quote>
inline bool recordAttempt(const std::filesystem::path& canonical_wallet_dir,
                          const T& review, const std::string& approved_digest,
                          const T& fresh, const Quote& quote,
                          bool request_pending, bool deployment_binding_verified, bool mutable_risk_acknowledged=false)
try {
    using namespace durable_detail;
    if (refusal(review,approved_digest,fresh,quote,false,request_pending,
                deployment_binding_verified,mutable_risk_acknowledged)) return false;
    const auto name=attemptName(review);
    const auto terms=canonicalTerms(review);
    if (!name||!terms) return false;
    const auto record=tokenRecordBytes({{"version",1},{"status","indeterminate"},
        {"digest",approved_digest},{"review",*terms}});
    if(!record)return false; // Serialize and bound before reserving the nonce.
    std::error_code ec;
    if (canonical_wallet_dir!=std::filesystem::canonical(canonical_wallet_dir,ec)||ec)
        return false;
    const auto wallet=openAnchor(canonical_wallet_dir);
    if (!ownerOnly(wallet,true)) return false;
    if (::mkdirat(wallet.get(),kAttemptDir,0700)!=0&&errno!=EEXIST) return false;
    const auto dir=walkNoFollow(wallet,kAttemptDir,false);
    if (!ownerOnly(dir,true)) return false;
    // An orphan hash hint is also uncertainty: never reserve a fresh marker
    // over it, even if the caller omitted the read-only nonce preflight.
    const auto hint=*name+".tx";
    struct stat hint_state{};
    int hint_rc;
    do {hint_rc=::fstatat(dir.get(),hint.c_str(),&hint_state,AT_SYMLINK_NOFOLLOW);}while(hint_rc<0&&errno==EINTR);
    if(hint_rc==0||errno!=ENOENT)return false;
    // The directory entry must survive before the marker can authorize dispatch.
    if (!flushFd(wallet.get())) return false;
    // Deliberately leave any created marker even on failure. A missing
    // hash is an unknown submission, not proof of no submission.
    if constexpr(std::same_as<T,ReceiveLinkIntent>) {
        // A holder initialization is also single-attempt across public payers.
        // Reserve holder first; a crash/failure before the payer record is
        // deliberately indeterminate, not permission to initialize again.
        const auto holder_name=receiveLinkHolderAttemptName(review);
        if(!holder_name||!createTokenRecord(dir,*holder_name,*record))return false;
    }
    return createTokenRecord(dir,*name,*record);
} catch(const std::exception&) { return false; }

// Record a returned candidate hash without altering the pre-dispatch marker.
// Recovery treats it as a lookup hint, never as proof of successful execution.
template<TokenAttemptIntent T>
inline bool recordSubmissionHash(const std::filesystem::path& wallet_dir,
                                 const T& review, const std::string& hash)
try {
    using namespace durable_detail;
    if(!isProgramCallId(hash)) return false;
    const auto name=attemptName(review); const auto expected=digest(review);
    const auto terms=canonicalTerms(review);
    if(!name||!expected||!terms) return false;
    const auto marker=tokenRecordBytes({{"version",1},{"status","indeterminate"},{"digest",*expected},{"review",*terms}});
    const auto record=tokenRecordBytes({{"version",1},{"digest",*expected},{"txHash",hash}});
    if(!marker||!record)return false;
    std::error_code ec;
    if(wallet_dir!=std::filesystem::canonical(wallet_dir,ec)||ec) return false;
    const auto wallet=openAnchor(wallet_dir);
    if(!ownerOnly(wallet,true))return false;
    const auto dir=walkNoFollow(wallet,kAttemptDir,false);
    if(!ownerOnly(dir,true))return false;
    if(readTokenRecord(dir,*name)!=marker)return false;
    return createTokenRecord(dir,*name+".tx",*record);
} catch(const std::exception&) { return false; }

template<TokenAttemptIntent T>
inline std::optional<std::string> recoveredHash(const std::filesystem::path& path,
                                                 const T& review)
try {
    using namespace durable_detail;
    const auto name = attemptName(review);
    const auto expected = digest(review);
    const auto terms = canonicalTerms(review);
    std::error_code ec;
    if (!name || !expected || !terms || path != std::filesystem::canonical(path,ec) || ec)
        return std::nullopt;
    const auto wallet = openAnchor(path);
    if (!ownerOnly(wallet,true)) return std::nullopt;
    const auto dir = walkNoFollow(wallet,kAttemptDir,false);
    if (!ownerOnly(dir,true)) return std::nullopt;
    const auto marker=tokenRecordBytes({{"version",1},{"status","indeterminate"},{"digest",*expected},{"review",*terms}});
    if(!marker||readTokenRecord(dir,*name)!=marker)return std::nullopt;
    const auto bytes=readTokenRecord(dir,*name+".tx");
    if(!bytes)return std::nullopt;
    const nlohmann::json hint=nlohmann::json::parse(*bytes,nullptr,false);
    if(!hint.is_object()||!hint.contains("txHash")||!hint["txHash"].is_string())return std::nullopt;
    const auto hash=hint["txHash"].get<std::string>();
    if(!isProgramCallId(hash)||
       tokenRecordBytes({{"version",1},{"digest",*expected},{"txHash",hash}})!=bytes)return std::nullopt;
    return hash;
} catch(const std::exception&) { return std::nullopt; }

} // namespace field::token_review

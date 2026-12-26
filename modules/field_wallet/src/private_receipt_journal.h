#pragma once

// Owner-only, per-vault receipt-attempt journal. Position is network-scoped.
// An ambiguity (including a process crash during a quote or submit) must never
// cause a second dispatch. Nothing in this file goes to apps or diagnostics.
#include "private_inbox.h"
#include "durable_file.h"
#include "fee_review.h"
#include "receipt_evidence.h"
#include "provider_validation.h"
#include <set>
#include <algorithm>

namespace field {
struct PrivateReceiptApproval {
    std::string wallet, zone, payer, token;
    NativePendingCredit credit;
    FeeReview fees;
    nlohmann::json token_context;
};

inline constexpr const char* kPrivateReceiptJournalFilename="field-private-receipts.json";
using ReceiptJournal=nlohmann::json;

inline bool validTokenReceiptTerms(const nlohmann::json& t,const nlohmann::json& row) {
    try{
        if(!t.is_object()||t.size()!=21||t.at("zone")!=kTokenDeployment.zone||
           t.at("zone")!=row.at("zone")||t.at("position")!=row.at("position")||
           t.at("recipient")!=row.at("receivingAccount")||t.at("sender")!=row.at("fromAccount")||
           t.at("payer")!=row.at("payerId")||t.at("amount")!=row.at("amountBaseUnits")||
           t.at("program")!=kTokenDeployment.program||
           t.at("definition")==std::string(64,'0')||t.at("recipient")==t.at("payer"))return false;
        for(const auto* k:{"scopeHash","recipient","sender","payer","program","definition","messageHash",
                          "recipientState","definitionState","publicationCommitment","publishedTo","receiptNullifierSha256"})if(!detail::inboxHex(t.at(k),64))return false;
        for(const auto* k:{"recipientNonce","payerNonce","payerBalance","balanceBefore","balanceAfter","amount"})
            if(!t.at(k).is_string()||!isU128Decimal(t.at(k).get<std::string>()))return false;
        const auto before=detail::parseU128Decimal(t.at("balanceBefore").get<std::string>());
        const auto amount=detail::parseU128Decimal(t.at("amount").get<std::string>());
        const auto after=detail::parseU128Decimal(t.at("balanceAfter").get<std::string>());
        if(!before||!amount||!*amount||!after||*before>~detail::u128(0)-*amount||*before+*amount!=*after)return false;
        const auto& trust=t.at("trust");
        if(!trust.is_object())return false;
        token_review::TokenTrust observed{trust.at("category").get<std::string>(),
            trust.at("registrySnapshotSha256").get<std::string>(),trust.at("headerSha256").get<std::string>(),
            trust.at("elfSha256").get<std::string>()};
        if((observed.category!=token_review::kMutableTestnet&&observed.category!=token_review::kRegisteredImmutable)||
            !detail::inboxHex(observed.registry_snapshot_sha256,64)||
            observed.elf_sha256!=kTokenDeployment.user_elf_sha256)return false;
        const auto header=decodeProgramActorHex("00"+std::string(kTokenDeployment.image)+
            std::string(kTokenSegments.front())+(observed.category==token_review::kMutableTestnet?"00":"01"));
        return header&&programArtifactSha256(*header)==observed.header_sha256&&
            trust==token_review::tokenTrustJson(observed,kTokenDeployment.zone,kTokenDeployment.program);
    }catch(const std::exception&){return false;}
}

inline bool validTokenReceiptEvidence(const nlohmann::json& evidence,const nlohmann::json& row,
    const std::string& hash,const std::string& zone) {
    try{
        if(!evidence.is_object()||!evidence.contains("tokenReceipt"))return false;
        auto base=evidence;const auto typed=base.at("tokenReceipt");base.erase("tokenReceipt");
        if(!validSequencerReceipt(base,hash,zone)||!typed.is_object()||typed.size()!=7)return false;
        return typed.at("image")==kTokenDeployment.image&&typed.at("program")==kTokenDeployment.program&&
            typed.at("payer")==row.at("payerId")&&typed.at("maxFee")==row.at("maxFee")&&
            typed.at("gasLimit")==row.at("gasLimit")&&typed.at("tip")=="0"&&typed.at("receiptNullifierSha256")==row.at("tokenTerms").at("receiptNullifierSha256");
    }catch(const std::exception&){return false;}
}
inline bool validPrivateReceiptJournal(const ReceiptJournal& j) {
    try {
        if(!j.is_array()||j.size()>10000)return false;
        std::set<std::pair<std::string,std::uint64_t>> keys;
        std::set<std::pair<std::string,std::string>> typed_nullifiers;
        for(const auto& r:j) {
            // Older records have no gas evidence and remain readable.
            const bool typed=r.contains("tokenTerms");
            if(!r.is_object()||r.size()!=(r.contains("executionReceipt")?13:12)+(typed?2:0))return false;
            if(typed&&(!validTokenReceiptTerms(r.at("tokenTerms"),r)||
                !r.at("gasLimit").is_string()||!isU64Decimal(r.at("gasLimit").get<std::string>())||
                !typed_nullifiers.emplace(r.at("zone").get<std::string>(),r.at("tokenTerms").at("receiptNullifierSha256").get<std::string>()).second))return false;
            for(const auto* f:{"zone","receivingAccount","fromAccount","payerId"})
                if(!detail::inboxHex(r.at(f),64))return false;
            auto p=detail::canonicalPosition(r.at("position"));
            if(!p||!keys.emplace(r.at("zone").get<std::string>(),*p).second)
                return false;
            for(const auto* f:{"amountBaseUnits","maxFee"})
                if(!r.at(f).is_string()||!isU128Decimal(r.at(f).get<std::string>()))return false;
            if(r.at("amountBaseUnits")=="0")return false;
            const auto state=r.at("status").get<std::string>();
            if(state!="indeterminate"&&state!="submitted"&&state!="included"&&state!="reverted")
                return false;
            if(typed&&(state=="included"||state=="reverted")&&!r.contains("executionReceipt"))return false;
            const auto hash=r.at("txHash").get<std::string>();
            if((!hash.empty()&&!isCanonicalTxHash(hash))||
               (state!="indeterminate"&&hash.empty()))return false;
            if(!r.at("code").is_string()||r.at("code").get_ref<const std::string&>().size()>100)return false;
            const auto charged=r.at("actualFee").get<std::string>();
            const auto refund=r.at("reportedRefund").get<std::string>();
            if(r.contains("executionReceipt")){
                const auto& evidence=r.at("executionReceipt");
                if((state!="included"&&state!="reverted")||
                   !(typed?validTokenReceiptEvidence(evidence,r,hash,r.at("zone").get<std::string>()):
                    validSequencerReceipt(evidence,hash,r.at("zone").get<std::string>()))||
                   evidence.at("success")!=(state=="included")||
                   evidence.at("charged")!=charged||evidence.at("refund")!=refund)return false;
            }
            if(state=="included"||state=="reverted"){
                const auto cap=detail::parseU128Decimal(r.at("maxFee").get<std::string>());
                const auto c=detail::parseU128Decimal(charged);
                const auto f=detail::parseU128Decimal(refund);
                if(!cap||!c||!f||*c>*cap||*f>*cap-*c)return false;
            }else if(!charged.empty()||!refund.empty())return false;
        }
        return true;
    } catch(const nlohmann::json::exception&) {return false;}
}

inline std::optional<ReceiptJournal> readPrivateReceiptJournal(const std::string& wallet_path) {
    using namespace durable_detail;
    if(wallet_path.empty())return std::nullopt;
    const auto dir=std::filesystem::path(wallet_path).parent_path();
    std::error_code ec;
    if(dir!=std::filesystem::canonical(dir,ec)||ec)return std::nullopt;
    const auto anchor=openAnchor(dir);
    if(!anchor.ok())return std::nullopt;
    Fd file(::openat(anchor.get(),kPrivateReceiptJournalFilename,O_RDONLY|O_NOFOLLOW|O_CLOEXEC));
    if(!file.ok())return errno==ENOENT?std::optional(ReceiptJournal::array()):std::nullopt;
    struct stat st{};
    if(::fstat(file.get(),&st)||!S_ISREG(st.st_mode)||st.st_uid!=::geteuid()||
       st.st_nlink!=1||(st.st_mode&0077)||st.st_size<0||st.st_size>10000000)
        return std::nullopt;
    std::string contents(static_cast<std::size_t>(st.st_size),'\0');
    std::size_t sofar=0;
    while(sofar<contents.size()) {
        const auto n=::read(file.get(),contents.data()+sofar,contents.size()-sofar);
        if(n<0&&errno==EINTR)continue;
        if(n<=0)return std::nullopt;
        sofar+=static_cast<std::size_t>(n);
    }
    auto j=nlohmann::json::parse(contents,nullptr,false);
    if(!validPrivateReceiptJournal(j))return std::nullopt;
    for(const auto& row:j)if(row.contains("tokenTerms")&&row["tokenTerms"]["scopeHash"]!=sha256Hex(wallet_path))return std::nullopt;
    return j;
}
inline bool writePrivateReceiptJournal(const std::string& wallet_path,const ReceiptJournal& j) {
    if(wallet_path.empty()||!validPrivateReceiptJournal(j))return false;
    for(const auto& row:j)if(row.contains("tokenTerms")&&row["tokenTerms"]["scopeHash"]!=sha256Hex(wallet_path))return false;
    const auto dir=std::filesystem::path(wallet_path).parent_path();
    std::error_code ec;
    const auto bytes=j.dump();
    return bytes.size()<=10000000 && dir==std::filesystem::canonical(dir,ec)&&!ec&&
        writeFileDurablyUnder(dir,dir/kPrivateReceiptJournalFilename,bytes,false);
}
inline ReceiptJournal::iterator receiptRecord(ReceiptJournal& j,const std::string& zone,std::uint64_t position) {
    return std::find_if(j.begin(),j.end(),[&](const auto& r){
        return r["zone"]==zone&&r["position"]==std::to_string(position);
    });
}
// The same exact typed receipt attempt is never dispatched twice, even
// if a corrupted or reorged listing moves its identity. Identical clear
// message bodies can be published at distinct positions, so commitment
// alone is not a duplicate key; the receipt nullifier binds position.
inline bool receiptAttemptExists(ReceiptJournal& j,const std::string& zone,const NativePendingCredit& c) {
    if(receiptRecord(j,zone,c.position)!=j.end())return true;
    if(!c.token())return false;
    return std::any_of(j.begin(),j.end(),[&](const auto& r){
        return r["zone"]==zone&&r.contains("tokenTerms")&&r["tokenTerms"]["receiptNullifierSha256"]==c.receipt_nullifier_hash;
    });
}
inline bool exactTokenReceiptContext(const nlohmann::json& t,const std::string& scope,
    const std::string& zone,const NativePendingCredit& c,const std::string& payer) {
    if(!c.token())return t.is_null()||t.empty();
    const nlohmann::json row={{"zone",zone},{"position",std::to_string(c.position)},
        {"receivingAccount",c.recipient},{"fromAccount",c.sender},{"payerId",payer},{"amountBaseUnits",c.amount}};
    return validTokenReceiptTerms(t,row)&&t["scopeHash"]==sha256Hex(scope)&&
        t["program"]==c.program&&t["definition"]==c.definition&&t["messageHash"]==c.message_hash&&
        t["publicationCommitment"]==c.publication_commitment&&t["publishedTo"]==c.published_to&&
        t["receiptNullifierSha256"]==c.receipt_nullifier_hash;
}
inline ReceiptJournal receiptBarrier(const std::string& zone,const NativePendingCredit& credit,
                                     const std::string& payer,const std::string& cap,
                                     const nlohmann::json& token_context={},const std::string& gas="0") {
    nlohmann::json row={{"zone",zone},{"position",std::to_string(credit.position)},
        {"receivingAccount",credit.recipient},{"fromAccount",credit.sender},
        {"payerId",payer},{"amountBaseUnits",credit.amount},{"maxFee",cap},
        {"status","indeterminate"},{"txHash",""},{"code","attempt_unverified"},{"actualFee",""},{"reportedRefund",""}};
    if(credit.token()){row["tokenTerms"]=token_context;row["gasLimit"]=gas;}
    return row;
}
inline bool validPublicReceiptReview(const FeeReview& q,const std::string& payer) {
    const auto canonical=detail::base58AccountId(payer);
    return canonical&&q.fee.kind==FeeKind::Public&&q.fee.payer==*canonical&&q.fee.tip=="0"&&
        isU64Decimal(q.fee.gas_limit)&&std::stoull(q.fee.gas_limit)>=kPrivateVerifyGas&&
        isU64Decimal(q.report.wire_bytes)&&q.report.wire_bytes!="0"&&
        isU64Decimal(q.report.fee_state_height)&&isU128Decimal(q.report.fee_at_head)&&
        isU128Decimal(q.report.reserve_at_head)&&q.report.reserve_at_head!="0"&&
        detail::decimalLessOrEqual(q.report.fee_at_head,q.report.reserve_at_head)&&
        detail::decimalLessOrEqual(q.report.reserve_at_head,q.fee.max_fee);
}
} // namespace field

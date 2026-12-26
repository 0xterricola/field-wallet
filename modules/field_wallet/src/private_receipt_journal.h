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
};

inline constexpr const char* kPrivateReceiptJournalFilename="field-private-receipts.json";
using ReceiptJournal=nlohmann::json;

inline bool validPrivateReceiptJournal(const ReceiptJournal& j) {
    try {
        if(!j.is_array()||j.size()>10000)return false;
        std::set<std::pair<std::string,std::uint64_t>> keys;
        for(const auto& r:j) {
            // Older records have no gas evidence and remain readable.
            if(!r.is_object()||r.size()!=(r.contains("executionReceipt")?13:12))return false;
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
            const auto hash=r.at("txHash").get<std::string>();
            if((!hash.empty()&&!isCanonicalTxHash(hash))||
               (state!="indeterminate"&&hash.empty()))return false;
            if(!r.at("code").is_string()||r.at("code").get_ref<const std::string&>().size()>100)return false;
            const auto charged=r.at("actualFee").get<std::string>();
            const auto refund=r.at("reportedRefund").get<std::string>();
            if(r.contains("executionReceipt")){
                const auto& evidence=r.at("executionReceipt");
                if((state!="included"&&state!="reverted")||
                   !validSequencerReceipt(evidence,hash,r.at("zone").get<std::string>())||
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
    return j;
}
inline bool writePrivateReceiptJournal(const std::string& wallet_path,const ReceiptJournal& j) {
    if(wallet_path.empty()||!validPrivateReceiptJournal(j))return false;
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
inline ReceiptJournal receiptBarrier(const std::string& zone,const NativePendingCredit& credit,
                                     const std::string& payer,const std::string& cap) {
    return {{"zone",zone},{"position",std::to_string(credit.position)},
        {"receivingAccount",credit.recipient},{"fromAccount",credit.sender},
        {"payerId",payer},{"amountBaseUnits",credit.amount},{"maxFee",cap},
        {"status","indeterminate"},{"txHash",""},{"code","attempt_unverified"},{"actualFee",""},{"reportedRefund",""}};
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

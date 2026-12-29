#include <logos_test.h>

#include <string>

#include <nlohmann/json.hpp>

#include "transaction_status_view.h"
#include "receipt_reconciliation.h"
#include "transaction_request_persistence.h"

namespace {

using nlohmann::json;
const std::string kWallet = "/disposable/wallet/storage.json";
const std::string kHash(64, 'c');

std::uint64_t request(field::TransactionRequestStore& store)
{
    return *store.createWalletPublicTransfer(std::string(64, 'a'), std::string(64, 'b'),
        "01000000000000000000000000000000", field::SigningSource::Software, kWallet);
}

std::string result(const json& hash, bool success, const char* error)
{
    return json{{"success", success}, {"tx_hash", hash}, {"error", error},
                {"is_dry_run", false}, {"dry_run", nullptr},
                {"fee", {{"kind", "public"}, {"max_fee", "1200"}}}}.dump();
}

} // namespace

LOGOS_TEST(wallet_outcomes_never_call_inclusion_success)
{
    field::TransactionRequestStore store;

    const auto pending = request(store);
    auto summary = field::walletRequestSummary(*store.find(pending));
    LOGOS_ASSERT_EQ(summary["outcome"].get<std::string>(), std::string("pending"));
    LOGOS_ASSERT_FALSE(summary["pollable"].get<bool>());
    LOGOS_ASSERT_FALSE(summary["feeReviewed"].get<bool>());

    const auto submitted = request(store);
    store.beginExecution(submitted);
    store.markSucceeded(submitted, result(kHash, true, ""));
    summary = field::walletRequestSummary(*store.find(submitted));
    LOGOS_ASSERT_EQ(summary["outcome"].get<std::string>(), std::string("submitted"));
    LOGOS_ASSERT_TRUE(summary["pollable"].get<bool>());
    LOGOS_ASSERT_EQ(summary["txHash"].get<std::string>(), kHash);

    store.markIncluded(submitted);
    summary = field::walletRequestSummary(*store.find(submitted));
    LOGOS_ASSERT_EQ(summary["outcome"].get<std::string>(), std::string("included"));
    LOGOS_ASSERT_FALSE(summary["pollable"].get<bool>());
    LOGOS_ASSERT_EQ(summary["txHash"].get<std::string>(), kHash);

    const auto failed = request(store);
    store.beginExecution(failed);
    store.markExecutionFailed(failed, result("", false, "transfer_public: wallet FFI error 12"));
    LOGOS_ASSERT_EQ(field::walletRequestSummary(*store.find(failed))["outcome"].get<std::string>(),
                    std::string("failed"));

    const auto unknown = request(store);
    store.beginExecution(unknown);
    store.markIndeterminate(unknown, "");
    summary = field::walletRequestSummary(*store.find(unknown));
    LOGOS_ASSERT_EQ(summary["outcome"].get<std::string>(), std::string("indeterminate"));
    LOGOS_ASSERT_FALSE(summary["pollable"].get<bool>());
    LOGOS_ASSERT_EQ(summary["txHash"].get<std::string>(), std::string());

    for (const auto& [key, value] : summary.items()) {
        (void)value;
        LOGOS_ASSERT_TRUE(key != "result" && key != "lezResult" && key != "fee");
    }
    for (const auto status : {field::TransactionRequestStatus::Succeeded,
                              field::TransactionRequestStatus::Included}) {
        const std::string label = field::walletOutcomeLabel(status);
        LOGOS_ASSERT_TRUE(label != "succeeded" && label != "success" && label != "confirmed");
    }
}

LOGOS_TEST(sequencer_receipt_reconciles_only_exact_journal_hash_and_preserves_attempt)
{
    field::TransactionRequestStore store;
    const auto id=request(store);
    const std::string zone(field::kZonePins[0].zone_id);
    json r={{"ok",true},{"format",field::kReceiptFormat},{"status","found"},{"hash",kHash},
        {"zone",zone},{"endpoint",std::string(field::kZonePins[0].sequencer)},{"block","42"},{"success",true},
        {"charged","5163400"},{"fee_base","5163400"},{"tip","0"},{"refund","0"},{"gas_exec","409764"},{"gas_stor","235661"}};
    LOGOS_ASSERT_TRUE(field::validSequencerReceipt(r,kHash,zone));
    LOGOS_ASSERT_FALSE(store.recordSequencerReceipt(id,kHash,r));
    store.beginExecution(id);store.markSucceeded(id,result(kHash,true,""));store.markIncluded(id);
    LOGOS_ASSERT_TRUE(field::receiptLookupHash(*store.find(id)).has_value());
    LOGOS_ASSERT_FALSE(field::recordedSequencerReceipt(*store.find(id),zone).has_value());
    auto bad=r;bad["hash"]=std::string(64,'d');LOGOS_ASSERT_FALSE(store.recordSequencerReceipt(id,kHash,bad));
    bad=r;bad["charged"]="5163401";LOGOS_ASSERT_FALSE(store.recordSequencerReceipt(id,kHash,bad));
    bad=r;bad["zone"]=std::string(64,'d');LOGOS_ASSERT_FALSE(store.recordSequencerReceipt(id,kHash,bad));
    bad=r;bad["fee_base"]=5163400;LOGOS_ASSERT_FALSE(store.recordSequencerReceipt(id,kHash,bad));
    LOGOS_ASSERT_TRUE(store.recordSequencerReceipt(id,kHash,r));
    auto stored=store.find(id);LOGOS_ASSERT_TRUE(field::recordedSequencerReceipt(*stored,zone).has_value());
    LOGOS_ASSERT_FALSE(field::recordedSequencerReceipt(*stored,std::string(64,'d')).has_value());
    bad=r;bad["success"]=false;LOGOS_ASSERT_FALSE(store.recordSequencerReceipt(id,kHash,bad));
    LOGOS_ASSERT_FALSE(store.beginExecution(id));
    const auto reverted=request(store);const std::string otherHash(64,'d');
    store.beginExecution(reverted);store.markSucceeded(reverted,result(otherHash,true,""));
    auto revertedReceipt=r;revertedReceipt["success"]=false;revertedReceipt["hash"]=otherHash;
    LOGOS_ASSERT_TRUE(store.recordSequencerReceipt(reverted,otherHash,revertedReceipt));
    LOGOS_ASSERT_FALSE((*field::recordedSequencerReceipt(*store.find(reverted),zone))["success"].get<bool>());
    const auto reload=field::transactionStoreFromJsonString(field::transactionStoreToJsonString(store));
    LOGOS_ASSERT_TRUE(reload.has_value());
    LOGOS_ASSERT_EQ(*field::recordedSequencerReceipt(*reload->find(id),zone),r);
    LOGOS_ASSERT_EQ(*field::recordedSequencerReceipt(*reload->find(reverted),zone),revertedReceipt);

    LOGOS_ASSERT_EQ(field::walletRequestSummary(*stored)["outcome"].get<std::string>(),std::string("included"));
}

LOGOS_TEST(executed_program_activity_is_app_neutral_and_wallet_zone_bound)
{
    const std::string zone(field::kZonePins[0].zone_id);
    field::TransactionRequestStore store;
    for(const auto& [name,id] : {std::pair{"testimonial",14U},std::pair{"other_application",15U}}) {
        field::TransactionRequest q;
        q.id=id;q.kind=field::TransactionRequestKind::PublicProgramCallReview;
        q.origin=field::TransactionOrigin::Provider;q.account_kind=field::AccountKind::Public;
        q.signing_source=field::SigningSource::Software;q.wallet_storage_path=kWallet;
        q.caller_key="module|"+std::to_string(std::string(name).size())+":"+name+"|0:";
        q.module_name=name;q.account_id=std::string(64,'a');q.program_zone_id=zone;
        q.program_id=std::string(64,'7');q.program_instruction_hex="010203";
        q.status=field::TransactionRequestStatus::Pending;
        LOGOS_ASSERT_FALSE(field::isWalletActivityRequestForStorage(q,kWallet,zone));
        field::generic_approval::Review v;
        v.identity={id,1,q.caller_key,field::sha256Hex(kWallet),zone,q.account_id,q.program_id,
            std::string(64,'e'),std::string(64,'f'),q.program_instruction_hex,"1",std::string(64,'b')};
        v.height=10;v.gas_limit=100;v.wire_bytes=300;v.estimated_fee="100";
        v.reserve_at_head="200";v.approved_maximum="250";
        q.program_approval=v;q.program_approval_digest=*field::generic_approval::digest(v);
        q.status=field::TransactionRequestStatus::Included;
        const std::string hash(64,id==14?'c':'d');
        q.result=result(hash,true,"");
        LOGOS_ASSERT_TRUE(field::isWalletActivityRequestForStorage(q,kWallet,zone));
        LOGOS_ASSERT_FALSE(field::isWalletActivityRequestForStorage(q,"another-wallet",zone));
        LOGOS_ASSERT_FALSE(field::isWalletActivityRequestForStorage(q,kWallet,std::string(64,'c')));
        auto canceled=q;canceled.status=field::TransactionRequestStatus::Rejected;
        LOGOS_ASSERT_FALSE(field::isWalletActivityRequestForStorage(canceled,kWallet,zone));
        auto altered=q;altered.program_approval_digest=std::string(64,'0');
        LOGOS_ASSERT_FALSE(field::isWalletActivityRequestForStorage(altered,kWallet,zone));
        auto summary=field::walletRequestSummary(q);
        LOGOS_ASSERT_EQ(summary["moduleName"].get<std::string>(),std::string(name));
        LOGOS_ASSERT_EQ(summary["programId"].get<std::string>(),q.program_id);
        LOGOS_ASSERT_EQ(summary["feePayer"].get<std::string>(),q.account_id);
        LOGOS_ASSERT_TRUE(summary["amountLe16Hex"].get<std::string>().empty());
        LOGOS_ASSERT_TRUE(summary["destinationAccountId"].get<std::string>().empty());
        LOGOS_ASSERT_FALSE(summary.contains("programInstructionHex"));
        LOGOS_ASSERT_FALSE(summary.contains("result"));
        LOGOS_ASSERT_TRUE(store.restore(q));
        json r={{"ok",true},{"format",field::kReceiptFormat},{"status","found"},{"hash",hash},
            {"zone",zone},{"endpoint",std::string(field::kZonePins[0].sequencer)},{"block","42"},{"success",true},
            {"charged","100"},{"fee_base","100"},{"tip","0"},{"refund","0"},{"gas_exec","100"},{"gas_stor","300"}};
        auto bad=r;bad["zone"]=std::string(64,'f');
        LOGOS_ASSERT_FALSE(store.recordSequencerReceipt(id,hash,bad));
        LOGOS_ASSERT_TRUE(store.recordSequencerReceipt(id,hash,r));
        LOGOS_ASSERT_TRUE(field::recordedSequencerReceipt(*store.find(id),zone).has_value());
    }
}

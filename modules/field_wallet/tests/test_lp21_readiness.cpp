#include <logos_test.h>

// LP-0021 readiness on official Core 0.8.1 (mock evidence): the
// private-payment inbox against the exact PR #101 contract (unavailable on
// stock Core), the reviewed receipt state machine, the disabled generic
// program execution gate and the token transfer effect preview.

#include "generic_execution_gate.h"
#include "private_inbox.h"
#include "private_receipt_journal.h"
#include "activity_sync_policy.h"
#include "receipt_evidence.h"
#include <filesystem>
#include <fstream>
#include "token_effect_preview.h"

#include <QCryptographicHash>
#include <QByteArray>

#include <string>

using namespace field;

namespace {

const std::string kModuleSource =
#include "fw_module_source.inc"
    ;

const std::string kMine(64, 'a');
const std::string kOther(64, 'b');

std::string message(const std::string& position, const std::string& to = kMine,
                    const std::string& bytes = "0102")
{
    return nlohmann::json{{"position", position}, {"receiving_account", to},
        {"from_account", std::string(64, 'c')}, {"from_program", std::string(64, 'd')},
        {"to_program", std::string(64, 'e')}, {"message_hex", bytes}}.dump();
}

std::string listing(const std::string& messages, bool success = true)
{
    return "{\"success\":" + std::string(success ? "true" : "false") + ",\"messages\":[" +
           messages + "],\"error\":\"\",\"ffi_error\":null}";
}

} // namespace

LOGOS_TEST(inbox_parses_the_exact_pr101_contract_strictly)
{
    const auto parsed = parsePendingMessages(
        listing(message("0") + "," + message("18446744073709551615", kMine, "")), {kMine});
    LOGOS_ASSERT_TRUE(parsed.has_value());
    LOGOS_ASSERT_EQ(parsed->size(), std::size_t(2));
    LOGOS_ASSERT_EQ((*parsed)[1].position, std::uint64_t(18446744073709551615ULL));
    LOGOS_ASSERT_EQ((*parsed)[0].message_bytes, std::size_t(2));
    // Refused as a whole: failure envelope, malformed or non-canonical
    // positions, duplicates, another account's message, bad hex.
    for (const auto& bad : {listing(message("1"), false), listing(message("01")),
                            listing(message("-1")), listing(message("18446744073709551616")),
                            listing(message("1") + "," + message("1")),
                            listing(message("2", kOther)), listing(message("3", kMine, "0g")),
                            listing(message("3", std::string(63, 'a'))), std::string("[]")})
        LOGOS_ASSERT_FALSE(parsePendingMessages(bad, {kMine}).has_value());
}

LOGOS_TEST(inbox_uses_field_owned_pinned_ffi_not_core_wrapper)
{
    LOGOS_ASSERT_TRUE(kPrivateInboxAvailable);
    const auto status = privateInboxStatus();
    LOGOS_ASSERT_TRUE(status["available"].get<bool>());
    LOGOS_ASSERT_TRUE(status["receiveKeysExport"].get<bool>());
    LOGOS_ASSERT_EQ(status["blocker"].get<std::string>(), std::string(kPrivateInboxBlocker));
    // Field never calls the #101 methods on stock Core.
    LOGOS_ASSERT_TRUE(kModuleSource.find("lez_core.list_pending_messages(") == std::string::npos);
    LOGOS_ASSERT_TRUE(kModuleSource.find("lez_core.receive_pending_message(") == std::string::npos);
    LOGOS_ASSERT_TRUE(kModuleSource.find("out[\"privateInbox\"] = field::privateInboxStatus(privateReceiptRuntimeReady());") !=
                      std::string::npos);
}

LOGOS_TEST(private_inbox_uses_canonical_pinned_runtime_endpoint)
{
    const auto& pin=kZonePins[0];
    const std::string zone(pin.zone_id), canonical(pin.sequencer);
    for(const auto& runtime:{canonical,canonical+"/"}) {
        const auto selected=activityRuntimePin(zone,runtime);
        LOGOS_ASSERT_TRUE(selected.has_value());
        LOGOS_ASSERT_EQ(std::string(selected->sequencer),canonical);
        LOGOS_ASSERT_TRUE(receiptEndpointPinned(zone,std::string(selected->sequencer)));
    }
    for(const auto& bad:{canonical+"//",canonical+"/other",canonical+"?q=x",
                        std::string("https://unreviewed.example")})
        LOGOS_ASSERT_FALSE(activityRuntimePin(zone,bad).has_value());
    LOGOS_ASSERT_FALSE(activityRuntimePin(std::string(64,'0'),canonical+"/").has_value());
    // The actual verifier still accepts only canonical receipt evidence.
    LOGOS_ASSERT_FALSE(receiptEndpointPinned(zone,canonical+"/"));
    const auto context=kModuleSource.find("bool FieldWalletModule::privateReceiptRuntimeReady()");
    const auto check=kModuleSource.find("std::string FieldWalletModule::reconcilePrivateReceiptRecord(");
    LOGOS_ASSERT_TRUE(context!=std::string::npos&&check!=std::string::npos);
    LOGOS_ASSERT_TRUE(kModuleSource.substr(context,1900).find("field::activityRuntimePin(providerGrantZone(),endpoint).has_value()")!=std::string::npos);
    const auto body=kModuleSource.substr(check,kModuleSource.find("\n}\n",check)-check);
    LOGOS_ASSERT_TRUE(body.find("field::activityRuntimePin(zone,endpoint)")!=std::string::npos);
    LOGOS_ASSERT_TRUE(body.find("{\"endpoint\",std::string(pin->sequencer)}")!=std::string::npos);
}

LOGOS_TEST(private_inbox_reconciliation_requires_saved_cursor_and_exact_receipt)
{
    const auto listing=kModuleSource.find("std::string FieldWalletModule::wallet_list_private_inbox(");
    const auto helper=kModuleSource.find("std::string FieldWalletModule::reconcilePrivateReceiptRecord(");
    LOGOS_ASSERT_TRUE(listing!=std::string::npos&&helper!=std::string::npos);
    const auto list=kModuleSource.substr(listing,kModuleSource.find("\n}\n",listing)-listing);
    const auto body=kModuleSource.substr(helper,kModuleSource.find("\n}\n",helper)-helper);
    LOGOS_ASSERT_TRUE(list.find("listing.ok()")!=std::string::npos);
    LOGOS_ASSERT_TRUE(list.find("reconcilePrivateReceiptRecord(*journal,item,scope,zone,account_id,*pos,false,true)")!=std::string::npos);
    LOGOS_ASSERT_TRUE(body.find("validSequencerReceipt(*receipt,hash,zone)")!=std::string::npos);
    LOGOS_ASSERT_TRUE(body.find("freshness.last_synced_block)<block")!=std::string::npos);
    LOGOS_ASSERT_TRUE(body.find("static_cast<uint64_t>(cursor)<block")!=std::string::npos);
    LOGOS_ASSERT_TRUE(body.find("writePrivateReceiptJournal(scope,journal)")!=std::string::npos);
    LOGOS_ASSERT_TRUE(body.find("receiveNativeCredit(")==std::string::npos);
}

LOGOS_TEST(private_refunds_use_pinned_fee_inbox_source_not_amount)
{
    const auto sha=[](const QByteArray& data){return QCryptographicHash::hash(data,QCryptographicHash::Sha256);};
    const QByteArray prefix=QByteArray("/LEE/v0.2/AccountId/PDA/")+QByteArray(8,'\0');
    const auto seed=sha(QByteArray("/LEE/SystemUpgrader/v1/Name")+QByteArray(5,'\0')+
        QByteArray("fee")+QByteArray(29,'\0'));
    const auto systemFee=sha(prefix+QByteArray(32,static_cast<char>(0xfd))+seed);
    const auto inbox=sha(prefix+systemFee+QByteArray("/LEZ/v0.3/FeeSeed/Inbox/0000000/")).toHex().toStdString();
    LOGOS_ASSERT_EQ(inbox,std::string(kPinnedFeeInboxAccount));
    LOGOS_ASSERT_EQ(std::string(nativeCreditKind(inbox)),std::string("fee_refund"));
    LOGOS_ASSERT_EQ(std::string(nativeCreditKind(std::string(64,'1'))),std::string("payment"));
}

LOGOS_TEST(private_receipt_accepts_exact_native_credit_only)
{
    const std::string native(64,'0');
    std::uint8_t bytes[17]{1,0xe8,3};
    LOGOS_ASSERT_EQ(*nativeCreditAmount(native,native,bytes,17),std::string("1000"));
    LOGOS_ASSERT_FALSE(nativeCreditAmount(kOther,native,bytes,17).has_value());
    LOGOS_ASSERT_FALSE(nativeCreditAmount(native,kOther,bytes,17).has_value());
    LOGOS_ASSERT_FALSE(nativeCreditAmount(native,native,bytes,16).has_value());
    LOGOS_ASSERT_FALSE(nativeCreditAmount(native,native,bytes,18).has_value());
    bytes[0]=0;
    LOGOS_ASSERT_FALSE(nativeCreditAmount(native,native,bytes,17).has_value());
    bytes[0]=1;
    for(unsigned i=1;i<17;++i)bytes[i]=255;
    LOGOS_ASSERT_EQ(*nativeCreditAmount(native,native,bytes,17),
        std::string("340282366920938463463374607431768211455"));
}

LOGOS_TEST(private_receipt_journal_preserves_attempt_and_refuses_corruption)
{
    namespace fs=std::filesystem;
    const auto root=fs::temp_directory_path()/("field-receipt-"+std::to_string(::getpid()));
    fs::create_directories(root);
    const auto dir=fs::canonical(root);
    const auto wallet=(dir/"storage.json").string();
    const auto path=dir/kPrivateReceiptJournalFilename;
    const std::string zone(64,'c'),payer(64,'d');
    NativePendingCredit credit{9,kMine,kOther,"1000"};
    auto journal=readPrivateReceiptJournal(wallet);
    LOGOS_ASSERT_TRUE(journal&&journal->empty());
    journal->push_back(receiptBarrier(zone,credit,payer,"5000"));
    LOGOS_ASSERT_TRUE(validPrivateReceiptJournal(*journal));
    LOGOS_ASSERT_TRUE(writePrivateReceiptJournal(wallet,*journal));
    auto restarted=readPrivateReceiptJournal(wallet);
    LOGOS_ASSERT_TRUE(restarted&&*restarted==*journal);
    LOGOS_ASSERT_TRUE(receiptRecord(*restarted,zone,9)!=restarted->end());
    LOGOS_ASSERT_TRUE(receiptRecord(*restarted,std::string(64,'e'),9)==restarted->end());
    auto settled=*journal;
    auto& row=settled.front();
    row["zone"]=std::string(kZonePins[0].zone_id);
    row["status"]="included";
    row["txHash"]=std::string(64,'a');
    row["actualFee"]="123";row["reportedRefund"]="1";
    LOGOS_ASSERT_TRUE(validPrivateReceiptJournal(settled)); // pre-gas release
    row["executionReceipt"]={{"ok",true},{"format",kReceiptFormat},{"status","found"},
        {"hash",row["txHash"]},{"zone",row["zone"]},{"endpoint",std::string(kZonePins[0].sequencer)},
        {"block","42"},{"success",true},{"charged","123"},{"fee_base","123"},{"tip","0"},
        {"refund","1"},{"gas_exec","409764"},{"gas_stor","235661"}};
    LOGOS_ASSERT_TRUE(writePrivateReceiptJournal(wallet,settled));
    auto saved=readPrivateReceiptJournal(wallet);
    LOGOS_ASSERT_TRUE(saved && *saved==settled);
    for(const auto key:{"hash","zone","charged","refund","gas_exec","gas_stor","success"}){
        auto bad=settled;
        bad.front()["executionReceipt"][key]="18446744073709551616";
        LOGOS_ASSERT_FALSE(validPrivateReceiptJournal(bad));
    }
    row["status"]="submitted";
    LOGOS_ASSERT_FALSE(validPrivateReceiptJournal(settled));
    restarted->push_back(restarted->front());
    LOGOS_ASSERT_FALSE(validPrivateReceiptJournal(*restarted));
    LOGOS_ASSERT_FALSE(writePrivateReceiptJournal(wallet,*restarted));
    std::ofstream(path,std::ios::trunc) << "{ broken";
    LOGOS_ASSERT_FALSE(readPrivateReceiptJournal(wallet).has_value());
    fs::remove(path);
    fs::create_symlink(dir/"not-present",path);
    LOGOS_ASSERT_FALSE(readPrivateReceiptJournal(wallet).has_value());
    fs::remove_all(dir);
}

LOGOS_TEST(receipt_state_machine_never_confirms_without_inclusion_or_resends)
{
    using S = ReceiptState;
    using E = ReceiptEvent;
    auto s = S::Pending;
    LOGOS_ASSERT_FALSE(nextReceiptState(s, E::Approve).has_value());   // review first
    s = *nextReceiptState(s, E::ReviewOk);
    s = *nextReceiptState(s, E::Approve);
    LOGOS_ASSERT_TRUE(s == S::Submitting);
    LOGOS_ASSERT_FALSE(nextReceiptState(s, E::Approve).has_value());   // one dispatch
    const auto submitted = *nextReceiptState(s, E::SubmitOk);
    LOGOS_ASSERT_FALSE(receiptStateConfirmsCredit(submitted));          // submission != receipt
    LOGOS_ASSERT_FALSE(nextReceiptState(submitted, E::Approve).has_value());
    LOGOS_ASSERT_TRUE(*nextReceiptState(submitted, E::ObservedIncluded) == S::Included);
    LOGOS_ASSERT_TRUE(receiptStateConfirmsCredit(S::Included));
    // Unknown outcome: only observation resolves it; never a resend.
    const auto unknown = *nextReceiptState(S::Submitting, E::SubmitUnknown);
    LOGOS_ASSERT_FALSE(nextReceiptState(unknown, E::Approve).has_value());
    LOGOS_ASSERT_FALSE(nextReceiptState(unknown, E::ReviewOk).has_value());
    // A duplicate receive (MessageNotFound) credits nothing and ends there.
    LOGOS_ASSERT_TRUE(*nextReceiptState(S::Reviewed, E::MessageNotFound) == S::Gone);
    LOGOS_ASSERT_FALSE(nextReceiptState(S::Gone, E::Approve).has_value());
    // A provable refusal returns to Pending for a fresh review.
    LOGOS_ASSERT_TRUE(*nextReceiptState(S::Submitting, E::SubmitRefused) == S::Pending);
}

LOGOS_TEST(generic_program_execution_cannot_run_on_official_core)
{
    GenericPublicPlan plan;
    plan.account_ids = {kMine};
    plan.signing_requirements = {true};
    plan.payer_account_id = kMine;
    plan.message = {1, 2};
    plan.actor_program_ids = {std::string(64, 'f')};
    const std::set<std::string> verified{std::string(64, 'f')};
    LOGOS_ASSERT_FALSE(kGenericProgramExecutionCapability);
    LOGOS_ASSERT_EQ(std::string(genericExecutionRefusal(plan, verified, officialCore081Capabilities())),
                    std::string("generic_execution_capability_disabled"));
    // Even with the capability forced on, stock Core is refused (actor
    // authorization is not preserved).
    LOGOS_ASSERT_EQ(std::string(genericExecutionRefusal(plan, verified, officialCore081Capabilities(), true)),
                    std::string(kGenericExecutionBlocker));
    // The plan checks never relax actor verification.
    CoreExecutionCapabilities future{true};
    LOGOS_ASSERT_TRUE(genericExecutionRefusal(plan, verified, future, true) == nullptr);
    auto unverified = plan;
    unverified.actor_program_ids = {std::string(64, '9')};
    LOGOS_ASSERT_EQ(std::string(genericExecutionRefusal(unverified, verified, future, true)),
                    std::string("generic_plan_actor_unverified"));
    auto payer = plan;
    payer.signing_requirements = {false};
    LOGOS_ASSERT_EQ(std::string(genericExecutionRefusal(payer, verified, future, true)),
                    std::string("generic_plan_payer_not_signer"));
    // No module path executes a program call.
    LOGOS_ASSERT_TRUE(kModuleSource.find("genericExecutionRefusal(") == std::string::npos ||
                      kModuleSource.find("kGenericProgramExecutionCapability &&") != std::string::npos);
    LOGOS_ASSERT_TRUE(kModuleSource.find("send_generic") == std::string::npos);
}

LOGOS_TEST(token_transfer_effect_preview_names_asset_amount_recipient_and_program)
{
    // 1000 raw units, little-endian u128.
    const auto p = tokenTransferEffectPreview("FIELD", std::string(64, '1'), std::string(64, '2'),
        std::string(64, '3'), "e8030000000000000000000000000000", std::string(64, '4'), true);
    LOGOS_ASSERT_EQ(p["amountRaw"].get<std::string>(), std::string("1000"));
    LOGOS_ASSERT_EQ(p["asset"]["name"].get<std::string>(), std::string("FIELD"));
    LOGOS_ASSERT_FALSE(p["writeAvailable"].get<bool>());
    const auto summary = p["summary"].get<std::string>();
    LOGOS_ASSERT_TRUE(summary.find("1000 raw units of FIELD") != std::string::npos);
    LOGOS_ASSERT_TRUE(summary.find("verified token program") != std::string::npos);
    LOGOS_ASSERT_TRUE(summary.find("cannot be sent") != std::string::npos);
    // Unsafe names are dropped, never shown; an unverified program is named so.
    const auto q = tokenTransferEffectPreview("FI\xe2\x80\xaeLD", std::string(64, '1'),
        std::string(64, '2'), std::string(64, '3'), "01000000000000000000000000000000",
        std::string(64, '4'), false);
    LOGOS_ASSERT_EQ(q["asset"]["name"].get<std::string>(), std::string());
    LOGOS_ASSERT_TRUE(q["summary"].get<std::string>().find("UNVERIFIED") != std::string::npos);
    LOGOS_ASSERT_TRUE(kModuleSource.find("{\"effectPreview\", field::tokenTransferEffectPreview(") !=
                      std::string::npos);
}

LOGOS_TEST(typed_token_receipt_is_exact_and_shared_journal_has_one_position)
{
    const std::string program(kTokenDeployment.program),zone(kTokenDeployment.zone),definition(64,'a');
    const std::string payer(64,'d'), published_to(64,'e'), commitment(64,'1'), receipt_hash(64,'2');
    const std::string scope="/tmp/synthetic-wallet/storage.json";
    std::array<uint8_t,49> bytes{};
    std::fill_n(bytes.begin()+1,32,0xaa);bytes[33]=5;
    auto credit=parsePrivateCredit(42,kMine,kOther,program,program,bytes.data(),bytes.size(),commitment,published_to,receipt_hash);
    LOGOS_ASSERT_TRUE(credit&&credit->token()&&credit->definition==definition&&credit->amount=="5");
    LOGOS_ASSERT_EQ(credit->publication_commitment,commitment);
    LOGOS_ASSERT_EQ(credit->published_to,published_to);
    LOGOS_ASSERT_EQ(credit->receipt_nullifier_hash,receipt_hash);
    LOGOS_ASSERT_FALSE(parsePrivateCredit(42,kMine,kOther,program,program,bytes.data(),49).has_value());
    LOGOS_ASSERT_FALSE(parsePrivateCredit(42,kMine,kOther,program,program,bytes.data(),49,"bad",published_to,receipt_hash).has_value());
    LOGOS_ASSERT_FALSE(parsePrivateCredit(42,kMine,kOther,program,program,bytes.data(),48,commitment,published_to,receipt_hash).has_value());
    LOGOS_ASSERT_FALSE(parsePrivateCredit(42,kMine,kOther,program,std::string(64,'f'),bytes.data(),49,commitment,published_to,receipt_hash).has_value());
    // Same message at same position but replaced publication can't satisfy
    // the exact reviewed structure. Sealed body destination may be blinded.
    auto swapped=parsePrivateCredit(42,kMine,kOther,program,program,bytes.data(),49,std::string(64,'3'),published_to,receipt_hash);
    auto wrong_body=parsePrivateCredit(42,kMine,kOther,program,program,bytes.data(),49,commitment,kMine,receipt_hash);
    LOGOS_ASSERT_TRUE(swapped&&*swapped!=*credit);
    LOGOS_ASSERT_TRUE(wrong_body&&*wrong_body!=*credit);
    bytes[0]=1;
    LOGOS_ASSERT_FALSE(parsePrivateCredit(42,kMine,kOther,program,program,bytes.data(),49,commitment,published_to,receipt_hash).has_value());
    bytes[0]=0;bytes[33]=0;
    LOGOS_ASSERT_FALSE(parsePrivateCredit(42,kMine,kOther,program,program,bytes.data(),49,commitment,published_to,receipt_hash).has_value());
    std::vector<uint8_t> holding(49);holding[0]=1;std::fill_n(holding.begin()+1,32,0xaa);holding[33]=9;
    LOGOS_ASSERT_TRUE(tokenReceiptExpectedBalance(*credit,holding)==std::optional<std::string>("14"));
    holding[1]=0xbb;LOGOS_ASSERT_FALSE(tokenReceiptExpectedBalance(*credit,holding).has_value());
    holding[1]=0xaa;std::fill(holding.begin()+33,holding.end(),0xff);
    LOGOS_ASSERT_FALSE(tokenReceiptExpectedBalance(*credit,holding).has_value());
    const std::string h="904486403cb7f9903d24bda330f506cb6265e4c141373c9e74324bc9f58730ce";
    const token_review::TokenTrust trust{token_review::kMutableTestnet,std::string(64,'a'),h,
        std::string(kTokenDeployment.user_elf_sha256)};
    nlohmann::json terms={{"scopeHash",sha256Hex(scope)},{"zone",zone},{"position","42"},
        {"recipient",kMine},{"sender",kOther},{"program",program},{"definition",definition},{"amount","5"},
        {"messageHash",credit->message_hash},{"recipientNonce","1"},{"recipientState",std::string(64,'b')},
        {"definitionState",std::string(64,'c')},{"balanceBefore","9"},{"balanceAfter","14"},{"payer",payer},
        {"payerNonce","7"},{"payerBalance","10000"},{"trust",token_review::tokenTrustJson(trust,zone,program)},
        {"publicationCommitment",commitment},{"publishedTo",published_to},{"receiptNullifierSha256",receipt_hash}};
    LOGOS_ASSERT_TRUE(exactTokenReceiptContext(terms,scope,zone,*credit,payer));
    LOGOS_ASSERT_FALSE(exactTokenReceiptContext(terms,scope,zone,*swapped,payer));
    LOGOS_ASSERT_FALSE(exactTokenReceiptContext(terms,scope,zone,*wrong_body,payer));
    for(auto key:{"publicationCommitment","publishedTo","receiptNullifierSha256","messageHash","definition","scopeHash"}){
        auto bad=terms;bad[key]=std::string(64,'f');
        LOGOS_ASSERT_FALSE(exactTokenReceiptContext(bad,scope,zone,*credit,payer));
    }
    auto rows=nlohmann::json::array({receiptBarrier(zone,*credit,payer,"5000",terms,"409764")});
    LOGOS_ASSERT_TRUE(validPrivateReceiptJournal(rows));
    LOGOS_ASSERT_TRUE(receiptAttemptExists(rows,zone,*credit));
    for(auto key:{"zone","position","program","definition","amount","messageHash","balanceAfter","payer","publishedTo","publicationCommitment","receiptNullifierSha256"}){
        auto bad=rows;bad.front()["tokenTerms"][key]="wrong";
        LOGOS_ASSERT_FALSE(validPrivateReceiptJournal(bad));
    }
    // Previous native journal schema remains readable. Position collision
    // with either kind remains prohibited (never resend on ambiguity).
    auto native=receiptBarrier(zone,NativePendingCredit{1,kMine,kOther,"10"},payer,"50");
    LOGOS_ASSERT_TRUE(validPrivateReceiptJournal(nlohmann::json::array({native})));
    auto duplicate=rows;duplicate.push_back(receiptBarrier(zone,NativePendingCredit{42,kMine,kOther,"10"},payer,"50"));
    LOGOS_ASSERT_FALSE(validPrivateReceiptJournal(duplicate));
    auto old_schema=rows;
    old_schema.front()["tokenTerms"].erase("publicationCommitment");
    old_schema.front()["tokenTerms"].erase("publishedTo");
    old_schema.front()["tokenTerms"].erase("receiptNullifierSha256");
    LOGOS_ASSERT_FALSE(validPrivateReceiptJournal(old_schema));
    // The same clear-body commitment can occur at a second position;
    // distinct nullifier identities are independent, not a duplicate.
    auto second=*credit;second.position=43;second.published_to=kMine;second.receipt_nullifier_hash=std::string(64,'4');
    auto secondTerms=terms;secondTerms["position"]="43";secondTerms["publishedTo"]=kMine;
    secondTerms["receiptNullifierSha256"]=second.receipt_nullifier_hash;
    LOGOS_ASSERT_TRUE(exactTokenReceiptContext(secondTerms,scope,zone,second,payer));
    LOGOS_ASSERT_FALSE(receiptAttemptExists(rows,zone,second));
    rows.push_back(receiptBarrier(zone,second,payer,"5000",secondTerms,"409764"));
    LOGOS_ASSERT_TRUE(validPrivateReceiptJournal(rows));
    auto same_spend=rows;same_spend.back()["tokenTerms"]["receiptNullifierSha256"]=receipt_hash;
    LOGOS_ASSERT_FALSE(validPrivateReceiptJournal(same_spend));
    // Two independent receipt results: one applied after exact holding
    // reconciliation, another reverted with fee only. No token credit can
    // be inferred from the reverted result, and no retry is possible.
    for(unsigned i=0;i<2;++i){
        auto& row=rows[i];row["status"]=i==0?"included":"reverted";
        row["txHash"]=std::string(64,i==0?'a':'b');row["actualFee"]="10";row["reportedRefund"]="0";
        row["executionReceipt"]={{"ok",true},{"format",kReceiptFormat},{"status","found"},
            {"hash",row["txHash"]},{"zone",zone},{"endpoint",std::string(kZonePins[0].sequencer)},
            {"block","42"},{"success",i==0},{"charged","10"},{"fee_base","10"},{"tip","0"},{"refund","0"},
            {"gas_exec","409764"},{"gas_stor","235661"},
            {"tokenReceipt",{{"program",program},{"image",kTokenDeployment.image},{"payer",payer},{"maxFee","5000"},
                {"gasLimit","409764"},{"tip","0"},{"receiptNullifierSha256",row["tokenTerms"]["receiptNullifierSha256"]}}}};
    }
    LOGOS_ASSERT_TRUE(validPrivateReceiptJournal(rows));
    auto wrong_nullifier=rows;wrong_nullifier[0]["executionReceipt"]["tokenReceipt"]["receiptNullifierSha256"]=second.receipt_nullifier_hash;
    LOGOS_ASSERT_FALSE(validPrivateReceiptJournal(wrong_nullifier));
    auto wrong_result=rows;wrong_result[1]["executionReceipt"]["success"]=true;
    LOGOS_ASSERT_FALSE(validPrivateReceiptJournal(wrong_result));
    rows[0]["executionReceipt"]["tokenReceipt"]["image"]=std::string(64,'f');
    LOGOS_ASSERT_FALSE(validPrivateReceiptJournal(rows));
}

// SPDX-License-Identifier: MIT OR Apache-2.0
#include "transaction_request_persistence.h"
#include "transaction_state.h"
#include "token_attempt_journal.h"
#ifdef NDEBUG
#undef NDEBUG // These regression assertions are required in Release too.
#endif
#include <cassert>
#ifdef FIELD_ATA_EMBEDDED_TESTS
#include <logos_test.h>
#endif
#include <iostream>
using namespace field;
using namespace field::token_review;
#ifdef FIELD_ATA_EMBEDDED_TESTS
LOGOS_TEST(associated_private_contract_regression)
#else
int main()
#endif
{
    const std::string owner(64,'1'),def(64,'2'),recipient(64,'3'),amount="01000000000000000000000000000000";
    // Simulated head advance during the expensive attestation: only an
    // affirmative full descendant check permits discarding/retrying the
    // old quote. Same-height fork, rewind, wrong recipient/scope or a
    // failed descendant check never request an automatic retry.
    const std::string old_hash(64,'a'),advanced_hash(64,'b');
    unsigned checked=0;
    auto descendant=[&]{++checked;return true;};
    assert(associatedRecipientHeadAdvanced(100,old_hash,101,advanced_hash,true,true,descendant));
    assert(checked==1);
    assert(!associatedRecipientHeadAdvanced(100,old_hash,100,advanced_hash,true,true,descendant));
    assert(!associatedRecipientHeadAdvanced(100,old_hash,99,advanced_hash,true,true,descendant));
    assert(!associatedRecipientHeadAdvanced(100,old_hash,101,advanced_hash,false,true,descendant));
    assert(!associatedRecipientHeadAdvanced(100,old_hash,101,advanced_hash,true,false,descendant));
    assert(checked==1);
    assert(!associatedRecipientHeadAdvanced(100,old_hash,101,advanced_hash,true,true,[&]{++checked;return false;}));
    assert(checked==2);
    auto instruction=associatedPrivateInstruction(owner,recipient,def,amount);auto holding=associatedHoldingId(owner,def);assert(instruction&&holding&&instruction->size()==226);
    AssociatedPrivateIntent i;i.route=kAssociatedOwnedPrivateRoute;i.recipient=recipient;i.definition=def;i.amount_le16=amount;i.source_holding=*holding;
    i.source_state_hash=std::string(64,'4');i.definition_state_hash=std::string(64,'5');i.recipient_nonce="4";i.recipient_state_hash=std::string(64,'6');i.catalog_sha256=std::string(64,'7');
    i.delivery="atomic";i.accepts_mutable=true;
    i.root.identity={1,1,"wallet:token",sha256Hex("/disposable/vault"),std::string(kAtaDeployment.zone),owner,
        std::string(kAtaDeployment.program),std::string(kAtaDeployment.image),kAtaIdlSha256,*instruction,"1",std::string(64,'8')};
    i.root.height=1;i.root.gas_limit=500000;i.root.wire_bytes=1000;i.root.estimated_fee="100";i.root.reserve_at_head="120";i.root.approved_maximum="150";
    i.token_trust={kMutableTestnet,std::string(64,'9'),ownedPrivatePinnedHeaderHash(false),std::string(kTokenDeployment.user_elf_sha256)};
    i.ata_trust={programArtifactSha256(*decodeProgramActorHex("00"+std::string(kAtaDeployment.image)+std::string(kAtaSegments.front())+"00")),
        std::string(kAtaDeployment.user_elf_sha256),std::string(64,'a')};
    auto terms=canonicalTerms(i);auto approved=digest(i);assert(terms&&approved&&parseAssociatedPrivateTerms(*terms));
    auto wrong=*terms;wrong["source_holding"]=owner;assert(!parseAssociatedPrivateTerms(wrong));
    AssociatedPrivateFreshQuote q;q.quote={i.root.identity,1,450000,1000,"120","1000",true,true,true,true};
    q.public_software_source_owned=true;q.private_recipient_owned=true;q.private_recipient_synced=true;
    assert(!refusal(i,*approved,i,q,false,true,true,true));assert(refusal(i,*approved,i,q,false,true,true,false));
    q.private_recipient_synced=false;assert(refusal(i,*approved,i,q,false,true,true,true));q.private_recipient_synced=true;
    TransactionRequest r;r.kind=TransactionRequestKind::PublicProgramCallReview;r.origin=TransactionOrigin::Wallet;r.caller_key="wallet:token";r.module_name="Field Wallet";
    r.wallet_storage_path="/disposable/vault";r.account_id=owner;r.account_kind=AccountKind::Public;r.signing_source=SigningSource::Software;
    r.program_zone_id=i.root.identity.zone;r.program_id=i.root.identity.program;r.program_instruction_hex=*instruction;
    r.token_route=i.route;r.token_definition=def;r.token_private_recipient=recipient;
    TransactionRequestStore store;auto id=store.createProgramCallReview(r);assert(id&&*id==1);assert(store.beginOwnedPrivatePreview(*id));assert(store.completeOwnedPrivatePreview(*id));
    assert(store.beginOwnedPrivatePreview(*id));assert(store.beginAssociatedPrivateExecution(*id,i,*approved));
    auto raw=transactionStoreToJsonString(store);auto doc=nlohmann::json::parse(raw);assert(doc["version"]==13&&transactionStoreFromJsonString(raw));
    assert(!store.beginAssociatedPrivateExecution(*id,i,*approved));
    doc["requests"][0]["associatedPrivateApproval"]["recipient"]=owner;assert(!transactionStoreFromJsonString(doc.dump()));
    const std::string hash(64,'f');
    nlohmann::json receipt={{"ok",true},{"format",kReceiptFormat},{"status","found"},{"hash",hash},{"zone",i.root.identity.zone},
      {"endpoint","https://testnet.lez.logos.co"},{"success",true},{"block","1"},{"gas_exec","450000"},{"gas_stor","1000"},
      {"fee_base","100"},{"tip","0"},{"refund","20"},{"charged","100"}};
    const nlohmann::json dispatch={{"tx_hash",hash}};
    auto e=*associatedPrivateReceiptQuery(i);
    nlohmann::json actors=nlohmann::json::array({{{"account",owner},{"program",kAtaDeployment.program},{"authorizes",true}},
        {{"account",*holding},{"program",kTokenDeployment.program},{"authorizes",false}},
        {{"account",owner},{"program",std::string(64,'0')},{"authorizes",false}}});
    e.update(nlohmann::json{{"transactionKind","privacy_preserving"},{"rootMention",0},{"actors",actors},{"feePayer",owner},
        {"tip","0"},{"ataImageBound",false},{"tokenImageBound",true},{"recipientCreditVerified",false},{"deliveryEvidence","atomic_private_proof"}});
    assert(associatedPrivateReceiptMatches(i,hash,dispatch,receipt,e));auto wrongEvidence=e;wrongEvidence["ataImageBound"]=true;
    assert(!associatedPrivateReceiptMatches(i,hash,dispatch,receipt,wrongEvidence));
    wrongEvidence=e;wrongEvidence["recipientCreditVerified"]=true;assert(!associatedPrivateReceiptMatches(i,hash,dispatch,receipt,wrongEvidence));
    assert(store.markSucceeded(*id,dispatch.dump()));assert(!store.recordSequencerReceipt(*id,hash,receipt));
    assert(store.recordAssociatedPrivateReceipt(*id,hash,receipt,e));assert(transactionStoreFromJsonString(transactionStoreToJsonString(store)));
    auto foreign=i;foreign.route=kAssociatedForeignPrivateRoute;foreign.delivery="clear";foreign.accepts_async=true;foreign.recovery_bound=true;
    foreign.recipient_nonce.clear();foreign.recipient_state_hash.clear();foreign.catalog_sha256.clear();const std::string link="field-token-receive:v1:"+std::string(1995,'A');
    foreign.request_hash=sha256Hex(link);foreign.init_hash=std::string(64,'a');foreign.init_payer=std::string(64,'b');foreign.init_commitment=std::string(64,'c');
    foreign.verified_head=std::string(64,'d');foreign.history_hash=std::string(64,'e');
    approved=digest(foreign);assert(approved);
    q.foreign_not_owned=q.request_decoded_and_exactly_bound=q.initialization_and_current_history_verified=q.delivery_mode_verified=q.recovery_branch_verified=q.recovery_bound=true;
    q.canonical_request_bytes=link;assert(!refusal(foreign,*approved,foreign,q,false,true,true,true));q.canonical_request_bytes[25]='B';assert(refusal(foreign,*approved,foreign,q,false,true,true,true));
    auto parsed=parseAssociatedPrivateProposal(std::string(kAssociatedForeignPrivateProposal)+def+"/"+amount+"/"+link);assert(parsed&&parsed->link==link);
    auto foreignEvidence=*associatedPrivateReceiptQuery(foreign);actors.erase(actors.end()-1);
    foreignEvidence.update(nlohmann::json{{"transactionKind","public"},{"rootMention",0},{"actors",actors},{"feePayer",owner},
        {"tip","0"},{"ataImageBound",false},{"tokenImageBound",false},{"recipientCreditVerified",false},{"deliveryEvidence","public_root_applied"}});
    assert(associatedPrivateReceiptMatches(foreign,hash,dispatch,receipt,foreignEvidence));
    foreignEvidence["deliveryEvidence"]="clear_publication";assert(!associatedPrivateReceiptMatches(foreign,hash,dispatch,receipt,foreignEvidence));
    assert(attemptName(foreign)==attemptNameForIdentity(foreign.root.identity));
    assert(retryAssociatedForeignHead(false,true,"token_quote_head_changed",0,true));
    assert(retryAssociatedForeignHead(false,true,"token_quote_head_changed",1,true));
    assert(!retryAssociatedForeignHead(true,true,"token_quote_head_changed",0,true));
    assert(!retryAssociatedForeignHead(false,false,"token_quote_head_changed",0,true));
    assert(!retryAssociatedForeignHead(false,true,"ata_private_approved_fee_changed",0,true));
    assert(!retryAssociatedForeignHead(false,true,"token_quote_head_changed",2,true));
    assert(!retryAssociatedForeignHead(false,true,"token_quote_head_changed",0,false));

    r.token_route=foreign.route;r.token_receive_request=link;r.token_receive_request_sha256=sha256Hex(link);
    TransactionRequestStore previewStore;auto previewId=previewStore.createProgramCallReview(r);assert(previewId);
    assert(previewStore.beginOwnedPrivatePreview(*previewId));
    const auto failure=nlohmann::json{{"success",false},{"tx_hash",""},{"is_dry_run",false},{"dry_run",nullptr},{"fee",nullptr},{"error","associated private token result: 8"}};
    assert(keylessPublicForeignPreviewFailure(*previewStore.find(*previewId),failure.dump()));
    assert(previewStore.markIndeterminate(*previewId,failure.dump(),true));
    assert(previewStore.recoverUnsignedForeignPreview(*previewId));
    assert(previewStore.find(*previewId)->status==TransactionRequestStatus::Pending);
    assert(previewStore.beginOwnedPrivatePreview(*previewId));
    auto dry=failure;dry["success"]=true;dry["is_dry_run"]=true;dry["error"]="";
    dry["dry_run"]=nlohmann::json::object();dry["fee"]=nlohmann::json::object();
    assert(previewStore.markIndeterminate(*previewId,dry.dump(),true));
    assert(previewStore.recoverUnsignedForeignPreview(*previewId));
    assert(previewStore.beginOwnedPrivatePreview(*previewId));
    assert(previewStore.beginAssociatedPrivateExecution(*previewId,foreign,*digest(foreign)));
    assert(previewStore.markIndeterminate(*previewId,failure.dump(),true));
    assert(!previewStore.recoverUnsignedForeignPreview(*previewId)); // actual execution never reset
    // Durable no-send certificate is only for the exact unsigned Pending
    // request. Preview/actual attempt/scope mismatch cannot release it.
    char temp[]="/tmp/field-ata-confirmation-XXXXXX";assert(::mkdtemp(temp));
    const auto dir=std::filesystem::canonical(temp);
    r.wallet_storage_path=(dir/"wallet.json").string();
    TransactionState state;state.initialize(dir);
    auto certId=state.createProgramCallReview(r).id;assert(certId);
    assert(state.certifiedUnsignedAssociatedForeign(*certId,r.wallet_storage_path,r.program_zone_id));
    assert(!state.certifiedUnsignedAssociatedForeign(*certId,"/wrong",r.program_zone_id));
    assert(state.beginOwnedPrivatePreview(*certId));
    assert(!state.certifiedUnsignedAssociatedForeign(*certId,r.wallet_storage_path,r.program_zone_id));
    assert(state.completeOwnedPrivatePreview(*certId));
    assert(state.certifiedUnsignedAssociatedForeign(*certId,r.wallet_storage_path,r.program_zone_id));
    auto attempt=foreign;attempt.root.identity.request_id=*certId;
    attempt.root.identity.wallet_scope_hash=sha256Hex(r.wallet_storage_path);
    auto fee=q;fee.quote.identity=attempt.root.identity;fee.canonical_request_bytes=link;
    assert(recordAttempt(dir,attempt,*digest(attempt),attempt,fee,true,true,true));
    assert(!state.certifiedUnsignedAssociatedForeign(*certId,r.wallet_storage_path,r.program_zone_id));
    std::filesystem::remove_all(dir);

    std::cout<<"ATA private model, V13 restart and foreign binding PASS\n";
}

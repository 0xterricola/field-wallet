// SPDX-License-Identifier: MIT OR Apache-2.0
#include "token_attempt_journal.h"
#include "token_associated_proposal.h"
#include "transaction_request_persistence.h"
#include "token_submission_fee.h"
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
LOGOS_TEST(associated_public_contract_regression)
#else
int main()
#endif
{
    const std::string owner(64,'1'),def(64,'2'),other(64,'3');
    const auto holding=associatedHoldingId(owner,def);
    assert(holding&&*holding=="1e1338279949ca8296ebbadb99c6aa5a1d2efde38b8a01f8a2afeba56352e08a");
    assert(associatedHoldingId(owner,other)!=holding);
    assert(associatedHoldingId(other,def)!=holding);
    AssociatedCall create{owner,def,"initialize","associated","","",""};
    auto p=associatedPlan(create);assert(p&&p->call.account_ids.size()==3&&p->call.account_ids[1]==*holding&&p->call.signing_requirements==std::vector<bool>({true,false,false}));
    assert(loaderBytesHex(p->call.message)=="00"+std::string(kTokenDeployment.program)+owner+def);
    auto payload=associatedProposal(create);assert(payload&&parseAssociatedProposal(owner,kAtaDeployment.program,*payload)==create);
    assert(!parseAssociatedProposal(owner,kTokenDeployment.program,*payload));
    assert(!parseAssociatedProposal(owner,kAtaDeployment.program,*payload+"/"));
    AssociatedCall send{owner,def,"transfer","associated","associated",other,"01000000000000000000000000000000"};
    auto transfer=associatedPlan(send);assert(transfer&&transfer->destination_holding==*associatedHoldingId(other,def));
    assert(loaderBytesHex(transfer->call.message)=="01"+std::string(kTokenDeployment.program)+def+transfer->destination_holding+send.amount_le16);
    auto rawSend=send;rawSend.destination_kind="holding";rawSend.destination_owner=*associatedHoldingId(other,def);assert(associatedPlan(rawSend)->destination_holding==rawSend.destination_owner);
    auto directRaw=rawSend;directRaw.source_kind="direct";assert(associatedPlan(directRaw)->destination_holding==rawSend.destination_owner);
    auto bad=send;bad.destination_owner=owner;assert(!associatedPlan(bad));
    bad=send;bad.amount_le16=std::string(32,'0');assert(!associatedPlan(bad));
    bad=send;bad.source_kind="direct";assert(associatedPlan(bad)->call.account_ids.size()==2);
    bad=send;bad.destination_kind="direct";bad.destination_owner=owner;auto self=associatedPlan(bad);assert(self&&self->call.account_ids[0]==self->call.account_ids[2]&&self->call.actor_program_ids[0]!=self->call.actor_program_ids[2]);
    auto list=publicAssociatedHoldings(owner,def,[](const auto&){return std::optional<std::string>{};});
    assert(list&&list->size()==2&&(*list)[0]["holdingAccountId"]==owner&&(*list)[1]["holdingAccountId"]==*holding&&!(*list)[1].contains("balanceRaw"));
    AssociatedIntent i;i.call=send;i.root.identity={1,1,"wallet:token",std::string(64,'4'),std::string(kAtaDeployment.zone),owner,
        std::string(kAtaDeployment.program),std::string(kAtaDeployment.image),kAtaIdlSha256,loaderBytesHex(transfer->call.message),"1",std::string(64,'5')};
    i.root.height=1;i.root.gas_limit=100;i.root.wire_bytes=400;i.root.estimated_fee="10";i.root.reserve_at_head="12";i.root.approved_maximum="15";
    i.source_state_hash=std::string(64,'6');i.destination_state_hash=std::string(64,'7');i.definition_state_hash=std::string(64,'8');
    i.token_trust={kMutableTestnet,std::string(64,'9'),programArtifactSha256(*decodeProgramActorHex("00"+std::string(kTokenDeployment.image)+std::string(kTokenSegments.front())+"00")),std::string(kTokenDeployment.user_elf_sha256)};
    i.ata_trust={programArtifactSha256(*decodeProgramActorHex("00"+std::string(kAtaDeployment.image)+std::string(kAtaSegments.front())+"00")),std::string(kAtaDeployment.user_elf_sha256),std::string(64,'a')};
    // A public PDA with a token holding but no signature history is not
    // an owner. Even a different-token or empty PDA cannot be nested.
    const auto rawEmpty=nlohmann::json{{"nonce","0"},{"actor_states",nlohmann::json::array()}}.dump();
    assert(!externalAssociatedOwnerAuthority(other,rawEmpty));
    auto withToken=nlohmann::json{{"nonce","0"},{"actor_states",nlohmann::json::array({{{"program",kTokenDeployment.program},{"data","01"+def+std::string(32,'0')}}})}};
    assert(inspectTokenHolding(withToken.dump(),def,std::string(kTokenDeployment.program)).status=="initialized");
    assert(!externalAssociatedOwnerAuthority(other,withToken.dump()));
    withToken["actor_states"][0]["data"]="01"+std::string(64,'e')+std::string(32,'0');
    assert(inspectTokenHolding(withToken.dump(),def,std::string(kTokenDeployment.program)).status=="conflicting_token");
    assert(!externalAssociatedOwnerAuthority(other,withToken.dump()));
    std::string systemDomain="/LEE/SystemUpgrader/v1/Name";systemDomain.resize(32,'\0');
    std::string signatureName="signature";signatureName.resize(32,'\0');
    auto signatureSeed=sha256Hex(systemDomain+signatureName);
    std::string upgrader;for(int n=0;n<32;++n)upgrader+="fd";
    auto pdaBytes=decodeProgramActorHex(upgrader+signatureSeed);assert(pdaBytes);
    std::string pdaDomain="/LEE/v0.2/AccountId/PDA/";pdaDomain.resize(32,'\0');
    pdaDomain.append(reinterpret_cast<const char*>(pdaBytes->data()),pdaBytes->size());
    assert(sha256Hex(pdaDomain)==kPublicSignatureProgram);

    auto protectedState=nlohmann::json{{"nonce","1"},{"actor_states",nlohmann::json::array({
        {{"program",kPublicSignatureProgram},{"data","00"+std::string(64,'d')}}})}};
    auto authority=externalAssociatedOwnerAuthority(other,protectedState.dump());
    assert(authority&&authority->kind=="protected_signer_history");
    auto fake=protectedState;fake["nonce"]="0";assert(!externalAssociatedOwnerAuthority(other,fake.dump()));
    fake=protectedState;fake["actor_states"][0]["program"]=kTokenDeployment.program;assert(!externalAssociatedOwnerAuthority(other,fake.dump()));
    fake=protectedState;fake["actor_states"][0]["data"]="01"+std::string(64,'d');assert(!externalAssociatedOwnerAuthority(other,fake.dump()));
    fake=protectedState;fake["actor_states"].push_back(fake["actor_states"][0]);assert(!externalAssociatedOwnerAuthority(other,fake.dump()));
    const std::string commitment(64,'b');auto key=field::detail::hex32(commitment);
    const auto realOwner=accountIdForInitialKey(kInitialKeyTypes[0],*key);
    assert(localAssociatedOwnerAuthority(realOwner,commitment));assert(!localAssociatedOwnerAuthority(other,commitment));
    assert(!canonicalTerms(i));i.destination_owner_authority=authority;
    auto terms=canonicalTerms(i);auto approval=digest(i);assert(terms&&approval&&parseAssociatedTerms(*terms));
    auto changedAuthority=*terms;changedAuthority["destination_owner_authority"]["kind"]="unknown";assert(!parseAssociatedTerms(changedAuthority));
    auto badFee=nlohmann::json{{"fee",{{"kind","public"},{"payer",*detail::base58AccountId(owner)},{"tip","0"},{"gas_limit","100"},{"max_fee","15"}}}};
    assert(tokenSubmittedFeeMatchesReview(i.root,badFee));
    badFee["fee"]["tip"]="1";assert(!tokenSubmittedFeeMatchesReview(i.root,badFee));badFee["fee"]["tip"]="0";
    badFee["fee"]["payer"]=*detail::base58AccountId(other);assert(!tokenSubmittedFeeMatchesReview(i.root,badFee));
    auto privateReview=i.root;privateReview.reserve_only=true;privateReview.approved_maximum.clear();
    auto privateFee=nlohmann::json{{"fee",{{"kind","private"},{"payer",*detail::base58AccountId(owner)},{"tip","0"},{"reserve","20"},{"refund_to",nullptr}}}};
    assert(tokenSubmittedFeeMatchesReview(privateReview,privateFee)); // actual reserve != reviewed estimate, not cap
    privateFee["fee"]["reserve"]="0";assert(!tokenSubmittedFeeMatchesReview(privateReview,privateFee));
    privateFee["fee"]["reserve"]="20";privateFee["fee"]["refund_to"]=*detail::base58AccountId(other);assert(!tokenSubmittedFeeMatchesReview(privateReview,privateFee));
    auto tampered=*terms;tampered["source_holding"]=other;assert(!parseAssociatedTerms(tampered));
    generic_approval::FreshQuote q{i.root.identity,1,90,400,"12","100",true,true,true,true};
    assert(!refusal(i,*approval,i,q,false,true,true,true));
    assert(refusal(i,*approval,i,q,false,true,true,false));
    auto changed=i;changed.ata_trust.registry_snapshot_sha256=std::string(64,'b');assert(refusal(i,*approval,changed,q,false,true,true,true));
    changed=i;changed.destination_owner_authority->evidence_sha256=std::string(64,'c');assert(refusal(i,*approval,changed,q,false,true,true,true));

    assert(attemptName(i)==attemptNameForIdentity(i.root.identity));
    TransactionRequestStore store;TransactionRequest request;
    request.origin=TransactionOrigin::Wallet;request.kind=TransactionRequestKind::PublicProgramCallReview;
    request.caller_key="wallet:token";request.module_name="Field Wallet";request.wallet_storage_path="/disposable/vault";
    request.account_id=owner;request.account_kind=AccountKind::Public;request.signing_source=SigningSource::Software;
    request.program_zone_id=i.root.identity.zone;request.program_id=i.root.identity.program;request.program_instruction_hex=i.root.identity.instruction_hex;
    request.token_definition=def;request.token_route=kAtaRoute;request.associated_token_payload=*associatedProposal(send);
    auto id=store.createProgramCallReview(request);assert(id&&*id==1);
    // Unresolved native sends must be detected even without a program zone.
    TransactionRequestStore nativeBlock;
    auto native=nativeBlock.createPublicTransfer("module|5:app_a|0:","app_a","",owner,other,
        "01000000000000000000000000000000",SigningSource::Software,request.wallet_storage_path);
    auto tokenDraft=nativeBlock.createProgramCallReview(request);
    assert(native&&tokenDraft&&!nativeBlock.associatedExecutionBlocked(*tokenDraft));
    assert(nativeBlock.beginExecution(*native));
    assert(nativeBlock.associatedExecutionBlocked(*tokenDraft));
    auto raw=transactionStoreToJsonString(store);auto parsed=nlohmann::json::parse(raw);
    assert(parsed["version"]==12&&transactionStoreFromJsonString(raw));
    parsed["requests"][0]["associatedTokenPayload"]="malformed";assert(!transactionStoreFromJsonString(parsed.dump()));
    i.root.identity.wallet_scope_hash=sha256Hex(request.wallet_storage_path);q.identity=i.root.identity;approval=digest(i);assert(approval);
    assert(!store.associatedExecutionBlocked(*id));
    assert(store.beginAssociatedExecution(*id,i,*approval));
    // A second draft from the same payer is blocked before fee review;
    // another public owner is not blocked by this unresolved attempt.
    auto sameOwner=store.createProgramCallReview(request);assert(sameOwner);
    assert(store.associatedExecutionBlocked(*sameOwner));
    auto another=request;another.account_id=other;
    AssociatedCall otherCreate{other,def,"initialize","associated","","",""};
    another.program_instruction_hex=loaderBytesHex(associatedPlan(otherCreate)->call.message);
    another.associated_token_payload=*associatedProposal(otherCreate);
    auto otherId=store.createProgramCallReview(another);assert(otherId);
    assert(!store.associatedExecutionBlocked(*otherId));
    auto saved=transactionStoreFromJsonString(transactionStoreToJsonString(store));assert(saved);
    assert(saved->find(*id)->associated_token_approval);
    const std::string txhash(64,'c');
    nlohmann::json receipt={{"ok",true},{"format",kReceiptFormat},{"status","found"},{"hash",txhash},{"zone",i.root.identity.zone},
        {"endpoint","https://testnet.lez.logos.co"},{"success",true},{"block","1"},{"gas_exec","90"},{"gas_stor","400"},
        {"fee_base","10"},{"tip","0"},{"refund","2"},{"charged","10"}};
    auto evidence=*associatedReceiptQuery(i);
    nlohmann::json actors=nlohmann::json::array();
    for(size_t n=0;n<transfer->call.account_ids.size();++n)actors.push_back({
       {"account",transfer->call.account_ids[n]},{"program",transfer->call.actor_program_ids[n]},{"authorizes",transfer->call.signing_requirements[n]}});
    evidence.update(nlohmann::json{{"transactionKind","public"},{"rootMention",0},{"actors",actors},{"feePayer",owner},{"tip","0"},{"imageBound",false},{"recipientCreditVerified",false}});
    const nlohmann::json dispatched={{"tx_hash",txhash}};
    assert(associatedReceiptMatches(i,txhash,dispatched,receipt,evidence));
    auto invalid=evidence;invalid["actors"][1]["authorizes"]=true;assert(!associatedReceiptMatches(i,txhash,dispatched,receipt,invalid));
    invalid=evidence;invalid["recipientCreditVerified"]=true;assert(!associatedReceiptMatches(i,txhash,dispatched,receipt,invalid));
    invalid=evidence;invalid["imageBound"]=true;assert(!associatedReceiptMatches(i,txhash,dispatched,receipt,invalid));
    auto costly=receipt;costly["charged"]="16";costly["fee_base"]="16";assert(!associatedReceiptMatches(i,txhash,dispatched,costly,evidence));
    assert(store.markSucceeded(*id,dispatched.dump()));assert(!store.recordSequencerReceipt(*id,txhash,receipt));
    assert(store.recordAssociatedReceipt(*id,txhash,receipt,evidence));
    assert(transactionStoreFromJsonString(transactionStoreToJsonString(store)));
    const auto path=std::filesystem::canonical(std::filesystem::temp_directory_path())/("field-ata-test-"+std::to_string(::getpid()));
    assert(::mkdir(path.c_str(),0700)==0);
    assert(recordAttempt(path,i,*approval,i,q,true,true,true));assert(!recordAttempt(path,i,*approval,i,q,true,true,true));
    assert(!tokenNonceAvailable(path,i.root.identity));
    const std::string hash(64,'c');assert(recordSubmissionHash(path,i,hash));assert(recoveredHash(path,i)==hash);assert(!recordSubmissionHash(path,i,hash));
    std::filesystem::remove_all(path);std::cout<<"ATA model, exact plan, canonical approval and shared crash barrier PASS\n";
}

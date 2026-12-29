// SPDX-License-Identifier: MIT OR Apache-2.0
// Offline standalone model test, no module, FFI, wallet, or chain access.
#include "token_attempt_journal.h"
#include "transaction_request_persistence.h"
#include "transaction_state.h"
#include "receipt_reconciliation.h"
#include "token_foreign_private_scope.h"
#ifdef NDEBUG
#undef NDEBUG
#endif
#include <cassert>
#ifdef FIELD_ATA_EMBEDDED_TESTS
#include <logos_test.h>
LOGOS_TEST(foreign_private_contract_regression)
#else
int main()
#endif
{
    using namespace field;
    using namespace field::token_review;
    auto value=[](char c){return std::string(64,c);};
    ForeignPrivateIntent i;
    i.route=kForeignPublicSource;
    i.recipient=value('b'); i.definition=value('c');
    i.amount_le16="01"+std::string(30,'0');
    const std::string envelope="field-token-receive:v1:"+std::string(1995,'A');
    i.request_hash=sha256Hex(envelope);
    i.init_hash=value('d'); i.init_payer=value('e'); i.init_commitment=value('f');
    i.verified_head=value('1'); i.history_hash=value('2'); i.definition_state_hash=value('3');
    i.delivery="clear"; i.accepts_async=true;
    i.trust={kRegisteredImmutable,value('3'),ownedPrivatePinnedHeaderHash(),
             std::string(kTokenDeployment.user_elf_sha256)};
    auto& id=i.root.identity;
    id.request_id=1; id.session_generation=2; id.wallet_scope_hash=value('4');
    id.caller_key="wallet:token"; id.zone=kTokenDeployment.zone; id.signer=value('a');
    id.program=kTokenDeployment.program; id.image=kTokenDeployment.image; id.idl_sha256=kIdlSha256;
    id.root_state_hash=value('5'); id.nonce="1";
    auto plan=buildTokenTransferPlan(id.signer,i.recipient,i.definition,id.program,i.amount_le16);
    assert(plan); id.instruction_hex=loaderBytesHex(plan->message);
    i.root.height=10; i.root.gas_limit=100; i.root.wire_bytes=200;
    i.root.estimated_fee="100"; i.root.reserve_at_head="100"; i.root.approved_maximum="150";
    const auto d=digest(i); const auto json=canonicalTerms(i);
    assert(d&&json&&isProgramCallId(*d)&&foreignExecutionDigest(std::string(kAsyncTokenPrefix)+*d)==d&&!foreignExecutionDigest(*d));
    auto parsed=parseForeignPrivateTerms(*json); assert(parsed&&digest(*parsed)==d);
    auto j=*json; j["recipientBalance"]="10"; assert(!parseForeignPrivateTerms(j));
    ForeignPrivateFreshQuote e{{id,10,90,200,"100","150",true,true,true,true},
        envelope,true,true,true,true,false,true,false};
    assert(!refusal(i,*d,i,e,false,true,true));
    auto advanced=i;advanced.root.height++;advanced.verified_head=value('6');advanced.history_hash=value('7');
    auto ae=e;ae.quote.height=advanced.root.height;
    assert(refusal(i,*d,advanced,ae,false,true,true));
    ae.reviewed_prefix_verified=true;ae.reviewed_head=i.verified_head;ae.reviewed_history=i.history_hash;ae.reviewed_height=i.root.height;
    assert(!refusal(i,*d,advanced,ae,false,true,true));
    auto changed=advanced;changed.definition_state_hash=value('8');assert(refusal(i,*d,changed,ae,false,true,true));
    ae.reviewed_history=value('9');assert(refusal(i,*d,advanced,ae,false,true,true));
    auto bound=i;bound.recovery_bound=true;
    assert(digest(bound)!=d&&refusal(i,*d,bound,e,false,true,true));
    auto bound_e=e;bound_e.recovery_bound=true;
    assert(refusal(i,*d,i,bound_e,false,true,true));
    assert(!refusal(bound,*digest(bound),bound,bound_e,false,true,true));
    bound_e.recovery_branch_verified=false;assert(refusal(bound,*digest(bound),bound,bound_e,false,true,true));
    assert(refusal(i,*d,i,e,true,true,true));
    auto bad=i; bad.history_hash=value('9'); assert(refusal(i,*d,bad,e,false,true,true));
    bad=i; bad.init_payer=value('9'); assert(refusal(i,*d,bad,e,false,true,true));
    bad=i; bad.delivery="sealed"; assert(!digest(bad));
    bad=i; bad.root.identity.caller_key="module|1:x|0:"; assert(digest(bad));
    assert(refusal(bad,*digest(bad),bad,e,false,true,true));
    PermissionStore permissions;
    const std::string key="module|1:x|0:", wallet="/synthetic/wallet";
    const auto zone=id.zone, private_id=value('6');
    const auto can=[&](const std::string& source,bool priv){return authorizedForeignPrivateTokenSource(permissions,key,source,wallet,zone,priv);};
    assert(!can(id.signer,false));
    assert(permissions.replaceCapabilities(key,id.signer,AccountKind::Public,
        {Capability::AccountIdentityRead,Capability::PublicProgramPropose},wallet,zone));
    assert(can(id.signer,false)); assert(!can(id.signer,true));
    assert(permissions.replaceCapabilities(key,private_id,AccountKind::Private,
        {Capability::AccountIdentityRead,Capability::TransactionPropose},wallet,zone));
    assert(!can(private_id,true));
    assert(permissions.replaceCapabilities(key,private_id,AccountKind::Private,
        {Capability::AccountIdentityRead,Capability::TransactionPropose,Capability::PrivateAccountAccess},wallet,zone));
    assert(can(private_id,true));
    assert(!authorizedForeignPrivateTokenSource(permissions,key,private_id,wallet+"2",zone,true));
    assert(!authorizedForeignPrivateTokenSource(permissions,key,private_id,wallet,value('9'),true));
    assert(!authorizedForeignPrivateTokenSource(permissions,"module|1:y|0:",private_id,wallet,zone,true));
    e.canonical_request_bytes+="!"; assert(refusal(i,*d,i,e,false,true,true));
    assert(attemptName(i)==attemptNameForIdentity(id));
    auto p=i; p.route=kForeignPrivateSource; p.delivery="sealed";
    p.accepts_reserve=true; p.root.reserve_only=true; p.root.approved_maximum="";
    assert(attemptName(p)==attemptNamePrivateRequest(id));
    TransactionRequestStore store;
    TransactionRequest q;
    q.origin=TransactionOrigin::Wallet;
    q.kind=TransactionRequestKind::PublicProgramCallReview;
    q.module_name="Field Wallet"; q.caller_key="wallet:token";
    q.wallet_storage_path="/synthetic/wallet";
    q.account_id=id.signer; q.account_kind=AccountKind::Public;
    q.signing_source=SigningSource::Software; q.program_zone_id=id.zone;
    q.program_id=id.program; q.program_instruction_hex=id.instruction_hex;
    q.token_definition=i.definition; q.token_private_recipient=i.recipient; q.token_route=i.route;
    q.token_receive_request="field-token-receive:v1:"+std::string(1995,'A'); q.token_receive_request_sha256=sha256Hex(q.token_receive_request);
    auto req=store.createProgramCallReview(q); assert(req&&*req==1);
    {
        char temp[]="/tmp/field-keyless-preview-XXXXXX";
        assert(::mkdtemp(temp));
        const auto dir=std::filesystem::canonical(temp);
        auto request=q;request.wallet_storage_path=(dir/"wallet.json").string();
        auto failure=nlohmann::json{{"success",false},{"tx_hash",""},{"is_dry_run",false},{"dry_run",nullptr},{"fee",nullptr},{"error","async token result: 8"}};
        TransactionState state;state.initialize(dir);
        const auto requestId=state.createProgramCallReview(request).id;assert(requestId);
        assert(state.beginOwnedPrivatePreview(*requestId));
        assert(keylessPublicForeignPreviewFailure(*state.find(*requestId),failure.dump()));
        for(const auto& key:{"is_dry_run","dry_run","fee"}){
            auto inconsistent=failure;inconsistent[key]=true;
            assert(!keylessPublicForeignPreviewFailure(*state.find(*requestId),inconsistent.dump()));
        }
        assert(state.markIndeterminate(*requestId,failure.dump(),true));
        assert(!state.recoverUnsignedForeignPreview(*requestId,"/wrong",request.program_zone_id));
        assert(!state.recoverUnsignedForeignPreview(*requestId,request.wallet_storage_path,"wrong"));
        const auto markerDir=dir/kAttemptDir;
        assert(std::filesystem::create_directory(markerDir));assert(::chmod(markerDir.c_str(),0700)==0);
        auto malformed=markerDir/"unexpected";std::ofstream(malformed)<<"invalid";
        assert(!state.recoverUnsignedForeignPreview(*requestId,request.wallet_storage_path,request.program_zone_id));
        std::filesystem::remove(malformed);
        // A syntactically valid attempt for this request must never be healed,
        // even with the legacy preview flag. Use a separate unrelated request
        // marker to show scanning is not a blanket block.
        auto marker=i;
        marker.root.identity.request_id=*requestId;
        marker.root.identity.wallet_scope_hash=sha256Hex(request.wallet_storage_path);
        marker.root.identity.nonce="2";
        ForeignPrivateFreshQuote exact{{marker.root.identity,10,90,200,"100","150",true,true,true,true},envelope,true,true,true,true,false,true,false};
        assert(recordAttempt(dir,marker,*digest(marker),marker,exact,true,true));
        assert(!state.recoverUnsignedForeignPreview(*requestId,request.wallet_storage_path,request.program_zone_id));
        // This is a disposable fixture. Remove the marker to simulate a
        // separate history where only a read-only failure existed.
        std::filesystem::remove(markerDir/(*attemptName(marker)));
        marker.root.identity.request_id=*requestId+1;
        marker.root.identity.nonce="3";exact.quote.identity=marker.root.identity;
        assert(recordAttempt(dir,marker,*digest(marker),marker,exact,true,true));
        token_review::ReceiveLinkIntent linkMarker;
        linkMarker.root=marker.root;linkMarker.root.identity.request_id=*requestId+2;
        linkMarker.root.identity.nonce="4";linkMarker.root.gas_limit=kPrivateVerifyGas+100;
        linkMarker.holder=request.token_private_recipient;linkMarker.definition=request.token_definition;
        linkMarker.holder_default_state_hash=value('7');linkMarker.definition_state_hash=value('8');linkMarker.verified_head=value('9');
        linkMarker.trust=i.trust;linkMarker.accepts_linkage=true;
        const auto initPlan=buildTokenInitializationPlan(linkMarker.holder,linkMarker.definition,linkMarker.root.identity.program);
        assert(initPlan);linkMarker.root.identity.instruction_hex=loaderBytesHex(initPlan->message);
        ReceiveLinkFreshQuote linkQuote{{linkMarker.root.identity,10,90,200,"100","150",true,true,true,true},
            true,true,true,true,true,true};
        assert(recordAttempt(dir,linkMarker,*digest(linkMarker),linkMarker,linkQuote,true,true));
        const auto holderName=receiveLinkHolderAttemptName(linkMarker);
        assert(holderName&&std::filesystem::exists(markerDir/(*holderName)));
        assert(noTokenAttemptForRequest(dir,*requestId));
        assert(!noTokenAttemptForRequest(dir,linkMarker.root.identity.request_id));
        auto wrongName=markerDir/(value('9')+".json");
        std::filesystem::rename(markerDir/(*holderName),wrongName);
        assert(!noTokenAttemptForRequest(dir,*requestId));
        std::filesystem::rename(wrongName,markerDir/(*holderName));
        TransactionState restart;restart.initialize(dir);
        assert(restart.recoverUnsignedForeignPreview(*requestId,request.wallet_storage_path,request.program_zone_id));
        assert(restart.find(*requestId)->status==TransactionRequestStatus::Pending);
        assert(!restart.find(*requestId)->private_token_preview&&!restart.find(*requestId)->initial_fee_check_unverified);
        assert(restart.beginOwnedPrivatePreview(*requestId));
        // A quote has the exact stock six-key shape but unusable fee details;
        // the durable phase and marker absence prove no dispatch.
        auto dry=failure;dry["success"]=true;dry["is_dry_run"]=true;dry["error"]="";
        dry["dry_run"]=nlohmann::json::object();dry["fee"]=nlohmann::json::object();
        assert(keylessPublicForeignPreviewFailure(*restart.find(*requestId),dry.dump()));
        for(const auto& key:{"is_dry_run","dry_run","fee","error","tx_hash"}){
            auto inconsistent=dry;inconsistent[key]="invalid";
            assert(!keylessPublicForeignPreviewFailure(*restart.find(*requestId),inconsistent.dump()));
        }
        assert(restart.markIndeterminate(*requestId,dry.dump(),true));
        assert(std::string(restart.unsignedForeignPreviewRecoveryBlocker(*requestId,request.wallet_storage_path,request.program_zone_id))=="preview_recovery_pending");
        assert(restart.recoverUnsignedForeignPreview(*requestId,request.wallet_storage_path,request.program_zone_id));
        assert(restart.beginOwnedPrivatePreview(*requestId));
        auto unexpected=failure;unexpected["tx_hash"]=value('a');
        assert(!keylessPublicForeignPreviewFailure(*restart.find(*requestId),unexpected.dump()));
        assert(restart.markIndeterminate(*requestId,unexpected.dump(),true));
        assert(!restart.recoverUnsignedForeignPreview(*requestId,request.wallet_storage_path,request.program_zone_id));
        std::filesystem::remove_all(dir);
    }

    const auto serialized=transactionStoreToJsonString(store);
    auto restored=transactionStoreFromJsonString(serialized); assert(restored);
    auto duplicate=serialized; duplicate.insert(1,"\"version\":10,");
    assert(!transactionStoreFromJsonString(duplicate));
    assert(restored->find(*req)->token_receive_request==q.token_receive_request);
    auto doc=nlohmann::json::parse(serialized);
    doc["requests"][0]["tokenReceiveRequest"]="YWJk";
    assert(!transactionStoreFromJsonString(doc.dump()));
    doc=nlohmann::json::parse(serialized); doc["version"]=9;
    assert(!transactionStoreFromJsonString(doc.dump()));
    i.root.identity.wallet_scope_hash=sha256Hex(q.wallet_storage_path);
    i.request_hash=q.token_receive_request_sha256;
    auto approval=digest(i); assert(approval);
    assert(!restored->beginForeignPrivateExecution(*req,i,*approval));
    assert(restored->beginOwnedPrivatePreview(*req));
    auto interrupted=transactionStoreFromJsonString(transactionStoreToJsonString(*restored));
    assert(interrupted&&interrupted->markIndeterminate(*req,kRecoveredAfterRestart));
    assert(!interrupted->recoverUnsignedForeignPreview(*req));
    assert(!interrupted->completeOwnedPrivatePreview(*req)&&!interrupted->beginForeignPrivateExecution(*req,i,*approval));
    assert(restored->completeOwnedPrivatePreview(*req));
    assert(restored->beginOwnedPrivatePreview(*req));
    assert(restored->beginForeignPrivateExecution(*req,i,*approval));
    auto restarted=transactionStoreFromJsonString(transactionStoreToJsonString(*restored));
    assert(restarted&&restarted->markIndeterminate(*req,kRecoveredAfterRestart));
    assert(!restarted->recoverUnsignedForeignPreview(*req));
    assert(!restarted->beginForeignPrivateExecution(*req,i,*approval));
    assert(!restarted->beginProgramExecution(*req,i.root,*approval));
    {
        char temp[]="/tmp/field-private-foreign-preflight-XXXXXX";assert(::mkdtemp(temp));
        const auto dir=std::filesystem::canonical(temp);
        auto row=q;row.wallet_storage_path=(dir/"wallet.json").string();
        row.account_kind=AccountKind::Private;row.token_route=kForeignPrivateSource;
        TransactionState scoped;scoped.initialize(dir);
        const auto rid=scoped.createProgramCallReview(row).id;assert(rid);
        auto certified=[&](){return scoped.certifiedUnsignedPrivateForeign(*rid,row.wallet_storage_path,row.program_zone_id);};
        assert(certified());
        assert(!scoped.certifiedUnsignedReceiveLink(*rid,row.wallet_storage_path,row.program_zone_id));
        assert(!scoped.certifiedUnsignedPrivateForeign(*rid,row.wallet_storage_path,"wrong"));
        assert(scoped.beginOwnedPrivatePreview(*rid));assert(!certified());
        assert(scoped.completeOwnedPrivatePreview(*rid));assert(certified());
        // Regression: exact private fee-only RPC refusal must restore the same
        // unsigned draft on restart, never create or authorize another send.
        const auto rpcFailure=nlohmann::json{{"success",false},{"tx_hash",""},{"is_dry_run",false},
            {"dry_run",nullptr},{"fee",nullptr},{"error","async token result: 8"}};
        assert(scoped.beginOwnedPrivatePreview(*rid));
        assert(scoped.markIndeterminate(*rid,rpcFailure.dump(),true));
        TransactionState resumed;resumed.initialize(dir);
        assert(!resumed.recoverUnsignedForeignPreview(*rid,"/wrong",row.program_zone_id));
        assert(!resumed.recoverUnsignedForeignPreview(*rid,row.wallet_storage_path,"wrong"));
        assert(resumed.recoverUnsignedForeignPreview(*rid,row.wallet_storage_path,row.program_zone_id));
        assert(resumed.certifiedUnsignedPrivateForeign(*rid,row.wallet_storage_path,row.program_zone_id));
        assert(resumed.find(*rid)->result.empty());
        const auto saved=*resumed.find(*rid);
        assert(privateForeignPreviewRpcFailure(saved,rpcFailure.dump()));
        for (const auto& k: {"success","tx_hash","is_dry_run","dry_run","fee","error"}) {
            auto bad=rpcFailure;bad[k]="invalid";
            assert(!privateForeignPreviewRpcFailure(saved,bad.dump()));
        }
        auto bad=rpcFailure;bad["extra"]=true;
        assert(!privateForeignPreviewRpcFailure(saved,bad.dump()));
        bad=rpcFailure;bad["error"]="async token result: 99";
        assert(!privateForeignPreviewRpcFailure(saved,bad.dump()));
        auto wrongRoute=saved;wrongRoute.token_route=kForeignPublicSource;
        assert(!privateForeignPreviewRpcFailure(wrongRoute,rpcFailure.dump()));
        assert(!privateForeignPreviewRpcFailure(saved,kRecoveredAfterRestart));
        // An exact RPC result cannot unlock a request with a durable attempt.
        auto exact=p;exact.root.identity.request_id=*rid;exact.root.identity.wallet_scope_hash=sha256Hex(row.wallet_storage_path);
        ForeignPrivateFreshQuote evidence{{exact.root.identity,exact.root.height,90,exact.root.wire_bytes,exact.root.reserve_at_head,"150",true,true,true,true},
            envelope,true,true,true,true,true,true,false};
        assert(recordAttempt(dir,exact,*digest(exact),exact,evidence,true,true));
        assert(!resumed.certifiedUnsignedPrivateForeign(*rid,row.wallet_storage_path,row.program_zone_id));
        assert(resumed.beginOwnedPrivatePreview(*rid));
        assert(resumed.markIndeterminate(*rid,rpcFailure.dump(),true));
        assert(!resumed.recoverUnsignedForeignPreview(*rid,row.wallet_storage_path,row.program_zone_id));
        assert(!resumed.createProgramCallReview(row).id); // unresolved duplicate is blocked
        // Independent disposable store: hash-bearing preview never reopens.
        char hashTemp[]="/tmp/field-private-foreign-hash-XXXXXX";assert(::mkdtemp(hashTemp));
        const auto hashDir=std::filesystem::canonical(hashTemp);
        auto hashRow=row;hashRow.wallet_storage_path=(hashDir/"wallet.json").string();
        TransactionState hashState;hashState.initialize(hashDir);
        const auto other=hashState.createProgramCallReview(hashRow).id;assert(other);
        assert(hashState.beginOwnedPrivatePreview(*other));
        auto unexpected=rpcFailure;unexpected["tx_hash"]=value('d');
        assert(hashState.markIndeterminate(*other,unexpected.dump(),true));
        assert(!hashState.recoverUnsignedForeignPreview(*other,hashRow.wallet_storage_path,hashRow.program_zone_id));
        std::filesystem::remove_all(hashDir);
        std::filesystem::remove_all(dir); // disposable synthetic fixture only
    }
    p.native_claim_count=5; p.native_claim_amount="1"; assert(!digest(p));
    // Wallet-only reviewed private holder initialization paid by another
    // public account. Native cap; no token transfer/mint.
    token_review::ReceiveLinkIntent link;
    link.root=i.root; link.holder=q.token_private_recipient; link.definition=q.token_definition;
    link.holder_default_state_hash=value('7');link.definition_state_hash=value('8');link.verified_head=value('9');
    link.trust=i.trust;link.accepts_linkage=true;
    link.root.gas_limit=kPrivateVerifyGas+100;
    auto init=buildTokenInitializationPlan(link.holder,link.definition,link.root.identity.program);
    assert(init); link.root.identity.instruction_hex=loaderBytesHex(init->message);
    auto ld=digest(link);assert(ld&&isProgramCallId(*ld)&&!receiveLinkExecutionDigest(*ld));
    assert(receiveLinkExecutionDigest(std::string(kTokenLinkPrefix)+*ld)==ld);
    auto lc=canonicalTerms(link);assert(lc&&parseReceiveLinkTerms(*lc));
    assert(attemptName(link)==attemptNameForIdentity(link.root.identity));
    auto invalid=link;invalid.accepts_linkage=false;assert(!digest(invalid));
    invalid=link;invalid.root.identity.signer=link.holder;assert(!digest(invalid));
    invalid=link;invalid.root.identity.caller_key=key;assert(!digest(invalid));
    ReceiveLinkFreshQuote lq{{link.root.identity,10,90,200,"100","150",true,true,true,true},
        true,true,true,true,true,true};
    assert(!refusal(link,*ld,link,lq,false,true,true));
    auto later=link;later.root.height++;later.verified_head=value('6');auto le=lq;le.quote.height=later.root.height;
    assert(refusal(link,*ld,later,le,false,true,true));
    le.reviewed_ancestor_verified=true;le.reviewed_head=link.verified_head;le.reviewed_height=link.root.height;
    assert(!refusal(link,*ld,later,le,false,true,true));
    le.reviewed_head=value('e');assert(refusal(link,*ld,later,le,false,true,true));
    lq.fresh_default_holder_verified=false;assert(refusal(link,*ld,link,lq,false,true,true));
    TransactionRequestStore links;
    auto l=q;l.token_route=kReceiveLinkRoute;l.token_receive_request.clear();l.token_receive_request_sha256.clear();
    l.program_instruction_hex=link.root.identity.instruction_hex;
    auto lid=links.createProgramCallReview(l);assert(lid&&*lid==1);
    assert(retryReceiveLinkPreflight(false,true,"token_quote_head_changed",0,true));
    assert(retryReceiveLinkPreflight(false,true,"token_quote_private_sync_needed",1,true));
    assert(!retryReceiveLinkPreflight(true,true,"token_quote_head_changed",0,true));
    assert(!retryReceiveLinkPreflight(false,false,"token_quote_head_changed",0,true));
    assert(!retryReceiveLinkPreflight(false,true,"token_fee_review_changed",0,true));
    assert(!retryReceiveLinkPreflight(false,true,"token_quote_head_changed",2,true));
    assert(!retryReceiveLinkPreflight(false,true,"token_quote_head_changed",0,false));
    {
        char temp[]="/tmp/field-receive-link-preflight-XXXXXX";assert(::mkdtemp(temp));
        const auto dir=std::filesystem::canonical(temp);
        auto row=l;row.wallet_storage_path=(dir/"wallet.json").string();
        TransactionState state;state.initialize(dir);
        const auto rid=state.createProgramCallReview(row).id;assert(rid);
        auto certified=[&](){return state.certifiedUnsignedReceiveLink(*rid,row.wallet_storage_path,row.program_zone_id);};
        assert(certified());
        assert(!state.certifiedUnsignedReceiveLink(*rid,row.wallet_storage_path,"wrong"));
        assert(state.beginOwnedPrivatePreview(*rid));assert(!certified());
        assert(state.completeOwnedPrivatePreview(*rid));assert(certified());
        auto exact=link;exact.root.identity.request_id=*rid;exact.root.identity.wallet_scope_hash=sha256Hex(row.wallet_storage_path);
        auto evidence=ReceiveLinkFreshQuote{{exact.root.identity,10,90,200,"100","150",true,true,true,true},
            true,true,true,true,true,true};
        assert(recordAttempt(dir,exact,*digest(exact),exact,evidence,true,true));
        assert(!certified());
        std::filesystem::remove_all(dir); // disposable synthetic fixture only
    }
    auto lr=transactionStoreFromJsonString(transactionStoreToJsonString(links));assert(lr);
    assert(!lr->beginReceiveLinkExecution(*lid,link,*ld));
    assert(lr->beginOwnedPrivatePreview(*lid));
    auto interrupted_link=transactionStoreFromJsonString(transactionStoreToJsonString(*lr));
    assert(interrupted_link&&interrupted_link->markIndeterminate(*lid,kRecoveredAfterRestart));
    assert(!interrupted_link->completeOwnedPrivatePreview(*lid)&&!interrupted_link->beginReceiveLinkExecution(*lid,link,*ld));
    assert(lr->completeOwnedPrivatePreview(*lid));
    assert(lr->beginOwnedPrivatePreview(*lid));
    assert(lr->beginReceiveLinkExecution(*lid,link,*ld));
    const auto tx=value('a');
    assert(lr->markSucceeded(*lid,nlohmann::json{{"tx_hash",tx}}.dump()));
    const nlohmann::json receipt={{"ok",true},{"format",kReceiptFormat},{"status","found"},
        {"hash",tx},{"zone",id.zone},{"endpoint","https://testnet.lez.logos.co"},{"success",true},
        {"block","11"},{"gas_exec",std::to_string(kPrivateVerifyGas)},{"gas_stor","200"},{"fee_base","100"},
        {"tip","0"},{"refund","10"},{"charged","100"}};
    ReceiveLinkCapture capture{tx,value('b'),value('c'),"123",11,true,true,envelope,true};
    auto unknown=capture;unknown.verified_exact_private_poststate=false;
    assert(!lr->recordReceiveLinkCapture(*lid,tx,receipt,unknown));
    unknown=capture;unknown.canonical_link.clear();assert(!lr->recordReceiveLinkCapture(*lid,tx,receipt,unknown));
    unknown=capture;unknown.verified_encoded_link_matches_capture=false;assert(!lr->recordReceiveLinkCapture(*lid,tx,receipt,unknown));
    auto reverted=receipt;reverted["success"]=false;assert(!lr->recordReceiveLinkCapture(*lid,tx,reverted,capture));
    auto revertedStore=*lr;
    assert(!revertedStore.recordSequencerReceipt(*lid,tx,receipt));
    auto excess=reverted;excess["charged"]="151";excess["fee_base"]="151";
    assert(!revertedStore.recordSequencerReceipt(*lid,tx,excess));
    assert(revertedStore.recordSequencerReceipt(*lid,tx,reverted));
    auto restoredRevert=transactionStoreFromJsonString(transactionStoreToJsonString(revertedStore));
    assert(restoredRevert&&!restoredRevert->find(*lid)->token_link_metadata);
    assert(recordedSequencerReceipt(*restoredRevert->find(*lid),id.zone)==reverted);
    assert(!restoredRevert->recordReceiveLinkCapture(*lid,tx,receipt,capture));
    assert(lr->recordReceiveLinkCapture(*lid,tx,receipt,capture));
    auto done=transactionStoreFromJsonString(transactionStoreToJsonString(*lr));assert(done&&done->find(*lid)->token_link_metadata);
    auto stale=nlohmann::json::parse(transactionStoreToJsonString(*done));stale["requests"][0]["tokenLinkMetadata"]["payer"]=value('f');
    assert(!transactionStoreFromJsonString(stale.dump()));
    stale=nlohmann::json::parse(transactionStoreToJsonString(*done));stale["requests"][0]["tokenLinkMetadata"]["tokenReceiveLink"]=envelope.substr(0,2017)+"E";
    assert(!transactionStoreFromJsonString(stale.dump()));
    stale=nlohmann::json::parse(transactionStoreToJsonString(*done));stale["requests"][0]["tokenLinkMetadata"].erase("tokenReceiveLink");
    assert(!transactionStoreFromJsonString(stale.dump()));
    assert(!done->beginReceiveLinkExecution(*lid,link,*ld));
    const auto senderHash=value('d');
    auto senderReceipt=receipt;
    senderReceipt["hash"]=senderHash;senderReceipt["gas_exec"]="90";
    nlohmann::json senderEvidence{{"route",i.route},{"deliveryMode","clear"},{"transactionKind","privacy_preserving"},
        {"sourceRootVerified",true},{"imageBound",false},{"deliveryEvidence","public_root_recovery"},
        {"recipientCreditVerified",false},{"feeModel","public_maximum"},{"reserve","110"},{"gasLimit","100"},{"maxFee","150"}};
    assert(restored->markSucceeded(*req,nlohmann::json{{"tx_hash",senderHash}}.dump()));
    assert(!restored->recordForeignPrivateSenderReceipt(*req,senderHash,senderReceipt,nlohmann::json::object()));
    auto dishonest=senderEvidence;dishonest["recipientCreditVerified"]=true;
    assert(!restored->recordForeignPrivateSenderReceipt(*req,senderHash,senderReceipt,dishonest));
    auto incorrect=senderEvidence;incorrect["deliveryEvidence"]="public_root_only";
    assert(!restored->recordForeignPrivateSenderReceipt(*req,senderHash,senderReceipt,incorrect));
    auto tooMuch=senderReceipt;tooMuch["fee_base"]="160";tooMuch["charged"]="160";
    assert(!restored->recordForeignPrivateSenderReceipt(*req,senderHash,tooMuch,senderEvidence));
    assert(restored->recordForeignPrivateSenderReceipt(*req,senderHash,senderReceipt,senderEvidence));
    auto senderDone=transactionStoreFromJsonString(transactionStoreToJsonString(*restored));assert(senderDone);
    auto mutated=nlohmann::json::parse(transactionStoreToJsonString(*senderDone));
    auto saved=nlohmann::json::parse(mutated["requests"][0]["result"].get<std::string>());
    saved["field_foreign_sender_v1"]["recipientCreditVerified"]=true;
    mutated["requests"][0]["result"]=saved.dump();
    assert(!transactionStoreFromJsonString(mutated.dump()));
}

// SPDX-License-Identifier: MIT OR Apache-2.0
// Offline integration test of the actual internal Session. Mock FFI below
// performs no wallet/network/proof operation. Run beside the exact compiled
// field-unsigned-quote helper; argument is the pinned public catalog input JSON.
#include "../src/official_lez_session.h"
#include <cassert>
#include <map>
#include <iostream>
#ifdef NDEBUG
#error "Compile without NDEBUG"
#endif
using namespace field;
using namespace field::official_lez;
using namespace marshalling;
namespace {
const std::string sender(64,'a'),receiver(64,'b'),definition(64,'c');
const std::string program(kTokenDeployment.program),loader(kTokenDeployment.loader);
const std::string registry(kLezProgramRegistryTestnet.program);
const auto success=FfiOperationError_Success;
using Bytes=std::vector<uint8_t>;
std::map<std::string,std::vector<std::pair<std::string,Bytes>>> accounts;
struct MockSession {};
MockSession mock;
bool dry=false,wrong_inventory=false,stale_sync=false,mutate_after_quote=false,head_after_quote=false,consumed=false;
bool bad_result=false,bad_submission=false,bad_hash=false, mutable_program=false;
bool private_source=false,private_dest=true,initialize=false;uint64_t claim_count=4,claim_amount=15238140;
uint8_t source_nonce=1;
unsigned previews=0,submits=0;
FieldOptions params{};
FfiFeeState state{10,2,3,2,3,3,4,10000000,1000000};
std::string hash(64,'d');
Bytes decode(const std::string& hex) {
    Bytes v;assert(hexToBytes(hex,v,int(hex.size()/2)));return v;
}
FfiBytes32 id(const std::string& s){FfiBytes32 x{};assert(hexToBytes32(s,&x));return x;}
void wide(uint8_t* p,uint64_t n){std::fill_n(p,16,0);for(unsigned i=0;i<8;i++)p[i]=uint8_t(n>>(8*i));}
Bytes holding(unsigned n){auto b=decode("01"+definition);b.resize(49);wide(b.data()+33,n);return b;}
Bytes def(){Bytes b{0,1,0,0,0,'A'};b.resize(22);wide(b.data()+6,1000);b.push_back(0);return b;}
FieldSessionStatus account(const std::string& who,FieldAccountSnapshot* out) {
    auto it=accounts.find(who);
    if(it==accounts.end())return FIELD_SESSION_ACCOUNT_NOT_FOUND;
    auto* a=new FieldActorState[it->second.size()]{};
    for(size_t i=0;i<it->second.size();i++){
        const auto& actor=it->second[i];auto program=id(actor.first);
        std::memcpy(a[i].program,program.data,32);a[i].data=const_cast<uint8_t*>(actor.second.data());a[i].len=actor.second.size();
    }
    *out={a,it->second.size(),{}};
    if(who==sender)out->nonce[0]=source_nonce;
    return FIELD_SESSION_SUCCESS;
}
FieldFeeState feeState(){return {state.height,state.base_fee_exec,state.base_fee_stor,state.next_base_fee_exec_floor,
    state.next_base_fee_exec_ceiling,state.next_base_fee_stor_floor,state.next_base_fee_stor_ceiling,state.max_gas_exec,state.max_gas_stor};}
}
extern "C" {
FieldSessionStatus field_session_open(const char*,const char*,const char*,FieldSession** out){*out=reinterpret_cast<FieldSession*>(&mock);return FIELD_SESSION_SUCCESS;}
void field_session_destroy(FieldSession* h){assert(h==reinterpret_cast<FieldSession*>(&mock));}
FieldSessionStatus field_session_open_state(const FieldSession*,bool* is_open,bool* usable){*is_open=*usable=true;return FIELD_SESSION_SUCCESS;}
FieldSessionStatus field_session_sequencer(const FieldSession*,char** out){*out=strdup("https://testnet.lez.logos.co");return FIELD_SESSION_SUCCESS;}
void field_session_free_string(char* p){free(p);}
FieldSessionStatus field_session_accounts(const FieldSession*,FieldAccountList* out){
    static FieldAccountEntry entries[2];
    std::memcpy(entries[0].id,id(sender).data,32);entries[0].is_public=!private_source;
    std::memcpy(entries[1].id,id(receiver).data,32);entries[1].is_public=wrong_inventory||!private_dest;
    *out={entries,2};return FIELD_SESSION_SUCCESS;
}
void field_session_free_accounts(FieldAccountList*){}
FieldSessionStatus field_session_initial_key(const FieldSession*,const uint8_t(*a)[32],uint8_t(*out)[33]){
    assert(bytesToHex(*a,32)==sender);std::fill_n(*out,33,0);return FIELD_SESSION_SUCCESS;
}
FieldSessionStatus field_session_account(const FieldSession*,const uint8_t(*a)[32],bool pub,FieldAccountSnapshot* out){
    const auto who=bytesToHex(*a,32);
    if(pub)assert((!private_dest||who!=receiver)&&(!private_source||who!=sender));
    else assert((private_dest&&who==receiver)||(private_source&&who==sender));
    return account(who,out);
}
void field_session_free_account(FieldAccountSnapshot* a){delete[] a->actors;*a={};}
FieldSessionStatus field_session_balance(const FieldSession*,const uint8_t(*a)[32],bool pub,uint8_t(*out)[16]){
    assert(pub!=private_source&&bytesToHex(*a,32)==sender);wide(*out,private_source?186279820:6000000);return FIELD_SESSION_SUCCESS;
}
FieldSessionStatus field_session_fee_state(const FieldSession*,FieldFeeState* out){*out=feeState();return FIELD_SESSION_SUCCESS;}
FieldSessionStatus field_session_height(const FieldSession*,bool synced,uint64_t* out){*out=state.height-(synced&&stale_sync);return FIELD_SESSION_SUCCESS;}
FieldSessionStatus field_session_generic_private(const FieldSession*,const FieldMention* m,
    size_t n,size_t root,const uint8_t* message,size_t len,const FieldDisclosedProgram* cat,const FieldOptions* opts,FieldSendResult* r){
    params=*opts;dry=opts->dry_run;assert(!opts->allow_revert);
    assert(n==(private_source?2:3)&&root==0&&len==(initialize?33:49)&&message[0]==(initialize?1:2));
    assert(bytesToHex(message+1,32)==(initialize?definition:receiver));
    if(!initialize)assert(message[33]==1);
    assert(bytesToHex(m[0].account,32)==sender&&m[0].kind==(private_source?2u:0u)&&m[0].authorizes);
    assert(bytesToHex(m[1].account,32)==(initialize?definition:receiver)&&m[1].kind==(private_dest?2u:1u)&&!m[1].authorizes);
    if(!private_source)assert(bytesToHex(m[2].account,32)==sender&&!m[2].authorizes&&bytesToHex(m[2].program,32)==std::string(64,'0'));
    assert(bytesToHex(m[0].program,32)==program&&bytesToHex(m[1].program,32)==program);
    assert(bytesToHex(cat->account,32)==program&&bytesToHex(cat->image,32)==kTokenDeployment.image);
    assert(programArtifactSha256(std::span(cat->bytes,cat->len))==
           "8daaac667a75fb92b0914d61d417a5fd93448d97e2918fd785e13d4acac2313b");
    assert(params.has_payer&&params.payer_is_public!=private_source&&bytesToHex(params.payer,32)==sender&&params.tip==0);
    if(params.has_max_fee)assert(params.has_gas_limit&&params.gas_limit==17484);
    if(private_source){
        assert(!params.has_max_fee&&!params.has_gas_limit);
        *r={};r->success=true;r->is_dry_run=dry;r->fee.kind=2;
        std::memcpy(r->fee.payer,id(sender).data,32);wide(r->fee.reserve,8597979);
        if(dry){
            ++previews;assert(!consumed);r->dry_run.state=feeState();r->dry_run.cycles=13996;r->dry_run.wire_bytes=237623;
            wide(r->dry_run.fee_at_head,5291064);wide(r->dry_run.headroom_reserve,8597979);
            r->dry_run.claims=claim_count;wide(r->dry_run.swept,claim_amount);
            if(head_after_quote)++state.height;
        }else{
            ++submits;assert(consumed);r->has_hash=true;std::memcpy(r->hash,id(hash).data,32);
            r->secret_count=1+private_dest;
        }
        return FIELD_SESSION_SUCCESS;
    }
    *r={};r->success=true;r->is_dry_run=dry;r->fee.kind=1;
    std::memcpy(r->fee.payer,id(sender).data,32);r->fee.gas_limit=427248;
    if(params.has_max_fee)std::memcpy(r->fee.max_fee,params.max_fee,16);
    else wide(r->fee.max_fee,2000000);
    if(dry){
        previews++;assert(!consumed);
        r->dry_run.state=feeState();r->dry_run.cycles=14000;r->dry_run.wire_bytes=235823;
        wide(r->dry_run.fee_at_head,1554997);wide(r->dry_run.reserve_at_head,1561965);
        if(mutate_after_quote)accounts[receiver][0].second=holding(1);
        if(head_after_quote)++state.height;
        if(bad_result){r->has_hash=true;std::memcpy(r->hash,id(hash).data,32);r->secret_count=1;}
    }else{
        assert(consumed&&params.has_max_fee);
        ++submits;r->has_hash=true;std::memcpy(r->hash,id(hash).data,32);
        r->secret_count=bad_submission?2:1;
        if(bad_hash)std::fill_n(r->hash,32,0);
    }
    return FIELD_SESSION_SUCCESS;
}
}

int main(int argc,char**argv){
    assert(argc==2);
    std::ifstream f(argv[1]);nlohmann::json input;f>>input;
    auto elf=decode(input.at("user_elf").get<std::string>());
    assert(programArtifactSha256(elf)==kTokenDeployment.user_elf_sha256);
    // Synthetic registry record, adapted from the repo's schema-1
    // minimal fixture, not a live registration claim.
    const std::string entry=
        "010000d7938095a321baf0b3acfd5837434c0694e32afeb3a948f1725fe3215997d6c922222222222222222222222222222222222222222222222222222222222222222222222222222222222222222222222222222222222222222222222222222222010000003001000000310000000000000000000000002400000001010101010101010101010101010101010101010101010101010101010101010101010111e6c3044095d33bf6d3ad47b215664e9a8a64b4b02a6a6af5ead405cd8c25a4300f0000000000000000000000010000002e01240000000202020202020202020202020202020202020202020202020202020202020202020202020202020202020202020202020202020202020202020202020202020202020202d20400000001017ae0a27f000000000000000000000000000000000000000000000000000000010900000072302e312e39372e3005000000332e302e3506000000312e39372e30340000006578616d706c65732f70726f6772616d5f6465706c6f796d656e742f6d6574686f64732f67756573742f436172676f2e746f6d6c0100000078000000009433401bed159cb0b273156b0d0effdd8b33853a26c87c02439b4363ebfd498600000000f55beffbaebed497c90ad487eab990d9d975987f37e215ec42418aa0965361700100000000000000010000000000000001000000";
    auto decoded=decodeRegistryEntryV1(decode(entry));
    assert(decoded.entry&&decoded.entry->program==program&&decoded.entry->image_id==kTokenDeployment.image&&decoded.entry->idl.sha256==token_review::kIdlSha256&&decoded.entry->idl.size==sizeof(token_review::kReferenceIdl)-1);
    accounts[registry]={{loader,decode("00"+std::string(kLezProgramRegistryTestnet.image)+std::string(64,'9')+"00")}};
    accounts[program]={{loader,decode("00"+std::string(kTokenDeployment.image)+std::string(kTokenSegments.front())+"01")},{registry,decode(entry)}};
    size_t pos=0;
    for(size_t i=0;i<kTokenSegments.size();++i){
        const size_t n=std::min(size_t(98304),elf.size()-pos);
        Bytes data{1};for(unsigned b=0;b<4;b++)data.push_back(uint8_t(n>>(8*b)));
        data.insert(data.end(),elf.begin()+pos,elf.begin()+pos+n);pos+=n;
        data.push_back(i+1<kTokenSegments.size()?1:0);
        if(i+1<kTokenSegments.size()){
            const auto next=decode(std::string(kTokenSegments[i+1]));data.insert(data.end(),next.begin(),next.end());
        }
        accounts[std::string(kTokenSegments[i])]={{loader,std::move(data)}};
    }
    assert(pos==elf.size());
    accounts[sender]={{program,holding(1000)}};
    accounts[receiver]={{program,holding(0)}};
    accounts[definition]={{program,def()}};
    auto path=std::filesystem::canonical(std::filesystem::temp_directory_path())/
        ("field-token-session-mock-"+std::to_string(getpid()));
    assert(std::filesystem::create_directory(path));assert(chmod(path.c_str(),0700)==0);
    const auto config=path/"mock-config.json",storage=path/"mock-storage.json";
    std::ofstream(config)<<nlohmann::json{{"zone_id",kTokenDeployment.zone}}.dump();
    std::ofstream(storage)<<"{}";
    assert(chmod(config.c_str(),0600)==0&&chmod(storage.c_str(),0600)==0);
    {
        Session s;assert(s.open(config,storage,"")==success);
        token_review::OwnedPrivateRequest request{1,1,sha256Hex(storage.string()),std::string(kTokenDeployment.zone),
            sender,receiver,definition,"01"+std::string(30,'0'),"module|5:app_a|0:"};
        auto current=[](){return true;};
        unsigned barriers=0;
        auto preview=[&](){barriers++;return true;};
        stale_sync=true;auto stale=s.quoteOwnedPrivateToken(request,10,current,preview);
        assert(!stale.review&&!stale.operation.attempted&&stale.refusal=="token_quote_private_sync_needed");stale_sync=false;
        wrong_inventory=true;auto wrong=s.quoteOwnedPrivateToken(request,10,current,preview);
        assert(!wrong.review&&!wrong.operation.attempted&&wrong.refusal=="token_quote_account_unverified");wrong_inventory=false;
        assert(previews==0&&barriers==0&&submits==0);
        mutate_after_quote=true;auto changed_holding=s.quoteOwnedPrivateToken(request,10,current,preview);
        assert(!changed_holding.review&&changed_holding.refusal=="token_quote_holding_changed");
        mutate_after_quote=false;accounts[receiver][0].second=holding(0);
        assert(previews==1&&submits==0);
        head_after_quote=true;auto changed_head=s.quoteOwnedPrivateToken(request,10,current,preview);head_after_quote=false;
        assert(!changed_head.review&&changed_head.operation.attempted&&changed_head.refusal=="token_quote_head_changed");
        assert(classifyPreviewOutcome(changed_head.operation.session_usable,changed_head.operation.payload).outcome==RefreshOutcome::Proceed);
        assert(previews==2&&submits==0);
        bad_result=true;auto unknown=s.quoteOwnedPrivateToken(request,10,current,preview);bad_result=false;
        assert(!unknown.review&&unknown.operation.attempted&&nlohmann::json::parse(unknown.operation.payload)["tx_hash"]==hash);
        // A production caller must quarantine that request. A new synthetic
        // request tests the separate valid path; the mock does not dispatch.
        request.request_id++;
        auto q=s.quoteOwnedPrivateToken(request,10,current,preview);
        assert(q.review&&q.review->root.approved_maximum=="1718162"&&submits==0);
        assert(q.review->root.identity.caller_key=="module|5:app_a|0:");
        auto approved=token_review::digest(*q.review);assert(approved);
        auto approve=[&](){assert(!consumed);consumed=true;return true;};
        auto no=s.submitReviewedOwnedPrivateToken(*q.review,std::string(64,'0'),current,preview,approve);
        assert(!no.submission.attempted&&!consumed);
        // A changed recipient holding cannot dispatch.
        accounts[receiver][0].second=holding(1);
        no=s.submitReviewedOwnedPrivateToken(*q.review,*approved,current,preview,approve);
        assert(!no.submission.attempted&&!consumed);
        accounts[receiver][0].second=holding(0);
        auto sent=s.submitReviewedOwnedPrivateToken(*q.review,*approved,current,preview,approve);
        assert(sent.recheck.review&&sent.submission.attempted&&sent.submission.error==success&&submits==1&&consumed);
        assert(token_review::recoveredHash(path,*q.review)==hash);
        auto duplicate=s.submitReviewedOwnedPrivateToken(*q.review,*approved,current,preview,approve);
        assert(!duplicate.submission.attempted&&submits==1);
        // New synthetic source nonce (not a retry) permits a separate
        // simulated execution. A malformed result can never erase the
        // durable attempt, even if its hash is absent/invalid.
        for(bool invalid_hash:{false,true}){
            ++source_nonce;++request.request_id;consumed=false;
            auto next=s.quoteOwnedPrivateToken(request,10,current,preview);
            assert(next.review);
            auto digest=token_review::digest(*next.review);assert(digest);
            bad_submission=!invalid_hash;bad_hash=invalid_hash;
            auto unknown=s.submitReviewedOwnedPrivateToken(*next.review,*digest,current,preview,approve);
            assert(unknown.submission.attempted&&unknown.submission.error==FfiOperationError_InternalError);
            assert(!token_review::tokenNonceAvailable(path,next.review->root.identity));
            if(invalid_hash)assert(!token_review::recoveredHash(path,*next.review));
            else assert(token_review::recoveredHash(path,*next.review)==hash);
            const auto attempts=submits;
            duplicate=s.submitReviewedOwnedPrivateToken(*next.review,*digest,current,preview,approve);
            assert(!duplicate.submission.attempted&&submits==attempts);
            bad_submission=false;bad_hash=false;
        }
        assert(submits==3);
        mutable_program=true;consumed=false;++source_nonce;++request.request_id;
        accounts[program]={{loader,decode("00"+std::string(kTokenDeployment.image)+std::string(kTokenSegments.front())+"00")}};
        auto mutable_quote=s.quoteOwnedPrivateToken(request,10,current,preview);
        assert(mutable_quote.review&&mutable_quote.review->trust.category==token_review::kMutableTestnet);
        const auto mutable_digest=token_review::digest(*mutable_quote.review);assert(mutable_digest);
        const auto no_ack=s.submitReviewedOwnedPrivateToken(*mutable_quote.review,*mutable_digest,current,preview,approve);
        assert(!no_ack.submission.attempted&&!consumed&&submits==3);
        accounts[program][0].second[1]^=1;
        auto changed=s.submitReviewedOwnedPrivateToken(*mutable_quote.review,*mutable_digest,current,preview,approve,true);
        assert(!changed.submission.attempted&&!consumed&&submits==3);
        accounts[program][0].second[1]^=1;
        auto accepted=s.submitReviewedOwnedPrivateToken(*mutable_quote.review,*mutable_digest,current,preview,approve,true);
        assert(accepted.submission.attempted&&accepted.submission.error==success&&submits==4&&consumed);
        assert(token_review::recoveredHash(path,*mutable_quote.review)==hash);
        private_source=true;source_nonce=0;
        for(bool destination_private:{false,true}){
            private_dest=destination_private;
            ++request.request_id;consumed=false;
            request.route=private_dest?token_review::kPrivateSourcePrivateRoute:token_review::kPrivateSourcePublicRoute;
            auto q=s.quoteOwnedPrivateToken(request,0,current,preview);
            assert(q.review&&q.review->root.reserve_only&&q.review->root.approved_maximum.empty());
            assert(q.review->root.reserve_at_head=="8597979"&&q.review->native_claim_count==4&&
                   q.review->native_claim_amount=="15238140");
            assert(!generic_approval::digest(q.review->root));
            const auto terms=token_review::canonicalTerms(*q.review);
            assert(terms&&(!(*terms)["root"].contains("maximum"))&&
                token_review::parseOwnedPrivateTerms(*terms));
            auto digest=token_review::digest(*q.review);assert(digest);
            auto changed=*q.review;changed.native_claim_amount="1";
            assert(token_review::digest(changed)!=digest);
            changed.accepts_reserve_and_claim_scope=false;assert(!token_review::canonicalTerms(changed));
            claim_count=3;auto stale=s.submitReviewedOwnedPrivateToken(*q.review,*digest,current,preview,approve,true);
            assert(!stale.submission.attempted&&!consumed);claim_count=4;
            auto sent=s.submitReviewedOwnedPrivateToken(*q.review,*digest,current,preview,approve,true);
            assert(sent.submission.attempted&&sent.submission.error==success&&consumed);
            assert(token_review::recoveredHash(path,*q.review)==hash);
            auto duplicate=s.submitReviewedOwnedPrivateToken(*q.review,*digest,current,preview,approve);
            assert(!duplicate.submission.attempted);
        }
        assert(submits==6);
        // Initialization is wallet-only; definition is the read-only actor.
        initialize=true;private_dest=false;++request.request_id;consumed=false;
        request.route=token_review::kPrivateInitializeRoute;
        request.recipient=definition;request.amount_le16.clear();
        auto denied=s.quoteOwnedPrivateToken(request,0,current,preview);
        assert(!denied.review&&!denied.operation.attempted); // app caller
        request.caller_key="wallet:token";
        denied=s.quoteOwnedPrivateToken(request,0,current,preview);
        assert(!denied.review&&!denied.operation.attempted); // already initialized
        accounts[sender].clear(); // verified absence, not an unverified RPC error
        auto init=s.quoteOwnedPrivateToken(request,0,current,preview);
        assert(init.review&&init.review->route==request.route&&init.review->root.reserve_only&&
            init.review->root.identity.instruction_hex=="01"+definition);
        auto terms=token_review::canonicalTerms(*init.review);
        assert(terms&&(*terms)["actors"][1]==definition&&(*terms)["authorizes"][1]==false&&
            token_review::parseOwnedPrivateTerms(*terms));
        auto digest=token_review::digest(*init.review);assert(digest);
        auto no_ack_init=s.submitReviewedOwnedPrivateToken(*init.review,*digest,current,preview,approve);
        assert(!no_ack_init.submission.attempted&&!consumed);
        accounts[sender]={{program,holding(0)}};
        auto stale_init=s.submitReviewedOwnedPrivateToken(*init.review,*digest,current,preview,approve,true);
        assert(!stale_init.submission.attempted&&!consumed); // another client already initialized
        accounts[sender].clear();
        // Confirmation after a block advances must not consume approval
        // before the caller brings the private cursor to the exact head.
        ++state.height;stale_sync=true;
        auto stale_cursor=s.submitReviewedOwnedPrivateToken(*init.review,*digest,current,preview,approve,true);
        assert(!stale_cursor.submission.attempted&&!stale_cursor.recheck.operation.attempted&&!consumed);
        assert(stale_cursor.recheck.refusal=="token_quote_private_sync_needed");
        stale_sync=false; // caller's bounded sync (mock)
        head_after_quote=true;
        auto moved_head=s.submitReviewedOwnedPrivateToken(*init.review,*digest,current,preview,approve,true);
        head_after_quote=false;
        // private mock path can deliberately advance during the preview.
        assert(!moved_head.submission.attempted&&!consumed&&moved_head.recheck.operation.attempted);
        assert(moved_head.recheck.refusal=="token_quote_head_changed");
        assert(classifyPreviewOutcome(moved_head.recheck.operation.session_usable,moved_head.recheck.operation.payload).outcome==RefreshOutcome::Proceed);
        claim_count=3;
        auto changed_fee=s.submitReviewedOwnedPrivateToken(*init.review,*digest,current,preview,approve,true);
        assert(!changed_fee.submission.attempted&&!consumed&&changed_fee.recheck.refusal=="token_fee_review_changed");
        claim_count=4;
        auto initialized=s.submitReviewedOwnedPrivateToken(*init.review,*digest,current,preview,approve,true);
        if(!(initialized.submission.attempted&&initialized.submission.error==success&&consumed&&submits==7)){
            std::cerr<<"init mock attempted="<<initialized.submission.attempted<<" error="<<int(initialized.submission.error)
                <<" consumed="<<consumed<<" submits="<<submits<<" refreshed="<<bool(initialized.recheck.review)
                <<" recheck_attempted="<<initialized.recheck.operation.attempted<<" code="
                <<nlohmann::json::parse(initialized.submission.payload,nullptr,false).value("error",std::string{})<<"\n";
            if(initialized.recheck.review){const auto why=token_review::refusal(*init.review,*digest,*initialized.recheck.review,initialized.recheck.fresh,false,true,true,true);
                std::cerr<<"refusal="<<(why?why:"none")<<"\n";}
        }
        assert(initialized.submission.attempted&&initialized.submission.error==success&&consumed&&submits==7);
        assert(token_review::recoveredHash(path,*init.review)==hash);
        auto duplicate_init=s.submitReviewedOwnedPrivateToken(*init.review,*digest,current,preview,approve,true);
        assert(!duplicate_init.submission.attempted&&submits==7);
        private_source=false;private_dest=true;initialize=false;
    }
    std::filesystem::remove_all(path);
    std::cout<<"PASS actual Session with synthetic mock ABI: actor admission, stale sync, quote uncertainty, tampering, exact cap, one-shot and durable recovery\n";
}

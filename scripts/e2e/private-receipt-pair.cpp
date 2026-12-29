// SPDX-License-Identifier: MIT OR Apache-2.0
#ifdef NDEBUG
#error "Synthetic private receipt acceptance requires active assertions."
#endif
#include "official_lez_session.h"
#include "fee_review.h"
#include "native_fee_buffer.h"
#include "private_receipt_journal.h"
#include <cassert>
#include <fstream>
#include <iostream>
#include <string>
#include <cstring>
using field::official_lez::Session;
using field::official_lez::NativeRoute;
using J=nlohmann::json;
static FfiBytes32 fromHex(std::string s){FfiBytes32 a{};assert(marshalling::hexToBytes32(s,&a));return a;}
static std::string id(std::string addr){auto sep=addr.find('/');assert(sep!=std::string::npos);FfiBytes32 bytes{};assert(wallet_ffi_account_id_from_base58(addr.substr(sep+1).c_str(),&bytes)==0);return marshalling::bytesToHex(bytes.data,32);}
static std::string amount(std::uint64_t n){uint8_t b[16]={0};for(int i=0;i<8;++i)b[i]=(n>>(8*i))&255;return marshalling::bytesToHex(b,16);}
static std::uint64_t u64(FfiU128 n){std::uint64_t v=0;for(int i=7;i>=0;i--)v=(v<<8)|n.data[i];for(int i=8;i<16;i++)assert(n.data[i]==0);return v;}
static std::uint64_t balance(Session&s,const std::string& a,bool pub){auto b=s.balance(fromHex(a),pub);assert(b.ok());return u64(b.value);}
static void sync(Session&s){auto h=s.height(false);assert(h.ok());assert(s.syncTo(h.value)==0);}
static void confirmed(Session&s,const field::official_lez::TransferReply& r) {
 auto j=J::parse(r.payload);if(!r.session_usable||!r.attempted||r.error||j["success"]!=true){std::cerr<<"Route refused: "<<"status/FFI error "<<r.error<<"\n";std::abort();}
 assert(j["is_dry_run"]==false);
 auto hash=j["tx_hash"].get<std::string>();assert(hash.size()==64);auto st=s.poll(fromHex(hash));assert(st.ok()&&st.value);
 sync(s);
 std::cout<<"confirmed tx="<<hash<<"\n"<<std::flush;
}
static void sendPrivacy(Session&s,NativeRoute route,const std::string& from,const std::string& dest,std::uint64_t value,const char* name){
 std::cout<<name<<": quote unsigned\n"<<std::flush;
 const bool shielding=route==NativeRoute::ShieldOwned||route==NativeRoute::ShieldForeign;
 auto preview=J{{"tip","0"},{"payer",from},{"payer_is_public",shielding}}.dump();
 auto r=s.native(route,from,dest,amount(value),preview,true);
 assert(r.error==0&&r.session_usable&&r.attempted);
 auto q=field::parseFeeReview(r.payload);assert(q.review);
 auto reviewed=*q.review;
 if(reviewed.fee.kind==field::FeeKind::Public) {
  auto cap=field::bufferedNativeFeeMaximum(reviewed.report.reserve_at_head,25);assert(cap);
  reviewed.fee.max_fee=field::nativeFeeDecimal(*cap);
 }
 auto params=field::pinnedFeeParamsJson(reviewed,field::TransferRoute::PrivacyPreserving);assert(!params.empty());
 auto again=s.native(route,from,dest,amount(value),params,true);assert(again.error==0&&again.session_usable);
 auto current=field::parseFeeReview(again.payload);assert(current.review);
 if(reviewed.fee.kind==field::FeeKind::Public) {
  assert(*field::detail::parseU128Decimal(current.review->report.reserve_at_head)<=*field::detail::parseU128Decimal(reviewed.fee.max_fee));
 } else {assert(current.review->fee.reserve==reviewed.fee.reserve);}
 confirmed(s,s.native(route,from,dest,amount(value),params,false));
}
// Compile against the pinned LEZ ABI and Field session (assertions enabled).
// Only synthetic, checked fresh local fixtures from prepare-loopback-fixture.py.
// RISC0_DEV_MODE=1: the proof path runs, but cryptographic proofs are skipped.
// The retained mode is exclusively the previously verified 1100-unit fixture.
static void openChecked(Session& s,const std::filesystem::path& folder,const std::string& config,const std::string& endpoint){
 std::ifstream pfile(folder/"password");std::string password;std::getline(pfile,password);assert(!password.empty());
 assert(s.open(folder/config,folder/"storage.json",password)==0);
 std::fill(password.begin(),password.end(),'\0');
 auto ep=s.sequencer();assert(ep.ok());if(ep.value.ends_with("/"))ep.value.pop_back();assert(ep.value==endpoint);sync(s);
}
static void checkReceipt(const std::filesystem::path& folder,const std::string& endpoint,
 const std::string& payer,const std::string& recipient,std::uint64_t expected_before,std::uint64_t expected_credit){
 auto rec=folder.parent_path()/"recipient";
 Session s;openChecked(s,rec,"wallet_config.json",endpoint);
 auto b0=balance(s,recipient,false);auto p0=balance(s,payer,true);assert(b0==expected_before);
 auto listed=s.pendingNativeCredits();assert(listed.ok());
 // The exact native message is pending, not in the spendable balance.
 assert(listed.value.size()==1);
 auto credit=listed.value.at(0);assert(credit.recipient==recipient&&credit.amount==std::to_string(expected_credit));
 auto params=J{{"tip","0"},{"payer",payer},{"payer_is_public",true}}.dump();
 const auto review=s.receiveNativeCredit(credit,payer,params,true);
 assert(review.error==0&&review.session_usable&&review.attempted);
 auto q=field::parseFeeReview(review.payload);
 assert(q.review&&field::validPublicReceiptReview(*q.review,payer));
 auto approved=field::shieldingReviewWithBuffer(*q.review,10);assert(approved);
 assert(balance(s,recipient,false)==b0&&balance(s,payer,true)==p0);
 auto changed=credit;changed.amount=std::to_string(expected_credit+1);
 auto refused=s.receiveNativeCredit(changed,payer,params,true);assert(!refused.attempted);
 std::cout<<"PASS: unsigned quote leaves both balances unchanged; wrong credit refused before FFI\n";
 params=field::pinnedFeeParamsJson(*approved,field::TransferRoute::PrivacyPreserving);
 assert(!params.empty());
 auto fresh=s.receiveNativeCredit(credit,payer,params,true);
 auto q2=field::parseFeeReview(fresh.payload);assert(q2.review);
 assert(field::validPublicReceiptReview(*q2.review,payer)&&field::checkFreshReview(*approved,*q2.review)==field::FeeCheck::Match);
 auto sent=s.receiveNativeCredit(credit,payer,params,false);
 auto outcome=J::parse(sent.payload);assert(outcome["success"]==true);
 assert(field::checkSubmittedFee(*approved,outcome["fee"])==field::FeeCheck::Match);
 assert(outcome["fee"]["max_fee"]==approved->fee.max_fee);
 confirmed(s,sent);
 auto after=balance(s,recipient,false);auto p1=balance(s,payer,true);
 assert(after==expected_before+expected_credit&&p0>p1&&p0-p1<=std::stoull(approved->fee.max_fee));
 std::cout<<"PASS: native credit exact="<<after-expected_before<<"; public payer charge="<<p0-p1<<"; approved cap="<<approved->fee.max_fee<<"; recipient total="<<after<<"\n";
 auto missing=s.receiveNativeCredit(credit,payer,params,false);assert(!missing.attempted);
 assert(balance(s,recipient,false)==after&&balance(s,payer,true)==p1);
 assert(s.close()==0);
 std::cout<<"PASS: duplicate refused before FFI; balances unchanged.\n";
}
int main(int argc,char**argv){
 assert(argc==4&&std::string(argv[2])=="DISPOSABLE_LOOPBACK_ONLY");
 assert(std::getenv("RISC0_DEV_MODE")&&std::string(std::getenv("RISC0_DEV_MODE"))=="1");
 const std::string mode=argv[3];assert(mode=="fresh-both"||mode=="retained-private-after-1100");
 std::filesystem::path folder=argv[1];assert(std::filesystem::is_regular_file(folder/".field-wallet-v04-disposable"));
 assert(std::filesystem::canonical(folder)==folder);
 std::ifstream ready(folder.parent_path()/"readiness.json");J j;ready>>j;assert(j["sequencer"].get<std::string>().starts_with("http://127.0.0.1:"));
 assert(j["fixture"]==folder.string());
 const auto accounts=j["accounts"];
 auto sender=id(accounts["sender"]),source=id(accounts["ownedPrivate"]),payer=id(accounts["foreignPublic"]),recipient=id(accounts["foreignPrivate"]);
 std::ifstream kf(folder.parent_path()/"recipient-receive-keys.txt");std::string nk,vk;std::getline(kf,nk);std::getline(kf,vk);assert(nk.size()==64&&vk.size()==2368);
 auto foreignKeys=J{{"nullifier_public_key",nk},{"viewing_public_key",vk}}.dump();
 auto endpoint=j["sequencer"].get<std::string>();
 // Verify exact initial receiver state before creating any new sender transaction.
 {
  Session r;openChecked(r,folder.parent_path()/"recipient","wallet_config.json",endpoint);
  assert(balance(r,recipient,false)==(mode=="fresh-both"?0:1100));
  auto pending=r.pendingNativeCredits();assert(pending.ok()&&pending.value.empty());
  assert(r.close()==0);
 }
 if(mode=="fresh-both"){
  Session s;openChecked(s,folder,"config.json",endpoint);
  sendPrivacy(s,NativeRoute::ShieldForeign,sender,foreignKeys,1100,"public->foreign-private");
  assert(s.close()==0);
  checkReceipt(folder,endpoint,payer,recipient,0,1100);
 }
 {
  Session s;openChecked(s,folder,"config.json",endpoint);
  // This can only be a freshly created synthetic source private account.
  assert(balance(s,source,false)==0);
  sendPrivacy(s,NativeRoute::ShieldOwned,sender,source,30000000,"synthetic private funding");
  assert(balance(s,source,false)==30000000);
  sendPrivacy(s,NativeRoute::PrivateForeign,source,foreignKeys,800,"private->foreign-private");
  assert(balance(s,source,false)<30000000-800);
  assert(s.close()==0);
 }
 checkReceipt(folder,endpoint,payer,recipient,1100,800);
 std::cout<<"PASS: two foreign-private native routes, total credit 1900; DEV MODE (proofs skipped)\n";
}

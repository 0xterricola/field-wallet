// SPDX-License-Identifier: MIT OR Apache-2.0
#pragma once

// Internal compatibility boundary for Field's existing typed call sites.
// Never register this object as a Logos service or hand out its wallet handle.
#include "official_lez_session.h"
#include "field_owned_wallet_scope.h"
#include <logos_call_error.h>
#include <limits>
#include <nlohmann/json.hpp>

namespace field::official_lez {
class Backend final {
public:
    void configureRoot(const std::filesystem::path& root) {
        std::lock_guard guard(root_mutex_);
        if (root_.empty()&&!root.empty()) root_=root;
        // Root is fixed for this Field module instance, not configurable via apps.
    }
    TransferReply submitGeneric(const generic_approval::Review& review,const std::string& digest,
        const generic_approval::FreshQuote& fresh,const std::function<bool()>& barrier) {
        return session_.submitGeneric(review,digest,fresh,false,true,barrier);
    }
    TransferReply submitToken(const token_review::Intent& review,const std::string& digest,
        const token_review::Intent& refreshed,const generic_approval::FreshQuote& fresh,
        const std::filesystem::path& storage,const std::function<bool()>& barrier,bool risk_acknowledged=false) {
        return session_.submitReviewedTokenPublic(review,digest,refreshed,fresh,true,
                                                  storage.parent_path(),barrier,risk_acknowledged);
    }
    OwnedPrivateQuoteReply quoteOwnedPrivateToken(const token_review::OwnedPrivateRequest& request,
        unsigned buffer,const std::function<bool()>& current,const std::function<bool()>& preview) {
        return session_.quoteOwnedPrivateToken(request,buffer,current,preview);
    }
    OwnedPrivateDispatchReply submitOwnedPrivateToken(const token_review::OwnedPrivateIntent& review,
        const std::string& digest,const std::function<bool()>& current,
        const std::function<bool()>& preview,const std::function<bool()>& consume,bool risk_acknowledged=false) {
        return session_.submitReviewedOwnedPrivateToken(review,digest,current,preview,consume,risk_acknowledged);
    }
    Result<std::vector<NativePendingCredit>> pendingNativeCredits() {
        return session_.pendingNativeCredits();
    }
    TransferReply receiveNativeCredit(const NativePendingCredit& expected,
        const std::string& payer,const std::string& params,bool dry_run) {
        return session_.receiveNativeCredit(expected,payer,params,dry_run);
    }
    Result<std::vector<NativePendingCredit>> pendingPrivateCredits(){return session_.pendingPrivateCredits();}
    bool tokenReceiptRuntimeAvailable(){return session_.tokenReceiptRuntimeAvailable();}
    std::optional<nlohmann::json> tokenReceiptContext(const NativePendingCredit& credit,const std::string& payer,std::string* refusal=nullptr){return session_.tokenReceiptContext(credit,payer,refusal);}
    Result<bool> pendingPositionPresent(uint64_t position){return session_.pendingPositionPresent(position);}
    TransferReply receivePrivateCredit(const NativePendingCredit& credit,const std::string& payer,const std::string& params,bool dry,const nlohmann::json& context={}){
        return session_.receivePrivateCredit(credit,payer,params,dry,context);
    }
    bool associatedTokenRuntimeAvailable(){return session_.associatedTokenRuntimeAvailable();}
    std::optional<token_review::AssociatedOwnerAuthority> getAssociatedOwnerAuthority(const std::string& owner){
        return session_.getAssociatedOwnerAuthority(owner);
    }
    std::optional<std::string> getAssociatedPublicHolding(const std::string& owner,const std::string& definition){
        return session_.getAssociatedPublicHolding(owner,definition);
    }
    AssociatedTokenQuoteReply quoteAssociatedToken(const AssociatedTokenRequest& request,unsigned buffer,const std::function<bool()>& current){
        return session_.quoteAssociatedToken(request,buffer,current);
    }
    AssociatedTokenDispatchReply submitAssociatedToken(const token_review::AssociatedIntent& review,const std::string& approved,
        const std::function<bool()>& current,const std::function<bool(const token_review::AssociatedIntent&,const generic_approval::FreshQuote&)>& consume,bool mutable_ack=false){
        return session_.submitAssociatedToken(review,approved,current,consume,mutable_ack);
    }
    bool associatedPrivateTokenRuntimeAvailable(){return session_.associatedPrivateTokenRuntimeAvailable();}
    AssociatedPrivateQuoteReply quoteAssociatedPrivateToken(const AssociatedPrivateRequest& request,unsigned buffer,
        const std::function<bool()>& current,const std::function<bool()>& preview){
        return session_.quoteAssociatedPrivateToken(request,buffer,current,preview);
    }
    AssociatedPrivateDispatchReply submitAssociatedPrivateToken(const token_review::AssociatedPrivateIntent& review,const std::string& link,
        const std::string& approved,const std::function<bool()>& current,const std::function<bool()>& preview,
        const std::function<bool(const token_review::AssociatedPrivateIntent&,const token_review::AssociatedPrivateFreshQuote&)>& consume,bool mutable_ack=false){
        return session_.submitAssociatedPrivateToken(review,link,approved,current,preview,consume,mutable_ack);
    }
    bool foreignTokenRuntimeAvailable(){return session_.foreignTokenRuntimeAvailable();}
    std::optional<nlohmann::json> verifyForeignTokenReceiveRequest(const std::string& link,const std::string& definition,FieldSessionStatus* status=nullptr){
        return session_.verifyForeignTokenReceiveRequest(link,definition,status);
    }
    ForeignPrivateQuoteReply quoteForeignPrivateToken(const ForeignTokenRequest& request,unsigned buffer,
        const std::function<bool()>& current,const std::function<bool()>& preview){
        return session_.quoteForeignPrivateToken(request,buffer,current,preview);
    }
    ForeignPrivateDispatchReply submitForeignPrivateToken(const token_review::ForeignPrivateIntent& review,const std::string& link,
        const std::string& approved,const std::function<bool()>& current,const std::function<bool()>& preview,
        const std::function<bool(const token_review::ForeignPrivateIntent&,const token_review::ForeignPrivateFreshQuote&)>& consume,bool mutable_ack=false){
        return session_.submitForeignPrivateToken(review,link,approved,current,preview,consume,mutable_ack);
    }
    ReceiveLinkQuoteReply quoteReceiveLink(const ReceiveLinkRequest& request,unsigned buffer,const std::function<bool()>& current,const std::function<bool()>& preview){
        return session_.quoteReceiveLink(request,buffer,current,preview);
    }
    ReceiveLinkDispatchReply submitReceiveLink(const token_review::ReceiveLinkIntent& review,const std::string& approved,
        const std::function<bool()>& current,const std::function<bool()>& preview,
        const std::function<bool(const token_review::ReceiveLinkIntent&,const token_review::ReceiveLinkFreshQuote&)>& consume,bool mutable_ack=false){
        return session_.submitReceiveLink(review,approved,current,preview,consume,mutable_ack);
    }
    std::optional<ReceiveLinkCaptureReply> captureReceiveLink(const token_review::ReceiveLinkIntent& review,const std::string& tx,FieldSessionStatus* status=nullptr){
        return session_.captureReceiveLink(review,tx,status);
    }
    std::optional<std::string> getReceiveLink(const std::string& holder,const std::string& definition,const std::string& link,FieldSessionStatus* status=nullptr){
        return session_.getReceiveLink(holder,definition,link,status);
    }
    std::optional<std::string> recoverReceiveLink(const std::string& holder,const std::string& definition,FieldSessionStatus* status){
        return session_.recoverReceiveLink(holder,definition,status);
    }
    bool recoveredReceiveLinkSaved(const std::string& holder,const std::string& definition){
        return session_.recoveredReceiveLinkSaved(holder,definition);
    }
    bool hasWalletLock() { return session_.isOpen(); }
    std::string version(logos::CallError* err=nullptr,int=0) {
        clear(err); return "LEZ 0.4.1 (official Core 0.8.1 ABI)";
    }
    std::string wallet_dir(logos::CallError* err=nullptr,int=0) {
        clear(err);
        std::lock_guard guard(root_mutex_);
        if(!root_.is_absolute()||root_.empty()) { fail(err,FfiOperationError_ConfigError);return {}; }
        std::error_code ec;
        auto parent=std::filesystem::canonical(root_.parent_path(),ec);
        if(ec||parent!=root_.parent_path()) {fail(err,FfiOperationError_ConfigError);return {};}
        if(::mkdir(root_.c_str(),0700)&&errno!=EEXIST) {fail(err,FfiOperationError_StorageError);return {};}
        struct stat st{};
        if(::lstat(root_.c_str(),&st)||!S_ISDIR(st.st_mode)||st.st_uid!=::geteuid()||(st.st_mode&0077)) {
            fail(err,FfiOperationError_StorageError);return {};
        }
        return root_.string();
    }
    std::string get_sequencer_addr(logos::CallError* err=nullptr,int=0) {
        clear(err);
        if(!session_.isOpen())return {}; // normal unopened state, not a transport failure
        auto r=session_.sequencer();if(!r.ok()){fail(err,r.error);return {};}
        return r.value;
    }
    bool ownedPaths(const std::string& config,const std::string& storage) {
#if defined(FIELD_WALLET_LOCAL_DEVNET_BUILD)
        // Loopback-only test fixtures use the independent disposable-root
        // preflight in Field; never compile this exception into a release.
        return true;
#else
        std::lock_guard guard(root_mutex_);
        return field::isFieldOwnedWalletPair(root_,config,storage);
#endif
    }
    std::int64_t open(const std::string& config,const std::string& storage,const std::string& password,bool force_rpc,logos::CallError* err=nullptr,int=0) {
        clear(err);if(!force_rpc)return FfiOperationError_NotSupported;
        if(!ownedPaths(config,storage))return FfiOperationError_InvalidArgument;
        return session_.open(config,storage,password);
    }
    std::string create_new(const std::string& config,const std::string& storage,const std::string& password,bool force_rpc,logos::CallError* err=nullptr,int=0) {
        const bool restore=std::exchange(restore_next_creation_,false);
        clear(err);if(!force_rpc){fail(err,FfiOperationError_NotSupported);return {};}
        if(!ownedPaths(config,storage)){fail(err,FfiOperationError_InvalidArgument);return {};}
        auto r=session_.create(config,storage,password,restore);
        if(!r.ok()){fail(err,r.error);return {};}return std::move(r.value);
    }
    // Called by Field's trusted restore procedure only immediately before creating the new vault.
    void expectRestoreCreation() {restore_next_creation_=true;}
    std::int64_t restore_storage(const std::string& phrase,std::uint64_t depth,logos::CallError* err=nullptr,int=0) {
        clear(err);if(depth>std::numeric_limits<std::uint32_t>::max())return FfiOperationError_InvalidArgument;
        return session_.restoreNewVault(phrase,static_cast<std::uint32_t>(depth));
    }
    std::int64_t save(logos::CallError* err=nullptr,int=0) {clear(err);return session_.save();}
    nlohmann::json list_accounts(logos::CallError* err=nullptr,int=0) {
        clear(err);auto result=session_.listAccounts();
        if(!result.ok()){fail(err,result.error);return nlohmann::json::array();}
        nlohmann::json result_json=nlohmann::json::array();
        for(auto entry:result.value) result_json.push_back({{"account_id",marshalling::bytes32ToHex(entry.id)},{"is_public",entry.is_public}});
        return result_json;
    }
    std::string create_account_public(logos::CallError* err=nullptr,int=0){return makeAccount(true,err);}
    std::string create_account_private(logos::CallError* err=nullptr,int=0){return makeAccount(false,err);}
    std::string get_account_public(const std::string& id,logos::CallError* err=nullptr,int=0){return account(id,true,err);}
    std::string get_account_private(const std::string& id,logos::CallError* err=nullptr,int=0){return account(id,false,err);}
    std::string get_balance(const std::string& id,bool pub,logos::CallError* err=nullptr,int=0){
        clear(err);FfiBytes32 bytes{};if(!marshalling::hexToBytes32(id,&bytes)){fail(err,FfiOperationError_InvalidAccountId);return {};}
        auto r=session_.balance(bytes,pub);if(!r.ok()){fail(err,r.error);return {};}
        return marshalling::u128LeToDecimal(r.value.data);
    }
    std::string get_public_account_initial_key(const std::string& id,logos::CallError* err=nullptr,int=0){
        clear(err);FfiBytes32 bytes{};if(!marshalling::hexToBytes32(id,&bytes)){fail(err,FfiOperationError_InvalidAccountId);return {};}
        auto r=session_.initialPublicKey(bytes);if(!r.ok()||r.value.key_type!=FfiKeyType_Schnorr){fail(err,r.ok()?FfiOperationError_NotSupported:r.error);return {};}
        return marshalling::bytes32ToHex(r.value.key_commitment);
    }
    std::string get_private_account_receive_keys(const std::string& id,logos::CallError* err=nullptr,int=0){
        clear(err);FfiBytes32 bytes{};
        if(!marshalling::hexToBytes32(id,&bytes)){fail(err,FfiOperationError_InvalidAccountId);return {};}
        auto r=session_.privateReceiveKeys(bytes);
        if(!r.ok()){fail(err,r.error);return {};}
        return field::privateRecipientKeysToCoreJson(r.value);
    }
    std::int64_t get_current_block_height(logos::CallError* err=nullptr,int=0){return height(false,err);}
    std::int64_t get_last_synced_block(logos::CallError* err=nullptr,int=0){return height(true,err);}
    std::int64_t sync_to_block(std::int64_t block,logos::CallError* err=nullptr,int=0){clear(err);if(block<0)return FfiOperationError_InvalidArgument;return session_.syncTo(static_cast<std::uint64_t>(block));}
    auto displayHeadIdentity(){return session_.displayHeadIdentity();}
    auto displayPublicAccounts(const std::vector<std::string>& ids){return session_.displayPublicAccounts(ids);}
    std::string get_fee_state(logos::CallError* err=nullptr,int=0){
        clear(err);auto r=session_.feeState();if(!r.ok()){fail(err,r.error);return {};}
        return marshalling::feeStateToJson(r.value).dump();
    }
    bool poll_transaction_status(const std::string& hash,logos::CallError* err=nullptr,int=0){
        clear(err);FfiBytes32 id{};if(!marshalling::hexToBytes32(hash,&id)){fail(err,FfiOperationError_InvalidArgument);return false;}
        auto r=session_.poll(id);if(!r.ok()){fail(err,r.error);return false;}return r.value;
    }
#define FIELD_LEZ_NATIVE(method, route) \
    std::string method(const std::string& from,const std::string& dest,const std::string& amount,const std::string& params,bool dry,logos::CallError* err=nullptr,int=0){ \
        return native(NativeRoute::route,from,dest,amount,params,dry,err);}
    FIELD_LEZ_NATIVE(transfer_public,Public)
    FIELD_LEZ_NATIVE(transfer_shielded_owned,ShieldOwned)
    FIELD_LEZ_NATIVE(transfer_shielded,ShieldForeign)
    FIELD_LEZ_NATIVE(transfer_private_owned,PrivateOwned)
    FIELD_LEZ_NATIVE(transfer_private,PrivateForeign)
    FIELD_LEZ_NATIVE(transfer_deshielded,Deshield)
#undef FIELD_LEZ_NATIVE
private:
    static void clear(logos::CallError* err){if(err)err->clear();}
    static void fail(logos::CallError* err,FfiOperationError code){if(err)*err=logos::callErrorCallFailed("field_official_lez","wallet FFI error "+std::to_string(code));}
    std::string makeAccount(bool pub,logos::CallError* err){
        clear(err);auto r=session_.createAccount(pub);if(!r.ok()){fail(err,r.error);return {};}return marshalling::bytes32ToHex(r.value);
    }
    std::string account(const std::string& id,bool pub,logos::CallError* err){
        clear(err);FfiBytes32 bytes{};if(!marshalling::hexToBytes32(id,&bytes)){fail(err,FfiOperationError_InvalidAccountId);return {};}
        auto r=session_.account(bytes,pub);if(!r.ok()){fail(err,r.error);return {};}
        nlohmann::json result={{"nonce",marshalling::u128LeToDecimal(r.value.nonce.data)},{"actor_states",nlohmann::json::array()}};
        for(const auto& a:r.value.actors)result["actor_states"].push_back({{"program",marshalling::bytes32ToHex(a.program)},{"data",marshalling::bytesToHex(a.data.data(),a.data.size())}});
        return result.dump();
    }
    std::int64_t height(bool synced,logos::CallError* err){
        clear(err);auto r=session_.height(synced);if(!r.ok()||r.value>std::numeric_limits<std::int64_t>::max()){fail(err,r.ok()?FfiOperationError_InvalidArgument:r.error);return 0;}return static_cast<std::int64_t>(r.value);
    }
    std::string native(NativeRoute route,const std::string& from,const std::string& dest,const std::string& amount,const std::string& params,bool dry,logos::CallError* err){
        clear(err);auto r=session_.native(route,from,dest,amount,params,dry);
        // Keep actual submission/receipt evidence intact even if cleanup
        // poisoned the session. The underlying adapter refuses later writes.
        if(!r.session_usable&&!r.attempted)fail(err,r.error);
        return r.payload;
    }
    Session session_;
    std::mutex root_mutex_;
    std::filesystem::path root_;
    bool restore_next_creation_=false;
};

struct RuntimeModules { Backend lez_core; };
} // namespace field::official_lez

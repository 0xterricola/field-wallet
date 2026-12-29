// SPDX-License-Identifier: MIT OR Apache-2.0
#pragma once

// Field-owned session over the official LEZ 0.4.1 C ABI.
// It is not a signer service and does not expose its WalletHandle. The sole session owns both
// the path lock and the process-wide claim, for the entire handle lifetime.
#include "process_lock.h"
#include "generic_approval_intent.h"
#include "token_attempt_journal.h"
#include "token_receive_recovery_store.h"
#include "owned_private_token_session_contract.h"
#include "generic_quote_process.h"
#include "token_transfer_preflight.h"
#include "token_definition_codec.h"
#include "token_discovery.h"
#include "program_source_identity.h"
#include "private_recipient_keys.h"

#include "private_inbox.h"
#include "receipt_review_snapshot.h"
#include <core_ffi.h>
#include "official_compat/lez_core_ffi_marshalling.h"
#include "owned_rust_ffi_bridge.h"
#include "token_foreign_private_intent.h"
#include "token_receive_link_intent.h"
#include <token_receive_abi.h>
#include <ata_abi.h>
#include "token_associated_proposal.h"
#include "token_associated_private_intent.h"
#include "token_submission_fee.h"
#include <ata_private_abi.h>
#include <atomic>
#include <cerrno>
#include <cstring>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <functional>
#include <mutex>
#include <optional>
#include <string>
#include <sys/stat.h>
#include <unistd.h>
#include <utility>
#include <vector>
#include <algorithm>
#include <set>

namespace field::official_lez {
#if defined(__GNUC__) || defined(__clang__)
__attribute__((used)) static const char kFieldOwnedAdapterMarker[]="FIELD_WALLET_OFFICIAL_LEZ_ADAPTER_V1";
#if defined(FIELD_WALLET_ADAPTER_TESTNET_ACCEPTANCE_BUILD)
__attribute__((used)) static const char kFieldAdapterTestnetAcceptanceMarker[]="FIELD_WALLET_ADAPTER_TESTNET_ACCEPTANCE_NOT_FOR_RELEASE";
#endif
#endif
template<class T>
struct Result {
    FfiOperationError error = FfiOperationError_InternalError;
    T value{};
    bool ok() const { return error == FfiOperationError_Success; }
};

struct AccountEntry {
    FfiBytes32 id{};
    bool is_public = false;
};

struct PublicAccountSnapshot {
    FfiU128 nonce{};
    struct ActorState {
        FfiBytes32 program{};
        std::vector<std::uint8_t> data;
    };
    std::vector<ActorState> actors;
};

enum class NativeRoute { Public, ShieldOwned, ShieldForeign, PrivateOwned, PrivateForeign, Deshield };

struct TransferReply {
    FfiOperationError error=FfiOperationError_InternalError;
    std::string payload;
    bool attempted=false; // true once dispatch is possible (or an unsigned FFI operation is entered)
    bool session_usable=false; // false means further signing is blocked
    std::string refusal; // fixed receipt pre-dispatch stage only, never raw wallet error
};

// The C ABI invokes this exactly once, synchronously, only after Rust has
// completed its own preflight. Never acquire either session lock here.
struct AtaAttemptBoundary {
    const std::function<bool()>& persist;
    bool entered=false;
    bool committed=false;
    static bool commit(void* raw) noexcept {
        auto& self=*static_cast<AtaAttemptBoundary*>(raw);
        if(self.entered)return false;
        self.entered=true;
        try { self.committed=self.persist(); }
        catch (...) { return false; }
        return self.committed;
    }
};

// Internal-only staged route. No wallet module/SDK entry point exposes it.
// Keep quote operation evidence separate from submission evidence: invoking
// the unsigned ABI must never be mistaken for an authorized dispatch.
struct OwnedPrivateQuoteReply {
    TransferReply operation;
    std::optional<token_review::OwnedPrivateIntent> review;
    token_review::OwnedPrivateFreshQuote fresh;
    std::string next_reserve;
    // Allowlisted diagnostic; no account data or raw RPC error text.
    std::string refusal="token_quote_unavailable";
};

struct OwnedPrivateDispatchReply {
    OwnedPrivateQuoteReply recheck;
    TransferReply submission;
};

struct AssociatedTokenRequest {
    uint64_t request_id=0,session_generation=0;
    std::string scope_hash,zone,caller_key;
    token_review::AssociatedCall call;
};
struct AssociatedTokenQuoteReply {
    TransferReply operation;std::optional<token_review::AssociatedIntent> review;
    generic_approval::FreshQuote fresh;std::string next_reserve;
};
struct AssociatedTokenDispatchReply {AssociatedTokenQuoteReply recheck;TransferReply submission;};

struct AssociatedPrivateRequest {
    uint64_t request_id=0,session_generation=0;
    std::string scope_hash,zone,caller_key,owner,definition,recipient,amount_le16,link;
    bool foreign=false,accepts_mutable=false,accepts_async=false;
};
struct AssociatedPrivateQuoteReply {
    TransferReply operation;std::optional<token_review::AssociatedPrivateIntent> review;
    token_review::AssociatedPrivateFreshQuote fresh;std::string next_reserve,refusal;
};
struct AssociatedPrivateDispatchReply {AssociatedPrivateQuoteReply recheck;TransferReply submission;};

struct ForeignTokenRequest {
    uint64_t request_id=0,session_generation=0;
    std::string scope_hash,zone,source,recipient,definition,amount_le16,caller_key,route,link;
    bool accepts_async=false,accepts_mutable=false,accepts_reserve=false;
};
struct ForeignPrivateQuoteReply {
    TransferReply operation;std::optional<token_review::ForeignPrivateIntent> review;
    token_review::ForeignPrivateFreshQuote fresh;std::string next_reserve;std::string refusal;
};
struct ForeignPrivateDispatchReply {ForeignPrivateQuoteReply recheck;TransferReply submission;};
struct ReceiveLinkRequest {
    uint64_t request_id=0,session_generation=0;
    std::string scope_hash,zone,holder,definition,payer;
    bool accepts_linkage=false,accepts_mutable=false;
};
struct ReceiveLinkQuoteReply {
    TransferReply operation;std::optional<token_review::ReceiveLinkIntent> review;
    token_review::ReceiveLinkFreshQuote fresh;std::string next_reserve;std::string refusal;
};
struct ReceiveLinkDispatchReply {ReceiveLinkQuoteReply recheck;TransferReply submission;};
struct ReceiveLinkCaptureReply {std::string link;token_review::ReceiveLinkCapture capture;};

class Session final {
public:
    Session() = default;
    Session(const Session&) = delete;
    Session& operator=(const Session&) = delete;
    Session(Session&&) = delete;
    Session& operator=(Session&&) = delete;

    ~Session() {
        // Normal close must explicitly save and be coordinated with Field's
        // durable attempt journal. This destructor is only resource cleanup.
        std::lock_guard guard(mutex_);
        releaseLocked();
    }

    FfiOperationError open(const std::filesystem::path& config,
                           const std::filesystem::path& storage,
                           const std::string& password) {
        std::lock_guard guard(mutex_);
        if (handle_ || claimed_) return FfiOperationError_InternalError;
        if (!safeFiles(config, storage)) return FfiOperationError_InvalidArgument;
        if (auto code=claimLocked(storage); code!=FfiOperationError_Success) return code;
        // Recheck the files under the cooperating path lock.
        if (!safeFiles(config,storage)) {
            releaseLocked();
            return FfiOperationError_InvalidArgument;
        }
        // Null sequencer means the official RPC-based wallet client. Field
        // must independently bind the reviewed zone and approved endpoint.
        FieldSession* opened = nullptr;
        const auto code = rust::status(field_session_open(config.c_str(), storage.c_str(),password.c_str(), &opened));
        if (code != FfiOperationError_Success || !opened) {
            if (opened) field_session_destroy(opened);
            releaseLocked();
            return code == FfiOperationError_Success
                ? FfiOperationError_InternalError : code;
        }
        handle_ = opened;
        bindScopeLocked(config,storage);
        poisoned_=false;
        return FfiOperationError_Success;
    }

    // Only a newly reserved destination may create (or restore) a vault.
    // Returning the generated recovery mnemonic to Field's existing protected
    // onboarding flow is required; do not log, copy to another wallet or cache it.
    Result<std::string> create(const std::filesystem::path& config,
                               const std::filesystem::path& storage,
                               const std::string& password,bool for_restore) {
        std::lock_guard guard(mutex_);
        if (handle_||claimed_) return {FfiOperationError_InternalError,{}};
        if (!safeFiles(config,storage,true)) return {FfiOperationError_InvalidArgument,{}};
        if (auto code=claimLocked(storage); code!=FfiOperationError_Success) return {code,{}};
        if (!safeFiles(config,storage,true)) {
            releaseLocked();
            return {FfiOperationError_InvalidArgument,{}};
        }
        FieldSession* created=nullptr;char* mnemonic=nullptr;
        auto created_code=rust::status(field_session_create(config.c_str(),storage.c_str(),password.c_str(),for_restore,&created,&mnemonic));
        struct Free {char* p;~Free(){if(p)field_session_free_mnemonic(p);}} free{mnemonic};
        if (created_code!=FfiOperationError_Success||!created||!mnemonic) {
            if(created)field_session_destroy(created);
            releaseLocked();
            // No deletion or retry: an upstream failure may leave a partial vault.
            return {created_code==FfiOperationError_Success?FfiOperationError_StorageError:created_code,{}};
        }
        handle_=created;
        bindScopeLocked(config,storage);
        poisoned_=false;
        restore_allowed_=for_restore;
        std::string phrase(mnemonic);
        return {FfiOperationError_Success,std::move(phrase)};
    }

    FfiOperationError restoreNewVault(const std::string& mnemonic,std::uint32_t depth) {
        std::lock_guard guard(mutex_);
        if(!handle_||!restore_allowed_||poisoned_||mnemonic.empty()||depth==0)
            return FfiOperationError_InvalidArgument;
        // Single use. A failed restore is not a reusable signing session.
        restore_allowed_=false;
        auto code=rust::status(field_session_restore_new(handle_,mnemonic.c_str(),depth));
        if(code!=FfiOperationError_Success)poisoned_=true;
        return code;
    }

    bool isOpen() {
        std::lock_guard guard(mutex_);
        return leaseOpenLocked();
    }

    FfiOperationError save() {
        std::lock_guard guard(mutex_);
        return handle_ ? rust::status(field_session_save(handle_)) : FfiOperationError_WalletNotInitialized;
    }

    // Field must check that no attempt or sync is unresolved before allowing
    // close. A failed save retains the claim and handle, not a silent unlock.
    FfiOperationError close() {
        std::lock_guard guard(mutex_);
        if (!handle_) return FfiOperationError_WalletNotInitialized;
        const auto code = rust::status(field_session_close(handle_));
        if (code != FfiOperationError_Success) return code;
        releaseLocked();
        return FfiOperationError_Success;
    }

    Result<std::vector<AccountEntry>> listAccounts() {
        std::lock_guard guard(mutex_);
        if (!handle_) return {FfiOperationError_WalletNotInitialized, {}};
        FfiAccountList list{};
        const auto code = rust::listAccounts(handle_, &list);
        if (code != FfiOperationError_Success) return {code, {}};
        struct Free { FfiAccountList* ptr; ~Free(){ rust::freeAccounts(ptr); } } free{&list};
        if (list.count && !list.entries) return {FfiOperationError_InternalError, {}};
        std::vector<AccountEntry> entries;
        entries.reserve(list.count);
        for (std::uintptr_t i = 0; i < list.count; ++i) {
            entries.push_back({list.entries[i].account_id, list.entries[i].is_public});
        }
        return {code, std::move(entries)};
    }

    Result<FfiBytes32> createAccount(bool is_public) {
        std::lock_guard guard(mutex_);
        if (!handle_||poisoned_||restore_allowed_||!leaseUsableLocked()) return {FfiOperationError_WalletNotInitialized, {}};
        FfiBytes32 id{};
        auto code = rust::createAccount(handle_,is_public,&id);
        return {code, id};
    }

    Result<FfiU128> balance(const FfiBytes32& id, bool is_public) {
        std::lock_guard guard(mutex_);
        if (!handle_) return {FfiOperationError_WalletNotInitialized, {}};
        FfiU128 value{};
        const auto code = rust::balance(handle_, &id, is_public, &value.data);
        return {code, value};
    }

    Result<PublicAccountSnapshot> account(const FfiBytes32& id, bool is_public) {
        std::lock_guard guard(mutex_);
        if (!handle_) return {FfiOperationError_WalletNotInitialized, {}};
        FfiAccount account{};
        const auto code = is_public ? rust::publicAccount(handle_, &id, &account)
                                    : rust::privateAccount(handle_, &id, &account);
        if (code != FfiOperationError_Success) return {code, {}};
        struct Free { FfiAccount* ptr; ~Free(){ rust::freeAccount(ptr); } } free{&account};
        if (account.actor_states_len && !account.actor_states)
            return {FfiOperationError_InternalError, {}};
        PublicAccountSnapshot result;
        result.nonce = account.nonce;
        result.actors.reserve(account.actor_states_len);
        for (std::uintptr_t i=0;i<account.actor_states_len;++i) {
            const auto& a=account.actor_states[i];
            if (a.data_len && !a.data) return {FfiOperationError_InternalError, {}};
            PublicAccountSnapshot::ActorState actor{a.program, {}};
            if (a.data_len) actor.data.assign(a.data, a.data+a.data_len);
            result.actors.push_back(std::move(actor));
        }
        return {code,std::move(result)};
    }

    struct DisplayPublicSnapshot {
        uint64_t height;
        std::string hash;
        std::map<std::string,std::string> accounts;
    };
    std::optional<DisplayPublicSnapshot> displayPublicAccounts(const std::vector<std::string>& ids){
        std::lock_guard guard(mutex_);
        return displayPublicAccountsLocked(ids);
    }
private:
    std::optional<DisplayPublicSnapshot> displayPublicAccountsLocked(const std::vector<std::string>& ids){
        if(!leaseUsableLocked()||ids.empty()||ids.size()>24)return {};
        std::vector<FfiBytes32> raw_ids(ids.size());
        static_assert(sizeof(FfiBytes32)==32);
        for(size_t i=0;i<ids.size();++i)
            if(!marshalling::hexToBytes32(ids[i],&raw_ids[i]))return {};
        char* raw=nullptr;
        const auto code=field_session_public_display_accounts(handle_,
            reinterpret_cast<const uint8_t (*)[32]>(raw_ids.data()),raw_ids.size(),&raw);
        struct Free{char* p;~Free(){field_session_free_string(p);}} free{raw};
        if(code!=FIELD_SESSION_SUCCESS||!raw)return {};
        const auto doc=nlohmann::json::parse(raw,nullptr,false);
        if(!doc.is_object()||!doc.contains("height")||!doc["height"].is_number_unsigned()||
            !doc.contains("hash")||!doc["hash"].is_string()||!doc.contains("accounts")||!doc["accounts"].is_object())return {};
        const auto height=doc["height"].get<uint64_t>();
        const auto hash=doc["hash"].get<std::string>();
        const auto& values=doc["accounts"];
        if(!height||!field::detail::isLowerHexString(hash,64)||values.size()>ids.size())return {};
        std::map<std::string,std::string> result;
        for(auto it=values.begin();it!=values.end();++it){
            if(std::find(ids.begin(),ids.end(),it.key())==ids.end()||!it.value().is_object())return {};
            auto value=it.value().dump();
            if(value.size()>1200*1024||!field::isLezPublicAccountJson(value))continue;
            result.emplace(it.key(),std::move(value));
        }
        return DisplayPublicSnapshot{height,hash,std::move(result)};
    }

public:
    std::optional<std::pair<uint64_t,std::string>> displayHeadIdentity() {
        std::lock_guard guard(mutex_);
        if(!leaseUsableLocked())return std::nullopt;
        uint64_t height=0;uint8_t head[32]{};
        if(field_session_head_identity(handle_,&height,&head)!=FIELD_SESSION_SUCCESS||!height)
            return std::nullopt;
        return std::pair{height,marshalling::bytesToHex(head,32)};
    }

    Result<FfiFeeState> feeState() {
        std::lock_guard guard(mutex_);
        if (!handle_) return {FfiOperationError_WalletNotInitialized, {}};
        FfiFeeState value{};
        return {rust::feeState(handle_,&value),value};
    }

    Result<std::uint64_t> height(bool synced) {
        std::lock_guard guard(mutex_);
        if (!handle_) return {FfiOperationError_WalletNotInitialized, 0};
        std::uint64_t value=0;
        auto code = synced ? rust::synced(handle_, &value)
                           : rust::tip(handle_, &value);
        return {code,value};
    }

    FfiOperationError syncTo(std::uint64_t height) {
        std::lock_guard guard(mutex_);
        return handle_ ? rust::status(field_session_sync(handle_,height))
                       : FfiOperationError_WalletNotInitialized;
    }

    Result<FfiSigningKeyState> initialPublicKey(const FfiBytes32& id) {
        std::lock_guard guard(mutex_);
        if (!handle_) return {FfiOperationError_WalletNotInitialized, {}};
        FfiSigningKeyState value{};
        const auto code=rust::initialKey(handle_,&id,&value);
        return {code,value};
    }

    // The official API only exports the two public receive keys for an owned
    // private account. It does not export the spending/nullifier secret key
    // or the viewing decryption key. Validate the FFI structure before copy.
    Result<field::PrivateRecipientKeys> privateReceiveKeys(const FfiBytes32& id) {
        std::lock_guard guard(mutex_);
        if (!handle_ || poisoned_ || restore_allowed_)
            return {FfiOperationError_WalletNotInitialized, {}};
        FieldPrivateReceiveKeys keys{};
        const auto code=rust::status(field_session_private_keys(handle_,&id.data,&keys));
        if (code!=FfiOperationError_Success)return {code,{}};
        const auto parsed=field::makePrivateRecipientKeys(
            marshalling::bytesToHex(keys.npk,32),marshalling::bytesToHex(keys.vpk,1184));
        if (!parsed) return {FfiOperationError_InvalidKeyValue, {}};
        return {code, *parsed};
    }

    Result<std::string> sequencer() {
        std::lock_guard guard(mutex_);
        if (!handle_) return {FfiOperationError_WalletNotInitialized, {}};
        char* address=rust::sequencer(handle_);
        if (!address) return {FfiOperationError_ConfigError,{}};
        struct Free { char* p; ~Free(){field_session_free_string(p);} } free{address};
        return {FfiOperationError_Success,std::string(address)};
    }

    Result<bool> poll(const FfiBytes32& hash) {
        std::lock_guard guard(mutex_);
        if (!handle_) return {FfiOperationError_WalletNotInitialized,false};
        bool included=false;
        const auto code=rust::poll(handle_,hash,&included);
        return {code,included};
    }

    Result<std::vector<NativePendingCredit>> pendingNativeCredits() {
        std::lock_guard guard(mutex_);
        return pendingNativeCreditsLocked();
    }

    // A publicly paid native receipt. The only explicit actor is the owned
    // public native fee payer; the pinned receipt path adds the private
    // recipient WITHOUT authorization. No auto-sweep for an authorized private
    // actor or private fee payer. In the public-funded send_proven path the
    // dry-run return precedes both proving and WitnessSet::sign.
    Result<std::vector<NativePendingCredit>> pendingPrivateCredits() {
        std::lock_guard guard(mutex_);return pendingNativeCreditsLocked(tokenReceiptRuntimeAvailableLocked());
    }
    bool tokenReceiptRuntimeAvailable() {
        std::lock_guard guard(mutex_);return tokenReceiptRuntimeAvailableLocked();
    }
    std::optional<nlohmann::json> tokenReceiptContext(const NativePendingCredit& credit,const std::string& payer,std::string* refusal=nullptr) {
        std::lock_guard guard(mutex_);
        receipt_observation_.reset();
        std::string stage="token_receipt_context_unverified";
        if(tokenReceiptRuntimeAvailableLocked()) receipt_observation_=observeTokenReceiptLocked(credit,payer,stage);
        if(refusal)*refusal=stage;
        return receipt_observation_?std::optional(receipt_observation_->terms):std::nullopt;
    }
    Result<bool> pendingPositionPresent(uint64_t position) {
        std::lock_guard guard(mutex_);
        if(!leaseUsableLocked())return {FfiOperationError_WalletNotInitialized,false};
        FieldPendingList list{};auto e=rust::status(field_session_pending(handle_,&list));
        struct Free{FieldPendingList* p;~Free(){field_session_free_pending(p);}} free{&list};
        if(e!=FfiOperationError_Success)return {e,false};
        if((list.count&&!list.entries)||list.count>100000)return {FfiOperationError_InternalError,false};
        std::set<uint64_t> positions;bool found=false;
        for(size_t i=0;i<list.count;++i){if(!positions.insert(list.entries[i].position).second)return {FfiOperationError_InternalError,false};found|=list.entries[i].position==position;}
        return {e,found};
    }
    TransferReply receiveNativeCredit(const NativePendingCredit& expected,
        const std::string& payer_hex,const std::string& fee_json,bool dry_run) {
        return receivePrivateCredit(expected,payer_hex,fee_json,dry_run,{});
    }
    TransferReply receivePrivateCredit(const NativePendingCredit& expected,
        const std::string& payer_hex,const std::string& fee_json,bool dry_run,const nlohmann::json& token_context={}) {
        std::lock_guard guard(mutex_);
        using namespace marshalling;
        auto failed=[&](FfiOperationError e,const std::string& why){
            return TransferReply{e,transferResultToJson(nullptr,why),false,handle_&&!poisoned_,why};
        };
        if(!handle_||poisoned_||restore_allowed_||!leaseUsableLocked())
            return failed(FfiOperationError_WalletNotInitialized,"wallet_session_unavailable");
        if(expected.token()&&!tokenReceiptRuntimeAvailableLocked())
            return failed(FfiOperationError_NotSupported,"token_receipt_message_binding_unavailable");
        // For tokens the module already fetched the exact credit, and Rust
        // re-fetches its exact selected position/object immediately before
        // execution. Repeating whole-history publication scans here adds no
        // binding. Native retains its existing path.
        auto observed=field::takeReceiptObservation(receipt_observation_,expected,payer_hex,token_context,scope_hash_,zone_);
        if(!expected.token()){
            const auto pending=pendingNativeCreditsLocked(false);
            if(!pending.ok())return failed(pending.error,"pending_list_unavailable");
            if(std::count(pending.value.begin(),pending.value.end(),expected)!=1)
                return failed(FfiOperationError_InvalidArgument,"pending_credit_changed");
        }
        FfiBytes32 payer{};
        if(!hexToBytes32(payer_hex,&payer))
            return failed(FfiOperationError_InvalidArgument,"invalid_fee_payer");
        FfiFeeParams params{};bool allow_revert=false;std::string parse_error;
        if(!jsonToFeeParams(fee_json,&params,&allow_revert,&parse_error)||
           allow_revert||params.tip||params.has_refund_to||!params.has_payer||
           !params.payer_is_public||std::memcmp(params.payer.data,payer.data,32)!=0||
           (!dry_run&&(!params.has_gas_limit||!params.has_max_fee)))
            return failed(FfiOperationError_InvalidArgument,"invalid_receipt_fee_terms");
        if(expected.token()){
            if(!observed)
                return failed(FfiOperationError_InvalidArgument,"token_receipt_context_changed");
            // Packed bytes are derived from the exact canonical ELF and pinned
            // image only, never from a caller. Fresh on-chain artifact bytes
            // are checked at each observation, including after every new head.
            if(receipt_packed_.empty()){
                OwnedPrivateObservation tmp;tmp.elf=observed->elf;
                auto catalog=ownedPrivateCatalogLocked(tmp);
                if(!catalog)return failed(FfiOperationError_InvalidArgument,"token_receipt_catalog_unavailable");
                receipt_packed_=std::move(*catalog);
            }
        }
        FieldExactReceiptRequest request{};
        request.position=expected.position;request.dry_run=dry_run;
        FfiBytes32 commitment{},sender{},recipient{},published{},nullifier_hash{};
        const auto amount=detail::parseU128Decimal(expected.amount);
        if(!amount||!*amount||!hexToBytes32(expected.publication_commitment,&commitment)||!hexToBytes32(expected.receipt_nullifier_hash,&nullifier_hash)||
           !hexToBytes32(expected.sender,&sender)||!hexToBytes32(expected.recipient,&recipient)||
           !hexToBytes32(expected.published_to,&published)||params.has_gas_limit!=params.has_max_fee)
            return failed(FfiOperationError_InvalidArgument,"pending_credit_changed");
        std::memcpy(request.commitment,commitment.data,32);std::memcpy(request.receipt_nullifier_hash,nullifier_hash.data,32);
        std::memcpy(request.from_account,sender.data,32);std::memcpy(request.to_account,published.data,32);
        std::memcpy(request.recipient,recipient.data,32);std::memcpy(request.payer,payer.data,32);
        std::vector<uint8_t> bytes(expected.token()?49:17,0);
        if(expected.token()){
            FfiBytes32 program{},definition{},image{};
            if(!hexToBytes32(expected.program,&program)||!hexToBytes32(expected.definition,&definition)||
               !hexToBytes32(std::string(kTokenDeployment.image),&image))
                return failed(FfiOperationError_InvalidArgument,"token_receipt_context_changed");
            std::memcpy(request.from_program,program.data,32);std::memcpy(request.to_program,program.data,32);
            std::memcpy(request.definition,definition.data,32);std::memcpy(request.image,image.data,32);
            std::memcpy(bytes.data()+1,definition.data,32);
            request.packed_program=receipt_packed_.data();request.packed_program_len=receipt_packed_.size();
            for(unsigned n=0;n<16;++n)bytes[33+n]=request.amount[n]=uint8_t(*amount>>(8*n));
            if(programArtifactSha256(bytes)!=expected.message_hash)
                return failed(FfiOperationError_InvalidArgument,"token_receipt_message_changed");
        }else{
            bytes[0]=1;for(unsigned n=0;n<16;++n)bytes[n+1]=request.amount[n]=uint8_t(*amount>>(8*n));
        }
        request.message=bytes.data();request.message_len=bytes.size();
        if(params.has_gas_limit){
            if(params.gas_limit>UINT64_MAX-field::kPrivateVerifyGas)
                return failed(FfiOperationError_InvalidArgument,"invalid_receipt_fee_terms");
            request.gas=params.gas_limit+field::kPrivateVerifyGas;
            std::memcpy(request.max_fee,params.max_fee.data,16);
        }
        if(expected.token()&&!receiptObservationCurrentLocked(*observed))
            return failed(FfiOperationError_InvalidArgument,"token_receipt_head_changed");
        FieldSendResult raw{};
        const auto transport=field_session_receive_exact(handle_,&request,&raw);
        const auto code=rust::stockCode(transport,raw);
        rust::SendView view(raw);
        if(transport==FIELD_SESSION_POISONED||!leaseUsableLocked())poisoned_=true;
        const auto payload=rust::transferJson(view,code,"native receipt: wallet FFI error ");
        // Only a successfully returned unsigned report can certify no
        // submission here. A malformed/failed ABI remains indeterminate.
        if(expected.token()&&dry_run&&code==FfiOperationError_Success&&raw.is_dry_run&&!raw.has_hash&&!poisoned_){
            const auto j=nlohmann::json::parse(payload,nullptr,false);
            if(j.is_object()&&j.contains("dry_run")&&j["dry_run"].is_object()&&
                (j["dry_run"].value("fee_state",nlohmann::json{})!=feeStateToJson(observed->fee_state)||
                !receiptObservationCurrentLocked(*observed)))
                return failed(FfiOperationError_InvalidArgument,"token_receipt_head_changed");
        }
        return {code,payload,true,!poisoned_};

    }

    // Internal transport primitive. Future Field integration must obtain
    // EligibleExecution and durable attempt authorization before dry_run=false.
    // Public review is deliberately excluded: pinned public dry_run signs.
    TransferReply native(NativeRoute route,const std::string& from_hex,
                         const std::string& destination,const std::string& amount_hex,
                         const std::string& fee_json,bool dry_run) {
        std::lock_guard guard(mutex_);
        using namespace marshalling;
        auto failed = [&](FfiOperationError e,std::string why,bool attempted=false) {
            return TransferReply{e,transferResultToJson(nullptr,why),attempted,handle_&&!poisoned_};
        };
        if (!handle_||poisoned_||restore_allowed_||!leaseUsableLocked()) return failed(FfiOperationError_WalletNotInitialized,"wallet_session_unavailable");
        if (dry_run && route==NativeRoute::Public)
            return failed(FfiOperationError_NotSupported,"public_signing_dry_run_forbidden");
        FfiBytes32 from{},to{};
        std::uint8_t amount[16]{};
        if (!hexToBytes32(from_hex,&from)||!hexToU128(amount_hex,&amount))
            return failed(FfiOperationError_InvalidArgument,"invalid native transfer arguments");
        const bool foreign=route==NativeRoute::ShieldForeign||route==NativeRoute::PrivateForeign;
        FieldNativeRequest request{};
        std::memcpy(request.from,from.data,32);std::memcpy(request.amount,amount,16);
        request.source_public=route==NativeRoute::Public||route==NativeRoute::ShieldOwned||route==NativeRoute::ShieldForeign;
        if (foreign) {
            auto keys=field::parsePrivateRecipientKeys(destination);
            FfiBytes32 npk{};std::vector<uint8_t> vpk;
            if(!keys||!hexToBytes32(keys->npk_hex,&npk)||!hexToBytes(keys->vpk_hex,vpk,1184)||vpk.size()!=1184)
                return failed(FfiOperationError_InvalidArgument,"invalid foreign recipient keys");
            request.recipient_kind=2;std::memcpy(request.npk,npk.data,32);std::memcpy(request.vpk,vpk.data(),1184);
        } else if (!hexToBytes32(destination,&to)) {
            return failed(FfiOperationError_InvalidArgument,"invalid recipient");
        } else {
            request.recipient_kind=(route==NativeRoute::ShieldOwned||route==NativeRoute::PrivateOwned)?1:0;
            std::memcpy(request.to,to.data,32);
        }
        FfiFeeParams params{};bool allow_revert=false;std::string parse_error;
        if (!fee_json.empty() && !jsonToFeeParams(fee_json,&params,&allow_revert,&parse_error))
            return failed(FfiOperationError_InvalidArgument,parse_error);
        if (allow_revert||params.tip!=0)
            return failed(FfiOperationError_InvalidArgument,"unapproved revert or tip");
        const bool shielding=route==NativeRoute::ShieldOwned||route==NativeRoute::ShieldForeign;
        if (params.has_refund_to)
            return failed(FfiOperationError_InvalidArgument,"unapproved refund destination");
        if (route==NativeRoute::Public) {
            if(params.has_payer)return failed(FfiOperationError_InvalidArgument,"unexpected public fee payer override");
            // Native public transfer is unmetered. Field's approved maximum
            // deliberately has no gas field; make its implicit zero explicit.
            if(params.has_gas_limit&&params.gas_limit!=0)
                return failed(FfiOperationError_InvalidArgument,"native public gas must be zero");
            params.has_gas_limit=true;
            params.gas_limit=0;
        } else {
            // Preserve Field's source-pays policy across all privacy routes, including foreign shield.
            if(!params.has_payer||params.payer_is_public!=shielding||
                std::memcmp(params.payer.data,from.data,32)!=0)
                return failed(FfiOperationError_InvalidArgument,"fee payer must equal reviewed sender and route");
            if(!shielding&&(params.has_gas_limit||params.has_max_fee))
                return failed(FfiOperationError_InvalidArgument,"private reserve cannot be a public fee cap");
        }
        // Public-funded submission must carry the reviewed explicit cap and gas.
        if (!dry_run && (route==NativeRoute::Public||route==NativeRoute::ShieldOwned||route==NativeRoute::ShieldForeign)
            && (!params.has_gas_limit||!params.has_max_fee))
            return failed(FfiOperationError_InvalidArgument,"approved public fee terms required");
        FieldSendResult raw{};
        const auto opts=rust::options(params,dry_run);
        const auto transport=field_session_native_send(handle_,&request,&opts,&raw);
        const auto e=rust::stockCode(transport,raw);
        rust::SendView view(raw);
        if(transport==FIELD_SESSION_POISONED||!leaseUsableLocked())poisoned_=true;
        return {e,rust::transferJson(view,e,"native transfer: wallet FFI error "),true,!poisoned_};

    }

    // Internal typed token candidate. No module/SDK route calls it.
    // Immutable registered program evidence must originate in the trusted
    // wallet review, not in an application-supplied payload.
    TransferReply submitReviewedTokenPublic(const token_review::Intent& review,
        const std::string& approved_digest,const token_review::Intent& fresh_intent,
        const generic_approval::FreshQuote& fresh,bool registry_binding_verified,
        const std::filesystem::path& wallet_dir,const std::function<bool()>& pending_context,bool risk_acknowledged=false) {
        const auto root_digest=generic_approval::digest(review.root);
        if (!root_digest || token_review::refusal(review,approved_digest,fresh_intent,fresh,
            false,true,registry_binding_verified,risk_acknowledged))
            return {FfiOperationError_InvalidArgument,"{}",false,isOpen()};
        return submitGenericImpl(review.root,*root_digest,fresh,false,true,[&](){
            return pending_context&&pending_context()&&
                token_review::recordAttempt(wallet_dir,review,approved_digest,fresh_intent,
                    fresh,true,registry_binding_verified,risk_acknowledged);
        }, &review, &wallet_dir);
    }

    // No signing or dispatch on this quote path. The trusted caller must
    // durably mark an in-progress preview before the ABI invocation; if the
    // result is unverifiable it must not clear the marker or allow retry.
    // current() must also attest the independently verified active zone,
    // wallet, request and session generation; it is never provider input.
    OwnedPrivateQuoteReply quoteOwnedPrivateToken(
        const token_review::OwnedPrivateRequest& request,unsigned buffer_percent,
        const std::function<bool()>& current,
        const std::function<bool()>& begin_unsigned_preview) {
        std::lock_guard guard(mutex_);
        return ownedPrivateQuoteLocked(request,buffer_percent,nullptr,current,
                                       begin_unsigned_preview).reply;
    }

    // Internal only: one exact user approval, one fresh stock unsigned quote,
    // one durable attempt marker and at most one proven submission. Caller
    // callbacks MUST be wallet-context/journal only (no recursive Session RPC).
    OwnedPrivateDispatchReply submitReviewedOwnedPrivateToken(
        const token_review::OwnedPrivateIntent& reviewed,const std::string& approved_digest,
        const std::function<bool()>& current,
        const std::function<bool()>& begin_unsigned_recheck,
        const std::function<bool()>& consume_approval,bool risk_acknowledged=false) {
        std::lock_guard guard(mutex_);
        OwnedPrivateDispatchReply out;
        const auto expected=token_review::digest(reviewed);
        const auto request=token_review::requestForReview(reviewed);
        if(!expected||*expected!=approved_digest||!request||!current||!current()||
           !consume_approval||!leaseOpenLocked()||
           (reviewed.trust.category==token_review::kMutableTestnet&&!risk_acknowledged)) {
            out.submission=ownedPrivateFailure("token_approval_mismatch");return out;
        }
        // Final shared nonce reservation is atomic; a previous attempt on
        // either route cannot authorize another dispatch.
        auto prepared=ownedPrivateQuoteLocked(*request,0,&reviewed,current,begin_unsigned_recheck);
        out.recheck=std::move(prepared.reply);
        if(!out.recheck.review||!out.recheck.operation.session_usable||!current()) {
            out.submission=ownedPrivateFailure("token_review_changed");return out;
        }
        if(const auto why=token_review::refusal(reviewed,approved_digest,*out.recheck.review,
               out.recheck.fresh,false,true,true,risk_acknowledged)){
            out.recheck.refusal=why;
            out.submission=ownedPrivateFailure("token_review_changed");return out;
        }
        // The same locked session and exact catalog/actor snapshots used in
        // the recheck are passed to submission. User approval is consumed only
        // after those checks and before the shared nonce barrier/FFI dispatch.
        const auto barrier=[&](){
            return current()&&consume_approval()&&
                token_review::recordAttempt(storage_dir_,reviewed,approved_digest,
                    *out.recheck.review,out.recheck.fresh,true,true,risk_acknowledged);
        };
        out.submission=invokeOwnedPrivateLocked(prepared,reviewed.root.gas_limit,
            reviewed.root.approved_maximum,false,barrier);
        if(!out.submission.attempted)return out;
        auto reply=nlohmann::json::parse(out.submission.payload,nullptr,false);
        const auto hash=reply.is_object()?reply.value("tx_hash",std::string{}):std::string{};
        const bool recorded=isProgramCallId(hash)&&token_review::recordSubmissionHash(storage_dir_,reviewed,hash);
        if(!recorded||!reply.is_object()||!reply.value("success",false)||!out.submission.session_usable||
           !token_review::tokenSubmittedFeeMatchesReview(reviewed.root,reply)) {
            out.submission.error=FfiOperationError_InternalError;
            out.submission.payload=nlohmann::json{{"success",false},{"tx_hash",hash},
                {"error","token_result_unverified"},{"is_dry_run",false}}.dump();
        }
        return out;
    }

    bool associatedTokenRuntimeAvailable() {
        std::lock_guard guard(mutex_);return leaseUsableLocked()&&!restore_allowed_&&
            zone_==kTokenDeployment.zone&&generic_approval::packagedQuoteHelper().has_value();
    }
    std::optional<std::string> getAssociatedPublicHolding(const std::string& owner,const std::string& definition);
    std::optional<token_review::AssociatedOwnerAuthority> getAssociatedOwnerAuthority(const std::string& owner);
    AssociatedTokenQuoteReply quoteAssociatedToken(const AssociatedTokenRequest&,unsigned,const std::function<bool()>& current);
    AssociatedTokenDispatchReply submitAssociatedToken(const token_review::AssociatedIntent&,const std::string& approved,
        const std::function<bool()>& current,
        const std::function<bool(const token_review::AssociatedIntent&,const generic_approval::FreshQuote&)>& consume,bool mutable_ack=false);

    bool associatedPrivateTokenRuntimeAvailable(){return associatedTokenRuntimeAvailable();}
    AssociatedPrivateQuoteReply quoteAssociatedPrivateToken(const AssociatedPrivateRequest&,unsigned,
        const std::function<bool()>& current,const std::function<bool()>& preview);
    AssociatedPrivateDispatchReply submitAssociatedPrivateToken(const token_review::AssociatedPrivateIntent&,const std::string& link,
        const std::string& approved,const std::function<bool()>& current,const std::function<bool()>& preview,
        const std::function<bool(const token_review::AssociatedPrivateIntent&,const token_review::AssociatedPrivateFreshQuote&)>& consume,bool mutable_ack=false);

    bool foreignTokenRuntimeAvailable() {
        std::lock_guard guard(mutex_);return leaseUsableLocked()&&generic_approval::packagedQuoteHelper().has_value();
    }
    std::optional<nlohmann::json> verifyForeignTokenReceiveRequest(const std::string& link,const std::string& definition,FieldSessionStatus* status=nullptr);
    ForeignPrivateQuoteReply quoteForeignPrivateToken(const ForeignTokenRequest& request,unsigned buffer,
        const std::function<bool()>& current,const std::function<bool()>& preview);
    ForeignPrivateDispatchReply submitForeignPrivateToken(const token_review::ForeignPrivateIntent& review,const std::string& link,
        const std::string& approved,const std::function<bool()>& current,const std::function<bool()>& preview,
        const std::function<bool(const token_review::ForeignPrivateIntent&,const token_review::ForeignPrivateFreshQuote&)>& consume,bool mutable_ack=false);
    ReceiveLinkQuoteReply quoteReceiveLink(const ReceiveLinkRequest& request,unsigned buffer,
        const std::function<bool()>& current,const std::function<bool()>& preview);
    ReceiveLinkDispatchReply submitReceiveLink(const token_review::ReceiveLinkIntent& review,const std::string& approved,
        const std::function<bool()>& current,const std::function<bool()>& preview,
        const std::function<bool(const token_review::ReceiveLinkIntent&,const token_review::ReceiveLinkFreshQuote&)>& consume,bool mutable_ack=false);
    std::optional<ReceiveLinkCaptureReply> captureReceiveLink(const token_review::ReceiveLinkIntent& review,const std::string& tx_hash,FieldSessionStatus* status=nullptr);
    std::optional<std::string> getReceiveLink(const std::string& holder,const std::string& definition,const std::string& storedLink,FieldSessionStatus* status=nullptr);
    std::optional<std::string> recoverReceiveLink(const std::string& holder,const std::string& definition,FieldSessionStatus* status);
    bool recoveredReceiveLinkSaved(const std::string& holder,const std::string& definition);
    TransferReply submitGeneric(const generic_approval::Review& review,
        const std::string& approved_digest,const generic_approval::FreshQuote& fresh,
        bool approval_consumed,bool pending,const std::function<bool()>& begin_attempt) {
        return submitGenericImpl(review,approved_digest,fresh,approval_consumed,pending,begin_attempt);
    }

private:
    struct AssociatedPrepared {
        AssociatedTokenQuoteReply reply;std::vector<uint8_t> ata_packed,token_packed;
        std::string balance;FfiFeeState state{};uint64_t height=0;uint8_t head[32]{};
    };
    std::optional<std::string> associatedPublicHoldingLocked(const std::string&,const std::string&);
    std::optional<token_review::AssociatedOwnerAuthority> associatedOwnerAuthorityLocked(const std::string& owner);
    AssociatedPrepared associatedQuoteLocked(const AssociatedTokenRequest&,unsigned,const token_review::AssociatedIntent*,const std::function<bool()>&);
    TransferReply associatedInvokeLocked(const AssociatedPrepared&,bool,uint64_t,const std::string&,const std::function<bool()>&);
    std::optional<std::vector<uint8_t>> ataCatalogLocked(const std::vector<uint8_t>&);
    struct AssociatedPrivatePrepared {
        AssociatedPrivateQuoteReply reply;std::vector<uint8_t> ata_packed,token_packed;
        FieldTokenReceiveEvidence evidence{};std::string balance;FfiFeeState state{};uint64_t height=0;uint8_t head[32]{};
    };
    AssociatedPrivatePrepared associatedPrivateQuoteLocked(const AssociatedPrivateRequest&,unsigned,const token_review::AssociatedPrivateIntent*,
        const std::function<bool()>&,const std::function<bool()>&);
    TransferReply associatedPrivateInvokeLocked(const AssociatedPrivatePrepared&,const AssociatedPrivateRequest&,bool,uint64_t,const std::string&,const std::function<bool()>&);
    struct TokenCommonObservation {token_review::TokenTrust trust;std::vector<uint8_t> packed;};
    struct ForeignPrepared {ForeignPrivateQuoteReply reply;FieldTokenReceiveEvidence evidence{};std::vector<uint8_t> packed;std::string balance;FfiFeeState state{};};
    struct LinkPrepared {ReceiveLinkQuoteReply reply;std::vector<uint8_t> packed;std::string balance;FfiFeeState state{};};
    std::optional<TokenCommonObservation> tokenCommonLocked(const std::function<bool()>& current,bool need_packed);
    std::optional<FieldTokenReceiveVerify> receiveVerifyLocked(const std::string& link,const std::string& definition,const token_review::TokenTrust& trust);
    std::optional<FieldTokenReceiveEvidence> verifyLinkLocked(const std::string& link,const std::string& definition,const token_review::TokenTrust& trust,const token_review::ForeignPrivateIntent* anchor=nullptr,FieldSessionStatus* verification_status=nullptr);
    ForeignPrepared foreignQuoteLocked(const ForeignTokenRequest&,unsigned,const token_review::ForeignPrivateIntent*,const std::function<bool()>&,const std::function<bool()>&);
    TransferReply foreignInvokeLocked(const ForeignPrepared&,const ForeignTokenRequest&,bool,uint64_t,const std::string&,const std::function<bool()>&);
    LinkPrepared linkQuoteLocked(const ReceiveLinkRequest&,unsigned,const token_review::ReceiveLinkIntent*,const std::function<bool()>&,const std::function<bool()>&);
    TransferReply linkInvokeLocked(const LinkPrepared&,const ReceiveLinkRequest&,bool,uint64_t,const std::string&,const std::function<bool()>&);
    struct OwnedPrivateObservation {
        token_review::OwnedPrivateIntent intent;
        std::string balance;
        FfiFeeState fee_state{};
        std::vector<uint8_t> elf;
    };
    struct OwnedPrivatePrepared {
        OwnedPrivateQuoteReply reply;
        OwnedPrivateObservation observed;
        std::vector<uint8_t> catalog_binary;
    };

    TransferReply ownedPrivateFailure(const char* code) const {
        return {FfiOperationError_InvalidArgument,
            nlohmann::json{{"success",false},{"tx_hash",""},{"error",code},
                {"is_dry_run",false}}.dump(),false,handle_&&!poisoned_};
    }

    // Public header/segment/registry reads only. Bound before serialization.
    std::optional<std::string> ownedPrivatePublicReadLocked(std::string_view address) {
        using namespace marshalling;
        FfiBytes32 id{};FfiAccount a{};
        if(!hexToBytes32(std::string(address),&id)||
           rust::publicAccount(handle_,&id,&a)!=FfiOperationError_Success)
            return std::nullopt;
        struct Free {FfiAccount* p;~Free(){rust::freeAccount(p);}} free{&a};
        if((a.actor_states_len&&!a.actor_states)||a.actor_states_len>256)return std::nullopt;
        size_t size=0;
        for(size_t n=0;n<a.actor_states_len;++n){
            const auto& actor=a.actor_states[n];
            if((actor.data_len&&!actor.data)||actor.data_len>512*1024-size)return std::nullopt;
            size+=actor.data_len;
        }
        return ffiAccountToJson(a).dump();
    }

    struct OwnedPrivateActor {
        std::string nonce;
        std::vector<uint8_t> data;
    };
    std::optional<OwnedPrivateActor> ownedPrivateActorLocked(
        const FfiBytes32& account,const FfiBytes32& program,bool is_public,bool allow_absent=false) {
        FfiAccount a{};
        const auto code=is_public?rust::publicAccount(handle_,&account,&a):
            rust::privateAccount(handle_,&account,&a);
        if(code!=FfiOperationError_Success)return std::nullopt;
        struct Free {FfiAccount* p;~Free(){rust::freeAccount(p);}} free{&a};
        if((a.actor_states_len&&!a.actor_states)||a.actor_states_len>256)return std::nullopt;
        OwnedPrivateActor out{marshalling::u128LeToDecimal(a.nonce.data),{}};
        bool found=false;
        for(size_t n=0;n<a.actor_states_len;++n){
            const auto& actor=a.actor_states[n];
            if(std::memcmp(actor.program.data,program.data,32))continue;
            if(found||!actor.data||!actor.data_len||actor.data_len>128*1024)return std::nullopt;
            found=true;out.data.assign(actor.data,actor.data+actor.data_len);
        }
        return (found||allow_absent)?std::optional<OwnedPrivateActor>(std::move(out)):std::nullopt;
    }

    bool ownedPrivateSyncLocked(const FfiFeeState& fee) {
        uint64_t tip=0,synced=0;
        // Recipient state must reflect the same settled head as fee data.
        // No automatic syncing or inferred freshness in this review path.
        return fee.height&&
            rust::tip(handle_,&tip)==FfiOperationError_Success&&
            rust::synced(handle_,&synced)==FfiOperationError_Success&&
            tip==fee.height&&synced==tip;
    }

    bool tokenReceiptRuntimeAvailableLocked()const {
        return leaseUsableLocked()&&generic_approval::packagedFieldHelper("field-read-receipt").has_value();
    }
    struct TokenReceiptObservation {
        nlohmann::json terms;
        std::vector<uint8_t> elf;
        FfiFeeState fee_state{};
        NativePendingCredit credit;
        std::string payer;
        uint64_t height=0;
        uint8_t head[32]{};
    };
    bool receiptObservationCurrentLocked(const TokenReceiptObservation& obs){
        FfiFeeState now{};uint64_t height=0,synced=0;uint8_t head[32]{};
        return leaseUsableLocked()&&!poisoned_&&!restore_allowed_&&
            rust::feeState(handle_,&now)==FfiOperationError_Success&&
            marshalling::feeStateToJson(now)==marshalling::feeStateToJson(obs.fee_state)&&
            field_session_head_identity(handle_,&height,&head)==FIELD_SESSION_SUCCESS&&height==obs.height&&
            std::memcmp(head,obs.head,32)==0&&rust::synced(handle_,&synced)==FfiOperationError_Success&&synced==height;
    }
    std::optional<TokenReceiptObservation> observeTokenReceiptLocked(
        const NativePendingCredit& credit,const std::string& payer_hex,std::string& refusal) {
        using namespace marshalling;
        if(!handle_||poisoned_||restore_allowed_||!leaseUsableLocked()||!credit.token()||
            zone_!=kTokenDeployment.zone||credit.program!=kTokenDeployment.program||
            !isProgramCallId(credit.message_hash)||!isProgramCallId(credit.publication_commitment)||!isProgramCallId(credit.published_to)||!isProgramCallId(credit.receipt_nullifier_hash)||scope_hash_.empty())return std::nullopt;
        char* ep=rust::sequencer(handle_);
        if(!ep)return std::nullopt;
        struct EndpointFree{char* p;~EndpointFree(){field_session_free_string(p);}} free_ep{ep};
        const std::string endpoint(ep);
        if(!receiptEndpointPinned(zone_,endpoint.ends_with('/')?endpoint.substr(0,endpoint.size()-1):endpoint))return std::nullopt;
        FfiBytes32 recipient{},payer{},program{},definition{},zero{};
        if(!hexToBytes32(credit.recipient,&recipient)||!hexToBytes32(payer_hex,&payer)||
            !hexToBytes32(credit.program,&program)||!hexToBytes32(credit.definition,&definition))return std::nullopt;
        FfiFeeState before{};
        refusal="token_receipt_sync_stale";
        if(rust::feeState(handle_,&before)!=FfiOperationError_Success||!ownedPrivateSyncLocked(before))return std::nullopt;
        refusal="token_receipt_payer_unverified";
        FfiAccountList accounts{};
        if(rust::listAccounts(handle_,&accounts)!=FfiOperationError_Success)return std::nullopt;
        struct FreeList{FfiAccountList* p;~FreeList(){rust::freeAccounts(p);}} free_list{&accounts};
        if((accounts.count&&!accounts.entries)||accounts.count>100000)return std::nullopt;
        size_t recipient_count=0,payer_count=0;bool correct=true;
        for(size_t i=0;i<accounts.count;++i){const auto& a=accounts.entries[i];
            if(!std::memcmp(a.account_id.data,recipient.data,32)){++recipient_count;correct&=!a.is_public;}
            if(!std::memcmp(a.account_id.data,payer.data,32)){++payer_count;correct&=a.is_public;}
            if(!a.is_public&&!std::memcmp(a.account_id.data,definition.data,32))correct=false;}
        FfiSigningKeyState key{};
        if(!correct||recipient_count!=1||payer_count!=1||
           rust::initialKey(handle_,&payer,&key)!=FfiOperationError_Success||
           key.key_type!=FfiKeyType_Schnorr)return std::nullopt;
        // The batch API returns fresh untruncated accounts only if the
        // sequencer head identity is identical before and after concurrent
        // reads. Use exact public artifact bytes (not display evidence cache)
        // and re-run the entire canonical trust verifier at this same head.
        // A missing/malformed/oversized account fails closed.
        refusal="token_receipt_artifact_unverified";
        const auto pin=activeProgramRegistryPin();
        std::vector<std::string> ids{std::string(pin.program),credit.program};
        for(auto id:kTokenSegments)ids.emplace_back(id);
        const auto snapshot=displayPublicAccountsLocked(ids);
        if(!snapshot||snapshot->accounts.size()!=ids.size())return std::nullopt;
        refusal="token_receipt_head_changed";
        if(snapshot->height!=before.height)return std::nullopt;
        refusal="token_receipt_artifact_unverified";
        const auto read=[&](std::string_view address)->std::optional<std::string>{
            auto found=snapshot->accounts.find(std::string(address));
            return found==snapshot->accounts.end()?std::nullopt:std::optional(found->second);
        };
        const auto current=[&](){return handle_&&!poisoned_&&!restore_allowed_&&leaseUsableLocked();};
        const auto attestation=token_review::verifyCanonicalTokenTrust(zone_,credit.program,read,current);
        if(!attestation||!tokenDeploymentHeaderImmutable(attestation->lookup.target_header_hex).has_value())return std::nullopt;
        std::vector<uint8_t> elf;
        if(!hexToBytes(attestation->elf_hex,elf,static_cast<int>(kTokenDeployment.user_elf_size))||
            programArtifactSha256(elf)!=kTokenDeployment.user_elf_sha256)return std::nullopt;
        refusal="token_receipt_holding_unverified";
        const auto holder=ownedPrivateActorLocked(recipient,program,false);
        const auto def=ownedPrivateActorLocked(definition,program,true);
        if(!holder||!def||!decodeTokenDefinition(def->data,TokenDefinitionLayout::ActorV04))return std::nullopt;
        const auto expected=tokenReceiptExpectedBalance(credit,holder->data);
        const auto holding=decodeTokenHolding(holder->data,TokenHoldingLayout::ActorV04);
        if(!expected||!holding)return std::nullopt;
        refusal="token_receipt_payer_unverified";
        const auto payer_state=ownedPrivateActorLocked(payer,zero,true,true);
        FfiU128 native{};FfiFeeState after{};
        if(!payer_state||rust::balance(handle_,&payer,true,&native.data)!=FfiOperationError_Success)return std::nullopt;
        refusal="token_receipt_head_changed";
        uint64_t height=0;uint8_t head[32]{};
        if(rust::feeState(handle_,&after)!=FfiOperationError_Success||
           feeStateToJson(before)!=feeStateToJson(after)||!ownedPrivateSyncLocked(after)||!current()||
           field_session_head_identity(handle_,&height,&head)!=FIELD_SESSION_SUCCESS||height!=snapshot->height||
           bytesToHex(head,32)!=snapshot->hash)return std::nullopt;
        TokenReceiptObservation out{{
            {"scopeHash",scope_hash_},{"zone",zone_},{"position",std::to_string(credit.position)},
            {"recipient",credit.recipient},{"sender",credit.sender},{"program",credit.program},
            {"definition",credit.definition},{"amount",credit.amount},{"messageHash",credit.message_hash},
            {"publicationCommitment",credit.publication_commitment},{"publishedTo",credit.published_to},{"receiptNullifierSha256",credit.receipt_nullifier_hash},
            {"recipientNonce",holder->nonce},{"recipientState",programArtifactSha256(holder->data)},
            {"definitionState",programArtifactSha256(def->data)},{"balanceBefore",tokenQuantityDecimal(holding->quantity_le)},
            {"balanceAfter",*expected},{"payer",payer_hex},{"payerNonce",payer_state->nonce},
            {"payerBalance",u128LeToDecimal(native.data)},{"trust",token_review::tokenTrustJson(attestation->trust,zone_,credit.program)}},
            std::move(elf),after,credit,payer_hex,height,{}};
        std::memcpy(out.head,head,32);
        refusal.clear();
        return out;
    }

    std::optional<OwnedPrivateObservation> observeOwnedPrivateLocked(
        const token_review::OwnedPrivateRequest& request,const std::function<bool()>& current,
        std::string& refusal) {
        using namespace marshalling;
        refusal="token_context_unverified";
        using namespace token_review;
        if(!handle_||poisoned_||restore_allowed_||!leaseOpenLocked()||!current||!current()||
           request.scope_hash!=scope_hash_||request.zone!=zone_||zone_!=kTokenDeployment.zone||
           !request.request_id||!request.session_generation||
           !validOwnedPrivateCallerKey(request.caller_key)||!privateTokenRoute(request.route))return std::nullopt;
        const bool private_source=privateSourceRoute(request.route), private_dest=tokenRecipientPrivate(request.route);
        char* endpoint=rust::sequencer(handle_);
        if(!endpoint)return std::nullopt;
        struct EndpointFree {char* p;~EndpointFree(){field_session_free_string(p);}} endpoint_free{endpoint};
        const std::string address(endpoint);
        const std::string normalized=address.ends_with('/')?address.substr(0,address.size()-1):address;
        if(!receiptEndpointPinned(zone_,normalized))return std::nullopt;
        const bool initialize=privateInitializeRoute(request.route);
        if(initialize&&request.caller_key!="wallet:token")return std::nullopt;
        const auto plan=ownedPrivatePlan(request.route,request.source,request.recipient,
            request.definition,std::string(kTokenDeployment.program),request.amount_le16);
        if(!plan)return std::nullopt;
        FfiBytes32 sender{},recipient{},program{},definition{};
        if(!hexToBytes32(request.source,&sender)||!hexToBytes32(request.recipient,&recipient)||
           !hexToBytes32(std::string(kTokenDeployment.program),&program)||
           !hexToBytes32(request.definition,&definition))return std::nullopt;
        FfiFeeState before{};
        refusal="token_quote_fee_state_unavailable";
        if(rust::feeState(handle_,&before)!=FfiOperationError_Success)return std::nullopt;
        refusal="token_quote_private_sync_needed";
        if(!ownedPrivateSyncLocked(before))return std::nullopt;
        refusal="token_quote_account_unverified";
        FfiAccountList list{};
        if(rust::listAccounts(handle_,&list)!=FfiOperationError_Success)return std::nullopt;
        struct Free {FfiAccountList* p;~Free(){rust::freeAccounts(p);}} free{&list};
        if((list.count&&!list.entries)||list.count>100000)return std::nullopt;
        size_t source_count=0,dest_count=0;bool source_public=false,dest_private=false;
        bool definition_private=false;
        for(size_t n=0;n<list.count;++n){
            const auto& item=list.entries[n];
            if(!std::memcmp(item.account_id.data,sender.data,32)){
                ++source_count;source_public=item.is_public;
            }
            if(!std::memcmp(item.account_id.data,recipient.data,32)){
                ++dest_count;dest_private=!item.is_public;
            }
            if(!item.is_public&&!std::memcmp(item.account_id.data,definition.data,32))
                definition_private=true;
        }
        FfiSigningKeyState key{};
        if(source_count!=1||source_public==private_source||
           (private_dest?(dest_count!=1||!dest_private):(dest_private||dest_count>1))||definition_private||
           (!private_source&&(rust::initialKey(handle_,&sender,&key)!=FfiOperationError_Success||
           key.key_type!=FfiKeyType_Schnorr)))return std::nullopt;

        // The pinned registry, header and segment chain are read from this
        // wallet's actual RPC; neither a caller-provided catalog nor a claimed
        // registry boolean is accepted. Recheck the same chain at execution.
        auto read=[&](std::string_view address){return ownedPrivatePublicReadLocked(address);};
        refusal="token_deployment_unverified";
        const auto attestation=verifyCanonicalTokenTrust(zone_,kTokenDeployment.program,read,current);
        if(!attestation)return std::nullopt;
        std::vector<uint8_t> elf;
        if(!hexToBytes(attestation->elf_hex,elf,static_cast<int>(kTokenDeployment.user_elf_size))||
           programArtifactSha256(elf)!=kTokenDeployment.user_elf_sha256)return std::nullopt;
        refusal="token_quote_holding_unverified";
        auto source=ownedPrivateActorLocked(sender,program,!private_source,initialize);
        auto dest=ownedPrivateActorLocked(recipient,program,!private_dest);
        auto def=ownedPrivateActorLocked(definition,program,true);
        const auto transfer=decodeActorTransfer(plan->message);
        std::array<uint8_t,32> definition_id{};
        std::copy_n(definition.data,32,definition_id.begin());
        if(!source||!dest||!def||
           !decodeTokenDefinition(def->data,TokenDefinitionLayout::ActorV04)||
           (initialize?(!source->data.empty()||dest->data!=def->data):
               (!transfer||tokenTransferHoldingError(source->data,dest->data,definition_id,transfer->amount_le))))
            return std::nullopt;
        FfiU128 balance{};
        FfiFeeState after{};
        refusal="token_quote_balance_unavailable";
        if(rust::balance(handle_,&sender,!private_source,&balance.data)!=FfiOperationError_Success)return std::nullopt;
        refusal="token_quote_fee_state_unavailable";
        if(rust::feeState(handle_,&after)!=FfiOperationError_Success)return std::nullopt;
        refusal="token_quote_head_changed";
        if(feeStateToJson(before)!=feeStateToJson(after)||!ownedPrivateSyncLocked(after))return std::nullopt;
        refusal="token_context_unverified";
        if(!current())return std::nullopt;
        OwnedPrivateObservation out;
        auto& i=out.intent;
        i.root.identity={request.request_id,request.session_generation,request.caller_key,scope_hash_,
            zone_,request.source,std::string(kTokenDeployment.program),std::string(kTokenDeployment.image),
            std::string(kIdlSha256),loaderBytesHex(plan->message),source->nonce,
            programArtifactSha256(source->data)};
        i.definition=request.definition;i.recipient=request.recipient;i.amount_le16=request.amount_le16;
        i.route=request.route;i.payer=request.source;i.recipient_nonce=dest->nonce;i.recipient_state_hash=programArtifactSha256(dest->data);
        i.definition_state_hash=programArtifactSha256(def->data);
        i.trust=attestation->trust;i.header_sha256=i.trust.header_sha256;
        out.balance=u128LeToDecimal(balance.data);out.fee_state=after;out.elf=std::move(elf);
        return out;
    }

    static bool sameOwnedPrivateObservation(const OwnedPrivateObservation& a,
                                             const OwnedPrivateObservation& b) {
        const auto& x=a.intent;const auto& y=b.intent;
        return x.route==y.route&&x.root.identity==y.root.identity&&x.definition==y.definition&&x.recipient==y.recipient&&
            x.amount_le16==y.amount_le16&&x.payer==y.payer&&x.recipient_nonce==y.recipient_nonce&&
            x.recipient_state_hash==y.recipient_state_hash&&x.definition_state_hash==y.definition_state_hash&&
            x.header_sha256==y.header_sha256&&x.trust==y.trust&&a.balance==b.balance&&a.elf==b.elf&&
            marshalling::feeStateToJson(a.fee_state)==marshalling::feeStateToJson(b.fee_state);
    }

    std::optional<std::vector<uint8_t>> ownedPrivateCatalogLocked(const OwnedPrivateObservation& observed) {
        using namespace marshalling;
        const auto helper=generic_approval::packagedQuoteHelper();
        if(!helper||programArtifactSha256(observed.elf)!=kTokenDeployment.user_elf_sha256)
            return std::nullopt;
        const auto reply=generic_approval::runTrustedQuoteHelper(*helper,"",{
            {"format","field-token-private-catalog/1"},{"image",kTokenDeployment.image},
            {"user_elf",loaderBytesHex(observed.elf)}},"field-token-private-catalog/1");
        if(!reply||reply->size()!=4||!reply->contains("image")||!(*reply)["image"].is_string()||
           (*reply)["image"]!=kTokenDeployment.image||
           !reply->contains("binary")||!(*reply)["binary"].is_string())return std::nullopt;
        const auto hex=(*reply)["binary"].get<std::string>();
        std::vector<uint8_t> bin;
        if(hex.empty()||hex.size()%2||hex.size()>1024*1024||
           !hexToBytes(hex,bin,static_cast<int>(hex.size()/2))||loaderBytesHex(bin)!=hex)
            return std::nullopt;
        return bin;
    }

    TransferReply invokeOwnedPrivateLocked(const OwnedPrivatePrepared& prepared,
        uint64_t gas,const std::string& maximum,bool dry_run,const std::function<bool()>& barrier) {
        using namespace marshalling;
        const auto& i=prepared.observed.intent;
        const auto plan=token_review::ownedPrivatePlan(i.route,i.root.identity.signer,i.recipient,i.definition,
            i.root.identity.program,i.amount_le16);
        FfiBytes32 sender{},recipient{},program{},image{},segment{};
        if(!handle_||poisoned_||!plan||prepared.catalog_binary.empty()||
           !hexToBytes32(i.root.identity.signer,&sender)||!hexToBytes32(i.recipient,&recipient)||
           !hexToBytes32(i.root.identity.program,&program)||!hexToBytes32(i.root.identity.image,&image)||
           !hexToBytes32(std::string(kTokenSegments.front()),&segment)||i.payer!=i.root.identity.signer)
            return ownedPrivateFailure("token_context_unverified");
        const bool private_source=token_review::privateSourceRoute(i.route);
        const bool private_dest=token_review::tokenRecipientPrivate(i.route);
        FfiAccountMention mentions[3]{};
        if(private_source){mentions[0].identity.kind=FfiAccountIdentityKind_PrivateOwned;
            mentions[0].identity.account_id=sender;}
        else if(rust::identity(sender,true,&mentions[0].identity)!=FfiOperationError_Success)
            return ownedPrivateFailure("token_payer_identity_unavailable");
        struct IdentityFree {FfiAccountIdentity* p;~IdentityFree(){if(p)rust::freeIdentity(p);}} identity_free{private_source?nullptr:&mentions[0].identity};
        if(!private_source&&mentions[0].identity.kind!=FfiAccountIdentityKind_Public)
            return ownedPrivateFailure("token_software_signer_required");
        mentions[0].program_account_id=program;mentions[0].authorizes=true;
        mentions[1].identity.kind=private_dest?FfiAccountIdentityKind_PrivateOwned:FfiAccountIdentityKind_PublicNoSign;
        mentions[1].identity.account_id=recipient;mentions[1].program_account_id=program;
        mentions[1].authorizes=false;
        if(!private_source)mentions[2].identity=mentions[0].identity; // borrowed, freed exactly once
        mentions[2].authorizes=false; // zero native program, read-only payer balance
        FfiFeeParams params{};params.has_payer=true;params.payer=sender;params.payer_is_public=!private_source;
        if(private_source){
            if(!maximum.empty())return ownedPrivateFailure("token_fee_model_invalid");
        } else if(!maximum.empty()){
            const auto cap=detail::parseU128Decimal(maximum);
            if(!cap||!*cap||gas<kPrivateVerifyGas)return ownedPrivateFailure("token_fee_review_invalid");
            params.has_gas_limit=true;
            params.gas_limit=gas-kPrivateVerifyGas; // stock LEZ adds verification gas once
            params.has_max_fee=true;
            for(unsigned n=0;n<16;++n)params.max_fee.data[n]=uint8_t(*cap>>(8*n));
        } else if(!dry_run||gas) return ownedPrivateFailure("token_approval_required");
        const auto opts=rust::options(params,dry_run);
        std::vector<FieldMention> actor_rows;
        if(!rust::mentions(mentions,private_source?2:3,actor_rows))
            return ownedPrivateFailure("token_actor_shape_invalid");
        FieldDisclosedProgram disclosed{};
        std::memcpy(disclosed.account,program.data,32);std::memcpy(disclosed.image,image.data,32);
        disclosed.bytes=prepared.catalog_binary.data();disclosed.len=prepared.catalog_binary.size();
        FfiFeeState latest{};
        if(rust::feeState(handle_,&latest)!=FfiOperationError_Success||
           marshalling::feeStateToJson(latest)!=marshalling::feeStateToJson(prepared.observed.fee_state)||
           !ownedPrivateSyncLocked(latest)){
            return ownedPrivateFailure("token_quote_head_changed");
        }
        if(!barrier||!barrier())return ownedPrivateFailure("token_attempt_not_durable");
        FieldSendResult raw{};
        const auto transport=field_session_generic_private(handle_,actor_rows.data(),actor_rows.size(),0,
            plan->message.data(),plan->message.size(),&disclosed,&opts,&raw);
        const auto code=rust::stockCode(transport,raw);
        rust::SendView view(raw);
        const auto payload=ownedPrivateTokenResultToJson(&view.generic,code,dry_run,sender,private_source,
            size_t(private_source)+size_t(private_dest),true);
        if(transport==FIELD_SESSION_POISONED||!leaseUsableLocked())poisoned_=true;
        return {code,payload,true,!poisoned_};

    }

    OwnedPrivatePrepared ownedPrivateQuoteLocked(const token_review::OwnedPrivateRequest& request,
        unsigned buffer_percent,const token_review::OwnedPrivateIntent* pinned,
        const std::function<bool()>& current,const std::function<bool()>& preview_barrier) {
        OwnedPrivatePrepared p;
        p.reply.operation=ownedPrivateFailure("token_context_unverified");
        if(!preview_barrier||buffer_percent>1000)return p;
        auto observed=observeOwnedPrivateLocked(request,current,p.reply.refusal);
        if(!observed)return p;
        const bool private_source=token_review::privateSourceRoute(request.route);
        if(!token_review::tokenNonceAvailable(storage_dir_,observed->intent.root.identity,private_source)){
            p.reply.refusal="token_nonce_already_attempted";
            p.reply.operation=ownedPrivateFailure("token_nonce_already_attempted");return p;
        }
        auto catalog=ownedPrivateCatalogLocked(*observed);
        p.reply.refusal=catalog?"token_context_unverified":"token_quote_catalog_unavailable";
        if(!catalog||!current())return p;
        p.catalog_binary=std::move(*catalog);p.observed=std::move(*observed);
        p.observed.intent.catalog_sha256=programArtifactSha256(p.catalog_binary);
        if(pinned){
            // Refuse changed intent before calling even the unsigned FFI.
            auto compare=p.observed.intent;compare.root=pinned->root;
            compare.root.identity=p.observed.intent.root.identity;
            compare.native_claim_count=pinned->native_claim_count;
            compare.native_claim_amount=pinned->native_claim_amount;
            compare.accepts_reserve_and_claim_scope=pinned->accepts_reserve_and_claim_scope;
            if(token_review::canonicalTerms(compare)!=token_review::canonicalTerms(*pinned))return p;
        }
        p.reply.operation=invokeOwnedPrivateLocked(p,pinned?pinned->root.gas_limit:0,
            pinned?pinned->root.approved_maximum:std::string{},true,
            [&](){return current()&&preview_barrier();});
        if(!p.reply.operation.attempted){
            const auto failure=nlohmann::json::parse(p.reply.operation.payload,nullptr,false);
            if(failure.is_object()&&failure.value("error",std::string{})=="token_quote_head_changed")
                p.reply.refusal="token_quote_head_changed";
            return p;
        }
        if(!p.reply.operation.session_usable||p.reply.operation.error!=FfiOperationError_Success)return p;
        const auto quote=parseFeeReview(p.reply.operation.payload);
        const auto raw=nlohmann::json::parse(p.reply.operation.payload,nullptr,false);
        p.reply.refusal="token_quote_terms_invalid";
        if(!quote.review||!raw.is_object()||!raw.contains("dry_run")||!raw["dry_run"].is_object())return p;
        if(raw["dry_run"].value("fee_state",nlohmann::json{})!=marshalling::feeStateToJson(p.observed.fee_state)){
            p.reply.refusal="token_quote_head_changed";return p;
        }
        auto post=observeOwnedPrivateLocked(request,current,p.reply.refusal);
        if(!post)return p;
        if(marshalling::feeStateToJson(p.observed.fee_state)!=marshalling::feeStateToJson(post->fee_state)){
            p.reply.refusal="token_quote_head_changed";return p;
        }
        p.reply.refusal="token_quote_holding_changed";
        if(!sameOwnedPrivateObservation(p.observed,*post))return p;
        p.reply.refusal="token_quote_terms_invalid";
        auto i=p.observed.intent;
        uint64_t claim_count=0;std::string claim_amount="0";
        if(private_source){
            std::string count;
            if(!detail::read(raw["dry_run"],"claims",count,isU64Decimal)||
               !detail::read(raw["dry_run"],"swept",claim_amount,isU128Decimal))return p;
            claim_count=std::stoull(count);
        }
        if(!token_review::applyOwnedPrivateFeeQuote(i,*quote.review,p.observed.balance,buffer_percent,
            private_source?nullptr:pinned,claim_count,claim_amount)||
           i.root.gas_limit>p.observed.fee_state.max_gas_exec||
           i.root.wire_bytes>p.observed.fee_state.max_gas_stor)return p;
        auto next=private_source?std::optional<std::string>{i.root.reserve_at_head}:shieldingNextReserveCeiling(*quote.review);
        if(!next)return p;
        p.reply.next_reserve=*next;p.reply.review=i;p.reply.refusal.clear();
        p.reply.fresh={{i.root.identity,i.root.height,std::stoull(quote.review->report.cycles)+kPrivateVerifyGas,
            i.root.wire_bytes,i.root.reserve_at_head,p.observed.balance,true,true,true,true},
            true,true,true,true,true,true,private_source};
        return p;
    }

    // Internal, constrained generic submit. The fresh quote and authorization
    // facts come only from Field's trusted review path. No app can invoke this.
    // begin_attempt must durably consume the exact approval/journal request.
    TransferReply submitGenericImpl(const generic_approval::Review& review,
                                 const std::string& approved_digest,
                                 const generic_approval::FreshQuote& fresh,
                                 bool approval_consumed, bool pending,
                                 const std::function<bool()>& begin_attempt,
                                 const token_review::Intent* token=nullptr,
                                 const std::filesystem::path* token_wallet_dir=nullptr) {
        std::lock_guard guard(mutex_);
        using namespace marshalling;
        using field::detail::u128;
        auto fail=[&](FfiOperationError code,std::string why) {
            return TransferReply{code,genericTransactionResultToJson(nullptr,why),false,handle_&&!poisoned_};
        };
        if (!handle_||poisoned_||restore_allowed_||!leaseUsableLocked())return fail(FfiOperationError_WalletNotInitialized,"wallet_session_unavailable");
        if (auto why=generic_approval::refusal(review,approved_digest,fresh,approval_consumed,pending))
            return fail(FfiOperationError_InvalidArgument,why);
        const auto& id=review.identity;
        if(scope_hash_!=id.wallet_scope_hash||zone_!=id.zone)
            return fail(FfiOperationError_InvalidArgument,"generic_wallet_or_zone_changed");
        if(token && (!token_wallet_dir || *token_wallet_dir!=storage_dir_ ||
                    !leaseOpenLocked() || !token_review::canonicalTerms(*token)))
            return fail(FfiOperationError_InvalidArgument,"token_wallet_context_unverified");
        FfiBytes32 sender{},program{},counterparty{},token_definition{};
        if(!hexToBytes32(id.signer,&sender)||!hexToBytes32(id.program,&program))
            return fail(FfiOperationError_InvalidAccountId,"generic_account_or_program_invalid");
        if(token&&(!hexToBytes32(token->counterparty,&counterparty)||!hexToBytes32(token->definition,&token_definition)))
            return fail(FfiOperationError_InvalidAccountId,"token_counterparty_invalid");
        FfiBytes32 loader{};std::memset(loader.data,0xfe,32);
        FfiBytes32 upgrader{};std::memset(upgrader.data,0xfd,32);
        if (!std::memcmp(&program,&loader,32)||!std::memcmp(&program,&upgrader,32))
            return fail(FfiOperationError_NotSupported,"generic_system_program_forbidden");
        FfiAccountList list{};
        const auto list_code=rust::listAccounts(handle_,&list);
        if(list_code!=FfiOperationError_Success)return fail(list_code,"generic_inventory_unavailable");
        bool owned=false,counterparty_private=false;
        for(std::uintptr_t i=0;list.entries&&i<list.count;++i) {
            owned|=list.entries[i].is_public&&!std::memcmp(&list.entries[i].account_id,&sender,32);
            if(token) counterparty_private|=!list.entries[i].is_public&&
                (!std::memcmp(&list.entries[i].account_id,&counterparty,32)||!std::memcmp(&list.entries[i].account_id,&token_definition,32));
        }
        rust::freeAccounts(&list);
        if(!owned)return fail(FfiOperationError_KeyNotFound,"generic_signer_not_owned");
        if(counterparty_private)return fail(FfiOperationError_InvalidArgument,"token_counterparty_not_public");
        FfiSigningKeyState key{};
        if(rust::initialKey(handle_,&sender,&key)!=FfiOperationError_Success||key.key_type!=FfiKeyType_Schnorr)
            return fail(FfiOperationError_NotSupported,"generic_signer_key_type");
        FfiFeeState before{};
        if(rust::feeState(handle_,&before)!=FfiOperationError_Success||before.height!=fresh.height)
            return fail(FfiOperationError_NetworkError,"generic_quote_head_changed");
        FfiAccount owner_state{};
        auto code=rust::publicAccount(handle_,&sender,&owner_state);
        if(code!=FfiOperationError_Success)return fail(code,"generic_signer_state_unavailable");
        bool nonce_matches=u128LeToDecimal(owner_state.nonce.data)==id.nonce;
        std::string root_hash=field::sha256Hex(std::string_view{});
        bool root_seen=false,root_ok=true;
        std::vector<std::uint8_t> root_bytes;
        for(std::uintptr_t i=0;owner_state.actor_states&&i<owner_state.actor_states_len;++i){
            const auto& a=owner_state.actor_states[i];if(std::memcmp(&a.program,&program,32))continue;
            if(root_seen||a.data_len>128*1024||(a.data_len&&!a.data)){root_ok=false;break;}
            root_seen=true;
            if(a.data_len){
                root_hash=field::sha256Hex(std::string_view(reinterpret_cast<const char*>(a.data),a.data_len));
                if(token)root_bytes.assign(a.data,a.data+a.data_len);
            }
        }
        rust::freeAccount(&owner_state);
        if(!nonce_matches||!root_ok||root_hash!=id.root_state_hash)
            return fail(FfiOperationError_InvalidArgument,"generic_actor_state_changed");
        if(token) {
            FfiAccount other{};
            code=rust::publicAccount(handle_,&counterparty,&other);
            if(code!=FfiOperationError_Success)return fail(code,"token_counterparty_unavailable");
            bool found=false, valid=true;
            std::vector<std::uint8_t> other_bytes;
            for(std::uintptr_t i=0;other.actor_states&&i<other.actor_states_len;++i){
                const auto& a=other.actor_states[i];if(std::memcmp(&a.program,&program,32))continue;
                if(found||!a.data||!a.data_len||a.data_len>128*1024){valid=false;break;}
                found=true;other_bytes.assign(a.data,a.data+a.data_len);
            }
            rust::freeAccount(&other);
            if(!found||!valid||field::sha256Hex(std::string_view(
                reinterpret_cast<const char*>(other_bytes.data()),other_bytes.size()))!=token->counterparty_state_hash)
                return fail(FfiOperationError_InvalidArgument,"token_counterparty_state_changed");
            if(token->kind=="token_transfer"){
                FfiBytes32 definition{};
                const auto plan=field::buildTokenTransferPlan(id.signer,token->counterparty,
                    token->definition,id.program,token->amount_le16);
                const auto instruction=plan?field::decodeActorTransfer(plan->message):std::nullopt;
                if(!hexToBytes32(token->definition,&definition)||!instruction)
                    return fail(FfiOperationError_InvalidArgument,"token_transfer_invalid");
                std::array<std::uint8_t,32> def{};
                std::copy_n(definition.data,32,def.begin());
                if(auto why=field::tokenTransferHoldingError(root_bytes,other_bytes,def,instruction->amount_le))
                    return fail(FfiOperationError_InvalidArgument,why);
            } else if(!root_bytes.empty()||!field::decodeTokenDefinition(other_bytes,field::TokenDefinitionLayout::ActorV04))
                return fail(FfiOperationError_InvalidArgument,"token_initialization_state_changed");
        }
        FfiAccount header_state{};
        code=rust::publicAccount(handle_,&program,&header_state);
        if(code!=FfiOperationError_Success)return fail(code,"generic_header_unavailable");
        bool header_ok=false,header_seen=false,duplicate=false;
        for(std::uintptr_t i=0;header_state.actor_states&&i<header_state.actor_states_len;++i){
            const auto& a=header_state.actor_states[i];if(std::memcmp(&a.program,&loader,32))continue;
            if(header_seen){duplicate=true;break;}header_seen=true;
            if(a.data&&a.data_len==66){
                auto h=field::decodeProgramLoaderHeader(bytesToHex(a.data,a.data_len));
                header_ok=h&&h->immutable==(!token||token->trust.category==token_review::kRegisteredImmutable)&&h->image_id==id.image&&(!token||
                    field::sha256Hex(std::string_view(reinterpret_cast<const char*>(a.data),a.data_len))==token->header_sha256);
            }
        }
        rust::freeAccount(&header_state);
        if(!header_ok||duplicate)return fail(FfiOperationError_InvalidBytecode,"generic_image_or_immutability_changed");
        if(token) {
            // Fresh, bounded read-only observation under the session mutex.
            // This does not bind mutable public bytecode at settlement.
            auto read=[&](std::string_view address)->std::optional<std::string>{
                FfiBytes32 account_id{};
                if(!hexToBytes32(std::string(address),&account_id)) return std::nullopt;
                FfiAccount state{};
                if(rust::publicAccount(handle_,&account_id,&state)!=FfiOperationError_Success) return std::nullopt;
                struct Free { FfiAccount* p; ~Free(){rust::freeAccount(p);} } free{&state};
                if(state.actor_states_len>128||(state.actor_states_len&&!state.actor_states)) return std::nullopt;
                std::size_t total=0;
                for(std::uintptr_t i=0;i<state.actor_states_len;++i){
                    const auto& a=state.actor_states[i];
                    if((a.data_len&&!a.data)||a.data_len>field::kProgramActorResponseLimit/2-total) return std::nullopt;
                    total+=a.data_len;
                }
                return ffiAccountToJson(state).dump();
            };
            auto attestation=field::token_review::verifyCanonicalTokenTrust(id.zone,id.program,read,
                [&](){return handle_&&!poisoned_&&zone_==id.zone;});
            if(!attestation||attestation->trust!=token->trust)
                return fail(FfiOperationError_InvalidArgument,"token_trust_changed");
            const auto definition=read(token->definition);
            const auto data=definition?field::tokenActorData(*definition,id.program):std::nullopt;
            const auto bytes=data?field::decodeProgramActorHex(*data):std::nullopt;
            if(!definition||!field::discoverTokenDefinition(*definition,id.program)||!bytes||
                field::programArtifactSha256(*bytes)!=token->definition_state_hash)
                return fail(FfiOperationError_InvalidArgument,"token_definition_state_changed");
        }
        FfiU128 balance{};
        code=rust::balance(handle_,&sender,true,&balance.data);
        if(code!=FfiOperationError_Success)return fail(code,"generic_balance_unavailable");
        auto cap=field::detail::parseU128Decimal(review.approved_maximum);
        auto amount=field::detail::parseU128Decimal(u128LeToDecimal(balance.data));
        if(!cap||!amount||*amount<*cap||u128LeToDecimal(balance.data)!=fresh.balance)
            return fail(FfiOperationError_InsufficientFunds,"generic_balance_changed");
        FfiFeeState after{};
        if(rust::feeState(handle_,&after)!=FfiOperationError_Success||
           after.height!=before.height||after.base_fee_exec!=before.base_fee_exec||
           after.base_fee_stor!=before.base_fee_stor||
           review.gas_limit>after.max_gas_exec||review.wire_bytes>after.max_gas_stor)
            return fail(FfiOperationError_NetworkError,"generic_quote_head_changed");
        const u128 exec=u128(review.gas_limit)*after.base_fee_exec;
        const u128 stor=u128(review.wire_bytes)*after.base_fee_stor;
        if(exec>~u128(0)-stor||exec+stor>*cap||
           *field::detail::parseU128Decimal(fresh.reserve_at_head)!=exec+stor)
            return fail(FfiOperationError_InvalidArgument,"generic_fee_reserve_changed");
        std::vector<std::uint8_t> bytes;
        bytes.reserve(id.instruction_hex.size()/2);
        for(std::size_t i=0;i<id.instruction_hex.size();i+=2) {
            const auto digit=[](char c)->unsigned{return c<='9'?c-'0':c-'a'+10;};
            bytes.push_back(static_cast<std::uint8_t>(digit(id.instruction_hex[i])*16+digit(id.instruction_hex[i+1])));
        }
        FfiAccountMention mentions[2]{};
        auto& mention=mentions[0];
        code=rust::identity(sender,true,&mention.identity);
        if(code!=FfiOperationError_Success)return fail(code,"generic_signer_identity_unavailable");
        struct FreeIdentity{FfiAccountIdentity* p;~FreeIdentity(){rust::freeIdentity(p);}} free_identity{&mention.identity};
        mention.program_account_id=program;
        mention.authorizes=true; // The ONLY authorized actor; native fee payer authority is not a mention.
        if(token){
            mentions[1].identity.kind=FfiAccountIdentityKind_PublicNoSign;
            mentions[1].identity.account_id=counterparty;
            mentions[1].program_account_id=program;
            mentions[1].authorizes=false;
        }
        FfiFeeParams params{};
        params.has_gas_limit=true;params.gas_limit=review.gas_limit;
        params.has_max_fee=true;for(unsigned i=0;i<16;++i)params.max_fee.data[i]=static_cast<std::uint8_t>(*cap>>(8*i));
        const auto opts=rust::options(params,false);
        std::vector<FieldMention> actor_rows;
        if(!rust::mentions(mentions,token?2:1,actor_rows))
            return fail(FfiOperationError_InvalidArgument,"generic_actor_shape_invalid");
        if(!begin_attempt||!begin_attempt())return fail(FfiOperationError_StorageError,"generic_attempt_not_durable");
        FieldSendResult raw{};
        const auto transport=field_session_generic_public(handle_,actor_rows.data(),actor_rows.size(),0,bytes.data(),bytes.size(),&sender.data,&opts,&raw);
        code=rust::stockCode(transport,raw);rust::SendView view(raw);const auto& result=view.generic;
        // Never expose secrets. Preserve a returned hash even on an incomplete response.
        std::string payload;
        bool token_result_unverified=false;
        if(token){
            const bool hash_recorded=result.tx_hash&&token_review::recordSubmissionHash(
                *token_wallet_dir,*token,result.tx_hash);
            token_result_unverified=!hash_recorded||!result.success||
                result.fee.kind!=FfiFeeKind_Public||
                std::memcmp(result.fee.public_fee.payer.data,sender.data,32)!=0||
                result.fee.public_fee.tip!=0||result.fee.public_fee.gas_limit!=review.gas_limit||
                u128LeToDecimal(result.fee.public_fee.max_fee.data)!=review.approved_maximum;
        }
        if(token_result_unverified||result.secrets_size||result.is_dry_run||code!=FfiOperationError_Success){
            nlohmann::json partial={{"success",false},{"error","generic_result_unverified"},
                {"tx_hash",result.tx_hash?result.tx_hash:""},{"is_dry_run",result.is_dry_run}};
            payload=partial.dump();
        } else payload=genericTransactionResultToJson(&result,{});
        if(transport==FIELD_SESSION_POISONED||!leaseUsableLocked())poisoned_=true;
        return {token_result_unverified&&code==FfiOperationError_Success?
            FfiOperationError_InternalError:code,payload,true,!poisoned_};
    }

private:
    Result<std::vector<NativePendingCredit>> pendingNativeCreditsLocked(bool typed=false) {
        using namespace marshalling;
        if(!handle_||poisoned_||restore_allowed_||!leaseUsableLocked())
            return {FfiOperationError_WalletNotInitialized,{}};
        FieldPendingList list{};
        const auto code=rust::status(field_session_pending(handle_,&list));
        if(code!=FfiOperationError_Success)return {code,{}};
        struct Free{FieldPendingList* p;~Free(){field_session_free_pending(p);}} free{&list};
        if((list.count&&!list.entries)||list.count>100000)
            return {FfiOperationError_InternalError,{}};
        std::vector<NativePendingCredit> result;
        std::set<std::uint64_t> positions;
        for(std::size_t i=0;i<list.count;++i) {
            const auto& item=list.entries[i];
            if(!positions.insert(item.position).second)
                return {FfiOperationError_InternalError,{}};
            auto credit=parsePrivateCredit(item.position,bytesToHex(item.recipient,32),bytesToHex(item.from_account,32),
                bytesToHex(item.from_program,32),bytesToHex(item.to_program,32),item.message,item.message_len,
                bytesToHex(item.commitment,32),bytesToHex(item.to_account,32),bytesToHex(item.receipt_nullifier_hash,32));
            if(credit&&(!credit->token()||typed))result.push_back(std::move(*credit));
        }
        return {FfiOperationError_Success,std::move(result)};

    }

    void bindScopeLocked(const std::filesystem::path& config,const std::filesystem::path& storage){
        scope_hash_=field::sha256Hex(storage.string());zone_.clear();storage_dir_=storage.parent_path();
        std::error_code ec;auto size=std::filesystem::file_size(config,ec);
        if(ec||size>65536)return;
        std::ifstream f(config);
        auto j=nlohmann::json::parse(f,nullptr,false);
        if(j.is_object()&&j.contains("zone_id")&&j["zone_id"].is_string()){
            const auto zone=j["zone_id"].get<std::string>();
            if(field::isProgramCallId(zone))zone_=zone;
        }
    }
    bool leaseOpenLocked() const {
        bool open=false,usable=false;
        return handle_&&claimed_&&field_session_open_state(handle_,&open,&usable)==FIELD_SESSION_SUCCESS&&open;
    }
    bool leaseUsableLocked() const {
        bool open=false,usable=false;
        return handle_&&claimed_&&field_session_open_state(handle_,&open,&usable)==FIELD_SESSION_SUCCESS&&open&&usable;
    }
    // The adapter currently accepts an existing owner-only, canonical folder
    // containing normal wallet files. Migration and new-wallet creation are
    // intentionally separate lifecycle work, not silent fallbacks.
    static bool safeFiles(const std::filesystem::path& config,
                          const std::filesystem::path& storage, bool creating=false) {
        namespace fs=std::filesystem;
        if (!config.is_absolute() || !storage.is_absolute()
            || config.parent_path()!=storage.parent_path()
            || config==storage) return false;
        std::error_code ec;
        auto base=fs::canonical(storage.parent_path(),ec);
        if (ec || base!=storage.parent_path()) return false;
        struct stat st{};
        if (::lstat(base.c_str(),&st) || !S_ISDIR(st.st_mode)
            || st.st_uid!=::geteuid() || (st.st_mode & 0077)) return false;
        for (const auto& p:{config,storage}) {
            if (creating&&p==storage) {
                if (::lstat(p.c_str(),&st)==0||errno!=ENOENT) return false;
                continue;
            }
            if (::lstat(p.c_str(),&st) || !S_ISREG(st.st_mode)
                || st.st_uid!=::geteuid() || (st.st_mode & 0077)
                || st.st_nlink!=1) return false;
        }
        return true;
    }

    FfiOperationError claimLocked(const std::filesystem::path& storage) {
        bool expected=false;
        if (!process_owner_.compare_exchange_strong(expected,true))
            return FfiOperationError_InternalError;
        claimed_=true;
        // Rust owns the sole canonical vault flock across the entire handle.
        (void)storage;
        return FfiOperationError_Success;
    }

    void releaseLocked() {
        if (handle_) {
            field_session_destroy(handle_);
            handle_=nullptr;
        }
        restore_allowed_=false;
        poisoned_=false;
        scope_hash_.clear();zone_.clear();storage_dir_.clear();
        receipt_observation_.reset();receipt_packed_.clear();
        if (claimed_) { claimed_=false; process_owner_.store(false); }
    }

    inline static std::atomic<bool> process_owner_{false};
    std::mutex mutex_;
    FieldSession* handle_=nullptr;
    bool claimed_=false;
    bool poisoned_=false;
    bool restore_allowed_=false;
    std::string scope_hash_,zone_;
    std::filesystem::path storage_dir_;
    std::optional<TokenReceiptObservation> receipt_observation_;
    std::vector<uint8_t> receipt_packed_;
};
#include "official_lez_token_receive_session_impl.h"
#include "official_lez_associated_session_impl.h"
#include "official_lez_associated_private_session_impl.h"
} // namespace field::official_lez

namespace field::token_review {
using AssociatedTokenRequest=field::official_lez::AssociatedTokenRequest;
using AssociatedPrivateRequest=field::official_lez::AssociatedPrivateRequest;
using ForeignTokenRequest=field::official_lez::ForeignTokenRequest;
using ReceiveLinkRequest=field::official_lez::ReceiveLinkRequest;
}

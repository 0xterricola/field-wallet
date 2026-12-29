// SPDX-License-Identifier: MIT OR Apache-2.0
#pragma once
// Field-owned C++ compatibility bridge. Core FFI PODs are retained as value
// shapes only; no stock wallet handle/function or stock allocation is used.
#include <core_ffi.h>
#include <field_session.h>
#include "official_compat/lez_core_ffi_marshalling.h"
#include <algorithm>
#include <cstring>
#include <memory>
#include <string>
#include <vector>

namespace field::official_lez::rust {
inline FfiOperationError status(FieldSessionStatus s) {
    switch(s) {
        case FIELD_SESSION_SUCCESS:return FfiOperationError_Success;
        case FIELD_SESSION_BUSY:case FIELD_SESSION_STORAGE:return FfiOperationError_StorageError;
        case FIELD_SESSION_UNSAFE_PATH:case FIELD_SESSION_INVALID_INPUT:return FfiOperationError_InvalidArgument;
        case FIELD_SESSION_WRONG_PASSWORD:return FfiOperationError_WrongPassword;
        case FIELD_SESSION_RESTORE:return FfiOperationError_StorageError;
        case FIELD_SESSION_NETWORK:case FIELD_SESSION_HISTORY_PENDING:
        case FIELD_SESSION_HEAD_ADVANCED:case FIELD_SESSION_MISSING_HISTORY:return FfiOperationError_NetworkError;
        case FIELD_SESSION_CLOSED:return FfiOperationError_WalletNotInitialized;
        case FIELD_SESSION_ACCOUNT_NOT_FOUND:return FfiOperationError_AccountNotFound;
        case FIELD_SESSION_KEY_NOT_FOUND:return FfiOperationError_KeyNotFound;
        case FIELD_SESSION_SERIALIZATION:return FfiOperationError_SerializationError;
        case FIELD_SESSION_SYNC:return FfiOperationError_SyncError;
        default:return FfiOperationError_InternalError;
    }
}
inline FfiOperationError stockCode(FieldSessionStatus s,const FieldSendResult& r) {
    if(s!=FIELD_SESSION_SUCCESS)return status(s);
    switch(r.stock_code) {
    case 0:return FfiOperationError_Success;
    case 3:return FfiOperationError_InvalidArgument;
    case 7:return FfiOperationError_StorageError;
    case 8:return FfiOperationError_NetworkError;
    case 11:return FfiOperationError_KeyNotFound;
    case 12:return FfiOperationError_InsufficientFunds;
    case 20:return FfiOperationError_InvalidBytecode;
    case 21:return FfiOperationError_PayerCannotFund;
    case 24:return FfiOperationError_MessageNotFound;
    case 26:return FfiOperationError_WouldRevert;
    default:return FfiOperationError_InternalError;
    }
}
inline FfiOperationError listAccounts(FieldSession* h,FfiAccountList* out) {
    *out={}; FieldAccountList l{};
    auto code=status(field_session_accounts(h,&l));
    struct Free{FieldAccountList* x;~Free(){field_session_free_accounts(x);}} f{&l};
    if(code!=FfiOperationError_Success)return code;
    if(l.count&&!l.entries)return FfiOperationError_InternalError;
    if(l.count){
        auto rows=std::make_unique<FfiAccountListEntry[]>(l.count);
        for(size_t i=0;i<l.count;++i){std::memcpy(rows[i].account_id.data,l.entries[i].id,32);rows[i].is_public=l.entries[i].is_public;}
        out->count=l.count;out->entries=rows.release();
    }return code;
}
inline void freeAccounts(FfiAccountList* l){if(l){delete[] l->entries;*l={};}}
inline FfiOperationError createAccount(FieldSession* h,bool pub,FfiBytes32* id){return status(field_session_create_account(h,pub,&id->data));}
inline FfiOperationError balance(FieldSession* h,const FfiBytes32* id,bool pub,uint8_t (*out)[16]){
    return status(field_session_balance(h,&id->data,pub,out));
}
inline FfiOperationError account(FieldSession* h,const FfiBytes32* id,bool pub,FfiAccount* out) {
    *out={};FieldAccountSnapshot raw{};auto e=status(field_session_account(h,&id->data,pub,&raw));
    struct Free{FieldAccountSnapshot* x;~Free(){field_session_free_account(x);}} f{&raw};
    if(e!=FfiOperationError_Success)return e;
    if(raw.count&&!raw.actors)return FfiOperationError_InternalError;
    std::memcpy(out->nonce.data,raw.nonce,16);
    if(raw.count){
        auto rows=std::make_unique<FfiActorState[]>(raw.count);
        std::vector<std::unique_ptr<uint8_t[]>> bytes(raw.count);
        for(size_t i=0;i<raw.count;++i){
            const auto& a=raw.actors[i];
            if(a.len&&!a.data)return FfiOperationError_InternalError;
            std::memcpy(rows[i].program.data,a.program,32);
            if(a.len){bytes[i]=std::make_unique<uint8_t[]>(a.len);std::memcpy(bytes[i].get(),a.data,a.len);}
            rows[i].data_len=a.len;
        }
        for(size_t i=0;i<raw.count;++i)rows[i].data=bytes[i].release();
        out->actor_states_len=raw.count;out->actor_states=rows.release();
    }return e;
}
inline FfiOperationError publicAccount(FieldSession* h,const FfiBytes32* id,FfiAccount* a){return account(h,id,true,a);}
inline FfiOperationError privateAccount(FieldSession* h,const FfiBytes32* id,FfiAccount* a){return account(h,id,false,a);}
inline void freeAccount(FfiAccount* a){
    if(!a)return;
    for(size_t i=0;i<a->actor_states_len;++i){
        auto* data=const_cast<uint8_t*>(a->actor_states[i].data);
        if(data){std::fill_n(data,a->actor_states[i].data_len,0);delete[] data;}
    }
    delete[] a->actor_states;*a={};
}
inline FfiFeeState feeStateValue(const FieldFeeState& a) {
    return {a.height,a.base_fee_exec,a.base_fee_stor,a.next_base_fee_exec_floor,a.next_base_fee_exec_ceiling,
        a.next_base_fee_stor_floor,a.next_base_fee_stor_ceiling,a.max_gas_exec,a.max_gas_stor};
}
inline FfiOperationError feeState(FieldSession* h,FfiFeeState* out){
    FieldFeeState a{};auto e=status(field_session_fee_state(h,&a));
    if(e==FfiOperationError_Success)*out=feeStateValue(a);
    return e;
}
inline FfiOperationError height(FieldSession* h,bool synced,uint64_t* out){return status(field_session_height(h,synced,out));}
inline FfiOperationError tip(FieldSession* h,uint64_t* out){return height(h,false,out);}
inline FfiOperationError synced(FieldSession* h,uint64_t* out){return height(h,true,out);}
inline FfiOperationError initialKey(FieldSession* h,const FfiBytes32* id,FfiSigningKeyState* out){
    uint8_t bytes[33]{};auto e=status(field_session_initial_key(h,&id->data,&bytes));
    if(e!=FfiOperationError_Success)return e;
    if(bytes[0]!=0)return FfiOperationError_InvalidKeyValue;
    out->key_type=FfiKeyType_Schnorr;std::memcpy(out->key_commitment.data,bytes+1,32);return e;
}
inline char* sequencer(FieldSession* h){char* out=nullptr;return field_session_sequencer(h,&out)==FIELD_SESSION_SUCCESS?out:nullptr;}
inline FfiOperationError poll(FieldSession* h,FfiBytes32 id,bool* included){return status(field_session_poll(h,&id.data,included));}
inline FfiOperationError identity(FfiBytes32 id,bool sign,FfiAccountIdentity* out){
    *out={};out->kind=sign?FfiAccountIdentityKind_Public:FfiAccountIdentityKind_PublicNoSign;out->account_id=id;return FfiOperationError_Success;
}
inline void freeIdentity(FfiAccountIdentity* out){if(out)*out={};} // never allocated
inline FieldOptions options(const FfiFeeParams& p,bool dry,bool revert=false){
    FieldOptions out{};out.has_gas_limit=p.has_gas_limit;out.gas_limit=p.gas_limit;
    out.has_max_fee=p.has_max_fee;std::memcpy(out.max_fee,p.max_fee.data,16);out.tip=p.tip;
    out.has_headroom_blocks=p.has_headroom_blocks;out.headroom_blocks=p.headroom_blocks;
    out.has_payer=p.has_payer;out.payer_is_public=p.payer_is_public;std::memcpy(out.payer,p.payer.data,32);
    out.has_refund_to=p.has_refund_to;std::memcpy(out.refund_to,p.refund_to.data,32);
    out.dry_run=dry;out.allow_revert=revert;return out;
}
inline bool mentions(const FfiAccountMention* in,size_t n,std::vector<FieldMention>& out){
    out.clear();out.reserve(n);
    for(size_t i=0;i<n;++i){
        auto& a=in[i];FieldMention m{};
        switch(a.identity.kind){
            case FfiAccountIdentityKind_Public:m.kind=0;break;
            case FfiAccountIdentityKind_PublicNoSign:m.kind=1;break;
            case FfiAccountIdentityKind_PrivateOwned:m.kind=2;break;
            default:return false;
        }
        if(a.address_openings_size||a.identity.key_path)return false;
        std::memcpy(m.account,a.identity.account_id.data,32);std::memcpy(m.program,a.program_account_id.data,32);
        m.authorizes=a.authorizes;out.push_back(m);
    }return true;
}
inline FfiDeclaredFee declared(const FieldDeclared& a){
    FfiDeclaredFee out{};
    if(a.kind==1){out.kind=FfiFeeKind_Public;
        std::memcpy(out.public_fee.payer.data,a.payer,32);out.public_fee.gas_limit=a.gas_limit;out.public_fee.tip=a.tip;
        std::memcpy(out.public_fee.max_fee.data,a.max_fee,16);
    }else if(a.kind==2){out.kind=FfiFeeKind_Private;
        std::memcpy(out.private_fee.payer.data,a.payer,32);out.private_fee.tip=a.tip;std::memcpy(out.private_fee.reserve.data,a.reserve,16);
        out.private_fee.has_refund_to=a.has_refund_to;std::memcpy(out.private_fee.refund_to.data,a.refund_to,32);
    }return out;
}
inline FfiDryRunReport dryReport(const FieldQuote& a){
    FfiDryRunReport out{};out.fee_state=feeStateValue(a.state);out.cycles=a.cycles;out.wire_bytes=a.wire_bytes;
    std::memcpy(out.fee_at_head.data,a.fee_at_head,16);std::memcpy(out.reserve_at_head.data,a.reserve_at_head,16);
    // Only sanitized signal, never original program/host diagnostic.
    static char reverted[]="Transaction simulation reverted";
    out.revert_reason=a.reverted?reverted:nullptr;out.headroom_blocks=a.headroom_blocks;out.exec_ceiling=a.exec_ceiling;out.stor_ceiling=a.stor_ceiling;
    std::memcpy(out.headroom_reserve.data,a.headroom_reserve,16);out.claims=a.claims;std::memcpy(out.swept.data,a.swept,16);return out;
}
// Value conversion, no stock free call; hash string is owned by this object,
// and secrets_data always null. The trusted adapter supplies count only.
struct SendView{
    std::string hash;
    FfiTransferResult transfer{};
    FfiTransactionResult generic{};
    explicit SendView(const FieldSendResult& r){
        if(r.has_hash)hash=marshalling::bytesToHex(r.hash,32);
        transfer.tx_hash=hash.empty()?nullptr:hash.data();transfer.success=r.success;transfer.is_dry_run=r.is_dry_run;
        transfer.fee=declared(r.fee);transfer.dry_run=dryReport(r.dry_run);
        generic.tx_hash=transfer.tx_hash;generic.success=transfer.success;generic.is_dry_run=transfer.is_dry_run;
        generic.fee=transfer.fee;generic.dry_run=transfer.dry_run;generic.secrets_size=r.secret_count;generic.secrets_data=nullptr;
    }
    SendView(const SendView&)=delete;SendView& operator=(const SendView&)=delete;
};
inline std::string transferJson(const SendView& v,FfiOperationError code,const std::string& label) {
    // Retain any known hash even on a malformed/error response; it is a
    // reconciliation hint, not success. Never substitute a false empty hash.
    if(code==FfiOperationError_Success)return marshalling::transferResultToJson(&v.transfer,{});
    auto obj=nlohmann::json::parse(marshalling::transferResultToJson(&v.transfer,{}),nullptr,false);
    obj["success"]=false;obj["error"]=label+std::to_string(code);return obj.dump();
}
} // namespace field::official_lez::rust

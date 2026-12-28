// SPDX-License-Identifier: MIT OR Apache-2.0
//! Own C-compatible structures; do not pair their allocations with stock FFI frees.
use std::{ffi::{CString,c_char},ptr};
use crate::{abi::{boundary,session,Status},session::FieldSession};
use lee::AccountId;
use wallet::{account::AccountIdWithPrivacy,FeeParams,FeeStateQuote};
use zeroize::Zeroize;

#[repr(C)]
pub struct AccountEntry {id:[u8;32],is_public:bool}
#[repr(C)]
pub struct AccountList {entries:*mut AccountEntry,count:usize}
#[repr(C)]
pub struct ActorState {program:[u8;32],data:*mut u8,len:usize}
#[repr(C)]
pub struct AccountSnapshot {actors:*mut ActorState,count:usize,nonce:[u8;16]}
#[repr(C)]
pub struct PrivateReceiveKeys {npk:[u8;32],vpk:[u8;1184]}
#[repr(C)]
#[derive(Default)]
pub struct FeeState {height:u64,base_fee_exec:u64,base_fee_stor:u64,next_base_fee_exec_floor:u64,next_base_fee_exec_ceiling:u64,next_base_fee_stor_floor:u64,next_base_fee_stor_ceiling:u64,max_gas_exec:u64,max_gas_stor:u64}
impl From<FeeStateQuote> for FeeState{
    fn from(f:FeeStateQuote)->Self{Self{height:f.height,base_fee_exec:f.base_fee_exec,base_fee_stor:f.base_fee_stor,
        next_base_fee_exec_floor:f.next_base_fee_exec_floor,next_base_fee_exec_ceiling:f.next_base_fee_exec_ceiling,
        next_base_fee_stor_floor:f.next_base_fee_stor_floor,next_base_fee_stor_ceiling:f.next_base_fee_stor_ceiling,
        max_gas_exec:f.max_gas_exec,max_gas_stor:f.max_gas_stor}}
}
#[repr(C)]
pub struct Options {has_gas_limit:bool,gas_limit:u64,has_max_fee:bool,max_fee:[u8;16],tip:u64,
    has_headroom_blocks:bool,headroom_blocks:u64,has_payer:bool,payer_is_public:bool,payer:[u8;32],
    has_refund_to:bool,refund_to:[u8;32],pub(crate) dry_run:bool,pub(crate) allow_revert:bool}
impl Options {
    pub(crate) fn fees(&self)->FeeParams {
        FeeParams {gas_limit:self.has_gas_limit.then_some(self.gas_limit),
            max_fee:self.has_max_fee.then(||u128::from_le_bytes(self.max_fee)),
            tip:self.tip,headroom_blocks:self.has_headroom_blocks.then_some(self.headroom_blocks),
            payer:self.has_payer.then(||if self.payer_is_public{AccountIdWithPrivacy::Public(AccountId::new(self.payer))}
                else{AccountIdWithPrivacy::Private(AccountId::new(self.payer))}),
            refund_to:self.has_refund_to.then(||AccountId::new(self.refund_to))}
    }
}

#[unsafe(no_mangle)]
pub unsafe extern "C" fn field_session_create_account(p:*const FieldSession,is_public:bool,out:*mut [u8;32])->Status{
    boundary(|| unsafe {let out=out.as_mut().ok_or(Status::InvalidInput)?;*out=[0;32];
        *out=*session(p)?.create_account(is_public)?.value();Ok(())})
}
#[unsafe(no_mangle)]
pub unsafe extern "C" fn field_session_accounts(p:*const FieldSession,out:*mut AccountList)->Status{
    boundary(|| unsafe {let out=out.as_mut().ok_or(Status::InvalidInput)?;
        *out=AccountList{entries:ptr::null_mut(),count:0};
        let rows:Box<[AccountEntry]>=session(p)?.accounts()?.into_iter().map(|a|match a{
            AccountIdWithPrivacy::Public(id)=>AccountEntry{id:*id.value(),is_public:true},
            AccountIdWithPrivacy::Private(id)=>AccountEntry{id:*id.value(),is_public:false}
        }).collect();
        if !rows.is_empty(){*out=AccountList{count:rows.len(),entries:Box::into_raw(rows).cast()};}Ok(())})
}
#[unsafe(no_mangle)]
pub unsafe extern "C" fn field_session_free_accounts(out:*mut AccountList){
    if let Some(o)=unsafe{out.as_mut()}{if !o.entries.is_null(){drop(unsafe{Box::from_raw(ptr::slice_from_raw_parts_mut(o.entries,o.count))});}
        *o=AccountList{entries:ptr::null_mut(),count:0};}
}
#[unsafe(no_mangle)]
pub unsafe extern "C" fn field_session_account(p:*const FieldSession,id:*const [u8;32],is_public:bool,out:*mut AccountSnapshot)->Status{
    boundary(|| unsafe {let out=out.as_mut().ok_or(Status::InvalidInput)?;
        *out=AccountSnapshot{actors:ptr::null_mut(),count:0,nonce:[0;16]};
        let a=session(p)?.account(AccountId::new(*id.as_ref().ok_or(Status::InvalidInput)?),is_public)?;
        let nonce=a.nonce.0.to_le_bytes();
        let mut staged=Vec::new();
        for (program,actor) in a.data.actor_states {
            let bytes:Box<[u8]>=actor.to_vec().into_boxed_slice();
            staged.push((ActorState{program:*program.value(),data:ptr::null_mut(),len:bytes.len()},bytes));
        }
        let rows:Box<[ActorState]>=staged.into_iter().map(|(mut a,b)|{a.data=Box::into_raw(b).cast();a}).collect();
        out.nonce=nonce;
        if !rows.is_empty(){out.count=rows.len();out.actors=Box::into_raw(rows).cast();}
        Ok(())})
}
#[unsafe(no_mangle)]
pub unsafe extern "C" fn field_session_free_account(out:*mut AccountSnapshot){
    if let Some(o)=unsafe{out.as_mut()}{if !o.actors.is_null(){
        let rows=unsafe{Box::from_raw(ptr::slice_from_raw_parts_mut(o.actors,o.count))};
        for a in rows.iter(){if !a.data.is_null(){let mut bytes=unsafe{Box::from_raw(ptr::slice_from_raw_parts_mut(a.data,a.len))};bytes.zeroize();}}
    }*o=AccountSnapshot{actors:ptr::null_mut(),count:0,nonce:[0;16]};}
}
// Compact JSON shaped exactly like the existing C++ public account read.
// All strings are hex or decimal digits. Bounded per-account and aggregate
// input/output; an omitted result does not prove account absence.
#[unsafe(no_mangle)]
pub unsafe extern "C" fn field_session_public_display_accounts(
    p:*const FieldSession,ids:*const [u8;32],count:usize,out:*mut *mut c_char)->Status{
    boundary(|| unsafe {
        use std::fmt::Write;
        let out=out.as_mut().ok_or(Status::InvalidInput)?;*out=ptr::null_mut();
        if ids.is_null()||count==0||count>24{return Err(Status::InvalidInput);}
        let ids:Vec<_>=std::slice::from_raw_parts(ids,count).iter().copied().map(AccountId::new).collect();
        let (height,hash,accounts)=session(p)?.public_display_accounts(&ids)?;
        if accounts.len()!=ids.len(){return Err(Status::Serialization);}
        let mut json=String::from("{");
        for(id,account)in ids.iter().zip(accounts){
            let Some(account)=account else{continue};
            if account.data.actor_states.len()>256{continue;}
            let mut size=0usize;
            let mut rows=String::new();
            let mut too_large=false;
            for(program,actor)in account.data.actor_states{
                let data=actor.to_vec();
                if data.len()>512*1024-size{too_large=true;break;}
                size+=data.len();
                if !rows.is_empty(){rows.push(',');}
                write!(&mut rows,"{{\"program\":\"{}\",\"data\":\"{}\"}}",
                    hex::encode(program.value()),hex::encode(data)).map_err(|_|Status::Serialization)?;
            }
            if too_large{continue;}
            if json.len()+rows.len()>16*1024*1024{return Err(Status::Serialization);}
            if json.len()>1{json.push(',');}
            write!(&mut json,"\"{}\":{{\"nonce\":\"{}\",\"actor_states\":[{}]}}",
                hex::encode(id.value()),account.nonce.0,rows).map_err(|_|Status::Serialization)?;
        }
        json.push('}');
        let envelope=format!("{{\"height\":{},\"hash\":\"{}\",\"accounts\":{}}}",
            height,hex::encode(hash),json);
        *out=CString::new(envelope).map_err(|_|Status::Serialization)?.into_raw();
        Ok(())
    })
}
#[unsafe(no_mangle)]
pub unsafe extern "C" fn field_session_balance(p:*const FieldSession,id:*const [u8;32],is_public:bool,out:*mut [u8;16])->Status{
    boundary(|| unsafe{let out=out.as_mut().ok_or(Status::InvalidInput)?;*out=[0;16];
        *out=session(p)?.balance(AccountId::new(*id.as_ref().ok_or(Status::InvalidInput)?),is_public)?.to_le_bytes();Ok(())})
}
#[unsafe(no_mangle)]
pub unsafe extern "C" fn field_session_height(p:*const FieldSession,synced:bool,out:*mut u64)->Status{
    boundary(|| unsafe{let out=out.as_mut().ok_or(Status::InvalidInput)?;*out=0;*out=session(p)?.height(synced)?;Ok(())})
}
#[unsafe(no_mangle)]
pub unsafe extern "C" fn field_session_sync(p:*const FieldSession,height:u64)->Status{
    boundary(|| unsafe{session(p)?.sync_to(height)?;Ok(())})
}
#[unsafe(no_mangle)]
pub unsafe extern "C" fn field_session_initial_key(p:*const FieldSession,id:*const [u8;32],out:*mut [u8;33])->Status{
    boundary(|| unsafe{let out=out.as_mut().ok_or(Status::InvalidInput)?;*out=[0;33];
        *out=session(p)?.initial_public_key(AccountId::new(*id.as_ref().ok_or(Status::InvalidInput)?))?;Ok(())})
}
#[unsafe(no_mangle)]
pub unsafe extern "C" fn field_session_private_keys(p:*const FieldSession,id:*const [u8;32],out:*mut PrivateReceiveKeys)->Status{
    boundary(|| unsafe{let out=out.as_mut().ok_or(Status::InvalidInput)?;*out=PrivateReceiveKeys{npk:[0;32],vpk:[0;1184]};
        let(npk,vpk)=session(p)?.private_receive_keys(AccountId::new(*id.as_ref().ok_or(Status::InvalidInput)?))?;
        *out=PrivateReceiveKeys{npk,vpk};Ok(())})
}
#[unsafe(no_mangle)]
pub unsafe extern "C" fn field_session_sequencer(p:*const FieldSession,out:*mut *mut c_char)->Status{
    boundary(|| unsafe{let out=out.as_mut().ok_or(Status::InvalidInput)?;*out=ptr::null_mut();
        *out=CString::new(session(p)?.sequencer()?).map_err(|_|Status::Serialization)?.into_raw();Ok(())})
}
#[unsafe(no_mangle)]
pub unsafe extern "C" fn field_session_free_string(p:*mut c_char){if !p.is_null(){drop(unsafe{CString::from_raw(p)});}}
#[unsafe(no_mangle)]
pub unsafe extern "C" fn field_session_fee_state(p:*const FieldSession,out:*mut FeeState)->Status{
    boundary(|| unsafe{let out=out.as_mut().ok_or(Status::InvalidInput)?;*out=session(p)?.fee_state()?.into();Ok(())})
}
#[unsafe(no_mangle)]
pub unsafe extern "C" fn field_session_poll(p:*const FieldSession,hash:*const [u8;32],out:*mut bool)->Status{
    boundary(|| unsafe{let out=out.as_mut().ok_or(Status::InvalidInput)?;*out=false;
        *out=session(p)?.poll(*hash.as_ref().ok_or(Status::InvalidInput)?)?;Ok(())})
}
#[unsafe(no_mangle)]
pub unsafe extern "C" fn field_session_options(p:*const FieldSession,options:*const Options)->Status{
    boundary(|| unsafe{let o=options.as_ref().ok_or(Status::InvalidInput)?;
        session(p)?.set_options(o.fees(),o.dry_run,o.allow_revert)?;Ok(())})
}

#[unsafe(no_mangle)]
pub unsafe extern "C" fn field_session_head_identity(p:*const FieldSession,height:*mut u64,hash:*mut [u8;32])->Status{
    boundary(||unsafe{let h=height.as_mut().ok_or(Status::InvalidInput)?;let b=hash.as_mut().ok_or(Status::InvalidInput)?;
        *h=0;*b=[0;32];(*h,*b)=session(p)?.head_identity()?;Ok(())})
}

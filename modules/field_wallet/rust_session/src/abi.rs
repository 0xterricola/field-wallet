// SPDX-License-Identifier: MIT OR Apache-2.0
//! Experimental private C ABI, not linked into Field release yet. The handle
//! is a pointer to our OWN allocation, never to upstream's WalletHandle.
//! All entrypoints require the caller to serialize destruction and only pass
//! pointers created by this library. No arbitrary write/claim entrypoint.
use std::{ffi::{CStr,CString,c_char}, panic::{catch_unwind,AssertUnwindSafe}, path::PathBuf, ptr};
use zeroize::{Zeroize,Zeroizing};
use crate::session::{FieldSession,SessionError};

#[repr(u32)]
#[derive(Clone,Copy,PartialEq,Eq)]
pub enum Status { Success=0, Busy=1, UnsafePath=2, Storage=3, WrongPassword=4, Restore=5,
    Network=6, Poisoned=7, Closed=8, InvalidInput=9, AccountNotFound=10, KeyNotFound=11, Serialization=12, Sync=13, HistoryPending=14, NoCompatibleHistory=15, HeadAdvanced=16, MissingHistory=17 }
impl From<SessionError> for Status {
    fn from(e:SessionError)->Self { match e {
        SessionError::Busy=>Self::Busy,SessionError::UnsafePath=>Self::UnsafePath,
        SessionError::Storage=>Self::Storage,SessionError::WrongPassword=>Self::WrongPassword,
        SessionError::Restore=>Self::Restore,SessionError::Network=>Self::Network,
        SessionError::Poisoned=>Self::Poisoned,SessionError::Closed=>Self::Closed,
        SessionError::AccountNotFound=>Self::AccountNotFound,SessionError::KeyNotFound=>Self::KeyNotFound,
        SessionError::Serialization=>Self::Serialization,SessionError::Sync=>Self::Sync,
        SessionError::HistoryPending=>Self::HistoryPending,
        SessionError::NoCompatibleHistory=>Self::NoCompatibleHistory,
        SessionError::HeadAdvanced=>Self::HeadAdvanced,SessionError::MissingHistory=>Self::MissingHistory,
    }}
}
pub(crate) fn boundary(f:impl FnOnce()->Result<(),Status>)->Status {
    match catch_unwind(AssertUnwindSafe(f)) {
        Ok(Ok(()))=>Status::Success,Ok(Err(e))=>e,Err(_)=>Status::Poisoned,
    }
}
unsafe fn text(p:*const c_char)->Result<String,Status> {
    if p.is_null() { return Err(Status::InvalidInput); }
    // Caller guarantees pointer valid for a NUL terminated UTF-8 string.
    unsafe { CStr::from_ptr(p) }.to_str().map(str::to_owned).map_err(|_|Status::InvalidInput)
}
pub(crate) unsafe fn session<'a>(p:*const FieldSession)->Result<&'a FieldSession,Status> {
    unsafe {p.as_ref()}.ok_or(Status::InvalidInput)
}

#[unsafe(no_mangle)]
pub unsafe extern "C" fn field_session_open(config:*const c_char,storage:*const c_char,
    password:*const c_char,out:*mut *mut FieldSession)->Status {
    boundary(|| unsafe {
        if out.is_null() {return Err(Status::InvalidInput);}
        *out=ptr::null_mut();
        let s=FieldSession::open(PathBuf::from(text(config)?),PathBuf::from(text(storage)?),Zeroizing::new(text(password)?))?;
        *out=Box::into_raw(Box::new(s));
        Ok(())
    })
}

#[unsafe(no_mangle)]
pub unsafe extern "C" fn field_session_create(config:*const c_char,storage:*const c_char,
    password:*const c_char,for_restore:bool,out:*mut *mut FieldSession,mnemonic:*mut *mut c_char)->Status {
    boundary(|| unsafe {
        if out.is_null()||mnemonic.is_null() {return Err(Status::InvalidInput);}
        *out=ptr::null_mut();*mnemonic=ptr::null_mut();
        let (s,words)=FieldSession::create(PathBuf::from(text(config)?),PathBuf::from(text(storage)?),
            Zeroizing::new(text(password)?),for_restore)?;
        // Same explicit existing create/onboarding recovery flow only.
        let output=CString::new(words.as_bytes()).map_err(|_|Status::Storage)?;
        *out=Box::into_raw(Box::new(s));*mnemonic=output.into_raw();
        Ok(())
    })
}
#[unsafe(no_mangle)]
pub unsafe extern "C" fn field_session_free_mnemonic(p:*mut c_char) {
    if !p.is_null() {
        // Own returned CString; clear the UTF-8 bytes before dropping.
        let mut bytes=unsafe {CString::from_raw(p)}.into_bytes_with_nul();
        bytes.zeroize();
    }
}
#[unsafe(no_mangle)]
pub unsafe extern "C" fn field_session_restore_new(p:*const FieldSession,words:*const c_char,depth:u32)->Status {
    boundary(|| unsafe {session(p)?.restore_new(Zeroizing::new(text(words)?),depth)?;Ok(())})
}
#[unsafe(no_mangle)]
pub unsafe extern "C" fn field_session_save(p:*const FieldSession)->Status {
    boundary(|| unsafe {session(p)?.save()?;Ok(())})
}
#[unsafe(no_mangle)]
pub unsafe extern "C" fn field_session_close(p:*const FieldSession)->Status {
    boundary(|| unsafe {session(p)?.close()?;Ok(())})
}
#[unsafe(no_mangle)]
pub unsafe extern "C" fn field_session_destroy(p:*mut FieldSession) {
    // Like stock FFI destructor: only cleanup, not a save/approval path. Normal
    // caller first requires durable close success. Destruction is serialized.
    if !p.is_null() {
        let _=catch_unwind(AssertUnwindSafe(|| drop(unsafe {Box::from_raw(p)})));
    }
}

#[repr(C)]
pub struct PendingEntry {
    position:u64, commitment:[u8;32], recipient:[u8;32], receipt_nullifier_hash:[u8;32],
    from_account:[u8;32], from_program:[u8;32], to_account:[u8;32], to_program:[u8;32],
    message:*mut u8,message_len:usize,
}
#[repr(C)]
pub struct PendingList {entries:*mut PendingEntry,count:usize}
#[unsafe(no_mangle)]
pub unsafe extern "C" fn field_session_pending(p:*const FieldSession,out:*mut PendingList)->Status {
    boundary(|| unsafe {
        if out.is_null(){return Err(Status::InvalidInput);}
        *out=PendingList {entries:ptr::null_mut(),count:0};
        let rows=session(p)?.pending()?;
        // Keep all allocations managed by Rust until successful output assembly.
        let mut staged=Vec::with_capacity(rows.len());
        for row in rows {
            let data=row.body.message.into_boxed_slice();
            staged.push((PendingEntry {
                position:row.position,commitment:row.commitment.to_byte_array(),
                recipient:*row.recipient.value(),receipt_nullifier_hash:row.receipt_nullifier_hash,from_account:*row.body.from.account_id.value(),
                from_program:*row.body.from.program_account_id.value(),to_account:*row.body.to.account_id.value(),
                to_program:*row.body.to.program_account_id.value(),message:ptr::null_mut(),message_len:data.len(),
            },data));
        }
        let mut entries=Vec::with_capacity(staged.len());
        for (mut entry,data) in staged {
            entry.message=Box::into_raw(data).cast::<u8>();entries.push(entry);
        }
        let rows=entries.into_boxed_slice();
        if !rows.is_empty() {
            *out=PendingList {count:rows.len(),entries:Box::into_raw(rows).cast::<PendingEntry>()};
        }
        Ok(())
    })
}
#[unsafe(no_mangle)]
pub unsafe extern "C" fn field_session_free_pending(out:*mut PendingList) {
    if out.is_null(){return;}
    let list=unsafe {&mut *out};
    if !list.entries.is_null() {
        let entries=unsafe {Box::from_raw(ptr::slice_from_raw_parts_mut(list.entries,list.count))};
        for e in entries.iter() {
            if !e.message.is_null() {
                let mut bytes=unsafe {Box::from_raw(ptr::slice_from_raw_parts_mut(e.message,e.message_len))};
                bytes.zeroize();
            }
        }
    }
    *list=PendingList {entries:ptr::null_mut(),count:0};
}

#[unsafe(no_mangle)]
pub unsafe extern "C" fn field_session_open_state(p:*const FieldSession,is_open:*mut bool,usable:*mut bool)->Status{
    boundary(||unsafe{
        let is_open=is_open.as_mut().ok_or(Status::InvalidInput)?;
        let usable=usable.as_mut().ok_or(Status::InvalidInput)?;
        *is_open=false;*usable=false;
        (*is_open,*usable)=session(p)?.open_state()?;
        Ok(())
    })
}

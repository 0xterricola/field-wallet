// SPDX-License-Identifier: MIT OR Apache-2.0
//! Field-private typed ATA ABI. Quote is keyless simulation; dispatch is only
//! called after approval; the local durable journal callback runs only after
//! Rust preflight, immediately before the signing-capable path.
use lee::{AccountId,program::Program,privacy_preserving_transaction::circuit::ProgramCatalog};
use wallet::account::AccountIdWithPrivacy;
use crate::{abi::{boundary,session,Status},session::{FieldSession,SessionError},query_abi::Options,send_abi::SendResult,
    send::{apply_options,reset_options,outcome,SendOutcome},ata_public::{self,Policy,Route,Terms,Error}};
#[repr(C)]
pub struct AtaRequest{
 pub(crate) route:u32,pub(crate) zone:[u8;32],pub(crate) ata_program:[u8;32],pub(crate) ata_image:[u8;32],pub(crate) token_program:[u8;32],pub(crate) token_image:[u8;32],pub(crate) definition:[u8;32],
 pub(crate) owner:[u8;32],pub(crate) recipient_owner:[u8;32],pub(crate) source_holding:[u8;32],pub(crate) destination_holding:[u8;32],pub(crate) amount:[u8;16],
 pub(crate) ata_immutable:bool,pub(crate) token_immutable:bool,pub(crate) source_state_hash:[u8;32],pub(crate) destination_state_hash:[u8;32],pub(crate) definition_state_hash:[u8;32],
 pub(crate) head_height:u64,pub(crate) head_hash:[u8;32],
 pub(crate) ata_packed:*const u8,pub(crate) ata_packed_len:usize,pub(crate) token_packed:*const u8,pub(crate) token_packed_len:usize
}
fn map(e:Error)->SessionError {match e{Error::Network=>SessionError::Network,Error::Ownership=>SessionError::AccountNotFound,_=>SessionError::Serialization}}
pub(crate) unsafe fn program(image:[u8;32],ptr:*const u8,len:usize)->Result<Program,Status> {
 if ptr.is_null()||len==0||len>512*1024{return Err(Status::InvalidInput)}
 let p=Program::new(unsafe{std::slice::from_raw_parts(ptr,len)}.to_vec().into()).map_err(|_|Status::Serialization)?;
 if !p.id().iter().flat_map(|i|i.to_le_bytes()).eq(image){return Err(Status::InvalidInput)}Ok(p)
}
pub(crate) type CommitAttempt = Option<unsafe extern "C" fn(*mut std::ffi::c_void)->bool>;
#[unsafe(no_mangle)]
pub unsafe extern "C" fn field_session_ata_send(p:*const FieldSession,r:*const AtaRequest,opts:*const Options,commit:CommitAttempt,context:*mut std::ffi::c_void,out:*mut SendResult)->Status{
 boundary(||unsafe{
    let out=out.as_mut().ok_or(Status::InvalidInput)?;*out=SendResult::default();
    let r=r.as_ref().ok_or(Status::InvalidInput)?;let opts=opts.as_ref().ok_or(Status::InvalidInput)?;
    let policy=Policy::canonical(r.ata_immutable,r.token_immutable);let ata=AccountId::new(r.ata_program);let token=AccountId::new(r.token_program);
    if !policy.matches(r.zone,ata,token,r.ata_image,r.token_image){return Err(Status::InvalidInput)}
    let route=match r.route{0=>Route::Create,1=>Route::DirectToAta,2=>Route::AtaToAta,3=>Route::AtaToDirect,4=>Route::DirectToRaw,5=>Route::AtaToRaw,_=>return Err(Status::InvalidInput)};
    let t=Terms{route,owner:AccountId::new(r.owner),recipient_owner:AccountId::new(r.recipient_owner),definition:AccountId::new(r.definition),
      source:AccountId::new(r.source_holding),destination:AccountId::new(r.destination_holding),amount:u128::from_le_bytes(r.amount),
      source_hash:r.source_state_hash,destination_hash:r.destination_state_hash,definition_hash:r.definition_state_hash};
    let fees=opts.fees();
    if opts.dry_run == commit.is_some(){return Err(Status::InvalidInput)}
    if opts.allow_revert||fees.tip!=0||fees.refund_to.is_some()||fees.payer!=Some(AccountIdWithPrivacy::Public(t.owner))||
      (!opts.dry_run&&(fees.gas_limit.is_none()||fees.max_fee.is_none())){return Err(Status::InvalidInput)}
    let catalog=ProgramCatalog::from_iter([(ata,program(r.ata_image,r.ata_packed,r.ata_packed_len)?),(token,program(r.token_image,r.token_packed,r.token_packed_len)?)]);
    let fs=session(p)?;
    *out=fs.use_core(|w|{
       let plan=fs.runtime.block_on(ata_public::plan(w,&policy,&t)).map_err(map)?;
       if plan.head()!=(r.head_height,common::HashType(r.head_hash)){return Err(SessionError::Network)}
       let quote=ata_public::quote(w,&plan,&t,&catalog,fees).map_err(map)?;
       fs.runtime.block_on(ata_public::recheck(w,&policy,&plan)).map_err(map)?;
       if opts.dry_run{return Ok(SendOutcome::Quote(quote))}
       // No wallet/session calls from this callback: the core lock is held.
       if !commit.ok_or(SessionError::Serialization)?(context){return Err(SessionError::Storage)}
       apply_options(w,fees,false);
       let sent=fs.runtime.block_on(w.send_pub_tx_with_pre_check(plan.mentions.clone(),0,plan.message.clone(),Some(t.owner),|rows|ata_public::check_rows(&plan,rows))).map(|h|(h,0));
       let declared=reset_options(w);Ok(outcome(sent,declared,false))
    })?.into();Ok(())
 })
}
#[cfg(test)]
mod tests{use super::*;#[test]fn abi_layout(){assert_eq!(std::mem::size_of::<AtaRequest>(),512);}}

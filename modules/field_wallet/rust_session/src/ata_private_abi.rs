// SPDX-License-Identifier: MIT OR Apache-2.0
use lee::{AccountId,privacy_preserving_transaction::circuit::ProgramCatalog};
use wallet::{WalletSequencerClient,account::AccountIdWithPrivacy};
use crate::{ata_abi::{AtaRequest,CommitAttempt,program},ata_public::{Policy,Error},ata_private::{self,Terms,Destination},token_receive::{TokenReceiveRequest,TokenReceivePolicy},
 token_receive_abi::{TokenReceiveEvidence,verify},abi::{boundary,session,Status},session::{FieldSession,SessionError},query_abi::Options,
 send_abi::SendResult,send::{SendOutcome,apply_options,reset_options,outcome,discard_secrets}};
#[repr(C)]
pub struct AtaPrivateRequest{base:AtaRequest,receive_link:*const u8,receive_link_len:usize,receive_evidence:TokenReceiveEvidence}
fn map(e:Error)->SessionError{match e{Error::Network=>SessionError::Network,Error::Ownership=>SessionError::AccountNotFound,_=>SessionError::Serialization}}
#[unsafe(no_mangle)]
pub unsafe extern "C" fn field_session_ata_private_send(p:*const FieldSession,v:*const AtaPrivateRequest,opts:*const Options,commit:CommitAttempt,context:*mut std::ffi::c_void,out:*mut SendResult)->Status{
 boundary(||unsafe{
  let out=out.as_mut().ok_or(Status::InvalidInput)?;*out=SendResult::default();
  let v=v.as_ref().ok_or(Status::InvalidInput)?;let b=&v.base;let opts=opts.as_ref().ok_or(Status::InvalidInput)?;
  let foreign=match b.route{6=>false,7=>true,_=>return Err(Status::InvalidInput)};
  let policy=Policy::canonical(b.ata_immutable,b.token_immutable);let ata=AccountId::new(b.ata_program);let token=AccountId::new(b.token_program);
  if !policy.matches(b.zone,ata,token,b.ata_image,b.token_image)||b.recipient_owner!=b.destination_holding{return Err(Status::InvalidInput)}
  let t=Terms{owner:AccountId::new(b.owner),token,ata,definition:AccountId::new(b.definition),source:AccountId::new(b.source_holding),dest:AccountId::new(b.destination_holding),
    amount:u128::from_le_bytes(b.amount),source_hash:b.source_state_hash,dest_hash:b.destination_state_hash,definition_hash:b.definition_state_hash};
  let fees=opts.fees();
  if opts.dry_run == commit.is_some(){return Err(Status::InvalidInput)}
  if opts.allow_revert||fees.tip!=0||fees.refund_to.is_some()||fees.payer!=Some(AccountIdWithPrivacy::Public(t.owner))||
     (!opts.dry_run&&(fees.gas_limit.is_none()||fees.max_fee.is_none())){return Err(Status::InvalidInput)}
  let catalog=ProgramCatalog::from_iter([(ata,program(b.ata_image,b.ata_packed,b.ata_packed_len)?),(token,program(b.token_image,b.token_packed,b.token_packed_len)?)]);
  let link=if foreign{
     if v.receive_link.is_null()||v.receive_link_len!=2018||b.destination_state_hash!=[0;32]{return Err(Status::InvalidInput)}
     let r=TokenReceiveRequest::decode(std::str::from_utf8(std::slice::from_raw_parts(v.receive_link,v.receive_link_len)).map_err(|_|Status::InvalidInput)?).map_err(|_|Status::InvalidInput)?;
     if r.zone!=b.zone||r.program!=token||r.image!=b.token_image||r.definition!=t.definition||r.recipient().map_err(|_|Status::InvalidInput)?!=t.dest{return Err(Status::InvalidInput)}
     Some(r)
  }else{
     if !v.receive_link.is_null()||v.receive_link_len!=0||v.receive_evidence!=TokenReceiveEvidence::default(){return Err(Status::InvalidInput)}None
  };
  let fs=session(p)?;
  *out=fs.use_core(|w|{
    let rp=TokenReceivePolicy::canonical_testnet(b.token_immutable);
    let ready=if let Some(r)=&link{let (ready,actual)=fs.runtime.block_on(verify(w,r,&rp,None,&fs.receive_history))?;
       if actual!=v.receive_evidence{return Ok(SendOutcome::Refused(3))}Some(ready)}else{None};
    let bound=if foreign{fs.runtime.block_on(w.client().get_recovery_binding(t.dest)).map_err(|_|SessionError::Network)?.is_some()}else{false};
    let mut plan=fs.runtime.block_on(ata_private::plan(w,&policy,&t,match (&link,&ready){
      (Some(request),Some(verified))=>Destination::Foreign{request,policy:&rp,verified,bound},
      (None,None)=>Destination::Owned,_=>return Err(SessionError::Serialization)})).map_err(map)?;
    if plan.head!=(b.head_height,common::HashType(b.head_hash)){return Err(SessionError::Network)}
    if opts.dry_run&&foreign{
       let q=ata_private::foreign_quote(w,&plan,&t,link.as_ref().ok_or(SessionError::Serialization)?,bound,&catalog,fees).map_err(map)?;
       fs.runtime.block_on(ata_private::recheck(w,&policy,&plan)).map_err(map)?;return Ok(SendOutcome::Quote(q))
    }
    fs.runtime.block_on(ata_private::recheck(w,&policy,&plan)).map_err(map)?;
    if !opts.dry_run && !commit.ok_or(SessionError::Serialization)?(context){return Err(SessionError::Storage)}
    apply_options(w,fees,opts.dry_run);
    let delivery=std::mem::take(&mut plan.delivery);
    let check=|rows:&[wallet::SelectedActorState]|ata_private::check_rows(&plan,rows);
    let sent=if foreign&&bound{
      // Exact explicit public path; no stock signed dryrun is allowed here.
      fs.runtime.block_on(w.send_pub_tx_with_pre_check(plan.mentions.clone(),0,plan.msg.clone(),Some(t.owner),check)).map(|h|(h,0))
    }else{
      // Owned always includes private mention and must take proof-only dryrun;
      // pinned publicly-paid proof dryrun returns before witness signing.
      discard_secrets(fs.runtime.block_on(w.send_tx_with_pre_check(plan.mentions.clone(),0,plan.msg.clone(),&catalog,None,delivery,None,check)))
    };
    let declared=reset_options(w);
    if opts.dry_run&&matches!(&sent,Err(wallet::ExecutionFailureKind::DryRun(_))){fs.runtime.block_on(ata_private::recheck(w,&policy,&plan)).map_err(map)?;}
    Ok(outcome(sent,declared,opts.dry_run))
  })?.into();Ok(())
 })
}

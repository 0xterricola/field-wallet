// SPDX-License-Identifier: MIT OR Apache-2.0
//! Private C ABI inside the single Field-owned Rust session. C++ owns policy
//! evidence, approval, journal, and single dispatch. No independent storage
//! access, no raw errors or secret state exports.
use sha2::{Digest,Sha256};
use lee::{AccountId, Actor, program::Program,privacy_preserving_transaction::circuit::ProgramCatalog};
use wallet::{WalletCore,WalletSequencerClient,SelectedActorState,AsyncDelivery,ExecutionFailureKind,account::AccountIdWithPrivacy};
use crate::{abi::{boundary,session,Status},session::{FieldSession,SessionError},query_abi::Options,
    send::{apply_options,reset_options,outcome,discard_secrets,SendOutcome},send_abi::SendResult,
    token_receive::{self,TokenReceivePolicy,TokenReceiveRequest,VerifiedReadiness,ReceiveError}};

const LINK_LEN:usize=2018;
#[repr(C)]
pub struct TokenReceiveVerify {
    zone:[u8;32],program:[u8;32],image:[u8;32],definition:[u8;32],immutable:bool,
    link:*const u8,link_len:usize,has_anchor:bool,anchor_height:u64,anchor_head:[u8;32],anchor_history:[u8;32],
}
#[repr(C)]
#[derive(Default,PartialEq,Eq)]
pub struct TokenReceiveEvidence {
    link_hash:[u8;32],recipient:[u8;32],init_tx:[u8;32],init_payer:[u8;32],commitment:[u8;32],init_block:[u8;32],head_hash:[u8;32],history_hash:[u8;32],
    init_nonce:[u8;16],init_height:u64,head_height:u64,recovery_bound:bool,
}
#[repr(C)]
pub struct TokenForeignSend {
    request:TokenReceiveVerify,evidence:TokenReceiveEvidence,source:[u8;32],amount:[u8;16],source_state_hash:[u8;32],source_public:bool,
    packed_program:*const u8,packed_program_len:usize,
}
#[repr(C)]
pub struct TokenReceiveInit {
    zone:[u8;32],program:[u8;32],image:[u8;32],definition:[u8;32],recipient:[u8;32],payer:[u8;32],immutable:bool,
    packed_program:*const u8,packed_program_len:usize,
}
#[repr(C)]
pub struct TokenReceiveCapture {init:TokenReceiveInit,tx_hash:[u8;32]}
#[repr(C)]
pub struct TokenReceiveRecover {zone:[u8;32],program:[u8;32],image:[u8;32],definition:[u8;32],recipient:[u8;32],immutable:bool}
#[repr(C)]
pub struct TokenReceiveLink {bytes:[u8;LINK_LEN]}
impl Default for TokenReceiveLink {fn default()->Self{Self{bytes:[0;LINK_LEN]}}}
fn map_error(e:ReceiveError)->SessionError{
    match e {ReceiveError::Network|ReceiveError::HeadChanged=>SessionError::Network,
        ReceiveError::HeadAdvanced=>SessionError::HeadAdvanced,ReceiveError::MissingHistory=>SessionError::MissingHistory,
        ReceiveError::HistoryPending=>SessionError::HistoryPending,
        ReceiveError::NoCompatibleHistory=>SessionError::NoCompatibleHistory,
        ReceiveError::NotOwned=>SessionError::AccountNotFound, _=>SessionError::Serialization}
}
fn canonical_context(zone:[u8;32],program:[u8;32],image:[u8;32])->bool{
    hex::encode(zone)=="52a0e23142834d7fd34215a14622015982d3c0b2e5c0252a74addf9bb6671bcb"&&
    hex::encode(program)=="d7938095a321baf0b3acfd5837434c0694e32afeb3a948f1725fe3215997d6c9"&&
    hex::encode(image)=="f55beffbaebed497c90ad487eab990d9d975987f37e215ec42418aa096536170"
}
unsafe fn decode(v:&TokenReceiveVerify)->Result<(TokenReceiveRequest,TokenReceivePolicy),Status>{
    if !canonical_context(v.zone,v.program,v.image)||v.link.is_null()||v.link_len!=LINK_LEN{return Err(Status::InvalidInput)}
    let text=std::str::from_utf8(unsafe{std::slice::from_raw_parts(v.link,v.link_len)}).map_err(|_|Status::InvalidInput)?;
    let r=TokenReceiveRequest::decode(text).map_err(|_|Status::InvalidInput)?;
    if r.zone!=v.zone||r.program.value()!=&v.program||r.image!=v.image||r.definition.value()!=&v.definition{return Err(Status::InvalidInput)}
    Ok((r,TokenReceivePolicy::canonical_testnet(v.immutable)))
}
unsafe fn catalog(program:[u8;32],image:[u8;32],bytes:*const u8,len:usize)->Result<ProgramCatalog,Status>{
    if len==0||len>512*1024||bytes.is_null(){return Err(Status::InvalidInput)}
    let prog=Program::new(unsafe{std::slice::from_raw_parts(bytes,len)}.to_vec().into()).map_err(|_|Status::Serialization)?;
    if !prog.id().iter().flat_map(|w|w.to_le_bytes()).eq(image){return Err(Status::InvalidInput)}
    Ok(ProgramCatalog::from_iter([(AccountId::new(program),prog)]))
}
pub(crate) async fn verify<C:WalletSequencerClient>(w:&WalletCore<C>,r:&TokenReceiveRequest,policy:&TokenReceivePolicy,anchor:Option<(u64,common::HashType,[u8;32])>,cache:&token_receive::VerificationCache)->Result<(VerifiedReadiness,TokenReceiveEvidence),SessionError>{
    tokio::time::timeout(token_receive::HISTORY_BUDGET,async {
    let readiness=token_receive::verify_anchored_cached(w.client(),r,policy,r.definition,anchor,cache).await.map_err(map_error)?;
    let recipient=r.recipient().map_err(map_error)?;
    let bound=w.client().get_recovery_binding(recipient).await.map_err(|_|SessionError::Network)?.is_some();
    token_receive::recheck(w.client(),r,policy,&readiness).await.map_err(map_error)?;
    let evidence=TokenReceiveEvidence {link_hash:r.fingerprint(),recipient:*recipient.value(),init_tx:r.init_tx.0,
        init_payer:*r.public_payer.value(),commitment:r.historical_commitment().map_err(map_error)?.to_byte_array(),
        init_nonce:r.nonce.to_le_bytes(),init_block:r.init_block.0,head_hash:readiness.head_hash().0,history_hash:readiness.history_hash(),init_height:r.init_height,head_height:readiness.head_height(),recovery_bound:bound};
    Ok((readiness,evidence))
    }).await.map_err(|_|SessionError::HistoryPending)?
}
fn strict_init(v:&TokenReceiveInit)->Result<TokenReceivePolicy,Status>{
    if !canonical_context(v.zone,v.program,v.image)||v.payer==v.recipient{return Err(Status::InvalidInput)}
    Ok(TokenReceivePolicy::canonical_testnet(v.immutable))
}
fn no_revert_gate()->ExecutionFailureKind{
    // No raw input values in error, mapped by existing stock sanitization.
    ExecutionFailureKind::SimulatedRevert("reviewed token actor changed".into())
}
fn source_check(rows:&[SelectedActorState],source:AccountId,program:AccountId,definition:AccountId,amount:u128,state_hash:[u8;32])->Result<(),ExecutionFailureKind>{
    let root=Actor::new(source,program);
    let mut found=rows.iter().filter(|r|r.selector==root);
    let r=found.next().ok_or_else(no_revert_gate)?;
    if found.next().is_some()||!r.is_authorized||rows.iter().any(|r|r.selector!=root&&r.is_authorized)||
        <[u8;32]>::from(Sha256::digest(&r.data[..]))!=state_hash||
        r.data.len()!=49||r.data[0]!=1||&r.data[1..33]!=definition.value()||
        u128::from_le_bytes(r.data[33..49].try_into().expect("bounded holding"))<amount{return Err(no_revert_gate())}
    Ok(())
}
fn init_check(rows:&[SelectedActorState],recipient:AccountId,program:AccountId,payer:AccountId,definition:AccountId)->Result<(),ExecutionFailureKind>{
    let root=Actor::new(recipient,program);let fee=Actor::native_balance(payer);
    let def=Actor::new(definition,program);
    if rows.iter().filter(|r|r.selector==root&&r.is_authorized&&r.data.is_empty()).count()!=1||
        rows.iter().filter(|r|r.selector==fee&&r.is_authorized).count()!=1||
        rows.iter().filter(|r|r.selector==def&&!r.is_authorized).count()!=1||
        rows.iter().any(|r|r.is_authorized&&r.selector!=root&&r.selector!=fee){return Err(no_revert_gate())}
    Ok(())
}
fn link(r:&TokenReceiveRequest)->Result<TokenReceiveLink,SessionError>{
    let bytes=r.encode().map_err(map_error)?.into_bytes().try_into().map_err(|_|SessionError::Serialization)?;
    Ok(TokenReceiveLink{bytes})
}
#[unsafe(no_mangle)]
pub unsafe extern "C" fn field_session_token_receive_verify(p:*const FieldSession,v:*const TokenReceiveVerify,out:*mut TokenReceiveEvidence)->Status {
    boundary(||unsafe{
        let out=out.as_mut().ok_or(Status::InvalidInput)?;*out=TokenReceiveEvidence::default();
        let v=v.as_ref().ok_or(Status::InvalidInput)?;let (r,policy)=decode(v)?;let fs=session(p)?;
        let anchor=v.has_anchor.then_some((v.anchor_height,common::HashType(v.anchor_head),v.anchor_history));
        *out=fs.use_core(|w|fs.runtime.block_on(verify(w,&r,&policy,anchor,&fs.receive_history)).map(|(_,e)|e))?;Ok(())
    })
}
#[unsafe(no_mangle)]
pub unsafe extern "C" fn field_session_token_receive_init(p:*const FieldSession,v:*const TokenReceiveInit,opts:*const Options,out:*mut SendResult)->Status {
    boundary(||unsafe{
        let out=out.as_mut().ok_or(Status::InvalidInput)?;*out=SendResult::default();
        let v=v.as_ref().ok_or(Status::InvalidInput)?;let opts=opts.as_ref().ok_or(Status::InvalidInput)?;
        let policy=strict_init(v)?;let fees=opts.fees();let payer=AccountId::new(v.payer);
        if opts.allow_revert||fees.payer!=Some(AccountIdWithPrivacy::Public(payer))||fees.tip!=0||fees.refund_to.is_some()||
            (!opts.dry_run&&(fees.gas_limit.is_none()||fees.max_fee.is_none())){return Err(Status::InvalidInput)}
        let programs=catalog(v.program,v.image,v.packed_program,v.packed_program_len)?;
        let recipient=AccountId::new(v.recipient);let d=AccountId::new(v.definition);let program=AccountId::new(v.program);
        let fs=session(p)?;*out=fs.use_core(|w|{
            // Dedicated fresh recipient: refuse existing pending messages for
            // this account before review/dispatch. Stock payer sweep can
            // otherwise claim native credits despite a public fee payer.
            let pending=fs.runtime.block_on(w.owned_pending_messages()).map_err(|_|SessionError::Network)?;
            if pending.iter().any(|m|m.recipient.account_id()==recipient){return Ok(SendOutcome::Refused(3))}
            let (mentions,msg)=fs.runtime.block_on(token_receive::initialization(w,&policy,d,recipient,payer)).map_err(map_error)?;
            apply_options(w,fees,opts.dry_run);
            // Public payer, explicit owned private root => cannot select stock
            // pure-public signing path even when recipient recovery is bound.
            let mut delivery=AsyncDelivery::default();delivery.promotions.listed_only=true;
            let result=discard_secrets(fs.runtime.block_on(w.send_tx_with_pre_check(mentions,0,msg,&programs,None,delivery,None,
                |rows|init_check(rows,recipient,program,payer,d))));
            let fee=reset_options(w);Ok(outcome(result,fee,opts.dry_run))
        })?.into();Ok(())
    })
}
#[unsafe(no_mangle)]
pub unsafe extern "C" fn field_session_token_receive_capture(p:*const FieldSession,v:*const TokenReceiveCapture,out:*mut TokenReceiveLink)->Status{
    boundary(||unsafe{
        let out=out.as_mut().ok_or(Status::InvalidInput)?;*out=TokenReceiveLink::default();
        let v=v.as_ref().ok_or(Status::InvalidInput)?;let policy=strict_init(&v.init)?;let fs=session(p)?;
        *out=fs.use_core(|w| {
            let r=fs.runtime.block_on(token_receive::capture_initialization_cached(w,&policy,AccountId::new(v.init.definition),AccountId::new(v.init.recipient),
                AccountId::new(v.init.payer),common::HashType(v.tx_hash),&fs.receive_history)).map_err(map_error)?;
            // Owner-only C++ journal persists this metadata before sharing; this
            // call does not itself mark the link available or mutate the wallet.
            link(&r)
        })?;Ok(())
    })
}
#[unsafe(no_mangle)]
pub unsafe extern "C" fn field_session_token_receive_get(p:*const FieldSession,v:*const TokenReceiveVerify,owner:*const [u8;32],out:*mut TokenReceiveLink)->Status{
    boundary(||unsafe{
        let out=out.as_mut().ok_or(Status::InvalidInput)?;*out=TokenReceiveLink::default();
        let (r,policy)=decode(v.as_ref().ok_or(Status::InvalidInput)?)?;
        let owner=AccountId::new(*owner.as_ref().ok_or(Status::InvalidInput)?);let fs=session(p)?;
        *out=fs.use_core(|w|{
            let found=w.storage().key_chain().private_account(owner).ok_or(SessionError::AccountNotFound)?;
            if r.recipient().map_err(map_error)?!=owner||r.npk!=found.key_chain.nullifier_public_key.0||
                r.vpk.as_slice()!=found.key_chain.viewing_public_key.to_bytes()||*found.kind!=lee_core::PrivateAccountKind::Regular||
                !token_receive::current_token_holding(found.account,r.program,r.definition){return Err(SessionError::Serialization)}
            fs.runtime.block_on(verify(w,&r,&policy,None,&fs.receive_history))?;
            link(&r)
        })?;Ok(())
    })
}
#[unsafe(no_mangle)]
pub unsafe extern "C" fn field_session_token_receive_recover(p:*const FieldSession,v:*const TokenReceiveRecover,out:*mut TokenReceiveLink)->Status{
    boundary(||unsafe{
        let out=out.as_mut().ok_or(Status::InvalidInput)?;*out=TokenReceiveLink::default();
        let v=v.as_ref().ok_or(Status::InvalidInput)?;
        if !canonical_context(v.zone,v.program,v.image){return Err(Status::InvalidInput)}
        let policy=TokenReceivePolicy::canonical_testnet(v.immutable);
        let owner=AccountId::new(v.recipient);let definition=AccountId::new(v.definition);let fs=session(p)?;
        *out=fs.use_core(|w|fs.runtime.block_on(async{
            tokio::time::timeout(token_receive::HISTORY_BUDGET,async{
                let r=token_receive::locate_initialization_cached(w,&policy,definition,owner,&fs.receive_history).await.map_err(map_error)?;
                // No candidate leaves the session before the entire existing
                // sender verifier (including recovery binding and head recheck).
                verify(w,&r,&policy,None,&fs.receive_history).await?;
                link(&r)
            }).await.map_err(|_|SessionError::HistoryPending)?
        }))?;Ok(())
    })
}
#[unsafe(no_mangle)]
pub unsafe extern "C" fn field_session_token_foreign_send(p:*const FieldSession,v:*const TokenForeignSend,opts:*const Options,out:*mut SendResult)->Status {
    boundary(||unsafe{
        let out=out.as_mut().ok_or(Status::InvalidInput)?;*out=SendResult::default();
        let v=v.as_ref().ok_or(Status::InvalidInput)?;let opts=opts.as_ref().ok_or(Status::InvalidInput)?;
        let (r,policy)=decode(&v.request)?;let source=AccountId::new(v.source);let amount=u128::from_le_bytes(v.amount);
        let payer=if v.source_public{AccountIdWithPrivacy::Public(source)}else{AccountIdWithPrivacy::Private(source)};
        let fees=opts.fees();
        if opts.allow_revert||fees.payer!=Some(payer)||fees.tip!=0||fees.refund_to.is_some()||amount==0||
            (v.source_public&&!opts.dry_run&&(fees.gas_limit.is_none()||fees.max_fee.is_none())){return Err(Status::InvalidInput)}
        let programs=catalog(v.request.program,v.request.image,v.packed_program,v.packed_program_len)?;
        let fs=session(p)?;*out=fs.use_core(|w|{
            let (ready,evidence)=fs.runtime.block_on(verify(w,&r,&policy,None,&fs.receive_history))?;
            if evidence!=v.evidence||(!v.source_public&&w.storage().last_synced_block()!=ready.head_height()){return Ok(SendOutcome::Refused(3))}
            let (mut mentions,msg,delivery)=token_receive::outbound(w,&r,&policy,&ready,source,!v.source_public,amount).map_err(map_error)?;
            // NEVER call stock send_tx dry run for a public source. Public
            // unsigned quote is separate keyless measurement (see module).
            if v.source_public&&opts.dry_run {
                let q=fs.runtime.block_on(crate::token_public_quote::public_quote(w,&r,&policy,&ready,source,amount,v.source_state_hash,evidence.recovery_bound,&programs,fees)).map_err(map_error)?;
                return Ok(SendOutcome::Quote(q));
            }
            fs.runtime.block_on(token_receive::recheck(w.client(),&r,&policy,&ready)).map_err(map_error)?;
            apply_options(w,fees,opts.dry_run);
            let check=|rows:&[SelectedActorState]|source_check(rows,source,r.program,r.definition,amount,v.source_state_hash);
            let result=if v.source_public&&evidence.recovery_bound {
                // Exact root-only ordinary public dispatch: no recovery proof
                // fallback. Recipient state is not a declared public actor.
                mentions.truncate(1);
                fs.runtime.block_on(w.send_pub_tx_with_pre_check(mentions,0,msg,Some(source),check)).map(|hash|(hash,0))
            }else{
                discard_secrets(fs.runtime.block_on(w.send_tx_with_pre_check(mentions,0,msg,&programs,None,delivery,None,check)))
            };
            let fee=reset_options(w);Ok(outcome(result,fee,opts.dry_run))
        })?.into();Ok(())
    })
}

#[cfg(test)]
mod tests {
    use super::*;
    #[test]
    fn fixed_wire_layout_and_policy() {
        assert_eq!(std::mem::size_of::<TokenReceiveVerify>(),232);
        assert_eq!(std::mem::size_of::<TokenReceiveEvidence>(),296);
        assert_eq!(std::mem::size_of::<TokenForeignSend>(),632);
        assert_eq!(std::mem::size_of::<TokenReceiveInit>(),216);
        assert_eq!(std::mem::size_of::<TokenReceiveCapture>(),248);
        assert_eq!(std::mem::size_of::<TokenReceiveRecover>(),161);
        assert_eq!(std::mem::size_of::<TokenReceiveLink>(),2018);
        assert!(!canonical_context([0;32],[0;32],[0;32]));
    }
}

#[unsafe(no_mangle)]
pub unsafe extern "C" fn field_session_token_head_descendant(p:*const FieldSession,v:*const TokenReceiveInit,old_height:u64,
    old_hash:*const [u8;32],new_height:u64,new_hash:*const [u8;32])->Status{
    boundary(||unsafe{
        let v=v.as_ref().ok_or(Status::InvalidInput)?;let policy=strict_init(v)?;
        // A creation-scan prefix is scoped to its exact reviewed definition,
        // private holder, public payer and policy, within this FieldSession.
        let creation_context=Sha256::new().chain_update(b"field/token-link-create-scan/v1\0")
            .chain_update(v.zone).chain_update(v.program).chain_update(v.image).chain_update(v.definition)
            .chain_update(v.recipient).chain_update(v.payer).chain_update([u8::from(v.immutable)]).finalize().into();
        let old=common::HashType(*old_hash.as_ref().ok_or(Status::InvalidInput)?);
        let new=common::HashType(*new_hash.as_ref().ok_or(Status::InvalidInput)?);
        let fs=session(p)?;
        fs.use_core(|w|fs.runtime.block_on(token_receive::verify_descendant_cached(w.client(),&policy,old_height,old,new_height,new,creation_context,&fs.receive_history)).map_err(map_error))?;
        Ok(())
    })
}

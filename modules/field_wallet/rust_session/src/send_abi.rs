// SPDX-License-Identifier: MIT OR Apache-2.0
//! Private compatibility transport. The surrounding C++ Session remains
//! responsible for verified route terms, permissions, journal and single-use approval.
use lee::{AccountId,program::Program,privacy_preserving_transaction::circuit::ProgramCatalog};
use wallet::{AccountIdentity,AccountMention,DeclaredFee,DryRunReport};
use crate::{abi::{boundary,session,Status},query_abi::{Options,FeeState},session::FieldSession,send::{Recipient,SendOutcome}};

#[repr(C)]
pub struct NativeRequest{
    from:[u8;32],source_public:bool,recipient_kind:u32,to:[u8;32],npk:[u8;32],vpk:[u8;1184],amount:[u8;16],
}
#[repr(C)]
pub struct Mention{kind:u32,account:[u8;32],program:[u8;32],authorizes:bool}
#[repr(C)]
pub struct DisclosedProgram{account:[u8;32],image:[u8;32],bytes:*const u8,len:usize}
#[repr(C)]
#[derive(Default)]
pub struct Declared{
    kind:u32,payer:[u8;32],gas_limit:u64,tip:u64,max_fee:[u8;16],reserve:[u8;16],
    has_refund_to:bool,refund_to:[u8;32],
}
impl From<Option<DeclaredFee>> for Declared{
    fn from(f:Option<DeclaredFee>)->Self{
        match f {
            Some(DeclaredFee::Public(f))=>Self{kind:1,payer:*f.payer.value(),gas_limit:f.gas_limit,tip:f.tip,max_fee:f.max_fee.to_le_bytes(),..Default::default()},
            Some(DeclaredFee::Private(f))=>Self{kind:2,payer:*f.payer.value(),tip:f.tip,reserve:f.reserve.to_le_bytes(),
                has_refund_to:f.refund_to.is_some(),refund_to:f.refund_to.map(|id|*id.value()).unwrap_or_default(),..Default::default()},
            None=>Default::default(),
        }
    }
}
#[repr(C)]
#[derive(Default)]
pub struct Quote{
    state:FeeState,cycles:u64,fee_at_head:[u8;16],reserve_at_head:[u8;16],wire_bytes:u64,reverted:bool,
    headroom_blocks:u64,exec_ceiling:u64,stor_ceiling:u64,headroom_reserve:[u8;16],claims:u64,swept:[u8;16],signer_actor_count:u64,
}
impl From<DryRunReport> for Quote{
    fn from(r:DryRunReport)->Self{match r{
        DryRunReport::Public{quote,cycles,wire_bytes,fee_at_head,reserve_at_head,revert_reason,signer_actors,..}=>Self{
            state:quote.into(),cycles,wire_bytes,fee_at_head:fee_at_head.to_le_bytes(),reserve_at_head:reserve_at_head.to_le_bytes(),
            reverted:revert_reason.is_some(),signer_actor_count:signer_actors.len() as u64,..Default::default()},
        DryRunReport::Private{quote,cycles,wire_bytes,fee_at_head,headroom_blocks,exec_ceiling,stor_ceiling,headroom_reserve,claims,swept,signer_actors,..}=>Self{
            state:quote.into(),cycles,wire_bytes,fee_at_head:fee_at_head.to_le_bytes(),
            headroom_blocks,exec_ceiling,stor_ceiling,headroom_reserve:headroom_reserve.to_le_bytes(),claims:claims as u64,
            swept:swept.to_le_bytes(),signer_actor_count:signer_actors.len() as u64,..Default::default()},
    }}
}
#[repr(C)]
#[derive(Default)]
pub struct SendResult{
    // code matches upstream numeric FfiOperationError; Status returned by C ABI
    // distinguishes transport/input failures before dispatch.
    stock_code:u32,success:bool,is_dry_run:bool,has_hash:bool,hash:[u8;32],fee:Declared,dry_run:Quote,secret_count:u64,
}
impl From<SendOutcome> for SendResult{
    fn from(o:SendOutcome)->Self{match o {
        SendOutcome::Refused(code)=>Self{stock_code:code,..Default::default()},
        SendOutcome::IndeterminateHash{hash,fee,secret_count}=>Self{stock_code:99,has_hash:true,hash,fee:fee.into(),secret_count:secret_count as u64,..Default::default()},
        SendOutcome::Submitted{hash,fee,secret_count}=>Self{success:true,has_hash:true,hash,fee:fee.into(),secret_count:secret_count as u64,..Default::default()},
        SendOutcome::Quote(r)=>Self{success:true,is_dry_run:true,fee:Some(r.fee()).into(),dry_run:r.into(),..Default::default()},
    }}
}

unsafe fn slice<'a,T>(p:*const T,n:usize)->Result<&'a [T],Status>{
    if n==0 {return Ok(&[]);}
    if p.is_null() || n > isize::MAX as usize / std::mem::size_of::<T>().max(1) {return Err(Status::InvalidInput);}
    Ok(unsafe{std::slice::from_raw_parts(p,n)})
}
fn account_mentions(rows:&[Mention])->Result<Vec<AccountMention>,Status>{
    rows.iter().map(|a|{
        let id=AccountId::new(a.account);
        let role=match a.kind {
            0=>AccountIdentity::Public(id),
            1 if !a.authorizes=>AccountIdentity::PublicNoSign(id),
            2=>AccountIdentity::PrivateOwned(id),
            _=>return Err(Status::InvalidInput),
        };
        let m=role.select_program_actor_state(AccountId::new(a.program));
        Ok(if a.authorizes{m}else{m.without_authorization()})
    }).collect()
}
fn image_id(bytes:[u8;32])->[u32;8]{
    std::array::from_fn(|i|u32::from_le_bytes(bytes[i*4..(i+1)*4].try_into().expect("exact four bytes")))
}
unsafe fn catalog(d:&DisclosedProgram)->Result<ProgramCatalog,Status>{
    let bytes=unsafe{slice(d.bytes,d.len)}?.to_vec();
    let p=Program::new(bytes.into()).map_err(|_|Status::Serialization)?;
    if p.id()!=image_id(d.image){return Err(Status::InvalidInput);}
    Ok([(AccountId::new(d.account),p)].into_iter().collect())
}

#[unsafe(no_mangle)]
pub unsafe extern "C" fn field_session_native_send(p:*const FieldSession,r:*const NativeRequest,opts:*const Options,out:*mut SendResult)->Status{
    boundary(|| unsafe{
        let out=out.as_mut().ok_or(Status::InvalidInput)?;*out=SendResult::default();
        let r=r.as_ref().ok_or(Status::InvalidInput)?;let o=opts.as_ref().ok_or(Status::InvalidInput)?;
        if o.allow_revert{return Err(Status::InvalidInput);}
        let to=match r.recipient_kind{
            0=>Recipient::Public(AccountId::new(r.to)),
            1=>Recipient::OwnedPrivate(AccountId::new(r.to)),
            2=>Recipient::ForeignPrivate{npk:r.npk,vpk:r.vpk.to_vec()},
            _=>return Err(Status::InvalidInput),
        };
        *out=session(p)?.native_transfer(AccountId::new(r.from),r.source_public,to,u128::from_le_bytes(r.amount),o.fees(),o.dry_run)?.into();
        Ok(())
    })
}
#[unsafe(no_mangle)]
pub unsafe extern "C" fn field_session_generic_public(p:*const FieldSession,mentions:*const Mention,count:usize,root:usize,
    message:*const u8,len:usize,payer:*const [u8;32],opts:*const Options,out:*mut SendResult)->Status{
    boundary(|| unsafe{
        let out=out.as_mut().ok_or(Status::InvalidInput)?;*out=SendResult::default();
        let opts=opts.as_ref().ok_or(Status::InvalidInput)?;if opts.allow_revert{return Err(Status::InvalidInput);}
        let a=account_mentions(slice(mentions,count)?)?;
        *out=session(p)?.generic_public(a,root,slice(message,len)?.to_vec(),payer.as_ref().map(|p|AccountId::new(*p)),opts.fees(),opts.dry_run)?.into();Ok(())
    })
}
#[unsafe(no_mangle)]
pub unsafe extern "C" fn field_session_generic_private(p:*const FieldSession,mentions:*const Mention,count:usize,root:usize,
    message:*const u8,len:usize,program:*const DisclosedProgram,opts:*const Options,out:*mut SendResult)->Status{
    boundary(|| unsafe{
        let out=out.as_mut().ok_or(Status::InvalidInput)?;*out=SendResult::default();
        let opts=opts.as_ref().ok_or(Status::InvalidInput)?;if opts.allow_revert{return Err(Status::InvalidInput);}
        let a=account_mentions(slice(mentions,count)?)?;
        let program=program.as_ref().ok_or(Status::InvalidInput)?;
        *out=session(p)?.generic_private(a,root,slice(message,len)?.to_vec(),catalog(program)?,opts.fees(),opts.dry_run)?.into();Ok(())
    })
}

#[repr(C)]
pub struct ExactReceiptRequest{
    position:u64,commitment:[u8;32],receipt_nullifier_hash:[u8;32],from_account:[u8;32],from_program:[u8;32],to_account:[u8;32],to_program:[u8;32],
    recipient:[u8;32],definition:[u8;32],amount:[u8;16],image:[u8;32],payer:[u8;32],gas:u64,max_fee:[u8;16],
    message:*const u8,message_len:usize,packed_program:*const u8,packed_program_len:usize,dry_run:bool,
}
#[unsafe(no_mangle)]
pub unsafe extern "C" fn field_session_receive_exact(p:*const FieldSession,r:*const ExactReceiptRequest,out:*mut SendResult)->Status{
    boundary(||unsafe{
        use crate::exact_claim::{ReviewedMessage,Refused,ResultKind};
        use lee_core::{Commitment,account::Actor,program::MessageBody};
        let out=out.as_mut().ok_or(Status::InvalidInput)?;*out=SendResult::default();
        let r=r.as_ref().ok_or(Status::InvalidInput)?;
        let expected=ReviewedMessage{
            position:r.position,commitment:Commitment::from_byte_array(r.commitment),receipt_nullifier_hash:r.receipt_nullifier_hash,
            body:MessageBody{from:Actor::new(AccountId::new(r.from_account),AccountId::new(r.from_program)),
                to:Actor::new(AccountId::new(r.to_account),AccountId::new(r.to_program)),
                message:slice(r.message,r.message_len)?.to_vec()},
            owned_destination:AccountId::new(r.recipient),token_program:AccountId::new(r.to_program),
            definition:AccountId::new(r.definition),amount:u128::from_le_bytes(r.amount),image:image_id(r.image),
            payer:AccountId::new(r.payer),gas:r.gas,max_fee:u128::from_le_bytes(r.max_fee),
        };
        let o=session(p)?.exact_claim(&expected,slice(r.packed_program,r.packed_program_len)?.to_vec(),r.dry_run)?;
        *out=match o{
            ResultKind::Quote(q)=>SendOutcome::Quote(q),
            ResultKind::Returned(hash,fee,count)=>SendOutcome::Submitted{hash:hash.0,fee,secret_count:count},
            ResultKind::Refused(e)=>SendOutcome::Refused(match e{
                Refused::Missing=>24,Refused::Unowned=>11,Refused::Transport=>8,
                Refused::Mismatch|Refused::InvalidTypedBody=>3,Refused::Catalog=>20}),
            ResultKind::Indeterminate=>SendOutcome::Refused(99),
            ResultKind::IndeterminateHash(hash,fee,count)=>SendOutcome::IndeterminateHash{hash:hash.0,fee,secret_count:count},
        }.into();Ok(())
    })
}

#[cfg(test)]
mod tests{
    use super::*;
    #[test]
    fn c_layout_and_indeterminate_hash_retained(){
        assert_eq!(std::mem::size_of::<Options>(),136);
        assert_eq!(std::mem::size_of::<NativeRequest>(),1304);
        assert_eq!(std::mem::size_of::<Declared>(),128);
        assert_eq!(std::mem::size_of::<Quote>(),200);
        assert_eq!(std::mem::size_of::<SendResult>(),376);
        assert_eq!(std::mem::size_of::<ExactReceiptRequest>(),408);
        let result=SendResult::from(SendOutcome::IndeterminateHash{hash:[3;32],fee:None,secret_count:1});
        assert!(!result.success&&result.has_hash&&result.stock_code==99&&result.hash==[3;32]&&result.secret_count==1);
    }
}

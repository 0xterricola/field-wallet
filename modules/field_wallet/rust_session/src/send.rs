// SPDX-License-Identifier: MIT OR Apache-2.0
//! Compatibility send core, only for existing reviewed C++ operations. The
//! isolated crate is not wired to production; no approval bypass/exported SDK.
use lee::{AccountId,privacy_preserving_transaction::circuit::ProgramCatalog};
use lee_core::{PrivateAccountKind,NullifierPublicKey,SharedSecretKey,encryption::ViewingPublicKey};
use wallet::{AccountIdentity,AccountMention,DeclaredFee,DryRunReport,ExecutionFailureKind,FeeParams,
    account::AccountIdWithPrivacy,program_facades::{CreditDelivery,native_token_transfer::NativeTokenTransfer}};
use crate::session::{FieldSession,SessionError};

pub(crate) enum SendOutcome {
    Submitted {hash:[u8;32],fee:Option<DeclaredFee>,secret_count:usize},
    Quote(DryRunReport),
    IndeterminateHash {hash:[u8;32],fee:Option<DeclaredFee>,secret_count:usize},
    Refused(u32), // exact stock FfiOperationError numeric mapping for caller
}
// Match upstream core_ffi::wallet::map_execution_error, not a more optimistic
// interpretation. 21/99/8 are not definitive non-submission; preserve quarantine.
fn stock_error(e:ExecutionFailureKind)->u32{
    match e {
        ExecutionFailureKind::SequencerClientError(s) if s.contains("Incorrect fee")=>21,
        ExecutionFailureKind::InsufficientFundsError=>12,
        ExecutionFailureKind::SimulatedRevert(_)=>26,
        ExecutionFailureKind::KeyNotFoundError=>11,
        ExecutionFailureKind::StorageError(_)=>7,
        ExecutionFailureKind::SequencerError(_)|ExecutionFailureKind::SequencerClientError(_)=>8,
        _=>99,
    }
}
type RawSend=Result<(common::HashType,usize),ExecutionFailureKind>;
pub(crate) fn discard_secrets(r:Result<(common::HashType,Vec<SharedSecretKey>),ExecutionFailureKind>)->RawSend{
    r.map(|(hash,secrets)|(hash,secrets.len()))
}
pub(crate) fn outcome(r:RawSend,fee:Option<DeclaredFee>,dry:bool)->SendOutcome{
    match r {
        Ok((hash,count)) if !dry=>SendOutcome::Submitted{hash:hash.0,fee,secret_count:count},
        Err(ExecutionFailureKind::DryRun(r)) if dry=>SendOutcome::Quote(*r),
        Ok((hash,count))=>SendOutcome::IndeterminateHash{hash:hash.0,fee,secret_count:count},
        Err(e)=>SendOutcome::Refused(stock_error(e)),
    }
}
pub(crate) fn apply_options(w:&mut wallet::WalletCore<sequencer_service_rpc::SequencerClient>, fees:FeeParams,dry:bool){
    let _=w.take_declared_fee();
    w.set_fee_params(fees);
    w.set_dry_run(dry);
    w.set_allow_revert(false);
}
pub(crate) fn reset_options(w:&mut wallet::WalletCore<sequencer_service_rpc::SequencerClient>)->Option<DeclaredFee>{
    let fee=w.take_declared_fee();
    w.set_fee_params(FeeParams::default());w.set_dry_run(false);w.set_allow_revert(false);fee
}

pub(crate) enum Recipient {
    Public(AccountId), OwnedPrivate(AccountId),
    ForeignPrivate{npk:[u8;32],vpk:Vec<u8>},
}
impl Recipient {
    pub(crate) fn identity(self)->Result<AccountIdentity,SessionError>{
        match self {
            Self::Public(id)=>Ok(AccountIdentity::PublicNoSign(id)),
            Self::OwnedPrivate(id)=>Ok(AccountIdentity::PrivateOwned(id)),
            Self::ForeignPrivate{npk,vpk}=>Ok(AccountIdentity::PrivateForeign{
                npk:NullifierPublicKey(npk),vpk:ViewingPublicKey::from_bytes(vpk).map_err(|_|SessionError::Serialization)?,
                kind:PrivateAccountKind::Regular}),
        }
    }
}
impl FieldSession {
    pub(crate) fn native_transfer(&self,sender:AccountId,source_public:bool,recipient:Recipient,
        amount:u128,fees:FeeParams,dry:bool)->Result<SendOutcome,SessionError>{
        // Exact six stock native shapes (two source kinds × three recipient kinds).
        // Pure public stock preview signs even in dry-run mode; Field must not call it.
        if amount==0 || (dry&&source_public&&matches!(recipient,Recipient::Public(_))){
            return Ok(SendOutcome::Refused(3));
        }
        if dry && source_public && !matches!(recipient,Recipient::Public(_))
            && fees.payer != Some(AccountIdWithPrivacy::Public(sender)) {
            return Ok(SendOutcome::Refused(3));
        }
        let to=recipient.identity()?;
        let from=if source_public{AccountIdentity::Public(sender)}else{AccountIdentity::PrivateOwned(sender)};
        // Field never permits unsupported private-funded fee routes with public signer,
        // or fee-only signer without explicit approval. Existing C++ binds payer terms.
        self.use_core(|w|{
            if source_public {
                if w.get_account_initial_key(sender).is_none(){return Ok(SendOutcome::Refused(11));}
            } else if !matches!(w.resolve_private_account(sender),Some(AccountIdentity::PrivateOwned(id)) if id==sender){
                return Ok(SendOutcome::Refused(11));
            }
            if let AccountIdentity::PrivateOwned(id)=&to {
                if !matches!(w.resolve_private_account(*id),Some(AccountIdentity::PrivateOwned(found)) if found==*id){
                    return Ok(SendOutcome::Refused(11));
                }
            }
            apply_options(w,fees,dry);
            let r=discard_secrets(self.runtime.block_on(NativeTokenTransfer(w).transfer(from,to,amount,CreditDelivery::Automatic)));
            let fee=reset_options(w);
            Ok(outcome(r,fee,dry))
        })
    }
    pub(crate) fn generic_public(&self,accounts:Vec<AccountMention>,root:usize,message:Vec<u8>,payer:Option<AccountId>,
        fees:FeeParams,dry:bool)->Result<SendOutcome,SessionError>{
        if dry||accounts.is_empty()||root>=accounts.len()||accounts.iter().any(|a|a.identity.is_private()){
            return Ok(SendOutcome::Refused(3));
        }
        self.use_core(|w|{
            apply_options(w,fees,false);
            let r=self.runtime.block_on(w.send_pub_tx_paid_by(accounts,root,message,payer)).map(|hash|(hash,0));
            let fee=reset_options(w);
            Ok(outcome(r,fee,false))
        })
    }
    pub(crate) fn generic_private(&self,accounts:Vec<AccountMention>,root:usize,message:Vec<u8>,programs:ProgramCatalog,
        fees:FeeParams,dry:bool)->Result<SendOutcome,SessionError>{
        if accounts.is_empty()||root>=accounts.len()||!accounts.iter().any(|a|a.identity.is_private()){
            return Ok(SendOutcome::Refused(3));
        }
        // Explicitly typed payer. Private-paid review cannot contain public authorization,
        // since that path may sign a public witness before returning a dry run.
        match fees.payer {
            Some(AccountIdWithPrivacy::Private(_)) if accounts.iter().any(|a|!a.identity.is_private()&&a.authorizes)=>
                return Ok(SendOutcome::Refused(3)),
            Some(_) => (),
            None=>return Ok(SendOutcome::Refused(3)),
        }
        self.use_core(|w|{
            apply_options(w,fees,dry);
            let r=discard_secrets(self.runtime.block_on(w.send_privacy_preserving_tx(accounts,root,message,&programs)));
            let fee=reset_options(w);
            Ok(outcome(r,fee,dry))
        })
    }
}

#[cfg(test)]
mod tests{
    use super::*;
    #[test]
    fn stock_unknown_and_refusal_classifications(){
        assert_eq!(stock_error(ExecutionFailureKind::InsufficientFundsError),12);
        assert_eq!(stock_error(ExecutionFailureKind::SimulatedRevert("synthetic".into())),26);
        assert_eq!(stock_error(ExecutionFailureKind::SequencerClientError("Incorrect fee".into())),21);
        assert_eq!(stock_error(ExecutionFailureKind::SequencerClientError("lost response".into())),8);
        assert_eq!(stock_error(ExecutionFailureKind::MultiSequencerTransactionSendError),99);
        assert_eq!(stock_error(ExecutionFailureKind::PrivateFeeBelowHead("synthetic".into())),99);
    }
    #[test]
    fn native_recipient_shapes(){
        let id=AccountId::new([3;32]);
        assert!(matches!(Recipient::Public(id).identity(),Ok(AccountIdentity::PublicNoSign(v)) if v==id));
        assert!(matches!(Recipient::OwnedPrivate(id).identity(),Ok(AccountIdentity::PrivateOwned(v)) if v==id));
        assert!(matches!(Recipient::ForeignPrivate{npk:[1;32],vpk:vec![0;1183]}.identity(),Err(SessionError::Serialization)));
        assert!(matches!(Recipient::ForeignPrivate{npk:[1;32],vpk:vec![0;1184]}.identity(),Ok(AccountIdentity::PrivateForeign{..})));
    }
    #[test]
    fn unexpected_success_during_dry_run_is_indeterminate(){
        let r=outcome(Ok((common::HashType([9;32]),1)),None,true);
        assert!(matches!(r,SendOutcome::IndeterminateHash{hash,secret_count:1,..} if hash==[9;32]));
    }
}

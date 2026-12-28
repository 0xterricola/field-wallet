// SPDX-License-Identifier: MIT OR Apache-2.0
//! Pinned WalletCore compatibility reads and local account lifecycle. No secret
//! material except public receive keys which current Field already exposes.
use lee::{Account, AccountId};
use wallet::{account::AccountIdWithPrivacy, FeeParams, FeeStateQuote, WalletSequencerClient};
use crate::session::{FieldSession,SessionError};

// Status is one observation, not a wait for inclusion. Keeping this bound
// below the host RPC deadline prevents a pending hash from monopolizing the
// wallet session and blocking unrelated account/status requests.
const TX_STATUS_BUDGET:std::time::Duration=std::time::Duration::from_secs(3);
async fn observe_transaction<T,E>(budget:std::time::Duration,
    query:impl std::future::Future<Output=Result<Option<(T,u64)>,E>>,
    matches:impl FnOnce(&T)->bool)->Result<bool,SessionError>{
    match tokio::time::timeout(budget,query).await {
        Ok(Ok(None))=>Ok(false),
        Ok(Ok(Some((tx,height)))) if height!=0&&matches(&tx)=>Ok(true),
        Ok(Ok(Some(_)))=>Err(SessionError::Serialization),
        Ok(Err(_))|Err(_)=>Err(SessionError::Network),
    }
}
impl FieldSession {
    pub(crate) fn create_account(&self, public:bool)->Result<AccountId,SessionError> {
        self.use_core(|w| Ok(if public {w.create_new_account_public(None).0} else {w.create_new_account_private(None).0}))
    }
    pub(crate) fn accounts(&self)->Result<Vec<AccountIdWithPrivacy>,SessionError>{
        self.use_core(|w| Ok(w.storage().key_chain().account_ids().map(|(a,_)|a).collect()))
    }
    pub(crate) fn account(&self,id:AccountId,public:bool)->Result<Account,SessionError>{
        self.use_core(|w| {
            if public {self.runtime.block_on(w.get_account_public(id)).map_err(|_|SessionError::Network)?}
            else {w.get_account_private(id)}.ok_or(SessionError::AccountNotFound)
        })
    }
    /// Display-only parallel public RPC reads on the existing session and
    /// configured sequencer. Never query an owned private account as public.
    /// No writes, signing, proof generation or wallet sync.
    pub(crate) fn public_display_accounts(&self, ids:&[AccountId])->Result<(u64,[u8;32],Vec<Option<Account>>),SessionError>{
        if ids.is_empty()||ids.len()>24{return Err(SessionError::Serialization);}
        self.use_core(|w| {
            if ids.iter().any(|id|w.storage().key_chain().private_account(*id).is_some()){
                return Err(SessionError::Serialization);
            }
            let w=&*w;
            self.runtime.block_on(async {
                // One coherent observation window. Read the initial block
                // concurrently with artifacts, then re-read that block and
                // tip. No snapshot if a block or same-height fork intervened.
                // One retry at a changed head, never indefinite.
                for _ in 0..2 {
                    let height=w.get_last_block_id().await.map_err(|_|SessionError::Network)?;
                    if height==0{return Err(SessionError::Network);}
                    let gather=async {
                        let mut out=Vec::with_capacity(ids.len());
                        for chunk in ids.chunks(8){
                            let read=|i:usize|async move {
                                let id=*chunk.get(i)?;
                                Some(w.get_account_public(id).await.ok().flatten())
                            };
                            let (a,b,c,d,e,f,g,h)=tokio::join!(read(0),read(1),read(2),read(3),read(4),read(5),read(6),read(7));
                            out.extend([a,b,c,d,e,f,g,h].into_iter().flatten());
                        }
                        out
                    };
                    let (before,out)=tokio::join!(w.get_block(height),gather);
                    let before=before.map_err(|_|SessionError::Network)?.ok_or(SessionError::Network)?;
                    let (tip,after)=tokio::join!(w.get_last_block_id(),w.get_block(height));
                    let after=after.map_err(|_|SessionError::Network)?.ok_or(SessionError::Network)?;
                    if before.header.block_id!=height||after.header.block_id!=height||
                        before.header.hash!=after.header.hash||tip.map_err(|_|SessionError::Network)?!=height||
                        w.get_last_block_id().await.map_err(|_|SessionError::Network)?!=height{
                        continue;
                    }
                    return Ok((height,before.header.hash.0,out));
                }
                Err(SessionError::Network)
            })
        })
    }
    pub(crate) fn balance(&self,id:AccountId,public:bool)->Result<u128,SessionError>{
        self.use_core(|w| {
            if public {self.runtime.block_on(w.get_account_balance(id)).map_err(|_|SessionError::Network)}
            else {w.get_account_private(id).ok_or(SessionError::AccountNotFound)?.data.native_balance().map_err(|_|SessionError::Serialization)}
        })
    }
    pub(crate) fn height(&self,synced:bool)->Result<u64,SessionError>{
        self.use_core(|w| if synced {Ok(w.storage().last_synced_block())} else {
            self.runtime.block_on(w.get_last_block_id()).map_err(|_|SessionError::Network)
        })
    }
    pub(crate) fn head_identity(&self)->Result<(u64,[u8;32]),SessionError>{
        self.use_core(|w|self.runtime.block_on(async {
            let height=w.get_last_block_id().await.map_err(|_|SessionError::Network)?;
            let block=w.get_block(height).await.map_err(|_|SessionError::Network)?.ok_or(SessionError::Network)?;
            if block.header.block_id!=height||w.get_last_block_id().await.map_err(|_|SessionError::Network)?!=height{
                return Err(SessionError::Network)
            }
            Ok((height,block.header.hash.0))
        }))
    }
    pub(crate) fn sync_to(&self,height:u64)->Result<(),SessionError>{
        self.use_core(|w|self.runtime.block_on(w.sync_to_block(height)).map_err(|_|SessionError::Sync))
    }
    pub(crate) fn initial_public_key(&self,id:AccountId)->Result<[u8;33],SessionError>{
        self.use_core(|w| {
            let key=w.get_account_initial_key(id).ok_or(SessionError::KeyNotFound)?;
            if AccountId::for_initial_key(&key)!=Some(id) {return Err(SessionError::Serialization);}
            key.encode().as_ref().try_into().map_err(|_|SessionError::Serialization)
        })
    }
    pub(crate) fn private_receive_keys(&self,id:AccountId)->Result<([u8;32],[u8;1184]),SessionError>{
        self.use_core(|w|{
            let k=w.storage().key_chain().private_account(id).ok_or(SessionError::AccountNotFound)?.key_chain;
            let npk=k.nullifier_public_key.0;
            let vpk=k.viewing_public_key.to_bytes();
            Ok((npk,vpk.try_into().map_err(|_|SessionError::Serialization)?))
        })
    }
    pub(crate) fn sequencer(&self)->Result<String,SessionError>{
        self.use_core(|w|Ok(w.client_url().to_string()))
    }
    pub(crate) fn fee_state(&self)->Result<FeeStateQuote,SessionError>{
        self.use_core(|w|self.runtime.block_on(WalletSequencerClient::get_fee_state(w.client())).map_err(|_|SessionError::Network))
    }
    pub(crate) fn poll(&self,hash:[u8;32])->Result<bool,SessionError>{
        // A found transaction is inclusion evidence only; execution success
        // or reversion is established separately by the verified receipt.
        // Not found and transport failure never authorize a retry/send.
        self.use_core(|w| {
            let expected=common::HashType(hash);
            self.runtime.block_on(observe_transaction(TX_STATUS_BUDGET,
                w.get_transaction(expected),|tx|tx.hash()==expected))
        })
    }
    pub(crate) fn set_options(&self,fees:FeeParams,dry_run:bool,allow_revert:bool)->Result<(),SessionError>{
        self.use_core(|w|{w.set_fee_params(fees);w.set_dry_run(dry_run);w.set_allow_revert(allow_revert);Ok(())})
    }
}


#[cfg(test)]
mod transaction_status_tests {
    use super::*;
    #[test]
    fn single_lookup_distinguishes_absence_error_timeout_and_mismatch(){
        let runtime=tokio::runtime::Builder::new_current_thread().enable_time().build().unwrap();
        runtime.block_on(async{
            let budget=std::time::Duration::from_millis(10);
            let once=std::cell::Cell::new(0);
            let lookup=async{once.set(once.get()+1);Ok::<_,()>(None::<(u8,u64)>)};
            assert!(matches!(observe_transaction(budget,lookup,|_|true).await,Ok(false)));
            assert_eq!(once.get(),1);
            assert!(matches!(observe_transaction(budget,async{Ok::<_,()>(Some((7,9)))},|tx|*tx==7).await,Ok(true)));
            assert!(matches!(observe_transaction(budget,async{Ok::<_,()>(Some((8,9)))},|tx|*tx==7).await,Err(SessionError::Serialization)));
            assert!(matches!(observe_transaction(budget,async{Ok::<_,()>(Some((7,0)))},|tx|*tx==7).await,Err(SessionError::Serialization)));
            assert!(matches!(observe_transaction(budget,async{Err::<Option<(u8,u64)>,_>(())},|_|true).await,Err(SessionError::Network)));
            let stalled=async{tokio::time::sleep(std::time::Duration::from_secs(60)).await;Ok::<_,()>(None::<(u8,u64)>)};
            assert!(matches!(observe_transaction(budget,stalled,|_|true).await,Err(SessionError::Network)));
        });
    }
}

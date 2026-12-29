// SPDX-License-Identifier: MIT OR Apache-2.0
//! Field's experimental token-specific private receive link, pinned LEZ 0.4.1.
//! A verified historical empty holding is not proof of current balance/unspent
//! state. Asynchronous receiver delivery can fail after sender debit.
//! Caller must independently check canonical artifact and registry policy,
//! disclose link/async risks, bind exact link in review and persist attempt
//! before dispatch. No wallet secrets, network writes or output logging here.
use std::{collections::VecDeque,sync::Mutex,time::Duration};
use base64::{Engine, engine::general_purpose::URL_SAFE_NO_PAD};
use sha2::{Digest, Sha256};
use lee::{Account, AccountId, Actor};
use lee_core::{Commitment, NullifierPublicKey, account::Nonce, encryption::ViewingPublicKey,
    program::{PrivateAccountKind, PROGRAM_LOADER_ACCOUNT_ID}};
use common::{HashType, block::{Block,TransactionReceipt}, transaction::LeeTransaction, system_upgrades::is_system_upgrader_tx};
use wallet::{AccountIdentity, AccountMention, AsyncDelivery, WalletCore, WalletSequencerClient};

const PREFIX: &str = "field-token-receive:v1:";
const PAYLOAD: usize = 1464;
const LEN: usize = PAYLOAD + 32;
const DOMAIN: &[u8] = b"field/token-private-receive/v1\0";
const IMAGE: &str = "f55beffbaebed497c90ad487eab990d9d975987f37e215ec42418aa096536170";
const ZONE: &str = "52a0e23142834d7fd34215a14622015982d3c0b2e5c0252a74addf9bb6671bcb";
const PROGRAM: &str = "d7938095a321baf0b3acfd5837434c0694e32afeb3a948f1725fe3215997d6c9";
const FIRST_SEGMENT: &str = "ff923a5a8db08c7fb2cfaa992708681aac22c719286f10a7a79bf213795ca85b";
const SEGMENTS: [&str; 3] = [FIRST_SEGMENT,
    "e75e90fe4abe0d6169f2b3b96f9d236db0c302ecebe994ef423d08782ddc0f6f",
    "9f45f39892be90da102efec59927a02082e2e4a41a552c2fe1dfd04c78ad3144"];
// Deliberately sanitized categorical errors: never print request bytes or raw upstream errors.
#[derive(Debug, Clone, Copy, PartialEq, Eq)]
pub enum ReceiveError { Format, Keys, Policy, WrongZone, WrongDefinition, Network, MissingHistory,
    InvalidHistory, ProgramChanged, InvalidInitialization, MissingCommitment, HeadChanged, HeadAdvanced,
    NotFresh, NotOwned, Amount, Delivery, HistoryPending, NoCompatibleHistory }
type Result<T> = std::result::Result<T, ReceiveError>;
fn bytes32(hexstr:&str)->[u8;32] { hex::decode(hexstr).expect("constant hex").try_into().expect("constant length") }
fn digest(data:&[u8])->[u8;32] { Sha256::new().chain_update(DOMAIN).chain_update(data).finalize().into() }
fn take<const N:usize>(slice:&mut &[u8])->Result<[u8;N]> {
    let (a,b)=slice.split_at_checked(N).ok_or(ReceiveError::Format)?;
    *slice=b; a.try_into().map_err(|_|ReceiveError::Format)
}
#[derive(Clone, PartialEq, Eq)]
pub struct TokenReceiveRequest {
    pub zone:[u8;32], pub program:AccountId, pub image:[u8;32], pub definition:AccountId,
    pub npk:[u8;32], pub vpk:[u8;1184], pub nonce:u128, pub init_tx:HashType,
    pub init_height:u64, pub init_block:HashType, pub public_payer:AccountId,
}
impl TokenReceiveRequest {
    fn viewing_key(&self)->Result<ViewingPublicKey> {
        // Pinned LEZ from_bytes checks length only; validate the actual KEM
        // encoding fallibly before stock encapsulation (which otherwise panics).
        let encoded:ml_kem::kem::Key<ml_kem::EncapsulationKey768> =
            self.vpk.as_slice().try_into().map_err(|_|ReceiveError::Keys)?;
        ml_kem::EncapsulationKey768::new(&encoded).map_err(|_|ReceiveError::Keys)?;
        ViewingPublicKey::from_bytes(self.vpk.to_vec()).map_err(|_|ReceiveError::Keys)
    }
    pub fn recipient(&self)->Result<AccountId> {
        Ok(AccountId::for_private_account(&NullifierPublicKey(self.npk),&self.viewing_key()?,&PrivateAccountKind::Regular))
    }
    fn payload(&self)->Vec<u8> {
        let mut b=Vec::with_capacity(PAYLOAD);
        for field in [&self.zone[..],self.program.value(),&self.image,self.definition.value(),&self.npk,&self.vpk,
            &self.nonce.to_le_bytes(),&self.init_tx.0,&self.init_height.to_le_bytes(),&self.init_block.0,self.public_payer.value()] {
            b.extend_from_slice(field);
        } b
    }
    pub fn fingerprint(&self)->[u8;32] { Sha256::digest(self.encode_unchecked().as_bytes()).into() }
    fn encode_unchecked(&self)->String {
        let mut b=self.payload(); b.extend_from_slice(&digest(&b));
        format!("{PREFIX}{}",URL_SAFE_NO_PAD.encode(b))
    }
    pub fn encode(&self)->Result<String> {
        self.recipient()?;
        if self.init_height==0 || self.nonce==0 {return Err(ReceiveError::Format)}
        Ok(self.encode_unchecked())
    }
    pub fn decode(encoded:&str)->Result<Self> {
        let b64=encoded.strip_prefix(PREFIX).ok_or(ReceiveError::Format)?;
        if b64.len()!=(LEN*8).div_ceil(6) {return Err(ReceiveError::Format)}
        let b=URL_SAFE_NO_PAD.decode(b64).map_err(|_|ReceiveError::Format)?;
        if b.len()!=LEN || b[PAYLOAD..]!=digest(&b[..PAYLOAD]) {return Err(ReceiveError::Format)}
        let mut s=&b[..PAYLOAD];
        let r=Self {zone:take(&mut s)?,program:AccountId::new(take(&mut s)?),image:take(&mut s)?,definition:AccountId::new(take(&mut s)?),
            npk:take(&mut s)?,vpk:take(&mut s)?,nonce:u128::from_le_bytes(take(&mut s)?),init_tx:HashType(take(&mut s)?),
            init_height:u64::from_le_bytes(take(&mut s)?),init_block:HashType(take(&mut s)?),public_payer:AccountId::new(take(&mut s)?)};
        if !s.is_empty() || r.encode()?!=encoded {return Err(ReceiveError::Format)}
        Ok(r)
    }
    pub fn historical_commitment(&self)->Result<Commitment> { Ok(Commitment::new(&self.recipient()?,&self.known_state())) }
    fn known_state(&self)->Account {
        let mut state=vec![1];state.extend_from_slice(self.definition.value());state.extend_from_slice(&0u128.to_le_bytes());
        Account{nonce:Nonce(self.nonce),..Account::default()}.with_actor_state(self.program,state.into())
    }
}

/// Only canonical official Testnet deployment in production; exact trust
/// (registry, ELF digest, full header) separately reverified by product caller.
/// Never take these fields from untrusted link or dApp.
#[derive(Clone)]
pub struct TokenReceivePolicy { zone:[u8;32], program:AccountId, image:[u8;32], segments:Vec<AccountId>, header:Vec<u8> }
impl TokenReceivePolicy {
    pub fn canonical_testnet(immutable:bool)->Self {
        let mut header=vec![0];header.extend_from_slice(&bytes32(IMAGE));header.extend_from_slice(&bytes32(FIRST_SEGMENT));header.push(u8::from(immutable));
        Self{zone:bytes32(ZONE),program:AccountId::new(bytes32(PROGRAM)),image:bytes32(IMAGE),
            segments:SEGMENTS.iter().map(|s|AccountId::new(bytes32(s))).collect(),header}
    }
    // Local test fixture only; no production alternate mutable scope.
    #[cfg(test)]
    pub(crate) fn synthetic(zone:[u8;32],program:AccountId,header:Vec<u8>)->Self {
        Self{zone,program,image:bytes32(IMAGE),segments:vec![AccountId::new(header[33..65].try_into().unwrap())],header}
    }
    fn check(&self,r:&TokenReceiveRequest,definition:AccountId)->Result<()> {
        if r.zone!=self.zone {return Err(ReceiveError::WrongZone)}
        if r.program!=self.program || r.image!=self.image {return Err(ReceiveError::Policy)}
        if r.definition!=definition {return Err(ReceiveError::WrongDefinition)}
        Ok(())
    }
}
/// Private fields deliberately prevent construction from untrusted UI data.
#[derive(Clone)]
pub struct VerifiedReadiness { link_digest:[u8;32], height:u64, head:HashType, history:[u8;32], header:Vec<u8> }
impl VerifiedReadiness {
    pub fn head_height(&self)->u64 {self.height}
    pub fn head_hash(&self)->HashType {self.head}
    pub fn link_digest(&self)->[u8;32] {self.link_digest}
    pub fn history_hash(&self)->[u8;32] {self.history}
}
fn loader_contact(tx:&LeeTransaction, policy:&TokenReceivePolicy)->bool {
    if is_system_upgrader_tx(tx) {return true}
    std::iter::once(policy.program).chain(policy.segments.iter().copied()).any(|id|{
        let target=Actor::new(id,PROGRAM_LOADER_ACCOUNT_ID);
        match tx {
            LeeTransaction::Public(tx)=>tx.message().execution.root.to==target||tx.message().public_context.actors.contains_key(&target),
            LeeTransaction::PrivacyPreserving(tx)=>tx.message().execution.public_root.as_ref().is_some_and(|r|r.to==target)||tx.message().public_context.actors.contains_key(&target),
        }
    })
}
fn block_integrity(block:&Block,height:u64,previous:Option<HashType>)->Result<()> {
    if block.header.block_id!=height || block.recompute_hash()!=block.header.hash ||
        previous.is_some_and(|h|h!=block.header.prev_block_hash) ||
        block.body.receipts.len()>block.body.transactions.len() {return Err(ReceiveError::InvalidHistory)}
    Ok(())
}
fn check_init(tx:&LeeTransaction,receipt:TransactionReceipt,r:&TokenReceiveRequest,commitment:Commitment)->Result<()> {
    let err=ReceiveError::InvalidInitialization;
    if tx.hash()!=r.init_tx || !receipt.success || receipt.fee.tip!=0 {return Err(err)}
    let LeeTransaction::PrivacyPreserving(tx)=tx else {return Err(err)};
    let m=tx.message();let e=&m.execution;
    // Stock private action vector includes padding; only the unique exact
    // historical commitment is publicly verifiable, not all hidden action contents.
    if e.public_root.is_some() || e.private_actions.iter().filter(|a|a.commitment==commitment).count()!=1 ||
        e.program_image_claims.len()!=1 || e.proven_fee.is_some() || !e.async_messages.is_empty() ||
        tx.witness_set().entries().len()!=1 || m.nonces.len()!=1 || !m.nonces.contains_key(&r.public_payer) {return Err(err)}
    let claim_ok=match &e.program_image_claims[0] {
        lee_core::ProgramImageClaim::Disclosed{account_id,image_id}=>*account_id==r.program &&
            image_id.iter().flat_map(|w|w.to_le_bytes()).eq(r.image),
        _=>false
    };
    let fee=m.fee.as_ref().ok_or(err)?;
    if !claim_ok || fee.payer!=r.public_payer || fee.tip!=0 ||
        receipt.fee.fee_base.checked_add(receipt.fee.refund).is_none_or(|s|s>fee.max_fee) {return Err(err)}
    Ok(())
}
fn valid_definition(bytes:&[u8])->bool {
    if bytes.len()<22 || bytes[0]!=0 {return false}
    let n=u32::from_le_bytes(bytes[1..5].try_into().expect("checked length")) as usize;
    if n>64 || n>bytes.len()-22 || std::str::from_utf8(&bytes[5..5+n]).is_err(){return false}
    let off=5+n+16;
    match bytes[off] {0=>bytes.len()==off+1,1=>bytes.len()==off+33,_=>false}
}
async fn head<C:WalletSequencerClient>(client:&C)->Result<(u64,HashType)> {
    let n=client.get_last_block_id().await.map_err(|_|ReceiveError::Network)?;
    let b=client.get_block(n).await.map_err(|_|ReceiveError::Network)?.ok_or(ReceiveError::MissingHistory)?;
    block_integrity(&b,n,None)?;
    Ok((n,b.header.hash))
}
async fn header<C:WalletSequencerClient>(client:&C,policy:&TokenReceivePolicy)->Result<Vec<u8>> {
    let a=client.get_account_view(Actor::new(policy.program,PROGRAM_LOADER_ACCOUNT_ID)).await.map_err(|_|ReceiveError::Network)?.ok_or(ReceiveError::ProgramChanged)?;
    let b=a.data.actor_state(PROGRAM_LOADER_ACCOUNT_ID).to_vec();
    if b!=policy.header {return Err(ReceiveError::ProgramChanged)} Ok(b)
}
// Bounded, memory-only prefix checkpoints. The owner of this cache is the
// exact open FieldSession, never a persisted or caller-supplied cache. Each
// entry is keyed by the complete policy and exact link (or creation anchor).
// A checkpoint is only a contiguous verified prefix, NOT readiness; every
// resumed verification checks its block against the current trusted RPC,
// verifies the initialization again, then scans every remaining block.
pub(crate) const HISTORY_BUDGET:Duration=Duration::from_secs(20);
const MAX_CHECKPOINTS:usize=8;
const MAX_REVIEW_ANCHORS:usize=16;
type Anchor=(u64,HashType,[u8;32]);
#[derive(Clone)]
struct HistoryProgress {
    key:[u8;32],height:u64,block:HashType,history:Option<Sha256>,anchors:VecDeque<Anchor>,
}
impl HistoryProgress {
    fn digest(&self)->Option<[u8;32]>{self.history.as_ref().map(|h|h.clone().finalize().into())}
    fn remember_anchor(&mut self){
        let Some(digest)=self.digest() else{return};
        let a=(self.height,self.block,digest);
        if !self.anchors.contains(&a){self.anchors.push_back(a);}
        while self.anchors.len()>MAX_REVIEW_ANCHORS{self.anchors.pop_front();}
    }
}
#[derive(Clone)]
struct RecoveryProgress {
    key:[u8;32], anchor_height:u64, anchor_hash:HashType,
    next:u64, next_hash:HashType, candidate:Option<TokenReceiveRequest>,
}
#[derive(Default)]
pub(crate) struct VerificationCache {
    entries:Mutex<VecDeque<HistoryProgress>>,
    recoveries:Mutex<VecDeque<RecoveryProgress>>,
    #[cfg(test)] pause_once:std::sync::atomic::AtomicBool,
}
impl VerificationCache {
    #[cfg(test)]
    pub(crate) fn pause_after_prefix_for_test(&self){self.pause_once.store(true,std::sync::atomic::Ordering::SeqCst);}
    #[cfg(test)]
    pub(crate) fn corrupt_checkpoint_for_test(&self){
        if let Ok(mut entries)=self.entries.lock(){if let Some(p)=entries.back_mut(){p.block=HashType([0;32]);}}
    }
    #[cfg(test)]
    fn take_pause(&self)->bool{self.pause_once.swap(false,std::sync::atomic::Ordering::SeqCst)}
    fn read(&self,key:[u8;32])->Option<HistoryProgress>{
        self.entries.lock().ok()?.iter().find(|p|p.key==key).cloned()
    }
    fn forget(&self,key:[u8;32]){
        if let Ok(mut entries)=self.entries.lock(){entries.retain(|p|p.key!=key);}
    }
    fn recovery(&self,key:[u8;32])->Option<RecoveryProgress>{
        self.recoveries.lock().ok()?.iter().find(|p|p.key==key).cloned()
    }
    fn store_recovery(&self,p:&RecoveryProgress){
        if let Ok(mut entries)=self.recoveries.lock(){
            entries.retain(|r|r.key!=p.key);entries.push_back(p.clone());
            while entries.len()>MAX_CHECKPOINTS{entries.pop_front();}
        }
    }
    fn forget_recovery(&self,key:[u8;32]){
        if let Ok(mut entries)=self.recoveries.lock(){entries.retain(|r|r.key!=key);}
    }
    fn store(&self,p:&HistoryProgress){
        if let Ok(mut entries)=self.entries.lock(){
            entries.retain(|old|old.key!=p.key);
            entries.push_back(p.clone());
            while entries.len()>MAX_CHECKPOINTS{entries.pop_front();}
        }
    }
}
fn policy_key(policy:&TokenReceivePolicy)->[u8;32]{
    let mut h=Sha256::new().chain_update(b"field/token-history-policy/v1\0").chain_update(policy.zone)
        .chain_update(policy.program.value()).chain_update(policy.image)
        .chain_update((policy.header.len() as u64).to_le_bytes()).chain_update(&policy.header)
        .chain_update((policy.segments.len() as u64).to_le_bytes());
    for segment in &policy.segments{h.update(segment.value());}h.finalize().into()
}
async fn resume<C:WalletSequencerClient>(client:&C,cache:&VerificationCache,key:[u8;32],min:u64,max:u64,
    anchor:Option<Anchor>,has_history:bool)->Result<Option<HistoryProgress>>{
    let Some(p)=cache.read(key) else{return Ok(None)};
    // If the caller asks about a reviewed anchor older than the checkpoint
    // that this small cache no longer remembers, re-scan rather than infer.
    if p.height<min||p.height>max||p.history.is_some()!=has_history||
        anchor.is_some_and(|a|a.0<=p.height&&!p.anchors.contains(&a)){
        cache.forget(key);return Ok(None)
    }
    let actual=client.get_block(p.height).await.map_err(|_|ReceiveError::Network)?;
    if actual.as_ref().is_none_or(|b|block_integrity(b,p.height,None).is_err()||b.header.hash!=p.block){
        // Fork or unknown checkpoint: this prefix cannot be skipped.
        cache.forget(key);return Ok(None)
    }
    Ok(Some(p))
}
async fn bounded_for<T>(budget:Duration,work:impl std::future::Future<Output=Result<T>>)->Result<T>{
    tokio::time::timeout(budget,work).await.map_err(|_|ReceiveError::HistoryPending)?
}
async fn bounded<T>(work:impl std::future::Future<Output=Result<T>>)->Result<T>{
    bounded_for(HISTORY_BUDGET,work).await
}
/// Full contiguous verification against the coherent, trusted sequencer head.
/// Pinned LEZ BlockHeader contains no commitment root; the membership RPC
/// supplies an internally consistent path/root, not independent state-root
/// authentication. The exact init commitment, receipt and disclosed image
/// are additionally bound to a checked block hash and contiguous history.
/// This is not trustless finality or proof of present balance/unspent state.
pub async fn verify<C:WalletSequencerClient>(client:&C,r:&TokenReceiveRequest,policy:&TokenReceivePolicy,definition:AccountId)->Result<VerifiedReadiness>{
    verify_anchored(client,r,policy,definition,None).await
}
pub async fn verify_anchored<C:WalletSequencerClient>(client:&C,r:&TokenReceiveRequest,policy:&TokenReceivePolicy,
    definition:AccountId,anchor:Option<Anchor>)->Result<VerifiedReadiness>{
    // Standalone callers/tests have no shared session cache.
    verify_anchored_cached(client,r,policy,definition,anchor,&VerificationCache::default()).await
}
pub(crate) async fn verify_anchored_cached<C:WalletSequencerClient>(client:&C,r:&TokenReceiveRequest,policy:&TokenReceivePolicy,
    definition:AccountId,anchor:Option<Anchor>,cache:&VerificationCache)->Result<VerifiedReadiness>{
    bounded(verify_history(client,r,policy,definition,anchor,cache)).await
}
async fn verify_history<C:WalletSequencerClient>(client:&C,r:&TokenReceiveRequest,policy:&TokenReceivePolicy,
    definition:AccountId,anchor:Option<Anchor>,cache:&VerificationCache)->Result<VerifiedReadiness>{
    policy.check(r,definition)?;
    let recipient=r.recipient()?;
    if client.get_zone_id().await.map_err(|_|ReceiveError::Network)?!=r.zone{return Err(ReceiveError::WrongZone)}
    let (height,head_hash)=head(client).await?;
    let first_header=header(client,policy).await?;
    if r.init_height==0||r.init_height>height{return Err(ReceiveError::MissingHistory)}
    if anchor.is_some_and(|(n,_,_)|n<r.init_height||n>height){return Err(ReceiveError::InvalidHistory)}
    let def=client.get_account_view(Actor::new(definition,r.program)).await.map_err(|_|ReceiveError::Network)?.ok_or(ReceiveError::WrongDefinition)?;
    if !valid_definition(def.data.actor_state(r.program)){return Err(ReceiveError::WrongDefinition)}
    let commitment=Commitment::new(&recipient,&r.known_state());
    let(paths,messages,root)=client.get_proofs_and_root(vec![commitment],vec![]).await.map_err(|_|ReceiveError::Network)?;
    if paths.len()!=1||!messages.is_empty(){return Err(ReceiveError::MissingCommitment)}
    let(pos,path)=paths[0].as_ref().ok_or(ReceiveError::MissingCommitment)?;
    if lee_core::compute_digest_for_path(&commitment,*pos,path).map_err(|_|ReceiveError::MissingCommitment)?!=root{return Err(ReceiveError::MissingCommitment)}
    let(tx,tx_height)=client.get_transaction(r.init_tx).await.map_err(|_|ReceiveError::Network)?.ok_or(ReceiveError::InvalidInitialization)?;
    let receipt=client.get_transaction_receipt(r.init_tx).await.map_err(|_|ReceiveError::Network)?.ok_or(ReceiveError::InvalidInitialization)?;
    if tx_height!=r.init_height{return Err(ReceiveError::InvalidInitialization)}
    check_init(&tx,receipt,r,commitment)?;
    // Always fetch and bind the exact init transaction and receipt even if a
    // previous read-only scan has a later reusable checkpoint.
    let first=client.get_block(r.init_height).await.map_err(|_|ReceiveError::Network)?.ok_or(ReceiveError::MissingHistory)?;
    block_integrity(&first,r.init_height,None)?;
    if first.header.hash!=r.init_block{return Err(ReceiveError::InvalidInitialization)}
    let mut seen=false;
    for(i,t)in first.body.transactions.iter().enumerate(){
        if loader_contact(t,policy){return Err(ReceiveError::ProgramChanged)}
        if t.hash()==r.init_tx{
            if seen||first.body.receipts.get(i)!=Some(&receipt){return Err(ReceiveError::InvalidInitialization)}
            seen=true;
        }
    }
    if !seen{return Err(ReceiveError::InvalidInitialization)}
    let key=Sha256::new().chain_update(b"field/token-link-scan/v1\0").chain_update(policy_key(policy))
        .chain_update(r.fingerprint()).finalize().into();
    let initial_history=Sha256::new().chain_update(b"field/token-private-history/v1\0").chain_update(r.zone)
        .chain_update(r.program.value()).chain_update(r.init_height.to_le_bytes()).chain_update(first.header.hash.0);
    let mut initial=HistoryProgress{key,height:r.init_height,block:first.header.hash,history:Some(initial_history),anchors:VecDeque::new()};
    initial.remember_anchor();
    if anchor.is_some_and(|a|a.0==initial.height&&!initial.anchors.contains(&a)){return Err(ReceiveError::InvalidHistory)}
    let mut p=resume(client,cache,key,r.init_height,height,anchor,true).await?.unwrap_or(initial);
    let mut prefix_verified=anchor.is_none_or(|a|p.anchors.contains(&a));
    cache.store(&p);
    #[cfg(test)]
    if cache.take_pause(){return Err(ReceiveError::HistoryPending)}
    // The pinned server supports 1024 blocks and services 16 concurrently.
    // Cap at 16, switch to the established eight-block window after any
    // transport/size failure or slow response. A malformed successful
    // response still fails closed below; no block is skipped.
    let mut width=16u64;
    while p.height<height{
        let next=p.height.checked_add(1).ok_or(ReceiveError::InvalidHistory)?;
        let mut end=next.saturating_add(width-1).min(height);
        let blocks=if width>8&&end-next>=8 {
            match tokio::time::timeout(Duration::from_secs(5),client.get_block_range(next,end)).await {
                Ok(Ok(blocks))=>blocks,
                _=>{
                    width=8;end=next.saturating_add(width-1).min(height);
                    client.get_block_range(next,end).await.map_err(|_|ReceiveError::Network)?
                }
            }
        }else{client.get_block_range(next,end).await.map_err(|_|ReceiveError::Network)?};
        if blocks.len()!=usize::try_from(end-next+1).map_err(|_|ReceiveError::InvalidHistory)?{return Err(ReceiveError::MissingHistory)}
        for(index,block)in blocks.iter().enumerate(){
            let n=next+index as u64;
            block_integrity(block,n,Some(p.block))?;
            for t in &block.body.transactions{
                if loader_contact(t,policy){return Err(ReceiveError::ProgramChanged)}
                if t.hash()==r.init_tx{return Err(ReceiveError::InvalidInitialization)}
            }
            p.history.as_mut().ok_or(ReceiveError::InvalidHistory)?.update(block.header.hash.0);
            p.height=n;p.block=block.header.hash;
            if let Some(a)=anchor&&n==a.0{
                if p.block!=a.1||p.digest()!=Some(a.2){return Err(ReceiveError::InvalidHistory)}
                prefix_verified=true;p.remember_anchor();
            }
        }
        // A timeout may discard an in-flight request, never its fully checked
        // prior prefix. Yield between bounded RPC batches for deadline fairness.
        cache.store(&p);
        tokio::task::yield_now().await;
    }
    if !prefix_verified||p.block!=head_hash{return Err(ReceiveError::InvalidHistory)}
    if header(client,policy).await?!=first_header{return Err(ReceiveError::HeadChanged)}
    let last_head=head(client).await?;
    if client.get_zone_id().await.map_err(|_|ReceiveError::Network)?!=r.zone{return Err(ReceiveError::HeadChanged)}
    confirm_observed_head(client,(height,head_hash),last_head).await?;
    p.remember_anchor();cache.store(&p);
    Ok(VerifiedReadiness{link_digest:r.fingerprint(),height,head:head_hash,history:p.digest().ok_or(ReceiveError::InvalidHistory)?,header:first_header})
}
/// Verify that the current coherent head descends from a reviewed creation
/// head. No old-age cutoff: interrupted verification can resume a checked
/// prefix in the same open Field session, never approve a partial scan.
pub async fn verify_descendant_head<C:WalletSequencerClient>(client:&C,policy:&TokenReceivePolicy,
    old_height:u64,old_hash:HashType,new_height:u64,new_hash:HashType)->Result<()>{
    verify_descendant_cached(client,policy,old_height,old_hash,new_height,new_hash,[0;32],&VerificationCache::default()).await
}
pub(crate) async fn verify_descendant_cached<C:WalletSequencerClient>(client:&C,policy:&TokenReceivePolicy,
    old_height:u64,old_hash:HashType,new_height:u64,new_hash:HashType,creation_context:[u8;32],cache:&VerificationCache)->Result<()>{
    bounded(descendant_history(client,policy,old_height,old_hash,new_height,new_hash,creation_context,cache)).await
}
async fn descendant_history<C:WalletSequencerClient>(client:&C,policy:&TokenReceivePolicy,
    old_height:u64,old_hash:HashType,new_height:u64,new_hash:HashType,creation_context:[u8;32],cache:&VerificationCache)->Result<()>{
    if old_height==0||old_height>new_height||head(client).await?!=(new_height,new_hash)||
        client.get_zone_id().await.map_err(|_|ReceiveError::Network)?!=policy.zone{return Err(ReceiveError::HeadChanged)}
    header(client,policy).await?;
    let old=client.get_block(old_height).await.map_err(|_|ReceiveError::Network)?.ok_or(ReceiveError::MissingHistory)?;
    block_integrity(&old,old_height,None)?;
    if old.header.hash!=old_hash{return Err(ReceiveError::InvalidHistory)}
    let key=Sha256::new().chain_update(b"field/token-descendant-scan/v1\0").chain_update(policy_key(policy))
        .chain_update(creation_context).chain_update(old_height.to_le_bytes()).chain_update(old_hash.0).finalize().into();
    let initial=HistoryProgress{key,height:old_height,block:old_hash,history:None,anchors:VecDeque::new()};
    let mut p=resume(client,cache,key,old_height,new_height,None,false).await?.unwrap_or(initial);
    cache.store(&p);
    #[cfg(test)]
    if cache.take_pause(){return Err(ReceiveError::HistoryPending)}
    while p.height<new_height{
        let next=p.height.checked_add(1).ok_or(ReceiveError::InvalidHistory)?;
        let end=next.saturating_add(7).min(new_height);
        let blocks=client.get_block_range(next,end).await.map_err(|_|ReceiveError::Network)?;
        if blocks.len()!=usize::try_from(end-next+1).map_err(|_|ReceiveError::InvalidHistory)?{return Err(ReceiveError::MissingHistory)}
        for(index,block)in blocks.iter().enumerate(){
            block_integrity(block,next+index as u64,Some(p.block))?;
            if block.body.transactions.iter().any(|t|loader_contact(t,policy)){return Err(ReceiveError::ProgramChanged)}
            p.height=next+index as u64;p.block=block.header.hash;
        }
        cache.store(&p);tokio::task::yield_now().await;
    }
    if p.block!=new_hash||header(client,policy).await?!=policy.header||
        head(client).await?!=(new_height,new_hash)||client.get_zone_id().await.map_err(|_|ReceiveError::Network)?!=policy.zone{
        return Err(ReceiveError::HeadChanged)
    }
    Ok(())
}
/// Strict same-head check immediately prior to dispatch. If a new head has
/// arrived, recompute full readiness and refresh the normal review; never
/// silently dispatch based on stale proof. A polling gap cannot bind a mutable
/// public root at settlement.
// A strictly greater observed height is retryable only as a fresh
// read-only verification; no old proof/approval remains usable. A regression
// or same-height different hash is not a retryable progression.
fn check_observed_head(expected:(u64,HashType),observed:(u64,HashType))->Result<()> {
    if observed==expected{Ok(())}
    else if observed.0>expected.0{Err(ReceiveError::HeadAdvanced)}
    else{Err(ReceiveError::HeadChanged)}
}
pub(crate) async fn confirm_observed_head<C:WalletSequencerClient>(client:&C,expected:(u64,HashType),observed:(u64,HashType))->Result<()> {
    if check_observed_head(expected,observed)==Err(ReceiveError::HeadAdvanced){
        let previous=client.get_block(expected.0).await.map_err(|_|ReceiveError::Network)?.ok_or(ReceiveError::MissingHistory)?;
        block_integrity(&previous,expected.0,None)?;
        if previous.header.hash!=expected.1{return Err(ReceiveError::HeadChanged)}
        return Err(ReceiveError::HeadAdvanced)
    }
    check_observed_head(expected,observed)
}
pub async fn recheck<C:WalletSequencerClient>(client:&C,r:&TokenReceiveRequest,policy:&TokenReceivePolicy,verified:&VerifiedReadiness)->Result<()> {
    bounded(async{
        policy.check(r,r.definition)?;
        if verified.link_digest!=r.fingerprint() || client.get_zone_id().await.map_err(|_|ReceiveError::Network)?!=r.zone
            || header(client,policy).await?!=verified.header{return Err(ReceiveError::HeadChanged)}
        let last_head=head(client).await?;
        if client.get_zone_id().await.map_err(|_|ReceiveError::Network)?!=r.zone{return Err(ReceiveError::HeadChanged)}
        confirm_observed_head(client,(verified.height,verified.head),last_head).await
    }).await
}

/// Caller syncs the same Rust wallet owner, builds normal reviewed public-payer
/// quote, persists single attempt, sets fee, and submits. No native claim from
/// recipient, no token issue/mint or transfer; initialization creates zero holding.
pub async fn initialization<C:WalletSequencerClient>(wallet:&WalletCore<C>,policy:&TokenReceivePolicy,definition:AccountId,recipient:AccountId,public_payer:AccountId)->Result<(Vec<AccountMention>,Vec<u8>)> {
    let entry=wallet.storage().key_chain().private_account(recipient).ok_or(ReceiveError::NotOwned)?;
    if *entry.kind!=PrivateAccountKind::Regular || *entry.account!=Account::default() {return Err(ReceiveError::NotFresh)}
    // get_private_account_commitment computes even an uninitialized cached
    // account, so its Some/None is not chain membership. Check the coherent
    // locally synced head; never use a stale default from another wallet.
    if wallet.client().get_zone_id().await.map_err(|_|ReceiveError::Network)?!=policy.zone {return Err(ReceiveError::WrongZone)}
    let h=head(wallet.client()).await?;
    if wallet.storage().last_synced_block()!=h.0 {return Err(ReceiveError::HeadChanged)}
    let c=Commitment::new(&recipient,&Account::default());
    let (paths,messages,_)=wallet.client().get_proofs_and_root(vec![c],vec![]).await.map_err(|_|ReceiveError::Network)?;
    if paths.len()!=1 || paths[0].is_some() || !messages.is_empty(){return Err(ReceiveError::NotFresh)}
    header(wallet.client(),policy).await?;
    let def=wallet.client().get_account_view(Actor::new(definition,policy.program)).await.map_err(|_|ReceiveError::Network)?.ok_or(ReceiveError::WrongDefinition)?;
    if !valid_definition(def.data.actor_state(policy.program)) {return Err(ReceiveError::WrongDefinition)}
    if head(wallet.client()).await?!=h || wallet.client().get_zone_id().await.map_err(|_|ReceiveError::Network)?!=policy.zone {return Err(ReceiveError::HeadChanged)}
    if wallet.get_account_initial_key(public_payer).is_none() || recipient==public_payer {return Err(ReceiveError::NotOwned)}
    let mut msg=vec![1];msg.extend_from_slice(definition.value());
    Ok((vec![AccountIdentity::PrivateOwned(recipient).select_program_actor_state(policy.program),
        AccountIdentity::PublicNoSign(definition).select_program_actor_state(policy.program).without_authorization(),
        AccountIdentity::Public(public_payer).balance()],msg))
}
/// The current local holding must still be bound to the requested definition.
/// It need not have zero balance or the historical nonce.
pub(crate) fn current_token_holding(account:&Account,program:AccountId,definition:AccountId)->bool {
    let b=account.data.actor_state(program);
    b.len()==49 && b[0]==1 && &b[1..33]==definition.value()
}

/// Recover a canonical public-fee initialization candidate from one settled
/// transaction. All decryption and commitment matching is local. Neither
/// tentative commitments nor private keys are sent to RPC. The same exact
/// check_init used by senders remains mandatory for every candidate.
fn historical_candidate(entry:&wallet::storage::key_chain::FoundPrivateAccount<'_>,
    policy:&TokenReceivePolicy,definition:AccountId,recipient:AccountId,
    tx:&LeeTransaction,receipt:TransactionReceipt,block:&Block,reviewed_init:bool)->Option<TokenReceiveRequest>{
    let LeeTransaction::PrivacyPreserving(pp)=tx else{return None};
    let m=pp.message();let e=&m.execution;let payer=m.fee.as_ref()?.payer;
    if !receipt.success || receipt.fee.tip!=0 || e.public_root.is_some() || e.proven_fee.is_some()
        || e.program_image_claims.len()!=1 || !e.async_messages.is_empty()
        || pp.witness_set().entries().len()!=1 || m.nonces.len()!=1 || !m.nonces.contains_key(&payer)
        || payer==recipient || m.fee.as_ref()?.tip!=0 {return None}
    if !matches!(&e.program_image_claims[0],lee_core::ProgramImageClaim::Disclosed{account_id,image_id}
        if *account_id==policy.program && image_id.iter().flat_map(|w|w.to_le_bytes()).eq(policy.image)){return None}
    let vpk=entry.key_chain.viewing_public_key.to_bytes().try_into().ok()?;
    let mut r=TokenReceiveRequest{zone:policy.zone,program:policy.program,image:policy.image,definition,
        npk:entry.key_chain.nullifier_public_key.0,vpk,nonce:0,init_tx:tx.hash(),
        init_height:block.header.block_id,init_block:block.header.hash,public_payer:payer};
    if r.recipient().ok()!=Some(recipient){return None}
    // The canonical first nonce is cheap to derive using the pinned stock
    // function. This is a local hypothesis, never a network witness request.
    let nsk=entry.key_chain.private_key_holder.nullifier_secret_key();
    r.nonce=Nonce::default().private_account_nonce_increment(&nsk).0;
    if r.nonce!=0 {
        let commitment=r.historical_commitment().ok()?;
        if check_init(tx,receipt,&r,commitment).is_ok(){return Some(r)}
    }
    // Free-form history search must identify the first transition, not a
    // subsequent spend-to-zero. A later nonce is acceptable only when the
    // caller supplied the exact previously reviewed initialization hash.
    if !reviewed_init{return None}
    // Learn that actual historical nonce from the stock note, matching the
    // shuffled commitment exactly, not the latest state.
    let commitments=e.commitments();
    for action in &e.private_actions {
        let Some(secret)=entry.key_chain.calculate_shared_secret_receiver(&action.encrypted_post_state.epk) else{continue};
        for commitment in &commitments {
            let Some((kind,account))=lee_core::EncryptionScheme::decrypt(
                &action.encrypted_post_state.ciphertext,&secret,commitment) else{continue};
            if kind!=PrivateAccountKind::Regular||account.nonce.0==0||
                Commitment::new(&recipient,&account)!=*commitment {continue}
            r.nonce=account.nonce.0;
            if account==r.known_state()&&check_init(tx,receipt,&r,*commitment).is_ok(){return Some(r)}
        }
    }
    None
}

/// Capture the exact reviewed init transaction even if the balance/nonce
/// changed before the first receipt check. Still require owned matching
/// token state and the original reviewed public fee payer.
pub async fn capture_initialization<C:WalletSequencerClient>(wallet:&WalletCore<C>,policy:&TokenReceivePolicy,definition:AccountId,recipient:AccountId,public_payer:AccountId,init_tx:HashType)->Result<TokenReceiveRequest> {
    capture_initialization_cached(wallet,policy,definition,recipient,public_payer,init_tx,&VerificationCache::default()).await
}
pub(crate) async fn capture_initialization_cached<C:WalletSequencerClient>(wallet:&WalletCore<C>,policy:&TokenReceivePolicy,definition:AccountId,recipient:AccountId,public_payer:AccountId,init_tx:HashType,cache:&VerificationCache)->Result<TokenReceiveRequest>{
    bounded(capture_history(wallet,policy,definition,recipient,public_payer,init_tx,cache)).await
}
async fn capture_history<C:WalletSequencerClient>(wallet:&WalletCore<C>,policy:&TokenReceivePolicy,definition:AccountId,recipient:AccountId,public_payer:AccountId,init_tx:HashType,cache:&VerificationCache)->Result<TokenReceiveRequest>{
    let entry=wallet.storage().key_chain().private_account(recipient).ok_or(ReceiveError::NotOwned)?;
    if *entry.kind!=PrivateAccountKind::Regular || wallet.get_account_initial_key(public_payer).is_none() {return Err(ReceiveError::NotOwned)}
    if !current_token_holding(entry.account,policy.program,definition){return Err(ReceiveError::WrongDefinition)}
    let (tx,init_height)=wallet.client().get_transaction(init_tx).await.map_err(|_|ReceiveError::Network)?.ok_or(ReceiveError::InvalidInitialization)?;
    if tx.hash()!=init_tx||init_height>wallet.storage().last_synced_block(){return Err(ReceiveError::InvalidInitialization)}
    let block=wallet.client().get_block(init_height).await.map_err(|_|ReceiveError::Network)?.ok_or(ReceiveError::MissingHistory)?;
    block_integrity(&block,init_height,None)?;
    let receipt=wallet.client().get_transaction_receipt(init_tx).await.map_err(|_|ReceiveError::Network)?.ok_or(ReceiveError::InvalidInitialization)?;
    let r=historical_candidate(&entry,policy,definition,recipient,&tx,receipt,&block,true).ok_or(ReceiveError::InvalidInitialization)?;
    if r.public_payer!=public_payer{return Err(ReceiveError::InvalidInitialization)}
    verify_anchored_cached(wallet.client(),&r,policy,definition,None,cache).await?;
    Ok(r)
}

/// Explicit receive preparation may recover evidence from old holdings with
/// no Field journal. Read bounded ordinary public block ranges only, newest
/// to oldest. A session-local checkpoint resumes after a deadline, never
/// asserts readiness from a partial scan, and is invalidated on reorg.
pub(crate) async fn locate_initialization_cached<C:WalletSequencerClient>(wallet:&WalletCore<C>,policy:&TokenReceivePolicy,
    definition:AccountId,recipient:AccountId,cache:&VerificationCache)->Result<TokenReceiveRequest>{
    bounded(recover_history(wallet,policy,definition,recipient,cache)).await
}
async fn recover_history<C:WalletSequencerClient>(wallet:&WalletCore<C>,policy:&TokenReceivePolicy,
    definition:AccountId,recipient:AccountId,cache:&VerificationCache)->Result<TokenReceiveRequest>{
    let entry=wallet.storage().key_chain().private_account(recipient).ok_or(ReceiveError::NotOwned)?;
    if *entry.kind!=PrivateAccountKind::Regular{return Err(ReceiveError::NotOwned)}
    if !current_token_holding(entry.account,policy.program,definition){return Err(ReceiveError::WrongDefinition)}
    let client=wallet.client();
    if client.get_zone_id().await.map_err(|_|ReceiveError::Network)?!=policy.zone{return Err(ReceiveError::WrongZone)}
    header(client,policy).await?;
    let (height,hash)=head(client).await?;
    let key=Sha256::new().chain_update(b"field/token-recover-history/v1\0").chain_update(policy_key(policy))
        .chain_update(recipient.value()).chain_update(definition.value()).finalize().into();
    let saved=cache.recovery(key);
    let mut p=RecoveryProgress{key,anchor_height:height,anchor_hash:hash,next:height,next_hash:hash,candidate:None};
    if let Some(old)=saved {
        let anchor=client.get_block(old.anchor_height).await.map_err(|_|ReceiveError::Network)?;
        if old.anchor_height<=height&&anchor.as_ref().is_some_and(|b|block_integrity(b,old.anchor_height,None).is_ok()&&b.header.hash==old.anchor_hash){
            // If a full search ended before a new block, scan the new suffix
            // rather than permanently cache absence. Successful candidates
            // are reverified against the fresh full chain below.
            if old.next>0 || old.candidate.is_some() || old.anchor_height==height{p=old}
        }else{cache.forget_recovery(key);}
    }
    while p.candidate.is_none()&&p.next>0 {
        let lo=p.next.saturating_sub(7).max(1);
        let blocks=client.get_block_range(lo,p.next).await.map_err(|_|ReceiveError::Network)?;
        if blocks.len()!=usize::try_from(p.next-lo+1).map_err(|_|ReceiveError::InvalidHistory)?{return Err(ReceiveError::MissingHistory)}
        for (offset,b) in blocks.iter().enumerate().rev(){
            let n=lo+offset as u64;
            block_integrity(b,n,None)?;
            if b.header.hash!=p.next_hash{return Err(ReceiveError::InvalidHistory)}
            if b.header.block_id<=wallet.storage().last_synced_block() {
                for (i,tx) in b.body.transactions.iter().enumerate().rev(){
                    let Some(receipt)=b.body.receipts.get(i).copied() else{continue};
                    if let Some(r)=historical_candidate(&entry,policy,definition,recipient,tx,receipt,b,false){
                        p.candidate=Some(r);break
                    }
                }
            }
            p.next=n-1;p.next_hash=b.header.prev_block_hash;
            if p.candidate.is_some(){break}
        }
        cache.store_recovery(&p);
        #[cfg(test)]
        if cache.take_pause(){return Err(ReceiveError::HistoryPending)}
        tokio::task::yield_now().await;
    }
    cache.store_recovery(&p);
    let r=p.candidate.ok_or(ReceiveError::NoCompatibleHistory)?;
    // Internal candidate only. The sole ABI caller immediately invokes the
    // complete existing verifier before returning any encoded request.
    Ok(r)
}
/// Build exact outbound actor set and stock AsyncDelivery, not a signature or
/// broadcast. Caller sets same source payer; no recipient witness or native
/// authority. Proof and reviewed fee validation remain caller-owned.
pub fn outbound<C:WalletSequencerClient>(wallet:&WalletCore<C>,r:&TokenReceiveRequest,policy:&TokenReceivePolicy,verified:&VerifiedReadiness,source:AccountId,private:bool,amount:u128)->Result<(Vec<AccountMention>,Vec<u8>,AsyncDelivery)> {
    policy.check(r,r.definition)?;
    if verified.link_digest!=r.fingerprint() || verified.header!=policy.header {return Err(ReceiveError::HeadChanged)}
    let recipient=r.recipient()?;
    if source==recipient || amount==0 {return Err(ReceiveError::Amount)}
    let identity=if private {
        if wallet.storage().key_chain().private_account(source).is_none() {return Err(ReceiveError::NotOwned)}
        AccountIdentity::PrivateOwned(source)
    }else{
        if wallet.get_account_initial_key(source).is_none() {return Err(ReceiveError::NotOwned)}
        AccountIdentity::Public(source)
    };
    let mut mentions=vec![identity.clone().select_program_actor_state(r.program)];
    if !private {mentions.push(identity.balance().without_authorization())}
    let destination=AccountIdentity::PrivateForeign{npk:NullifierPublicKey(r.npk),vpk:r.viewing_key()?,kind:PrivateAccountKind::Regular}
        .select_program_actor_state(r.program).without_authorization();
    let (declared,mut delivery)=if private {wallet.seal_destination(destination)}else{wallet.async_destination(destination)}
        .map_err(|_|ReceiveError::Delivery)?;
    if declared.is_some() {return Err(ReceiveError::Delivery)}
    delivery.promotions.listed_only=true;
    let mut msg=vec![2];msg.extend_from_slice(recipient.value());msg.extend_from_slice(&amount.to_le_bytes());
    Ok((mentions,msg,delivery))
}


// Resource and isolation regressions without any wallet or network.
#[cfg(test)]
mod history_cache_tests {
    use super::*;
    #[test]
    fn cache_bounded_and_scoped(){
        let first=VerificationCache::default();let second=VerificationCache::default();
        for n in 0..MAX_CHECKPOINTS+1{
            let p=HistoryProgress{key:[n as u8;32],height:1,block:HashType([n as u8;32]),history:None,anchors:VecDeque::new()};
            first.store(&p);
        }
        assert!(first.read([0;32]).is_none());assert!(first.read([MAX_CHECKPOINTS as u8;32]).is_some());
        assert!(second.read([MAX_CHECKPOINTS as u8;32]).is_none());
        assert_ne!(policy_key(&TokenReceivePolicy::canonical_testnet(false)),policy_key(&TokenReceivePolicy::canonical_testnet(true)));
        let mut p=HistoryProgress{key:[42;32],height:1,block:HashType([1;32]),history:Some(Sha256::new()),anchors:VecDeque::new()};
        for n in 1..=MAX_REVIEW_ANCHORS+1{p.height=n as u64;p.block=HashType([n as u8;32]);p.remember_anchor();}
        assert_eq!(p.anchors.len(),MAX_REVIEW_ANCHORS);assert_eq!(p.anchors.front().unwrap().0,2);
    }
    #[test]
    fn recovery_cache_and_present_holding_are_scoped(){
        let first=VerificationCache::default();let other=VerificationCache::default();
        for n in 0..MAX_CHECKPOINTS+1 {
            first.store_recovery(&RecoveryProgress{key:[n as u8;32],anchor_height:5,
                anchor_hash:HashType([1;32]),next:2,next_hash:HashType([2;32]),candidate:None});
        }
        assert!(first.recovery([0;32]).is_none());
        assert!(first.recovery([MAX_CHECKPOINTS as u8;32]).is_some());
        assert!(other.recovery([MAX_CHECKPOINTS as u8;32]).is_none());
        first.forget_recovery([MAX_CHECKPOINTS as u8;32]);
        assert!(first.recovery([MAX_CHECKPOINTS as u8;32]).is_none());
        let program=AccountId::new([3;32]);let definition=AccountId::new([4;32]);
        for amount in [0u128,1,u128::MAX] {
            let mut state=vec![1];state.extend_from_slice(definition.value());state.extend_from_slice(&amount.to_le_bytes());
            let account=Account{nonce:Nonce(42),..Account::default()}.with_actor_state(program,state.into());
            assert!(current_token_holding(&account,program,definition));
            assert!(!current_token_holding(&account,program,AccountId::new([5;32])));
            assert!(!current_token_holding(&account,AccountId::new([6;32]),definition));
        }
        assert!(!current_token_holding(&Account::default(),program,definition));
    }
    #[test]
    fn deadline_is_retryable_not_readiness(){
        tokio::runtime::Builder::new_current_thread().enable_time().build().unwrap().block_on(async{
            let expired=bounded_for(Duration::from_millis(1),async{
                tokio::time::sleep(Duration::from_millis(50)).await;Ok(())
            }).await;
            assert_eq!(expired,Err(ReceiveError::HistoryPending));
            assert_eq!(bounded_for(Duration::from_secs(1),async{Ok(7)}).await,Ok(7));
        });
    }
}

#[cfg(test)]
#[test]
fn observed_head_categories_refuse_forks_and_distinguish_advances(){
    let old=(12,HashType([1;32]));
    assert_eq!(check_observed_head(old,old),Ok(()));
    assert_eq!(check_observed_head(old,(13,HashType([2;32]))),Err(ReceiveError::HeadAdvanced));
    assert_eq!(check_observed_head(old,(12,HashType([2;32]))),Err(ReceiveError::HeadChanged));
    assert_eq!(check_observed_head(old,(11,HashType([2;32]))),Err(ReceiveError::HeadChanged));
}

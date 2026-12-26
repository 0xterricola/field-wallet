// SPDX-License-Identifier: MIT OR Apache-2.0
//! Field's experimental token-specific private receive link, pinned LEZ 0.4.1.
//! A verified historical empty holding is not proof of current balance/unspent
//! state. Asynchronous receiver delivery can fail after sender debit.
//! Caller must independently check canonical artifact and registry policy,
//! disclose link/async risks, bind exact link in review and persist attempt
//! before dispatch. No wallet secrets, network writes or output logging here.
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
    InvalidHistory, ProgramChanged, InvalidInitialization, MissingCommitment, HeadChanged,
    NotFresh, NotOwned, Amount, Delivery }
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
/// Full contiguous scan from the exact disclosed initialization block to
/// coherent trusted sequencer head. Do not confuse with trustless finality
/// evidence. Reject any loader contact from the init block onward (including
/// segment contacts and system upgrades); a mutable deployer can still replace
/// the program AFTER dispatch/before receiver claim.
pub async fn verify<C:WalletSequencerClient>(client:&C,r:&TokenReceiveRequest,policy:&TokenReceivePolicy,definition:AccountId)->Result<VerifiedReadiness> {
    verify_anchored(client,r,policy,definition,None).await
}
/// Full current history scan, with an optional exact prefix from the user's
/// reviewed snapshot. This authenticates descent without trusting a cache.
pub async fn verify_anchored<C:WalletSequencerClient>(client:&C,r:&TokenReceiveRequest,policy:&TokenReceivePolicy,
    definition:AccountId,anchor:Option<(u64,HashType,[u8;32])>)->Result<VerifiedReadiness> {

    policy.check(r,definition)?;
    let recipient=r.recipient()?;
    if client.get_zone_id().await.map_err(|_|ReceiveError::Network)?!=r.zone {return Err(ReceiveError::WrongZone)}
    let (height,head_hash)=head(client).await?;
    let first_header=header(client,policy).await?;
    if r.init_height==0 || r.init_height>height {return Err(ReceiveError::MissingHistory)}
    if anchor.is_some_and(|(n,_,_)|n<r.init_height||n>height){return Err(ReceiveError::InvalidHistory)}
    let mut prefix_verified=anchor.is_none();
    let def=client.get_account_view(Actor::new(definition,r.program)).await.map_err(|_|ReceiveError::Network)?.ok_or(ReceiveError::WrongDefinition)?;
    let defbytes=def.data.actor_state(r.program);
    if !valid_definition(defbytes) {return Err(ReceiveError::WrongDefinition)}
    let commitment=Commitment::new(&recipient,&r.known_state());
    let (paths,messages,root)=client.get_proofs_and_root(vec![commitment],vec![]).await.map_err(|_|ReceiveError::Network)?;
    if paths.len()!=1 || !messages.is_empty() {return Err(ReceiveError::MissingCommitment)}
    let (pos,path)=paths[0].as_ref().ok_or(ReceiveError::MissingCommitment)?;
    if lee_core::compute_digest_for_path(&commitment,*pos,path).map_err(|_|ReceiveError::MissingCommitment)?!=root {return Err(ReceiveError::MissingCommitment)}
    let (tx,tx_height)=client.get_transaction(r.init_tx).await.map_err(|_|ReceiveError::Network)?.ok_or(ReceiveError::InvalidInitialization)?;
    let receipt=client.get_transaction_receipt(r.init_tx).await.map_err(|_|ReceiveError::Network)?.ok_or(ReceiveError::InvalidInitialization)?;
    if tx_height!=r.init_height {return Err(ReceiveError::InvalidInitialization)}
    check_init(&tx,receipt,r,commitment)?;
    let mut seen=false;let mut previous=None;let mut next=r.init_height;
    let mut history=Sha256::new().chain_update(b"field/token-private-history/v1\0").chain_update(r.zone).chain_update(r.program.value()).chain_update(r.init_height.to_le_bytes());
    loop {
        // Small batches cap individual response size; fail closed on missing
        // blocks and never trust an unverified cached suffix across restarts.
        let end=next.saturating_add(7).min(height);
        let blocks=client.get_block_range(next,end).await.map_err(|_|ReceiveError::Network)?;
        if blocks.len()!=usize::try_from(end-next+1).map_err(|_|ReceiveError::InvalidHistory)? {return Err(ReceiveError::MissingHistory)}
        for (index,block) in blocks.iter().enumerate(){
            let n=next+index as u64;
            block_integrity(block,n,previous)?;
            if n==r.init_height && block.header.hash!=r.init_block {return Err(ReceiveError::InvalidInitialization)}
            for (i,t) in block.body.transactions.iter().enumerate(){
                if loader_contact(t,policy) {return Err(ReceiveError::ProgramChanged)}
                if t.hash()==r.init_tx {
                    if seen || n!=r.init_height || block.body.receipts.get(i)!=Some(&receipt) {return Err(ReceiveError::InvalidInitialization)}
                    seen=true;
                }
            }
            history.update(block.header.hash.0);
            if let Some((old_height,old_hash,old_digest))=anchor
                && n==old_height {
                if block.header.hash!=old_hash || <[u8;32]>::from(history.clone().finalize())!=old_digest {
                    return Err(ReceiveError::InvalidHistory)
                }
                prefix_verified=true;
            }
            previous=Some(block.header.hash);
        }
        if end==height {break}
        next=end.checked_add(1).ok_or(ReceiveError::InvalidHistory)?;
    }
    if !seen || !prefix_verified || previous!=Some(head_hash) {return Err(ReceiveError::InvalidHistory)}
    if header(client,policy).await?!=first_header || head(client).await?!=(height,head_hash) ||
        client.get_zone_id().await.map_err(|_|ReceiveError::Network)?!=r.zone {return Err(ReceiveError::HeadChanged)}
    Ok(VerifiedReadiness{link_digest:r.fingerprint(),height,head:head_hash,history:history.finalize().into(),header:first_header})
}
/// Verify a contiguous descendant of a reviewed creation head, rejecting
/// any loader contact in the suffix. The new initialization still binds its
/// actual image at settlement. The caller separately verifies exact fresh
/// holder/definition/payer and fee terms and same-head before dispatch.
pub async fn verify_descendant_head<C:WalletSequencerClient>(client:&C,policy:&TokenReceivePolicy,
    old_height:u64,old_hash:HashType,new_height:u64,new_hash:HashType)->Result<()>{
    if old_height==0||old_height>new_height||head(client).await?!=(new_height,new_hash)||
        client.get_zone_id().await.map_err(|_|ReceiveError::Network)?!=policy.zone{return Err(ReceiveError::HeadChanged)}
    let _=header(client,policy).await?;
    let old=client.get_block(old_height).await.map_err(|_|ReceiveError::Network)?.ok_or(ReceiveError::MissingHistory)?;
    block_integrity(&old,old_height,None)?;
    if old.header.hash!=old_hash{return Err(ReceiveError::InvalidHistory)}
    let mut previous=old_hash;let mut next=old_height.checked_add(1).ok_or(ReceiveError::InvalidHistory)?;
    while next<=new_height {
        let end=next.saturating_add(7).min(new_height);
        let blocks=client.get_block_range(next,end).await.map_err(|_|ReceiveError::Network)?;
        if blocks.len()!=usize::try_from(end-next+1).map_err(|_|ReceiveError::InvalidHistory)?{return Err(ReceiveError::MissingHistory)}
        for (index,block) in blocks.iter().enumerate(){
            block_integrity(block,next+index as u64,Some(previous))?;
            if block.body.transactions.iter().any(|t|loader_contact(t,policy)){return Err(ReceiveError::ProgramChanged)}
            previous=block.header.hash;
        }
        if end==new_height{break}
        next=end.checked_add(1).ok_or(ReceiveError::InvalidHistory)?;
    }
    if previous!=new_hash||head(client).await?!=(new_height,new_hash)||header(client,policy).await?!=policy.header{
        return Err(ReceiveError::HeadChanged)
    }
    Ok(())
}
/// Strict same-head check immediately prior to dispatch. If a new head has
/// arrived, recompute full readiness and refresh the normal review; never
/// silently dispatch based on stale proof. A polling gap cannot bind a mutable
/// public root at settlement.
pub async fn recheck<C:WalletSequencerClient>(client:&C,r:&TokenReceiveRequest,policy:&TokenReceivePolicy,verified:&VerifiedReadiness)->Result<()> {
    policy.check(r,r.definition)?;
    if verified.link_digest!=r.fingerprint() || client.get_zone_id().await.map_err(|_|ReceiveError::Network)?!=r.zone
        || header(client,policy).await?!=verified.header || head(client).await?!=(verified.height,verified.head) {return Err(ReceiveError::HeadChanged)}
    Ok(())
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
    if head(wallet.client()).await?!=h {return Err(ReceiveError::HeadChanged)}
    if wallet.get_account_initial_key(public_payer).is_none() || recipient==public_payer {return Err(ReceiveError::NotOwned)}
    let mut msg=vec![1];msg.extend_from_slice(definition.value());
    Ok((vec![AccountIdentity::PrivateOwned(recipient).select_program_actor_state(policy.program),
        AccountIdentity::PublicNoSign(definition).select_program_actor_state(policy.program).without_authorization(),
        AccountIdentity::Public(public_payer).balance()],msg))
}
/// Generate metadata immediately after verified, locally synced successful
/// initialization. Persist encoded request in owner-only vault journal before
/// any subsequent state changes. Older holdings cannot safely infer the old
/// nonce from their current state; if metadata absent, create a fresh holding.
pub async fn capture_initialization<C:WalletSequencerClient>(wallet:&WalletCore<C>,policy:&TokenReceivePolicy,definition:AccountId,recipient:AccountId,public_payer:AccountId,init_tx:HashType)->Result<TokenReceiveRequest> {
    let entry=wallet.storage().key_chain().private_account(recipient).ok_or(ReceiveError::NotOwned)?;
    if *entry.kind!=PrivateAccountKind::Regular || wallet.get_account_initial_key(public_payer).is_none() {return Err(ReceiveError::NotOwned)}
    let (_,init_height)=wallet.client().get_transaction(init_tx).await.map_err(|_|ReceiveError::Network)?.ok_or(ReceiveError::InvalidInitialization)?;
    let init_block=wallet.client().get_block(init_height).await.map_err(|_|ReceiveError::Network)?.ok_or(ReceiveError::MissingHistory)?.header.hash;
    let r=TokenReceiveRequest{zone:policy.zone,program:policy.program,image:policy.image,definition,
        npk:entry.key_chain.nullifier_public_key.0,vpk:entry.key_chain.viewing_public_key.to_bytes().try_into().map_err(|_|ReceiveError::Keys)?,
        nonce:entry.account.nonce.0,init_tx,init_height,init_block,public_payer};
    if r.recipient()!=Ok(recipient) || *entry.account!=r.known_state() ||
        wallet.get_private_account_commitment(recipient)!=Some(Commitment::new(&recipient,&r.known_state())) {return Err(ReceiveError::NotFresh)}
    verify(wallet.client(),&r,policy,definition).await?;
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

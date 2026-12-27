// SPDX-License-Identifier: MIT OR Apache-2.0
//! Exact public associated holding protocol (canonical LEZ testnet v0.4.1).
//! No generic program grant, PDA signer, private witness or raw secrets.
//! Caller independently verifies both deployment artifacts and registry policy,
//! obtains review/approval and durable dispatch before this typed transport.
use std::collections::{BTreeMap,BTreeSet,HashMap};
use sha2::{Digest,Sha256};
use lee::{AccountId,Actor,Authority,ActorState,FeeDeclaration,PublicAccountEvidence,PublicTransaction,Simulation,
    simulate_public_transaction,public_transaction::{Message,WitnessSet,WitnessEntry},signature::SchnorrAuthData,
    privacy_preserving_transaction::circuit::ProgramCatalog};
use lee_core::{account::Nonce,program::{PdaSeed,PROGRAM_LOADER_ACCOUNT_ID},signing_key::{KeyType,SigningKeyState}};
use common::transaction::LeeTransaction;
use wallet::{AccountIdentity,AccountMention,WalletCore,WalletSequencerClient,SelectedActorState,DryRunReport,FeeParams,ExecutionFailureKind};
const ZONE:&str="52a0e23142834d7fd34215a14622015982d3c0b2e5c0252a74addf9bb6671bcb";
const ATA:&str="b1299858809b9be2983f9bb716da31c376bcc5057fb3b6ff22a30ea6e79a5541";
const ATA_IMAGE:&str="0506eb887d8a4c2bc137ab322e98b7f5c03f24a0582ea4de62b88fc099004465";
const ATA_SEG:&str="fecb3d70bc4d5637a30ac0bca5496ebd7465fc367c2b6ab31e272f2437378717";
const TOKEN:&str="d7938095a321baf0b3acfd5837434c0694e32afeb3a948f1725fe3215997d6c9";
const TOKEN_IMAGE:&str="f55beffbaebed497c90ad487eab990d9d975987f37e215ec42418aa096536170";
const TOKEN_SEG:&str="ff923a5a8db08c7fb2cfaa992708681aac22c719286f10a7a79bf213795ca85b";
#[derive(Debug,Clone,Copy,PartialEq,Eq)] pub enum Error{Terms,Policy,State,Ownership,Network,Fee,Simulation}
type Result<T>=std::result::Result<T,Error>;
fn raw(s:&str)->[u8;32]{hex::decode(s).expect("pin").try_into().expect("pin length")}
pub(crate) fn digest(b:&[u8])->[u8;32]{Sha256::digest(b).into()}
pub fn seed(token:AccountId,owner:AccountId,d:AccountId)->PdaSeed{PdaSeed::new(Sha256::new().chain_update(token.value()).chain_update(owner.value()).chain_update(d.value()).finalize().into())}
pub fn holding(ata:AccountId,token:AccountId,owner:AccountId,d:AccountId)->AccountId{AccountId::for_public_pda(&ata,&seed(token,owner,d))}
#[derive(Clone)]
pub struct Policy{zone:[u8;32],ata:AccountId,token:AccountId,ata_image:[u8;32],token_image:[u8;32],ata_header:Vec<u8>,token_header:Vec<u8>}
impl Policy {
 fn header(image:[u8;32],segment:[u8;32],immutable:bool)->Vec<u8>{let mut b=vec![0];b.extend_from_slice(&image);b.extend_from_slice(&segment);b.push(u8::from(immutable));b}
 pub fn canonical(ata_immutable:bool,token_immutable:bool)->Self{Self{zone:raw(ZONE),ata:AccountId::new(raw(ATA)),token:AccountId::new(raw(TOKEN)),ata_image:raw(ATA_IMAGE),token_image:raw(TOKEN_IMAGE),
    ata_header:Self::header(raw(ATA_IMAGE),raw(ATA_SEG),ata_immutable),token_header:Self::header(raw(TOKEN_IMAGE),raw(TOKEN_SEG),token_immutable)}}
 pub fn matches(&self,zone:[u8;32],ata:AccountId,token:AccountId,ai:[u8;32],ti:[u8;32])->bool{self.zone==zone&&self.ata==ata&&self.token==token&&self.ata_image==ai&&self.token_image==ti}
 #[cfg(test)] pub(crate) fn synthetic(zone:[u8;32],ata:AccountId,token:AccountId,ata_header:Vec<u8>,token_header:Vec<u8>)->Self{
  Self{zone,ata,token,ata_image:raw(ATA_IMAGE),token_image:raw(TOKEN_IMAGE),ata_header,token_header}
 }
}
#[derive(Clone,Copy,PartialEq,Eq)]
pub enum Route{Create,DirectToAta,AtaToAta,AtaToDirect,DirectToRaw,AtaToRaw}
#[derive(Clone)]
pub struct Terms{pub route:Route,pub owner:AccountId,pub recipient_owner:AccountId,pub definition:AccountId,pub source:AccountId,pub destination:AccountId,pub amount:u128,
 pub source_hash:[u8;32],pub destination_hash:[u8;32],pub definition_hash:[u8;32]}
pub struct Plan{pub mentions:Vec<AccountMention>,pub message:Vec<u8>,root:Actor,actors:Vec<(Actor,Authority)>,states:HashMap<Actor,ActorState>,admission:Vec<PublicAccountEvidence>,admitted:BTreeSet<AccountId>,
 nonce:Nonce,balance:u128,head:(u64,common::HashType),pub(crate) fee_state:wallet::FeeStateQuote}
impl Plan {pub fn head(&self)->(u64,common::HashType){self.head}}
pub(crate) fn valid_def(b:&[u8])->bool{
 if b.len()<22||b[0]!=0{return false}let n=u32::from_le_bytes(b[1..5].try_into().expect("length")) as usize;
 if n>64||n>b.len()-22||std::str::from_utf8(&b[5..5+n]).is_err(){return false} let o=5+n+16;
 match b[o]{0=>b.len()==o+1,1=>b.len()==o+33,_=>false}
}
pub(crate) fn bal(b:&[u8],d:AccountId)->Option<u128>{if b.len()!=49||b[0]!=1||&b[1..33]!=d.value(){return None}Some(u128::from_le_bytes(b[33..].try_into().ok()?))}
pub(crate) async fn head<C:WalletSequencerClient>(w:&WalletCore<C>)->Result<(u64,common::HashType)>{
 let n=w.client().get_last_block_id().await.map_err(|_|Error::Network)?;
 let b=w.client().get_block(n).await.map_err(|_|Error::Network)?.ok_or(Error::Network)?;
 if b.header.block_id!=n||b.recompute_hash()!=b.header.hash{return Err(Error::Network)}Ok((n,b.header.hash))
}
pub(crate) async fn verify_header<C:WalletSequencerClient>(w:&WalletCore<C>,p:&Policy)->Result<()>{
 if w.client().get_zone_id().await.map_err(|_|Error::Network)?!=p.zone{return Err(Error::Policy)}
 for (id,b) in [(p.ata,&p.ata_header),(p.token,&p.token_header)]{
  let account=w.get_account_view(Actor::new(id,PROGRAM_LOADER_ACCOUNT_ID)).await.map_err(|_|Error::Network)?.ok_or(Error::Policy)?;
  if &account.data.actor_state(PROGRAM_LOADER_ACCOUNT_ID)[..]!=b.as_slice(){return Err(Error::Policy)}
 }Ok(())
}
impl Terms {
 fn check(&self,p:&Policy)->Result<()>{
  let own=holding(p.ata,p.token,self.owner,self.definition);let target=holding(p.ata,p.token,self.recipient_owner,self.definition);
  if self.owner==AccountId::new([0;32])||self.recipient_owner==AccountId::new([0;32])||
     self.definition==AccountId::new([0;32])||self.source==self.destination{return Err(Error::Terms)}
  let valid=match self.route{
   Route::Create=>self.amount==0&&self.source==target&&self.destination==self.definition,
   Route::DirectToAta=>self.amount>0&&self.source==self.owner&&self.destination==target,
   Route::AtaToAta=>self.amount>0&&self.source==own&&self.destination==target,
   Route::AtaToDirect|Route::AtaToRaw=>self.amount>0&&self.source==own&&self.destination==self.recipient_owner,
   Route::DirectToRaw=>self.amount>0&&self.source==self.owner&&self.destination==self.recipient_owner,
  };if !valid{return Err(Error::Terms)} Ok(())
 }
}
pub async fn plan<C:WalletSequencerClient>(w:&WalletCore<C>,p:&Policy,t:&Terms)->Result<Plan>{
 t.check(p)?;if w.get_account_initial_key(t.owner).is_none()||w.current_key_type(t.owner).await.map_err(|_|Error::Network)?!=KeyType::Schnorr{return Err(Error::Ownership)}
 let observed=head(w).await?;verify_header(w,p).await?;
 let owner=w.get_account_public(t.owner).await.map_err(|_|Error::Network)?.ok_or(Error::Ownership)?;
 let balance=owner.data.native_balance().map_err(|_|Error::State)?;
 let d=w.get_account_view(Actor::new(t.definition,p.token)).await.map_err(|_|Error::Network)?.ok_or(Error::State)?;
 let def=d.data.actor_state(p.token);if !valid_def(def)||digest(def)!=t.definition_hash{return Err(Error::State)}
 let source_actor=Actor::new(t.source,p.token);let destination_actor=Actor::new(t.destination,p.token);
 let root=Actor::new(t.owner,if matches!(t.route,Route::DirectToAta|Route::DirectToRaw){p.token}else{p.ata});
 let sa=w.get_account_view(source_actor).await.map_err(|_|Error::Network)?;
 let da=w.get_account_view(destination_actor).await.map_err(|_|Error::Network)?.ok_or(Error::State)?;
 let source=sa.as_ref().map(|a|a.data.actor_state(p.token).clone()).unwrap_or_default();
 let destination=da.data.actor_state(p.token).clone();
 if digest(&source)!=t.source_hash||digest(&destination)!=t.destination_hash{return Err(Error::State)}
 let mut mentions=vec![AccountIdentity::Public(t.owner).select_program_actor_state(root.program_account_id)];
 let mut actors=vec![(root,Authority::Signer)];let mut states=HashMap::new();let mut admission=Vec::new();
 let admitted=BTreeSet::from([t.owner,t.source,t.destination]);
 let message=match t.route {
   Route::Create=>{
    if !(source.is_empty()||bal(&source,t.definition).is_some())||destination!=*def||t.destination_hash!=t.definition_hash{return Err(Error::State)}
    let seed=seed(p.token,t.recipient_owner,t.definition);
    if sa.is_none(){admission.push(PublicAccountEvidence::Pda{program:p.ata,seed});}
    mentions.push(AccountIdentity::PublicPda{program:p.ata,seed}.select_program_actor_state(p.token).without_authorization());
    let mut b=vec![0];b.extend_from_slice(p.token.value());b.extend_from_slice(t.recipient_owner.value());b.extend_from_slice(t.definition.value());b
   },
   Route::DirectToAta|Route::DirectToRaw=>{
    if bal(&source,t.definition).is_none_or(|n|n<t.amount)||bal(&destination,t.definition).is_none(){return Err(Error::State)}
    let mut b=vec![2];b.extend_from_slice(t.destination.value());b.extend_from_slice(&t.amount.to_le_bytes());b
   },
   Route::AtaToAta|Route::AtaToDirect|Route::AtaToRaw=>{
    if bal(&source,t.definition).is_none_or(|n|n<t.amount)||bal(&destination,t.definition).is_none(){return Err(Error::State)}
    mentions.push(AccountIdentity::PublicNoSign(t.source).select_program_actor_state(p.token).without_authorization());
    let mut b=vec![1];b.extend_from_slice(p.token.value());b.extend_from_slice(t.definition.value());b.extend_from_slice(t.destination.value());b.extend_from_slice(&t.amount.to_le_bytes());b
   }
 };
 mentions.push(AccountIdentity::PublicNoSign(t.destination).select_program_actor_state(p.token).without_authorization());
 if root!=source_actor{actors.push((source_actor,Authority::None));}
 if root==destination_actor{return Err(Error::Terms)}
 actors.push((destination_actor,Authority::None));states.insert(source_actor,source);states.insert(destination_actor,destination);
 if root!=source_actor{
    let rt=owner.data.actor_state(root.program_account_id).clone();
    if !rt.is_empty(){return Err(Error::State)}
    states.insert(root,rt);
 }
 // Existing public source/destination, or explicit valid public PDA admission.
 if t.route!=Route::Create && sa.is_none(){return Err(Error::State)}
 // No other actors reachable through these exact canonical token instructions.
 let fee_state=w.client().get_fee_state().await.map_err(|_|Error::Network)?;
 if fee_state.height!=observed.0||head(w).await?!=observed{return Err(Error::Network)}
 verify_header(w,p).await?;
 Ok(Plan{mentions,message,root,actors,states,admission,admitted,nonce:owner.nonce,balance,head:observed,fee_state})
}
fn wire(tx:&PublicTransaction,nonce:Nonce)->Result<u64>{
 let key=SigningKeyState{key_type:KeyType::Schnorr,key_commitment:[0;32]};
 let entry=borsh::object_length(&WitnessEntry{auth_data:vec![0;std::mem::size_of::<SchnorrAuthData>()],next:key}).map_err(|_|Error::Simulation)?;
 let init=borsh::object_length(&key).map_err(|_|Error::Simulation)?;
 LeeTransaction::Public(tx.clone()).charged_bytes().map_err(|_|Error::Simulation)?.checked_add((entry+if nonce==Nonce(0){init}else{0})as u64).ok_or(Error::Simulation)
}
/// Pure unsigned simulation and exact charged size. No signer/wallet-send API.
pub fn quote<C:WalletSequencerClient>(w:&WalletCore<C>,plan:&Plan,t:&Terms,catalog:&ProgramCatalog,fees:FeeParams)->Result<DryRunReport>{
 let q=plan.fee_state.clone();let budget=fees.gas_limit.unwrap_or(w.config().gas_limit).min(fee_core::market::MAX_GAS_EXEC);
 let m=Message::new(plan.root,plan.message.clone(),plan.actors.clone(),BTreeMap::from([(t.owner,plan.nonce)]),
    Some(FeeDeclaration::new(t.owner,budget,0,0)),plan.admission.clone());
 let tx=PublicTransaction::new(m,WitnessSet::from_raw_parts(vec![]));let size=wire(&tx,plan.nonce)?;
 let sim=Simulation{public_actor_states:plan.states.clone(),admitted_accounts:Some(plan.admitted.clone())};
 let(cycles,r)=simulate_public_transaction(&tx,&sim,catalog,budget);r.map_err(|_|Error::Simulation)?;
 let margin=cycles.saturating_mul(w.config().public_gas_margin_percent.saturating_add(100)).div_ceil(100);
 let gas=fees.gas_limit.unwrap_or(margin.min(budget));
 if gas<cycles||gas>q.max_gas_exec||size>q.max_gas_stor{return Err(Error::Fee)}
 let(_,second)=simulate_public_transaction(&tx,&sim,catalog,gas);second.map_err(|_|Error::Simulation)?;
 let at=|g|fee_core::assess::fee_for(g,size,0,q.base_fee_exec,q.base_fee_stor);
 let reserve=at(gas);let estimate=at(cycles);
 let blocks=fees.headroom_blocks.unwrap_or(w.config().fee_headroom_blocks);
 let climb=|b,m,t,d,l,h| (0..blocks).fold(b,|f,_|fee_core::market::next_base_fee(f,m,t,d,l,h));
 let cap=fees.max_fee.unwrap_or_else(||fee_core::assess::fee_for(gas,size,0,
 climb(q.base_fee_exec,fee_core::market::MAX_GAS_EXEC,fee_core::market::TARGET_GAS_EXEC,fee_core::market::D_EXEC,fee_core::market::BASE_FEE_EXEC_MIN,fee_core::market::BASE_FEE_EXEC_MAX),
 climb(q.base_fee_stor,fee_core::market::MAX_GAS_STOR,fee_core::market::TARGET_GAS_STOR,fee_core::market::D_STOR,fee_core::market::BASE_FEE_STOR_MIN,fee_core::market::BASE_FEE_STOR_MAX)));
 if plan.balance<reserve||cap<reserve{return Err(Error::Fee)}
 Ok(DryRunReport::Public{fee:FeeDeclaration::new(t.owner,gas,0,cap),quote:q,cycles,wire_bytes:size,fee_at_head:estimate,reserve_at_head:reserve,revert_reason:None,signer_actors:vec![plan.root]})
}
pub async fn recheck<C:WalletSequencerClient>(w:&WalletCore<C>,p:&Policy,plan:&Plan)->Result<()>{
 verify_header(w,p).await?;if head(w).await?!=plan.head{return Err(Error::Network)}Ok(())
}
pub fn check_rows(plan:&Plan,rows:&[SelectedActorState])->std::result::Result<(),ExecutionFailureKind>{
 let bad=||ExecutionFailureKind::SimulatedRevert("reviewed ATA actor changed".into());
 if rows.len()!=plan.actors.len(){return Err(bad())}
 for (actor,authority) in &plan.actors{
  let mut found=rows.iter().filter(|r|r.selector==*actor);let row=found.next().ok_or_else(bad)?;
  if found.next().is_some()||row.is_authorized!=(*authority==Authority::Signer)||plan.states.get(actor)!=Some(&row.data){return Err(bad())}
 }Ok(())
}

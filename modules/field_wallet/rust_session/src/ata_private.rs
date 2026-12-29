// SPDX-License-Identifier: MIT OR Apache-2.0
//! Typed public ATA source to a regular private token holding. The public
//! root is ATA owner@ATA, the actual asset sender is its token-specific PDA.
//! No private source signing or generic actor requests. Public ATA image is
//! not bound by the stock proof; recipient token image is bound on owned
//! atomic private receipt. Foreign public-root delivery is clear and async.
use std::collections::{BTreeMap,BTreeSet,HashMap};
use lee::{AccountId,Actor,Authority,ActorState,FeeDeclaration,PublicTransaction,PrivacyPreservingTransaction,Simulation,
 execute_unproven,simulate_privacy_preserving_transaction,simulate_public_transaction,public_transaction::{Message as PublicMessage,WitnessSet as PublicWitnessSet,WitnessEntry},
 privacy_preserving_transaction::{message::Message as PrivateMessage,witness_set::WitnessSet as PrivateWitnessSet,circuit::{Proof,ProgramCatalog}},signature::SchnorrAuthData};
use lee_core::{account::Nonce,signing_key::{KeyType,SigningKeyState},ProvingInput,DummyInput,DummyOutput,NullifierPublicKey,EphemeralSecretKey,SenderPresentation,PublicationMode,
 PrivateAccountKind,RootCall,execution_state::{TransactionEntry,PublicExecutionContext},encryption::{ViewingPublicKey,EncryptedNote,Ciphertext},SharedSecretKey,Recipient,RecipientEncryption};
use common::transaction::LeeTransaction;
use wallet::{WalletCore,WalletSequencerClient,AccountIdentity,AccountMention,AsyncDelivery,FeeParams,DryRunReport,SelectedActorState,ExecutionFailureKind};
use crate::ata_public::{self,Policy,Error};
use crate::token_receive::{TokenReceiveRequest,TokenReceivePolicy,VerifiedReadiness};
type Result<T>=std::result::Result<T,Error>;
#[derive(Clone)]
pub struct Terms{pub owner:AccountId,pub token:AccountId,pub ata:AccountId,pub definition:AccountId,pub source:AccountId,pub dest:AccountId,pub amount:u128,
 pub source_hash:[u8;32],pub dest_hash:[u8;32],pub definition_hash:[u8;32]}
pub enum Destination<'a>{Owned,Foreign{request:&'a TokenReceiveRequest,policy:&'a TokenReceivePolicy,verified:&'a VerifiedReadiness,bound:bool}}
pub struct Plan{pub mentions:Vec<AccountMention>,pub msg:Vec<u8>,pub delivery:AsyncDelivery,root:Actor,
 actors:Vec<(Actor,Authority)>,states:HashMap<Actor,ActorState>,pub(crate) head:(u64,common::HashType),
 nonce:Nonce,balance:u128,fee_state:wallet::FeeStateQuote,expected_rows:HashMap<Actor,(ActorState,bool)>}
pub async fn plan<C:WalletSequencerClient>(w:&WalletCore<C>,policy:&Policy,t:&Terms,d:Destination<'_>)->Result<Plan>{
 if t.amount==0||t.source!=ata_public::holding(t.ata,t.token,t.owner,t.definition)||t.dest==t.source||t.dest==t.owner||
    w.get_account_initial_key(t.owner).is_none()||w.current_key_type(t.owner).await.map_err(|_|Error::Network)?!=KeyType::Schnorr{return Err(Error::Terms)}
 let head=ata_public::head(w).await?;ata_public::verify_header(w,policy).await?;
 let owner=w.get_account_public(t.owner).await.map_err(|_|Error::Network)?.ok_or(Error::Ownership)?;
 let balance=owner.data.native_balance().map_err(|_|Error::State)?;
 let root=Actor::new(t.owner,t.ata);let source=Actor::new(t.source,t.token);let native=Actor::native_balance(t.owner);
 let target=Actor::new(t.dest,t.token);
 if !owner.data.actor_state(t.ata).is_empty(){return Err(Error::State)}
 let s=w.get_account_view(source).await.map_err(|_|Error::Network)?.ok_or(Error::State)?;
 let source_data=s.data.actor_state(t.token);
 if ata_public::digest(source_data)!=t.source_hash||ata_public::bal(source_data,t.definition).is_none_or(|n|n<t.amount){return Err(Error::State)}
 let def=w.get_account_view(Actor::new(t.definition,t.token)).await.map_err(|_|Error::Network)?.ok_or(Error::State)?;
 let def=def.data.actor_state(t.token);if !ata_public::valid_def(def)||ata_public::digest(def)!=t.definition_hash{return Err(Error::State)}
 let mut mentions=vec![AccountIdentity::Public(t.owner).select_program_actor_state(t.ata),AccountIdentity::PublicNoSign(t.source).select_program_actor_state(t.token).without_authorization()];
 let mut actors=vec![(root,Authority::Signer),(source,Authority::None)];
 let mut states=HashMap::from([(root,owner.data.actor_state(t.ata).clone()),(source,source_data.clone())]);
 let mut expected_rows=HashMap::from([(root,(owner.data.actor_state(t.ata).clone(),true)),(source,(source_data.clone(),false))]);
 let(delivery,proof)=match d{
   Destination::Owned=>{
    if w.storage().last_synced_block()!=head.0{return Err(Error::Network)}
    let private=w.storage().key_chain().private_account(t.dest).ok_or(Error::Ownership)?;
    if *private.kind!=PrivateAccountKind::Regular{return Err(Error::Ownership)}
    let data=private.account.data.actor_state(t.token);
    if ata_public::digest(data)!=t.dest_hash||ata_public::bal(data,t.definition).is_none_or(|n|n.checked_add(t.amount).is_none()){return Err(Error::State)}
    mentions.push(AccountIdentity::PrivateOwned(t.dest).select_program_actor_state(t.token).without_authorization());
    expected_rows.insert(target,(data.clone(),false));
    (AsyncDelivery::default(),true)
   },
   Destination::Foreign{request,policy,verified,bound}=>{
     if t.dest_hash!=[0;32]||request.recipient().map_err(|_|Error::Terms)?!=t.dest||request.definition!=t.definition||request.program!=t.token||
        verified.head_height()!=head.0||verified.head_hash()!=head.1{return Err(Error::Terms)}
     crate::token_receive::recheck(w.client(),request,policy,verified).await.map_err(|_|Error::Network)?;
     if w.client().get_recovery_binding(t.dest).await.map_err(|_|Error::Network)?.is_some()!=bound{return Err(Error::Network)}
     let vpk=ViewingPublicKey::from_bytes(request.vpk.to_vec()).map_err(|_|Error::Terms)?;
     let foreign=AccountIdentity::PrivateForeign{npk:NullifierPublicKey(request.npk),vpk,kind:PrivateAccountKind::Regular};
     let (declared,mut out)=w.async_destination(foreign.select_program_actor_state(t.token)).map_err(|_|Error::Terms)?;
     if declared.is_some(){return Err(Error::Terms)}out.promotions.listed_only=true;
     (out,!bound)
   }
 };
 if proof{
   let data=owner.data.actor_state(lee_core::native_token::NATIVE_TOKEN_PROGRAM_ID).clone();
   mentions.push(AccountIdentity::Public(t.owner).balance().without_authorization());
   actors.push((native,Authority::None));states.insert(native,data.clone());expected_rows.insert(native,(data,false));
 }
 // Owned recipient default promotion is the only private witness. No native
 // auto-claim from it (non-authorizing private actor + public payer).
 let mut msg=vec![1];msg.extend_from_slice(t.token.value());msg.extend_from_slice(t.definition.value());msg.extend_from_slice(t.dest.value());msg.extend_from_slice(&t.amount.to_le_bytes());
 let fee_state=w.client().get_fee_state().await.map_err(|_|Error::Network)?;
 if fee_state.height!=head.0||ata_public::head(w).await?!=head{return Err(Error::Network)}
 ata_public::verify_header(w,policy).await?;
 Ok(Plan{mentions,msg,delivery,root,actors,states,head,nonce:owner.nonce,balance,fee_state,expected_rows})
}
pub async fn recheck<C:WalletSequencerClient>(w:&WalletCore<C>,p:&Policy,plan:&Plan)->Result<()>{
 ata_public::verify_header(w,p).await?;if ata_public::head(w).await?!=plan.head{return Err(Error::Network)}Ok(())
}
pub fn check_rows(plan:&Plan,rows:&[SelectedActorState])->std::result::Result<(),ExecutionFailureKind>{
 let bad=||ExecutionFailureKind::SimulatedRevert("reviewed associated private actor changed".into());
 if plan.expected_rows.len()!=rows.len(){return Err(bad())}
 for (actor,(data,auth)) in &plan.expected_rows{
   let mut found=rows.iter().filter(|r|r.selector==*actor);let row=found.next().ok_or_else(bad)?;
   if found.next().is_some()||row.is_authorized!=*auth||&row.data!=data{return Err(bad())}
 }Ok(())
}
fn size(tx:&LeeTransaction,nonce:Nonce)->Result<u64>{
 let key=SigningKeyState{key_type:KeyType::Schnorr,key_commitment:[0;32]};
 let entry=borsh::object_length(&WitnessEntry{auth_data:vec![0;std::mem::size_of::<SchnorrAuthData>()],next:key}).map_err(|_|Error::Simulation)?;
 let init=borsh::object_length(&key).map_err(|_|Error::Simulation)?;
 tx.charged_bytes().map_err(|_|Error::Simulation)?.checked_add((entry+if nonce==Nonce(0){init}else{0})as u64).ok_or(Error::Simulation)
}
/// Public ATA -> external private quote. Keyless unsigned public simulation
/// (bound) or low-level unproven recovery wire simulation (first binding).
/// Never call stock pure-public dry-run send, which would produce signature.
pub fn foreign_quote<C:WalletSequencerClient>(w:&WalletCore<C>,plan:&Plan,t:&Terms,r:&TokenReceiveRequest,bound:bool,catalog:&ProgramCatalog,fees:FeeParams)->Result<DryRunReport>{
 let q=plan.fee_state.clone();let budget=fees.gas_limit.unwrap_or(w.config().gas_limit).min(fee_core::market::MAX_GAS_EXEC);
 let nonces=BTreeMap::from([(t.owner,plan.nonce)]);let admitted=BTreeSet::from([t.owner,t.source]);
 let sim=Simulation{public_actor_states:plan.states.clone(),admitted_accounts:Some(admitted)};
 let(cycles,wire,proof_gas)=if bound{
    let msg=PublicMessage::new(plan.root,plan.msg.clone(),plan.actors.clone(),nonces,Some(FeeDeclaration::new(t.owner,budget,0,0)),vec![]);
    let tx=PublicTransaction::new(msg,PublicWitnessSet::from_raw_parts(vec![]));let(c,r)=simulate_public_transaction(&tx,&sim,catalog,budget);r.map_err(|_|Error::Simulation)?;
    (c,size(&LeeTransaction::Public(tx),plan.nonce)?,0)
 }else{
    let vpk=ViewingPublicKey::from_bytes(r.vpk.to_vec()).map_err(|_|Error::Terms)?;
    let recoveries=vec![RecipientEncryption{recipient:Recipient{npk:NullifierPublicKey(r.npk),vpk:vpk.clone(),kind:PrivateAccountKind::Regular,opening:None},esk:EphemeralSecretKey([11;32])}];
    let input=ProvingInput{root:TransactionEntry::Sync(RootCall{to:plan.root,message:plan.msg.clone()}),claims:vec![],fee:None,
       public_context:PublicExecutionContext::new(plan.actors.clone(),[t.owner]),private_witnesses:vec![],
       dummy_inputs:(0..7).map(|i|DummyInput{nullifier_seed:[i+1;32],commitment_root:[1;32],output:DummyOutput{commitment_seed:[i+21;32],note:EncryptedNote{
          ciphertext:Ciphertext::from_inner(vec![i+40;512]),epk:SharedSecretKey::encapsulate_deterministic(&vpk,&EphemeralSecretKey([i+50;32])).1}}}).collect(),
       ciphertext_padding:Some(512),recoveries,private_promotions:BTreeSet::new()};
    let cycles=simulate_privacy_preserving_transaction(&input,&sim,catalog,|_|SenderPresentation::Canonical,|_,_|false).map_err(|_|Error::Simulation)?;
    let out=execute_unproven(input,&sim,catalog,|_|SenderPresentation::Canonical,|_,_|false,|b|Ok(b.iter().map(|_|PublicationMode::Clear).collect())).map_err(|_|Error::Simulation)?;
    let msg=PrivateMessage{admission_evidence:vec![],fee:Some(FeeDeclaration::new(t.owner,0,0,0)),..PrivateMessage::from_circuit_output(nonces,out)};
    let tx=PrivacyPreservingTransaction::new(msg,PrivateWitnessSet::from_raw_parts(vec![],Proof::from_inner(vec![])));
    (cycles,size(&LeeTransaction::PrivacyPreserving(tx),plan.nonce)?,fee_core::market::PRIVATE_VERIFY_GAS)
 };
 let margin=cycles.saturating_mul(w.config().public_gas_margin_percent.saturating_add(100)).div_ceil(100);
 let act=fees.gas_limit.unwrap_or(if bound{margin.min(budget)}else{margin});
 let gas=act.saturating_add(proof_gas).min(fee_core::market::MAX_GAS_EXEC);
 if act<cycles||gas<cycles.saturating_add(proof_gas)||gas>q.max_gas_exec||wire>q.max_gas_stor{return Err(Error::Fee)}
 let price=|g|fee_core::assess::fee_for(g,wire,0,q.base_fee_exec,q.base_fee_stor);
 let reserve=price(gas);let estimate=price(cycles.saturating_add(proof_gas));
 let blocks=fees.headroom_blocks.unwrap_or(w.config().fee_headroom_blocks);
 let climb=|b,m,t,d,l,h|(0..blocks).fold(b,|f,_|fee_core::market::next_base_fee(f,m,t,d,l,h));
 let cap=fees.max_fee.unwrap_or_else(||fee_core::assess::fee_for(gas,wire,0,
  climb(q.base_fee_exec,fee_core::market::MAX_GAS_EXEC,fee_core::market::TARGET_GAS_EXEC,fee_core::market::D_EXEC,fee_core::market::BASE_FEE_EXEC_MIN,fee_core::market::BASE_FEE_EXEC_MAX),
  climb(q.base_fee_stor,fee_core::market::MAX_GAS_STOR,fee_core::market::TARGET_GAS_STOR,fee_core::market::D_STOR,fee_core::market::BASE_FEE_STOR_MIN,fee_core::market::BASE_FEE_STOR_MAX)));
 if plan.balance<reserve||cap<reserve{return Err(Error::Fee)}
 Ok(DryRunReport::Public{fee:FeeDeclaration::new(t.owner,gas,0,cap),quote:q,cycles,wire_bytes:wire,fee_at_head:estimate,reserve_at_head:reserve,revert_reason:None,signer_actors:vec![plan.root]})
}

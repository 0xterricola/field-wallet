use std::collections::{BTreeMap,BTreeSet,HashMap};
use lee::{AccountId,Actor,Authority,FeeDeclaration,PublicTransaction,PrivacyPreservingTransaction,Simulation,execute_unproven,public_transaction::{Message as PublicMessage,WitnessSet as PublicWitnessSet},privacy_preserving_transaction::{message::Message as PrivateMessage,witness_set::WitnessSet as PrivateWitnessSet,circuit::{Proof,ProgramCatalog}},program::Program,signature::SchnorrAuthData};
use lee_core::{account::Nonce, native_token::{Message as NativeMessage,encode_balance},signing_key::{KeyType,SigningKeyState},ProvingInput,DummyInput,DummyOutput,NullifierPublicKey,EphemeralSecretKey,SenderPresentation,PublicationMode,PrivateAccountKind,RootCall,execution_state::TransactionEntry,execution_state::PublicExecutionContext,encryption::{ViewingPublicKey,EncryptedNote,Ciphertext},SharedSecretKey,Recipient,RecipientEncryption};
use common::transaction::LeeTransaction;
fn main(){
 let from=AccountId::new([7;32]); let npk=NullifierPublicKey([8;32]); let vpk=ViewingPublicKey::from_seed(&[9;32],&[10;32]); let to=AccountId::for_regular_private_account(&npk,&vpk);
 let root=Actor::native_balance(from); let action=Program::serialize_message(NativeMessage::Transfer{to,amount:1000000}).unwrap();
 let key=SigningKeyState{key_type:KeyType::Schnorr,key_commitment:[0;32]};
 let witness=borsh::object_length(&lee::public_transaction::WitnessEntry{auth_data:vec![0;std::mem::size_of::<SchnorrAuthData>()],next:key}).unwrap() as u64;
 let initial=borsh::object_length(&key).unwrap() as u64;
 for nonce in [0u128,1,u128::MAX/2] {
  let nonces=BTreeMap::from([(from,Nonce(nonce))]); let fee=FeeDeclaration::new(from,0,0,0);
  let pub_msg=PublicMessage::new(root,action.clone(),vec![(root,Authority::Signer)],nonces.clone(),Some(fee),vec![]);
  let pub_tx=LeeTransaction::Public(PublicTransaction::new(pub_msg,PublicWitnessSet::from_raw_parts(vec![])));
  let entry=witness+if nonce==0 {initial}else{0};
  let public=pub_tx.charged_bytes().unwrap()+entry;
  let recoveries=vec![RecipientEncryption{recipient:Recipient{npk,vpk:vpk.clone(),kind:PrivateAccountKind::Regular,opening:None},esk:EphemeralSecretKey([11;32])}];
  let input=ProvingInput{root:TransactionEntry::Sync(RootCall{to:root,message:action.clone()}),claims:vec![],fee:None,public_context:PublicExecutionContext::new([(root,Authority::Signer)],[from]),private_witnesses:vec![],dummy_inputs:(0..7).map(|i|DummyInput{nullifier_seed:[i+1;32],commitment_root:[1;32],output:DummyOutput{commitment_seed:[i+21;32],note:EncryptedNote{ciphertext:Ciphertext::from_inner(vec![i+40;512]),epk:SharedSecretKey::encapsulate_deterministic(&vpk,&EphemeralSecretKey([i+50;32])).1}}}).collect(),ciphertext_padding:Some(512),recoveries,private_promotions:BTreeSet::new()};
  let sim=Simulation{public_actor_states:HashMap::from([(root,encode_balance(100_000_000))]),admitted_accounts:Some(BTreeSet::from([from]))};
  let output=execute_unproven(input,&sim,&ProgramCatalog::default(),|_|SenderPresentation::Canonical,|_,_|false,|b|Ok(b.iter().map(|_|PublicationMode::Clear).collect())).unwrap();
  let msg=PrivateMessage{admission_evidence:vec![],fee:Some(FeeDeclaration::new(from,409764,0,0)),..PrivateMessage::from_circuit_output(nonces,output)};
  let tx=LeeTransaction::PrivacyPreserving(PrivacyPreservingTransaction::new(msg,PrivateWitnessSet::from_raw_parts(vec![],Proof::from_inner(vec![]))));
  let privacy=tx.charged_bytes().unwrap()+entry;
  println!("nonce={nonce}: bound={public}, unbound={privacy}"); assert_eq!(public,if nonce==0{522}else{489}); assert_eq!(privacy,if nonce==0{236785}else{236752});
 }
}

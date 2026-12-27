// SPDX-License-Identifier: MIT OR Apache-2.0
//! Read-only validation of a public associated-token journal's exact executed
//! wire. Matching applied receipt is not independent recipient balance proof
//! and public transaction does not bind mutable program images.
use std::collections::{BTreeMap,BTreeSet};
use lee::{AccountId,Actor,Authority,PublicAccountEvidence};
use lee_core::program::PdaSeed;
use common::{block::{Block,TransactionReceipt,OwnHasher},transaction::LeeTransaction,HashType};
use serde_json::{Value,json};
type Result<T>=std::result::Result<T,&'static str>;
const ATA:&str="b1299858809b9be2983f9bb716da31c376bcc5057fb3b6ff22a30ea6e79a5541";
const TOKEN:&str="d7938095a321baf0b3acfd5837434c0694e32afeb3a948f1725fe3215997d6c9";
const FIELDS:[&str;15]=["route","operation","sourceKind","destinationKind","owner","sourceHolding","destinationHolding","definition","tokenProgram","ataProgram","destinationInput","amountLe16","instructionHex","gasLimit","maxFee"];
fn hex(s:&str,n:usize)->Result<Vec<u8>>{
 if s.len()!=n*2{return Err("associated field length")}
 let digit=|c:u8|match c{b'0'..=b'9'=>Ok(c-b'0'),b'a'..=b'f'=>Ok(c-b'a'+10),_=>Err("associated noncanonical hex")};
 s.as_bytes().chunks_exact(2).map(|c|Ok((digit(c[0])?<<4)|digit(c[1])?)).collect()
}
fn id(s:&str)->Result<AccountId>{let a:[u8;32]=hex(s,32)?.try_into().map_err(|_|"associated account")?;if a==[0;32]{return Err("associated zero address")}Ok(AccountId::new(a))}
fn hex_id(a:AccountId)->String{a.value().iter().map(|b|format!("{b:02x}")).collect()}
fn text<'a>(v:&'a Value,k:&str)->Result<&'a str>{v[k].as_str().ok_or("associated field type")}
fn decimal<T:std::str::FromStr>(s:&str)->Result<T>{if s.is_empty()||(s.len()>1&&s.starts_with('0'))||!s.bytes().all(|c|c.is_ascii_digit()){return Err("associated decimal")}s.parse().map_err(|_|"associated decimal")}
fn seed(token:AccountId,owner:AccountId,d:AccountId)->PdaSeed{let mut b=Vec::with_capacity(96);b.extend_from_slice(token.value());b.extend_from_slice(owner.value());b.extend_from_slice(d.value());PdaSeed::new(OwnHasher::hash(&b).0)}
fn associated(ata:AccountId,token:AccountId,owner:AccountId,d:AccountId)->AccountId{AccountId::for_public_pda(&ata,&seed(token,owner,d))}
#[derive(Clone)]
struct Expected{owner:AccountId,root:Actor,message:Vec<u8>,actors:Vec<(Actor,Authority)>,admission:Option<PublicAccountEvidence>,gas:u64,max:u128}
fn parse(v:&Value,ata_pin:&str,token_pin:&str)->Result<Expected>{
 let o=v.as_object().ok_or("associated request object")?;
 if o.len()!=FIELDS.len()||FIELDS.iter().any(|k|!o.contains_key(*k)){return Err("associated request fields")}
 if text(v,"route")?!="public_associated_token_v1"||text(v,"ataProgram")?!=ata_pin||text(v,"tokenProgram")?!=token_pin{return Err("associated deployment")}
 let owner=id(text(v,"owner")?)?;let source=id(text(v,"sourceHolding")?)?;let dest=id(text(v,"destinationHolding")?)?;let d=id(text(v,"definition")?)?;
 let token=id(token_pin)?;let ata=id(ata_pin)?;
 if source==dest{return Err("associated duplicate holding")}
 let operation=text(v,"operation")?;let sk=text(v,"sourceKind")?;let dk=text(v,"destinationKind")?;
 let input=text(v,"destinationInput")?;let amount=text(v,"amountLe16")?;
 let (root,msg,admission)=if operation=="initialize"{
   if sk!="associated"||!dk.is_empty()||!input.is_empty()||!amount.is_empty()||source!=associated(ata,token,owner,d)||dest!=d{return Err("associated initialization terms")}
   let mut msg=vec![0];msg.extend_from_slice(token.value());msg.extend_from_slice(owner.value());msg.extend_from_slice(d.value());
   (Actor::new(owner,ata),msg,Some(PublicAccountEvidence::Pda{program:ata,seed:seed(token,owner,d)}))
 }else if operation=="transfer"{
   if !matches!(sk,"direct"|"associated")||!matches!(dk,"direct"|"associated"|"holding")||(sk=="direct"&&dk=="direct"){return Err("associated transfer kinds")}
   let input=id(input)?;
   if source!=(if sk=="direct"{owner}else{associated(ata,token,owner,d)})||
      dest!=(if dk=="associated"{associated(ata,token,input,d)}else{input}){return Err("associated holding derivation")}
   let n=hex(amount,16)?;if n.iter().all(|b|*b==0){return Err("associated zero amount")}
   let (root,mut msg)=if sk=="direct"{(Actor::new(owner,token),vec![2])}else{let mut b=vec![1];b.extend_from_slice(token.value());b.extend_from_slice(d.value());(Actor::new(owner,ata),b)};
   msg.extend_from_slice(dest.value());msg.extend_from_slice(&n);(root,msg,None)
 }else{return Err("associated operation")};
 if hex(text(v,"instructionHex")?,msg.len())?!=msg{return Err("associated instruction mismatch")}
 let mut actors=vec![(root,Authority::Signer)];let sa=Actor::new(source,token);let da=Actor::new(dest,token);
 if root!=sa{actors.push((sa,Authority::None))}if root==da{return Err("associated duplicate actor")}actors.push((da,Authority::None));
 let gas=decimal(text(v,"gasLimit")?)?;
 let max=decimal(text(v,"maxFee")?)?;
 if gas==0||max==0{return Err("associated fee")}
 Ok(Expected{owner,root,message:msg,actors,admission,gas,max})
}
pub fn validate(v:&Value,tx:&LeeTransaction,receipt:&TransactionReceipt,block:&Block,tx_hash:HashType,height:u64)->Result<Value>{
 validate_pins(v,tx,receipt,block,tx_hash,height,ATA,TOKEN)
}
fn validate_pins(v:&Value,tx:&LeeTransaction,receipt:&TransactionReceipt,block:&Block,tx_hash:HashType,height:u64,ata_pin:&str,token_pin:&str)->Result<Value>{
 let expected=parse(v,ata_pin,token_pin)?;
 if tx.hash()!=tx_hash||block.header.block_id!=height||height==0||block.recompute_hash()!=block.header.hash{return Err("associated block mismatch")}
 let mut hits=block.body.transactions.iter().enumerate().filter(|(_,t)|t.hash()==tx_hash);
 let (index,_)=hits.next().ok_or("associated transaction absent")?;
 if hits.next().is_some()||block.body.receipts.get(index)!=Some(receipt){return Err("associated receipt mismatch")}
 let LeeTransaction::Public(tx)=tx else{return Err("associated nonpublic transaction")};
 let m=tx.message();let context=&m.public_context;
 let actor_map:BTreeMap<_,_>=expected.actors.iter().copied().collect();
 if context.actors!=actor_map||context.authorized_accounts!=BTreeSet::from([expected.owner])||
    !context.promotions.is_empty()||!context.private_signers.is_empty()||
    m.execution.root.to!=expected.root||m.execution.root.message!=expected.message||
    m.nonces.len()!=1||!m.nonces.contains_key(&expected.owner)||tx.witness_set().entries().len()!=1{return Err("associated actor authorization mismatch")}
 if !m.admission_evidence.is_empty()&&
    (m.admission_evidence.len()!=1||expected.admission.as_ref()!=m.admission_evidence.first()){return Err("associated unexpected admission evidence")}
 let f=m.fee.as_ref().ok_or("associated missing fee")?;
 let total=receipt.fee.fee_base.checked_add(receipt.fee.tip).and_then(|n|n.checked_add(receipt.fee.refund)).ok_or("associated fee overflow")?;
 if f.payer!=expected.owner||f.tip!=0||f.gas_limit!=expected.gas||f.max_fee!=expected.max||receipt.fee.tip!=0||receipt.fee.gas_exec>expected.gas||total>expected.max{return Err("associated fee mismatch")}
 let mut output=v.clone();
 output["transactionKind"]=json!("public");output["rootMention"]=json!(0);
 output["actors"]=json!(expected.actors.iter().map(|(a,auth)|json!({"account":hex_id(a.account_id),"program":hex_id(a.program_account_id),"authorizes":*auth==Authority::Signer})).collect::<Vec<_>>());
 output["feePayer"]=json!(hex_id(expected.owner));output["tip"]=json!("0");output["imageBound"]=json!(false);output["recipientCreditVerified"]=json!(false);
 Ok(output)
}

#[cfg(test)]
pub(crate) fn validate_fixture(v:&Value,tx:&LeeTransaction,receipt:&TransactionReceipt,block:&Block,tx_hash:HashType,height:u64,ata_pin:&str,token_pin:&str)->Result<Value>{validate_pins(v,tx,receipt,block,tx_hash,height,ata_pin,token_pin)}

const PRIVATE_FIELDS:[&str;12]=["route","owner","sourceHolding","recipient","definition","tokenProgram","ataProgram","amountLe16","instructionHex","recoveryBound","gasLimit","maxFee"];
const TOKEN_IMAGE:&str="f55beffbaebed497c90ad487eab990d9d975987f37e215ec42418aa096536170";
pub fn validate_private(v:&Value,tx:&LeeTransaction,receipt:&TransactionReceipt,block:&Block,tx_hash:HashType,height:u64)->Result<Value>{
 validate_private_pins(v,tx,receipt,block,tx_hash,height,ATA,TOKEN)
}
fn validate_private_pins(v:&Value,tx:&LeeTransaction,receipt:&TransactionReceipt,block:&Block,tx_hash:HashType,height:u64,ata_pin:&str,token_pin:&str)->Result<Value>{
 use lee_core::{ProgramImageClaim,execution_state::BoundaryStep};
 let o=v.as_object().ok_or("associated private object")?;
 if o.len()!=PRIVATE_FIELDS.len()||PRIVATE_FIELDS.iter().any(|k|!o.contains_key(*k)){return Err("associated private fields")}
 let owned=match text(v,"route")?{"public_associated_to_owned_private_token_v1"=>true,"public_associated_to_foreign_private_token_v1"=>false,_=>return Err("associated private route")};
 if text(v,"ataProgram")?!=ata_pin||text(v,"tokenProgram")?!=token_pin{return Err("associated private deployment")}
 let ata=id(ata_pin)?;let token=id(token_pin)?;let owner=id(text(v,"owner")?)?;let source=id(text(v,"sourceHolding")?)?;
 let dest=id(text(v,"recipient")?)?;let d=id(text(v,"definition")?)?;
 if source!=associated(ata,token,owner,d)||source==dest||owner==dest{return Err("associated private holding")}
 let amount=hex(text(v,"amountLe16")?,16)?;if amount.iter().all(|n|*n==0){return Err("associated private amount")}
 let bound=v["recoveryBound"].as_bool().ok_or("associated private recovery status")?;
 if owned&&bound{return Err("associated owned recovery status is not used")}
 let proof=owned||!bound;
 let root=Actor::new(owner,ata);let sender=Actor::new(source,token);let receiver=Actor::new(dest,token);
 let mut instruction=vec![1];instruction.extend_from_slice(token.value());instruction.extend_from_slice(d.value());instruction.extend_from_slice(dest.value());instruction.extend_from_slice(&amount);
 if hex(text(v,"instructionHex")?,instruction.len())?!=instruction{return Err("associated private instruction")}
 let mut increase=vec![0];increase.extend_from_slice(d.value());increase.extend_from_slice(&amount);
 let mut actors=vec![(root,Authority::Signer),(sender,Authority::None)];
 if proof{actors.push((Actor::native_balance(owner),Authority::None))}
 let actor_map:BTreeMap<_,_>=actors.iter().copied().collect();
 if tx.hash()!=tx_hash||height==0||block.header.block_id!=height||block.recompute_hash()!=block.header.hash{return Err("associated private block mismatch")}
 let mut hits=block.body.transactions.iter().enumerate().filter(|(_,t)|t.hash()==tx_hash);
 let (index,_)=hits.next().ok_or("associated private transaction absent")?;
 if hits.next().is_some()||block.body.receipts.get(index)!=Some(receipt){return Err("associated private receipt mismatch")}
 let (kind,ctx,actual_root,nonces,fee,witnesses,admissions,delivery)=match tx{
  LeeTransaction::Public(tx) if !proof=>{
    let m=tx.message();("public",&m.public_context,&m.execution.root,&m.nonces,&m.fee,tx.witness_set().entries().len(),&m.admission_evidence,"public_root_applied")
  },
  LeeTransaction::PrivacyPreserving(tx) if proof=>{
    let m=tx.message();let e=&m.execution;let actual=e.public_root.as_ref().ok_or("associated private public root absent")?;
    if e.proven_fee.is_some()||!e.async_messages.is_empty(){return Err("associated private extra proof effects")}
    let delivery=if owned {
      let image=hex(TOKEN_IMAGE,32)?;
      if e.program_image_claims.len()!=1||!e.program_image_claims.iter().any(|c|matches!(c,ProgramImageClaim::Disclosed{account_id,image_id} if *account_id==token&&image_id.iter().flat_map(|w|w.to_le_bytes()).eq(image.iter().copied())))||
          !e.recovery_bindings.is_empty(){return Err("associated private image claims")}
      let mut deliveries=e.boundary.iter().filter_map(|step|match step{BoundaryStep::PublicToPrivate(delivery)=>Some(delivery),_=>None});
      let msg=deliveries.next().ok_or("associated private delivery absent")?;
      if deliveries.next().is_some()||e.boundary.iter().any(|step|matches!(step,BoundaryStep::PrivateToPublic(_)))||
          msg.envelope.from!=sender||msg.envelope.to!=receiver||msg.envelope.message!=increase||!msg.grants.is_empty()||!msg.pda_seeds.is_empty(){return Err("associated private delivery mismatch")}
      "atomic_private_proof"
    }else{
      if !e.program_image_claims.is_empty()||!e.boundary.is_empty()||e.recovery_bindings.len()!=1||e.recovery_bindings[0].address!=dest{return Err("associated first recovery mismatch")}
      "public_root_recovery_bound"
    };
    ("privacy_preserving",&m.public_context,actual,&m.nonces,&m.fee,tx.witness_set().entries().len(),&m.admission_evidence,delivery)
  },
  _=>return Err("associated private transaction shape")
 };
 if ctx.actors!=actor_map||ctx.authorized_accounts!=BTreeSet::from([owner])||ctx.promotions!=(if owned{BTreeSet::from([0])}else{BTreeSet::new()})||!ctx.private_signers.is_empty()||
    actual_root.to!=root||actual_root.message!=instruction||nonces.len()!=1||!nonces.contains_key(&owner)||witnesses!=1||!admissions.is_empty(){return Err("associated private actors mismatch")}
 let gas:u64=decimal(text(v,"gasLimit")?)?;let max:u128=decimal(text(v,"maxFee")?)?;let f=fee.as_ref().ok_or("associated private fee absent")?;
 let total=receipt.fee.fee_base.checked_add(receipt.fee.tip).and_then(|n|n.checked_add(receipt.fee.refund)).ok_or("associated private fee overflow")?;
 if gas==0||max==0||f.payer!=owner||f.gas_limit!=gas||f.max_fee!=max||f.tip!=0||receipt.fee.tip!=0||receipt.fee.gas_exec>gas||total>max{return Err("associated private fee mismatch")}
 let mut output=v.clone();
 output["transactionKind"]=json!(kind);output["rootMention"]=json!(0);output["actors"]=json!(actors.iter().map(|(a,au)|json!({"account":hex_id(a.account_id),"program":hex_id(a.program_account_id),"authorizes":*au==Authority::Signer})).collect::<Vec<_>>());
 output["feePayer"]=json!(hex_id(owner));output["tip"]=json!("0");output["ataImageBound"]=json!(false);output["tokenImageBound"]=json!(owned);
 output["recipientCreditVerified"]=json!(false);output["deliveryEvidence"]=json!(delivery);
 Ok(output)
}
#[cfg(test)]
pub(crate) fn validate_private_fixture(v:&Value,tx:&LeeTransaction,receipt:&TransactionReceipt,block:&Block,tx_hash:HashType,height:u64,ata_pin:&str,token_pin:&str)->Result<Value>{validate_private_pins(v,tx,receipt,block,tx_hash,height,ata_pin,token_pin)}

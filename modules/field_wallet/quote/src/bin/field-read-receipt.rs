// SPDX-License-Identifier: MIT OR Apache-2.0
//! Read-only receipt lookup using the exact official pinned LEZ RPC client.
//! No wallet files, key material, signing or submission. Only a local journal hash.
mod ata_receipt;
use std::{io::{self, Read}, time::Duration};
use common::{HashType, block::{Block, FeeReceipt, TransactionReceipt}, transaction::LeeTransaction};
use lee_core::ProgramImageClaim;
use lee::{AccountId, privacy_preserving_transaction::Message};
use lee_core::{RootCall, account::Actor, execution_state::{Authority, BoundaryStep, PublicExecutionContext}};
use sequencer_service_rpc::{RpcClient, SequencerClientBuilder};
use serde_json::{json, Value};
use sha2::{Digest, Sha256};
const ENDPOINT: &str = "https://testnet.lez.logos.co";
const ZONE: &str = "52a0e23142834d7fd34215a14622015982d3c0b2e5c0252a74addf9bb6671bcb";
const FORMAT: &str = "field-sequencer-receipt/1";
const TOKEN_PROGRAM: &str = "d7938095a321baf0b3acfd5837434c0694e32afeb3a948f1725fe3215997d6c9";
const TOKEN_IMAGE: &str = "f55beffbaebed497c90ad487eab990d9d975987f37e215ec42418aa096536170";
const FOREIGN_PUBLIC: &str = "public_to_foreign_private_token_v1";
const FOREIGN_PRIVATE: &str = "private_to_foreign_private_token_v1";
const FEE_INBOX: &str = "45003d797a2203edd96039bb27ca3247f34a4620d9b2534582c68a84bab6f239";
fn canonical_decimal<T: std::str::FromStr+ToString>(value:&Value)->Result<T,&'static str>{
    let text=value.as_str().ok_or("fee term missing")?;
    let n=text.parse::<T>().map_err(|_|"fee term malformed")?;
    if n.to_string()!=text{return Err("noncanonical fee term")}
    Ok(n)
}
fn canonical_account(value:&Value)->Result<AccountId,&'static str>{
    let id=canonical_hash(value.as_str().ok_or("account missing")?)?.0;
    if id==[0;32]{return Err("zero account")}
    Ok(AccountId::new(id))
}
fn positive_amount_le16(value:&Value)->Result<[u8;16],&'static str>{
    let text=value.as_str().ok_or("amount missing")?;
    if text.len()!=32 || !text.bytes().all(|b|b.is_ascii_digit()||matches!(b,b'a'..=b'f')){
        return Err("amount malformed")
    }
    let mut out=[0;16];
    for (i,b) in out.iter_mut().enumerate(){
        *b=u8::from_str_radix(&text[2*i..2*i+2],16).map_err(|_|"amount malformed")?;
    }
    if out==[0;16]{return Err("amount zero")}
    Ok(out)
}
fn disclosed_canonical_image(claims:&[ProgramImageClaim],program:AccountId)->Result<bool,&'static str>{
    let image=canonical_hash(TOKEN_IMAGE)?.0;
    match claims {
        []=>Ok(false),
        [ProgramImageClaim::Disclosed{account_id,image_id}]
            if *account_id==program&&image_id.iter().flat_map(|w|w.to_le_bytes()).eq(image)=>Ok(true),
        _=>Err("sender program image mismatch"),
    }
}
fn exact_public_root(root:&RootCall,source:AccountId,program:AccountId,recipient:AccountId,amount:[u8;16])->bool{
    let mut bytes=Vec::with_capacity(49);bytes.push(2);bytes.extend_from_slice(recipient.value());bytes.extend_from_slice(&amount);
    root.to==Actor::new(source,program)&&root.message==bytes
}
fn exact_public_context(ctx:&PublicExecutionContext,source:AccountId,program:AccountId,recovery:bool)->bool{
    ctx.authorized_accounts.len()==1&&ctx.authorized_accounts.contains(&source)&&
        ctx.actors.len()==if recovery {2}else{1}&&ctx.actors.get(&Actor::new(source,program))==Some(&Authority::Signer)&&
        (!recovery||ctx.actors.get(&Actor::native_balance(source))==Some(&Authority::None))&&
        ctx.promotions.is_empty()&&ctx.private_signers.is_empty()
}
fn exact_public_sender_fee(fee:Option<lee::FeeDeclaration>,source:AccountId,gas_limit:u64,max_fee:u128,
                           receipt:&FeeReceipt)->bool{
    fee.is_some_and(|f|f.payer==source&&f.tip==0&&f.gas_limit==gas_limit&&f.max_fee==max_fee)&&
        receipt.tip==0&&receipt.gas_exec<=gas_limit&&
        receipt.fee_base.checked_add(receipt.refund).is_some_and(|r|r>0&&r<=max_fee)
}
fn exact_private_sender_fee(msg:&Message,reserve:u128,receipt:&FeeReceipt)->Result<(),&'static str>{
    // The pinned chain-state classifier derives the in-proof reserve from a
    // single native Credit crossing into the reviewed fee inbox. The sender
    // is a blinded refund alias; never compare that alias to the canonical
    // wallet account or disclose it.
    let inbox=Actor::native_balance(AccountId::new(canonical_hash(FEE_INBOX)?.0));
    let [BoundaryStep::PrivateToPublic(delivery),BoundaryStep::EndPublicSubtree]=msg.execution.boundary.as_slice()
        else{return Err("sender fee boundary mismatch")};
    let sender=delivery.envelope.from;
    if delivery.envelope.to!=inbox||sender!=Actor::native_balance(sender.account_id)||
        !delivery.grants.is_empty()||!delivery.pda_seeds.is_empty()||
        !matches!(borsh::from_slice(&delivery.envelope.message),Ok(lee_core::native_token::Message::Credit(amount)) if amount==reserve){
        return Err("sender in-proof reserve mismatch");
    }
    let proved=msg.execution.proven_fee.as_ref().ok_or("sender in-proof fee absent")?;
    if msg.fee.is_some()||proved.tip!=0||proved.refund_to.is_some()||
        proved.fallback.as_ref().is_some_and(|f|f.boundary!=msg.execution.boundary)||
        msg.execution.recovery_bindings.len()!=1||msg.execution.recovery_bindings[0].address!=sender.account_id||
        !msg.nonces.is_empty()||!msg.admission_evidence.is_empty()||
        msg.public_context.actors.len()!=1||msg.public_context.actors.get(&inbox)!=Some(&Authority::None)||
        !msg.public_context.authorized_accounts.is_empty()||!msg.public_context.promotions.is_empty()||
        !msg.public_context.private_signers.is_empty(){
        return Err("sender fee-only context mismatch");
    }
    let held=receipt.fee_base.checked_add(receipt.tip).and_then(|a|a.checked_add(receipt.refund));
    // LEZ keeps a dust surplus as a settlement tip even with declared tip
    // zero. The proved refund-alias binding above makes a larger surplus
    // refundable. Never reject a valid dust settlement or mistake it for
    // an app-authorized tip.
    if held!=Some(reserve)||receipt.gas_exec<fee_core::market::PRIVATE_VERIFY_GAS||
        (receipt.refund>0&&(receipt.tip!=0||receipt.refund<=fee_core::market::MIN_PRIVATE_REFUND))||
        (receipt.refund==0&&receipt.tip>fee_core::market::MIN_PRIVATE_REFUND){
        return Err("sender fee settlement mismatch");
    }
    Ok(())
}
fn checked_foreign_token_sender(tx:&LeeTransaction,request:&Value,receipt:&FeeReceipt)->Result<Value,&'static str>{
    let route=request["route"].as_str().ok_or("sender route missing")?;
    let private=match route{FOREIGN_PUBLIC=>false,FOREIGN_PRIVATE=>true,_=>return Err("sender route mismatch")};
    if request.as_object().is_none_or(|o|o.len()!=if private{9}else{11})||
        request["program"]!=TOKEN_PROGRAM{
        return Err("sender terms malformed")
    }
    let source=canonical_account(&request["source"])?;
    let recipient=canonical_account(&request["recipient"])?;
    let definition=canonical_account(&request["definition"])?;
    let program=AccountId::new(canonical_hash(TOKEN_PROGRAM)?.0);
    if source==recipient||source==definition||recipient==definition||[source,recipient,definition].contains(&program){
        return Err("sender identities collide")
    }
    let amount=positive_amount_le16(&request["amountLe16"])?;
    let bound=request["recoveryBound"].as_bool().ok_or("sender recovery mode missing")?;
    let delivery=request["deliveryMode"].as_str().ok_or("sender delivery missing")?;
    if delivery!=if private{"sealed"}else{"clear"}||private&&bound{return Err("sender delivery mode mismatch")}
    let reviewed_reserve=canonical_decimal::<u128>(&request["reserve"])?;
    if reviewed_reserve==0{return Err("sender reserve missing")}
    let reserve=receipt.fee_base.checked_add(receipt.tip).and_then(|a|a.checked_add(receipt.refund)).ok_or("sender fee overflow")?;
    if reserve==0||tx.charged_bytes().map_err(|_|"sender size unavailable")?!=receipt.gas_stor{
        return Err("sender storage fee mismatch")
    }
    let (transaction_kind,source_root_verified,image_bound,delivery_evidence,fee_model)=if private{
        let LeeTransaction::PrivacyPreserving(tx)=tx else{return Err("sender proof missing")};
        let msg=tx.message();
        if msg.execution.public_root.is_some()||
            !matches!(msg.execution.async_messages.as_slice(),[lee_core::program::Publication::Sealed(_)])||
            !disclosed_canonical_image(&msg.execution.program_image_claims,program)?{
            return Err("sender sealed proof shape mismatch")
        }
        exact_private_sender_fee(msg,reviewed_reserve,receipt)?;
        ("privacy_preserving",false,true,"sealed_publication","private_reserve_not_cap")
    }else{
        let gas=canonical_decimal::<u64>(&request["gasLimit"])?;
        let cap=canonical_decimal::<u128>(&request["maxFee"])?;
        if gas==0||reviewed_reserve>cap{return Err("sender public fee terms mismatch")}
        if bound {
            let LeeTransaction::Public(tx)=tx else{return Err("sender public transaction mismatch")};
            let msg=tx.message();
            if !exact_public_root(&msg.execution.root,source,program,recipient,amount)||
                !exact_public_context(&msg.public_context,source,program,false)||
                msg.nonces.len()!=1||!msg.nonces.contains_key(&source)||!msg.admission_evidence.is_empty()||
                !exact_public_sender_fee(msg.fee,source,gas,cap,receipt){
                return Err("sender public root or fee mismatch")
            }
            ("public",true,false,"public_root_only","public_maximum")
        }else{
            let LeeTransaction::PrivacyPreserving(tx)=tx else{return Err("sender recovery proof missing")};
            let msg=tx.message();
            if !msg.execution.public_root.as_ref().is_some_and(|root|exact_public_root(root,source,program,recipient,amount))||
                !exact_public_context(&msg.public_context,source,program,true)||
                msg.nonces.len()!=1||!msg.nonces.contains_key(&source)||!msg.admission_evidence.is_empty()||
                !exact_public_sender_fee(msg.fee,source,gas,cap,receipt)||gas<fee_core::market::PRIVATE_VERIFY_GAS||
                msg.execution.proven_fee.is_some()||!msg.execution.boundary.is_empty()||
                !msg.execution.async_messages.is_empty()||
                msg.execution.recovery_bindings.len()!=1||msg.execution.recovery_bindings[0].address!=recipient{
                return Err("sender public recovery context mismatch");
            }
            let image=disclosed_canonical_image(&msg.execution.program_image_claims,program)?;
            // The clear publication is generated by live public execution,
            // not necessarily serialized in the proof's private async list.
            ("privacy_preserving",true,image,"public_root_recovery","public_maximum")
        }
    };
    // Never echo private recipient identity, payment amount, keys, aliases or
    // publication ciphertext, nor imply the recipient claimed a credit.
    let mut evidence=json!({"route":route,"deliveryMode":delivery,"transactionKind":transaction_kind,
        "sourceRootVerified":source_root_verified,"imageBound":image_bound,"deliveryEvidence":delivery_evidence,
        "recipientCreditVerified":false,"feeModel":fee_model,"reserve":reserve.to_string()});
    if !private{evidence["gasLimit"]=request["gasLimit"].clone();evidence["maxFee"]=request["maxFee"].clone();}
    Ok(evidence)
}
fn sender_block_matches(block:&Block,expected_block:u64,expected_hash:HashType,
                        tx:&LeeTransaction,receipt:&TransactionReceipt)->bool{
    if block.header.block_id!=expected_block||block.recompute_hash()!=block.header.hash{return false}
    let mut matches=block.body.transactions.iter().enumerate().filter(|(_,t)|t.hash()==expected_hash);
    let Some((index,found))=matches.next()else{return false};
    matches.next().is_none()&&found==tx&&block.body.receipts.get(index)==Some(receipt)
}

fn matches_exact_receipt_nullifier<'a>(
    expected: &str, nullifiers: impl Iterator<Item=&'a lee_core::Nullifier>
) -> Result<bool,&'static str> {
    let digest=canonical_hash(expected)?.0;
    // Private receipts publish the message-spend nullifier in the proven
    // transaction. Hash its canonical raw32 without exposing pre-submission
    // nullifier material; require one exact match even with padded actions.
    Ok(nullifiers.filter(|n| {
        Sha256::digest(n.to_byte_array()).as_slice()==digest
    }).count()==1)
}
fn checked_token_receipt(tx:&LeeTransaction,request:&Value)->Result<Value,&'static str>{
    let LeeTransaction::PrivacyPreserving(tx)=tx else {return Err("not a proven receipt")};
    checked_token_message(tx.message(),request)
}
fn checked_token_message(msg:&Message,request:&Value)->Result<Value,&'static str>{
    if request.as_object().is_none_or(|o|o.len()!=4) {return Err("invalid receipt terms");}
    let receipt_hash=request["receiptNullifierSha256"].as_str().ok_or("receipt identity missing")?;
    let payer_hex=request["payer"].as_str().ok_or("payer missing")?;
    let payer=AccountId::new(canonical_hash(payer_hex)?.0);
    let program=AccountId::new(canonical_hash(TOKEN_PROGRAM)?.0);
    let image=canonical_hash(TOKEN_IMAGE)?.0;
    let fee=msg.fee.ok_or("public fee declaration absent")?;
    if fee.payer!=payer || fee.tip!=0 ||
        request["gasLimit"]!=fee.gas_limit.to_string() || request["maxFee"]!=fee.max_fee.to_string() ||
        msg.nonces.len()!=1 || !msg.nonces.contains_key(&payer) ||
        msg.public_context.authorized_accounts.len()!=1 || !msg.public_context.authorized_accounts.contains(&payer) ||
        msg.public_context.actors.len()!=1 || msg.public_context.actors.get(&Actor::native_balance(payer))!=Some(&Authority::Signer) ||
        !msg.public_context.promotions.is_empty() || !msg.public_context.private_signers.is_empty() ||
        !msg.admission_evidence.is_empty() ||
        msg.execution.public_root.is_some() || msg.execution.proven_fee.is_some() ||
        !msg.execution.boundary.is_empty() ||
        !msg.execution.async_messages.is_empty() || !msg.execution.recovery_bindings.is_empty() ||
        msg.execution.program_image_claims.len()!=1 {
        return Err("receipt actor or fee context mismatch");
    }
    match &msg.execution.program_image_claims[0] {
        ProgramImageClaim::Disclosed {account_id,image_id}
            if *account_id == program && image_id.iter().flat_map(|w|w.to_le_bytes()).eq(image) => (),
        _=>return Err("receipt image mismatch"),
    }
    if !matches_exact_receipt_nullifier(receipt_hash,msg.execution.private_actions.iter().map(|a|&a.nullifier))? {
        return Err("receipt nullifier mismatch");
    }
    Ok(json!({"program":TOKEN_PROGRAM,"image":TOKEN_IMAGE,"payer":payer_hex,
        "gasLimit":fee.gas_limit.to_string(),"maxFee":fee.max_fee.to_string(),"tip":"0",
        "receiptNullifierSha256":receipt_hash}))
}
fn canonical_hash(s: &str) -> Result<HashType, &'static str> {
    let hash: HashType = s.parse().map_err(|_| "invalid hash")?;
    if hash.to_string() != s { return Err("noncanonical hash"); }
    Ok(hash)
}
const BINDING_FORMAT: &str = "field-sequencer-binding/1";
async fn lookup_binding(v: &Value) -> Result<Value, &'static str> {
    if v["endpoint"] != ENDPOINT || v["zone"] != ZONE { return Err("unapproved endpoint or zone"); }
    let address = v["account"].as_str().ok_or("account missing")?;
    let id: AccountId = address.parse().map_err(|_| "invalid account")?;
    if id.to_string()!=address { return Err("noncanonical account"); }
    let client=SequencerClientBuilder::default().request_timeout(Duration::from_secs(8))
        .max_response_size(4*1024*1024).build(ENDPOINT).map_err(|_| "client unavailable")?;
    let zone=canonical_hash(ZONE)?.0;
    if client.get_zone_id().await.map_err(|_| "zone query failed")?.0 != zone { return Err("zone mismatch"); }
    let before=client.get_fee_state().await.map_err(|_| "fee state unavailable")?;
    let bound=client.get_recovery_binding(id).await.map_err(|_| "binding query failed")?.is_some();
    let after=client.get_fee_state().await.map_err(|_| "fee state unavailable")?;
    if before.height!=after.height || client.get_zone_id().await.map_err(|_| "zone recheck failed")?.0!=zone { return Err("chain changed"); }
    Ok(json!({"ok":true,"format":BINDING_FORMAT,"zone":ZONE,"endpoint":ENDPOINT,
        "account":address,"bound":bound,"height":before.height.to_string()}))
}
async fn lookup(v: Value) -> Result<Value, &'static str> {
    if v["format"]==BINDING_FORMAT { return lookup_binding(&v).await; }
    if v["format"] != FORMAT || v["endpoint"] != ENDPOINT || v["zone"] != ZONE {
        return Err("unapproved endpoint or zone");
    }
    if ["tokenReceipt","foreignTokenSender","associatedToken","associatedPrivateToken"].iter().filter(|k|v.get(**k).is_some()).count()>1{return Err("ambiguous receipt type");}
    let hash = canonical_hash(v["hash"].as_str().ok_or("hash missing")?)?;
    let client = SequencerClientBuilder::default()
        .request_timeout(Duration::from_secs(8))
        .max_response_size(4 * 1024 * 1024)
        .build(ENDPOINT).map_err(|_| "client unavailable")?;
    let zone = canonical_hash(ZONE)?.0;
    if client.get_zone_id().await.map_err(|_| "zone query failed")?.0 != zone {
        return Err("zone mismatch");
    }
    let receipt = client.get_transaction_receipt(hash).await.map_err(|_| "receipt query failed")?;
    let Some(receipt) = receipt else {
        return Ok(json!({"ok":true,"format":FORMAT,"status":"missing","hash":hash.to_string(),"zone":ZONE,"endpoint":ENDPOINT}));
    };
    // Recompute the returned transaction hash instead of trusting an echoed ID.
    let Some((tx, block)) = client.get_transaction(hash).await.map_err(|_| "transaction query failed")? else {
        return Err("receipt without transaction");
    };
    if tx.hash() != hash || block == 0 { return Err("transaction mismatch"); }
    if client.get_zone_id().await.map_err(|_| "zone recheck failed")?.0 != zone { return Err("zone changed"); }
    let f = receipt.fee;
    let charged = f.fee_base.checked_add(f.tip).ok_or("fee overflow")?;
    let mut result=json!({"ok":true,"format":FORMAT,"status":"found","hash":hash.to_string(),"zone":ZONE,"endpoint":ENDPOINT,
      "block":block.to_string(),"success":receipt.success,"charged":charged.to_string(),"fee_base":f.fee_base.to_string(),"tip":f.tip.to_string(),"refund":f.refund.to_string(),"gas_exec":f.gas_exec.to_string(),"gas_stor":f.gas_stor.to_string()});
    if let Some(request)=v.get("tokenReceipt"){
        if v.get("foreignTokenSender").is_some(){return Err("ambiguous receipt type")}
        result["tokenReceipt"]=checked_token_receipt(&tx,request)?;
    }
    if let Some(request)=v.get("foreignTokenSender"){
        let block_data=client.get_block(block).await.map_err(|_|"sender block query failed")?.ok_or("sender block missing")?;
        if !sender_block_matches(&block_data,block,hash,&tx,&receipt){
            return Err("sender block receipt mismatch")
        }
        // A second transaction/receipt read detects ordinary reorg/race
        // changes. This records observed sequencer settlement, not finality.
        let reread=client.get_transaction(hash).await.map_err(|_|"sender transaction recheck failed")?;
        let receipt_again=client.get_transaction_receipt(hash).await.map_err(|_|"sender receipt recheck failed")?;
        if reread.as_ref()!=Some(&(tx.clone(),block))||receipt_again.as_ref()!=Some(&receipt)||
            client.get_zone_id().await.map_err(|_|"sender zone recheck failed")?.0!=zone{
            return Err("sender chain changed")
        }
        result["foreignTokenSender"]=checked_foreign_token_sender(&tx,request,&f)?;
    }
    if let Some((key,request))=["associatedToken","associatedPrivateToken"].iter().find_map(|k|v.get(*k).map(|r|(*k,r))){
        let block_data=client.get_block(block).await.map_err(|_|"associated block query failed")?.ok_or("associated block missing")?;
        if !sender_block_matches(&block_data,block,hash,&tx,&receipt){return Err("associated block receipt mismatch")}
        let reread=client.get_transaction(hash).await.map_err(|_|"associated transaction recheck failed")?;
        let receipt_again=client.get_transaction_receipt(hash).await.map_err(|_|"associated receipt recheck failed")?;
        if reread.as_ref()!=Some(&(tx.clone(),block))||receipt_again.as_ref()!=Some(&receipt)||
            client.get_zone_id().await.map_err(|_|"associated zone recheck failed")?.0!=zone{return Err("associated chain changed")}
        result[key]=if key=="associatedToken"{ata_receipt::validate(request,&tx,&receipt,&block_data,hash,block)?}
            else{ata_receipt::validate_private(request,&tx,&receipt,&block_data,hash,block)?};
    }
    Ok(result)
}
fn main() {
    let result = (|| { let mut input = Vec::new(); io::stdin().take(8193).read_to_end(&mut input).map_err(|_| "input failed")?;
        if input.len() > 8192 {return Err("input too large");}
        let v: Value = serde_json::from_slice(&input).map_err(|_| "invalid JSON")?;
        let rt = tokio::runtime::Builder::new_current_thread().enable_all().build().map_err(|_| "runtime unavailable")?;
        rt.block_on(lookup(v))
    })();
    match result { Ok(v)=>println!("{v}"), Err(e)=>{println!("{}",json!({"ok":false,"error":e}));std::process::exit(1)} }
}


#[cfg(test)]
mod tests {
    use super::*;
    use lee_core::Nullifier;
    fn nullifier(byte:u8)->Nullifier { borsh::from_slice(&[byte;32]).unwrap() }
    fn hash(byte:u8)->String {
        Sha256::digest([byte;32]).iter().map(|b|format!("{b:02x}")).collect()
    }
    fn message(byte:u8)->(Message,Value) {
        use lee::FeeDeclaration;
        use lee_core::{PrivateAction, account::Nonce, execution_state::PublicExecutionContext};
        let payer_hex="dd".repeat(32);
        let payer=AccountId::new([0xdd;32]);
        let program=AccountId::new(canonical_hash(TOKEN_PROGRAM).unwrap().0);
        let image_raw=canonical_hash(TOKEN_IMAGE).unwrap().0;
        let image=std::array::from_fn(|i|u32::from_le_bytes(image_raw[i*4..i*4+4].try_into().unwrap()));
        let mut msg=Message::default();
        msg.nonces.insert(payer,Nonce(1));
        msg.fee=Some(FeeDeclaration::new(payer,409764,0,5000));
        msg.public_context=PublicExecutionContext::new([(Actor::native_balance(payer),Authority::Signer)],[payer]);
        msg.execution.program_image_claims.push(ProgramImageClaim::Disclosed{account_id:program,image_id:image});
        msg.execution.private_actions.push(PrivateAction{nullifier:nullifier(byte),..Default::default()});
        let terms=json!({"payer":payer_hex,"maxFee":"5000","gasLimit":"409764","receiptNullifierSha256":hash(byte)});
        (msg,terms)
    }
    #[test]
    fn exact_token_message_rejects_wrong_receipt_or_unapproved_authority() {
        // Pure typed-message fixtures, not consensus proofs or live execution.
        let (a,terms)=message(1);let (b,terms_b)=message(2);
        assert_eq!(checked_token_message(&a,&terms).unwrap()["receiptNullifierSha256"],hash(1));
        assert_eq!(checked_token_message(&b,&terms_b).unwrap()["receiptNullifierSha256"],hash(2));
        assert!(checked_token_message(&a,&terms_b).is_err());
        let mut wrong=a.clone();wrong.public_context.actors.insert(Actor::native_balance(AccountId::new([0xdd;32])),Authority::None);
        assert!(checked_token_message(&wrong,&terms).is_err());
        let mut wrong=a.clone();wrong.fee.as_mut().unwrap().max_fee=5001;
        assert!(checked_token_message(&wrong,&terms).is_err());
        let mut wrong=a.clone();wrong.public_context.actors.insert(Actor::native_balance(AccountId::new([0xee;32])),Authority::Signer);
        assert!(checked_token_message(&wrong,&terms).is_err());
        let mut wrong=a.clone();wrong.public_context.promotions.insert(42);
        assert!(checked_token_message(&wrong,&terms).is_err());
        let mut wrong=a.clone();wrong.execution.program_image_claims.clear();
        assert!(checked_token_message(&wrong,&terms).is_err());
        let mut wrong=a.clone();wrong.execution.private_actions.push(wrong.execution.private_actions[0].clone());
        assert!(checked_token_message(&wrong,&terms).is_err());
    }
    fn synthetic_note()->lee_core::EncryptedNote {
        lee_core::EncryptedNote{ciphertext:lee_core::encryption::Ciphertext::from_inner(vec![]),
            epk:lee_core::EphemeralPublicKey(vec![])}
    }
    fn sender_terms(private:bool,bound:bool)->Value {
        let mut v=json!({"route":if private{FOREIGN_PRIVATE}else{FOREIGN_PUBLIC},"source":"11".repeat(32),
            "program":TOKEN_PROGRAM,"definition":"22".repeat(32),"recipient":"33".repeat(32),
            "amountLe16":format!("05{}","00".repeat(15)),"recoveryBound":bound,"deliveryMode":if private{"sealed"}else{"clear"},
            "reserve":"3000000"});
        if !private{v["gasLimit"]=json!("500000");v["maxFee"]=json!("4000000");}
        v
    }
    fn synthetic_public(bound:bool)->LeeTransaction {
        use lee::{PublicTransaction,PrivacyPreservingTransaction,FeeDeclaration,
            public_transaction::{Message as PublicMessage,WitnessSet as PublicWitnessSet},
            privacy_preserving_transaction::{WitnessSet as PrivateWitnessSet,circuit::Proof}};
        use lee_core::{RecoveryBinding,account::Nonce};
        use std::collections::BTreeMap;
        let source=AccountId::new([0x11;32]);let recipient=AccountId::new([0x33;32]);
        let program=AccountId::new(canonical_hash(TOKEN_PROGRAM).unwrap().0);
        let token_actor=Actor::new(source,program);
        let mut bytes=vec![2];bytes.extend_from_slice(recipient.value());bytes.extend_from_slice(&5u128.to_le_bytes());
        let fee=FeeDeclaration::new(source,500000,0,4000000);
        let nonces=BTreeMap::from([(source,Nonce(1))]);
        if bound {
            return LeeTransaction::Public(PublicTransaction::new(
                PublicMessage::new(token_actor,bytes,[(token_actor,Authority::Signer)],nonces,Some(fee),vec![]),
                PublicWitnessSet::from_raw_parts(vec![])));
        }
        let mut msg=Message::default();
        msg.nonces=nonces;msg.fee=Some(fee);
        msg.public_context=PublicExecutionContext::new([(token_actor,Authority::Signer),(Actor::native_balance(source),Authority::None)],[source]);
        msg.execution.public_root=Some(RootCall{to:token_actor,message:bytes});
        msg.execution.recovery_bindings.push(RecoveryBinding{address:recipient,note:synthetic_note()});
        LeeTransaction::PrivacyPreserving(PrivacyPreservingTransaction::new(msg,PrivateWitnessSet::from_raw_parts(vec![],Proof::from_inner(vec![]))))
    }
    fn synthetic_private()->LeeTransaction {
        use lee::{PrivacyPreservingTransaction,privacy_preserving_transaction::{WitnessSet,circuit::Proof}};
        use lee_core::{RecoveryBinding,ProvenFee,SealedMessage,execution_state::Delivery,program::{Publication,MessageEnvelope}};
        let payer_alias=AccountId::new([0x77;32]);
        let inbox=Actor::native_balance(AccountId::new(canonical_hash(FEE_INBOX).unwrap().0));
        let image_raw=canonical_hash(TOKEN_IMAGE).unwrap().0;
        let image=std::array::from_fn(|i|u32::from_le_bytes(image_raw[i*4..i*4+4].try_into().unwrap()));
        let mut msg=Message::default();
        msg.public_context=PublicExecutionContext::new([(inbox,Authority::None)],[]);
        msg.execution.boundary=vec![BoundaryStep::PrivateToPublic(Delivery{
            envelope:MessageEnvelope{from:Actor::native_balance(payer_alias),to:inbox,
                message:borsh::to_vec(&lee_core::native_token::Message::Credit(3000000)).unwrap()},
            grants:Default::default(),pda_seeds:Default::default()}),BoundaryStep::EndPublicSubtree];
        msg.execution.recovery_bindings.push(RecoveryBinding{address:payer_alias,note:synthetic_note()});
        msg.execution.proven_fee=Some(ProvenFee{refund_to:None,tip:0,fallback:None});
        msg.execution.async_messages.push(Publication::Sealed(SealedMessage{commitment:lee_core::DUMMY_COMMITMENT,note:synthetic_note()}));
        msg.execution.program_image_claims.push(ProgramImageClaim::Disclosed{
            account_id:AccountId::new(canonical_hash(TOKEN_PROGRAM).unwrap().0),image_id:image});
        LeeTransaction::PrivacyPreserving(PrivacyPreservingTransaction::new(msg,WitnessSet::from_raw_parts(vec![],Proof::from_inner(vec![]))))
    }
    fn sender_receipt(tx:&LeeTransaction,private:bool)->FeeReceipt{
        FeeReceipt{gas_exec:if private{409764}else{450000},gas_stor:tx.charged_bytes().unwrap(),
            fee_base:if private{1000000}else{2000000},tip:0,refund:if private{2000000}else{1000000}}
    }
    #[test]
    fn public_sender_receipts_bind_exact_public_root_and_recovery_branch() {
        for bound in [true,false] {
            let tx=synthetic_public(bound);let receipt=sender_receipt(&tx,false);let terms=sender_terms(false,bound);
            let evidence=checked_foreign_token_sender(&tx,&terms,&receipt).unwrap();
            assert_eq!(evidence["deliveryEvidence"],if bound{"public_root_only"}else{"public_root_recovery"});
            assert_eq!(evidence["sourceRootVerified"],true);
            assert_eq!(evidence["imageBound"],false);
            assert_eq!(evidence["recipientCreditVerified"],false);
            assert_eq!(evidence["reserve"],"3000000");
            for (key,value) in [("source",json!("88".repeat(32))),("recipient",json!("99".repeat(32))),
                ("amountLe16",json!("04".to_owned()+&"00".repeat(15))),("recoveryBound",json!(!bound)),
                ("gasLimit",json!("500001")),("maxFee",json!("4000001")),("program",json!("88".repeat(32)))] {
                let mut wrong=terms.clone();wrong[key]=value;
                assert!(checked_foreign_token_sender(&tx,&wrong,&receipt).is_err(),"{key}");
            }
            let mut bad_fee=receipt;bad_fee.refund=4000000;
            assert!(checked_foreign_token_sender(&tx,&terms,&bad_fee).is_err());
            let mut bad_fee=receipt;bad_fee.gas_stor+=1;
            assert!(checked_foreign_token_sender(&tx,&terms,&bad_fee).is_err());
            let mut bad_tx=tx.clone();
            match &mut bad_tx {
                LeeTransaction::Public(p)=>p.message.public_context.actors.insert(Actor::native_balance(AccountId::new([0x11;32])),Authority::Signer),
                LeeTransaction::PrivacyPreserving(p)=>p.message.public_context.actors.insert(Actor::native_balance(AccountId::new([0x11;32])),Authority::Signer)
            };
            assert!(checked_foreign_token_sender(&bad_tx,&terms,&sender_receipt(&bad_tx,false)).is_err());
        }
    }
    #[test]
    fn private_sender_receipt_checks_sealed_image_and_actual_private_reserve_only(){
        let tx=synthetic_private();let mut receipt=sender_receipt(&tx,true);let terms=sender_terms(true,false);
        let evidence=checked_foreign_token_sender(&tx,&terms,&receipt).unwrap();
        assert_eq!(evidence["imageBound"],true);
        assert_eq!(evidence["sourceRootVerified"],false);
        assert_eq!(evidence["recipientCreditVerified"],false);
        assert_eq!(evidence["deliveryEvidence"],"sealed_publication");
        assert_eq!(evidence["feeModel"],"private_reserve_not_cap");
        assert!(evidence.get("recipient").is_none()&&evidence.get("amountLe16").is_none()&&evidence.get("source").is_none());
        // Private amount and recipient aren't observable. A changed local
        // owner-only input is not proof of their correctness, and is never
        // represented by the output evidence.
        let mut other=terms.clone();other["recipient"]=json!("44".repeat(32));
        other["amountLe16"]=json!("06".to_owned()+&"00".repeat(15));
        assert_eq!(checked_foreign_token_sender(&tx,&other,&receipt).unwrap(),evidence);
        let mut wrong=terms.clone();wrong["reserve"]=json!("3000001");
        assert!(checked_foreign_token_sender(&tx,&wrong,&receipt).is_err());
        let mut wrong=tx.clone();
        let LeeTransaction::PrivacyPreserving(ref mut p)=wrong else{unreachable!()};
        p.message.execution.program_image_claims.clear();
        assert!(checked_foreign_token_sender(&wrong,&terms,&sender_receipt(&wrong,true)).is_err());
        let mut wrong=tx.clone();
        let LeeTransaction::PrivacyPreserving(ref mut p)=wrong else{unreachable!()};
        p.message.execution.async_messages.push(p.message.execution.async_messages[0].clone());
        assert!(checked_foreign_token_sender(&wrong,&terms,&sender_receipt(&wrong,true)).is_err());
        receipt.refund=0;receipt.tip=1000000;receipt.fee_base=2000000;
        assert!(checked_foreign_token_sender(&tx,&terms,&receipt).is_ok()); // dust surplus
        receipt.tip+=1;receipt.fee_base-=1;
        assert!(checked_foreign_token_sender(&tx,&terms,&receipt).is_err());
    }
    #[test]
    fn sender_block_evidence_requires_exact_receipt_and_transaction(){
        use common::block::{BlockHeader,BlockBody,BedrockStatus,BlockHash};
        let tx=synthetic_private();let hash=tx.hash();
        let receipt=TransactionReceipt{success:true,fee:sender_receipt(&tx,true)};
        let mut block=Block{header:BlockHeader{block_id:42,prev_block_hash:BlockHash::default(),hash:BlockHash::default(),timestamp:1},
            body:BlockBody{transactions:vec![tx.clone()],receipts:vec![receipt]},bedrock_status:BedrockStatus::Pending};
        block.header.hash=block.recompute_hash();
        assert!(sender_block_matches(&block,42,hash,&tx,&receipt));
        let mut reverted=receipt;reverted.success=false;
        assert!(!sender_block_matches(&block,42,hash,&tx,&reverted));
        block.body.receipts[0]=reverted;block.header.hash=block.recompute_hash();
        assert!(sender_block_matches(&block,42,hash,&tx,&reverted));
        assert!(!sender_block_matches(&block,43,hash,&tx,&reverted));
        block.header.hash=BlockHash::default();
        assert!(!sender_block_matches(&block,42,hash,&tx,&reverted));
    }
    #[test]
    fn exact_receipt_requires_one_matching_message_nullifier() {
        let a=nullifier(1);let b=nullifier(2);
        assert!(matches_exact_receipt_nullifier(&hash(1),[&a,&b].into_iter()).unwrap());
        assert!(!matches_exact_receipt_nullifier(&hash(2),[&a].into_iter()).unwrap());
        assert!(!matches_exact_receipt_nullifier(&hash(1),[&a,&a].into_iter()).unwrap());
        assert!(matches_exact_receipt_nullifier("bad",[&a].into_iter()).is_err());
    }
}

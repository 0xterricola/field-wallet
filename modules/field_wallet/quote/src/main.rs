// SPDX-License-Identifier: MIT OR Apache-2.0
//! Pure, bounded, unsigned, single-signer generic quote over the pinned official LEZ library.
//! Receives public data through stdin. No wallet, key, signer, network or filesystem input.
use std::{collections::{BTreeMap,BTreeSet,HashMap},io::{self,Read}};
use lee::{AccountId,Actor,ActorState,Authority,FeeDeclaration,PublicTransaction,Simulation,simulate_public_transaction,public_transaction::{Message,WitnessSet,WitnessEntry},privacy_preserving_transaction::circuit::{ProgramCatalog,ProgramKind,Dependency},program::Program,signature::SchnorrAuthData};
use lee_core::{account::Nonce,signing_key::{KeyType,SigningKeyState}};
use common::transaction::LeeTransaction;
use serde_json::{Value,json};

const INPUT_LIMIT:u64=8*1024*1024;
const PROGRAM_BYTES:usize=2*1024*1024;
const STATE_BYTES:usize=128*1024;
const INSTRUCTION_BYTES:usize=2048;
const MAX_ACTION_CYCLES:u64=2_000_000;
fn hex(value:&Value, max:usize)->Result<Vec<u8>,String>{
    let v=value.as_str().ok_or("hex string required")?;
    if v.len()%2!=0||v.len()/2>max{return Err("hex size invalid".into())}
    let mut out=Vec::with_capacity(v.len()/2);
    let nibble=|c:u8|match c{b'0'..=b'9'=>Ok(c-b'0'),b'a'..=b'f'=>Ok(c-b'a'+10),_=>Err("noncanonical hex")};
    for pair in v.as_bytes().chunks_exact(2){out.push((nibble(pair[0])?<<4)|nibble(pair[1])?);}
    Ok(out)
}
fn id(value:&Value)->Result<AccountId,String>{let a:[u8;32]=hex(value,32)?.try_into().map_err(|_|"account id length")?;if a==[0;32]{return Err("reserved zero account/program".into())}Ok(AccountId::new(a))}
fn decimal<T:std::str::FromStr>(v:&Value)->Result<T,String>{
    let s=v.as_str().ok_or("decimal string required")?;
    if s.is_empty()||(s.len()>1&&s.starts_with('0'))||!s.bytes().all(|c|c.is_ascii_digit()){return Err("noncanonical decimal".into())}
    s.parse().map_err(|_|"decimal out of range".into())
}
fn signed_size(m:&Message)->Result<u64,String>{
    let tx=LeeTransaction::Public(PublicTransaction::new(m.clone(),WitnessSet::from_raw_parts(vec![])));
    let key=SigningKeyState{key_type:KeyType::Schnorr,key_commitment:[0;32]};
    let witness=borsh::object_length(&WitnessEntry{auth_data:vec![0;std::mem::size_of::<SchnorrAuthData>()],next:key}).map_err(|e|e.to_string())?;
    let init=borsh::object_length(&key).map_err(|e|e.to_string())?;
    if m.nonces.len()!=1{return Err("only single signer supported".into())}
    let extra=witness+if m.nonces.values().next()==Some(&Nonce(0)){init}else{0};
    tx.charged_bytes().map_err(|e|e.to_string())?.checked_add(extra as u64).ok_or_else(||"wire-size overflow".into())
}
// Separate bounded public-only catalog reconstruction. Never accepts a
// wallet, actor state, caller-selected program image or full binary.
fn owned_private_catalog(v:&Value)->Result<Value,String>{
    const IMAGE:&str="f55beffbaebed497c90ad487eab990d9d975987f37e215ec42418aa096536170";
    const ELF_BYTES:usize=225476;
    if v.as_object().map(|o|o.len())!=Some(3)||v["image"].as_str()!=Some(IMAGE){
        return Err("private token catalog not pinned".into())
    }
    let user=hex(&v["user_elf"],ELF_BYTES)?;
    if user.len()!=ELF_BYTES{return Err("private token ELF length".into())}
    let bin=risc0_binfmt::ProgramBinary::new(&user,risc0_zkos_v1compat::V1COMPAT_ELF).encode();
    if bin.is_empty()||bin.len()>512*1024{return Err("private catalog size".into())}
    let program=Program::new(bin.clone().into()).map_err(|_|"private catalog decode")?;
    let want=hex(&v["image"],32)?;
    let image:Vec<u8>=program.id().iter().flat_map(|x|x.to_le_bytes()).collect();
    if image!=want{return Err("private catalog image mismatch".into())}
    let binary=bin.iter().map(|b|format!("{b:02x}")).collect::<String>();
    Ok(json!({"ok":true,"format":"field-token-private-catalog/1","image":IMAGE,"binary":binary}))
}
// ATA-specific deployment packer; distinct from token-only and generic quote formats.
// Artifact equality is verified independently by C++ against the live deployed segments.
fn ata_catalog(v:&Value)->Result<Value,String>{
    use sha2::{Digest,Sha256};
    const IMAGE:&str="0506eb887d8a4c2bc137ab322e98b7f5c03f24a0582ea4de62b88fc099004465";
    const ELF_HASH:&str="f31e06c9318a556c91ab21e72bc8f38c8047001d60d2c2843af75d68f12247d9";
    const ELF_BYTES:usize=194760;
    if v.as_object().map(|o|o.len())!=Some(3)||v["image"].as_str()!=Some(IMAGE){return Err("ATA catalog not pinned".into())}
    let user=hex(&v["user_elf"],ELF_BYTES)?;
    if user.len()!=ELF_BYTES||Sha256::digest(&user).iter().map(|b|format!("{b:02x}")).collect::<String>()!=ELF_HASH{return Err("ATA ELF mismatch".into())}
    let bin=risc0_binfmt::ProgramBinary::new(&user,risc0_zkos_v1compat::V1COMPAT_ELF).encode();
    if bin.is_empty()||bin.len()>512*1024{return Err("ATA catalog size".into())}
    let program=Program::new(bin.clone().into()).map_err(|_|"ATA catalog decode")?;
    let image:Vec<u8>=program.id().iter().flat_map(|x|x.to_le_bytes()).collect();
    if image!=hex(&v["image"],32)?{return Err("ATA catalog image mismatch".into())}
    Ok(json!({"ok":true,"format":"field-ata-catalog/1","image":IMAGE,"binary":bin.iter().map(|b|format!("{b:02x}")).collect::<String>()}))
}
fn quote(v:Value)->Result<Value,String>{
    if v["format"].as_str()==Some("field-ata-catalog/1"){return ata_catalog(&v)}
    if v["format"].as_str()==Some("field-token-private-catalog/1"){return owned_private_catalog(&v)}
    // Keep these wire formats disjoint. Root-only approvals must never
    // authorize a second actor, even an unsigned one.
    let format = match v["format"].as_str() {
        Some("field-official-root-quote/1") if v.get("counterparty").is_none() =>
            "field-official-root-quote/1",
        Some("field-official-pair-quote/1") => "field-official-pair-quote/1",
        _ => return Err("unsupported quote format".into()),
    };
    let sender=id(&v["signer"])?;let program_id=id(&v["program"])?;
    if sender==program_id{return Err("unsupported actor shape".into())}
    let root=Actor::new(sender,program_id);
    let state=ActorState::from(hex(&v["actor_state"],STATE_BYTES)?);
    let mut actors = vec![(root, Authority::Signer)];
    let mut states = HashMap::from([(root, state)]);
    let mut admitted = BTreeSet::from([sender]);
    if format == "field-official-pair-quote/1" {
        let other = &v["counterparty"];
        if other.as_object().map(|o| o.len()) != Some(2) {
            return Err("expected counterparty account and actor_state".into());
        }
        let account = id(&other["account"])?;
        if account == sender || account == program_id {
            return Err("invalid counterparty".into());
        }
        let actor = Actor::new(account, program_id);
        let data = hex(&other["actor_state"], STATE_BYTES)?;
        if data.is_empty() {
            return Err("missing counterparty state".into());
        }
        actors.push((actor, Authority::None));
        states.insert(actor, ActorState::from(data));
        admitted.insert(account);
    }
    let instruction=hex(&v["instruction"],INSTRUCTION_BYTES)?;
    if instruction.is_empty(){return Err("empty instruction".into())}
    // Production quote callers pass only the user ELF read from the immutable
    // loader segments. Reattach the exact protocol kernel from the pin.
    // Full binary input is retained for the disposable harness vectors.
    let bin=match (v.get("user_elf"),v.get("program_binary")) {
        (Some(user),None)=>risc0_binfmt::ProgramBinary::new(
            &hex(user,PROGRAM_BYTES)?,risc0_zkos_v1compat::V1COMPAT_ELF).encode(),
        (None,Some(full))=>hex(full,PROGRAM_BYTES)?,
        _=>return Err("exactly one program bytecode representation required".into()),
    };
    let program=Program::new(bin.into()).map_err(|e|format!("{e:?}"))?;
    let declared=hex(&v["image"],32)?;
    let image:Vec<u8>=program.id().iter().flat_map(|x|x.to_le_bytes()).collect();
    if declared!=image{return Err("program image mismatch".into())}
    let nonce=Nonce(decimal::<u128>(&v["nonce"])?);
    let balance=decimal::<u128>(&v["balance"])?;
    let height=decimal::<u64>(&v["height"])?;
    let exec=decimal::<u64>(&v["base_fee_exec"])?;
    let stor=decimal::<u64>(&v["base_fee_stor"])?;
    let next_exec=decimal::<u64>(&v["next_base_fee_exec_ceiling"])?;
    let next_stor=decimal::<u64>(&v["next_base_fee_stor_ceiling"])?;
    let max_gas=decimal::<u64>(&v["max_gas_exec"])?;
    if height==0||balance==0||exec==0||stor==0||next_exec<exec||next_stor<stor||
       next_exec>fee_core::market::BASE_FEE_EXEC_MAX||next_stor>fee_core::market::BASE_FEE_STOR_MAX||
       max_gas==0||max_gas>fee_core::market::MAX_GAS_EXEC{return Err("invalid fee state".into())}
    let budget=max_gas.min(MAX_ACTION_CYCLES);
    let m=Message::new(root,instruction,actors,BTreeMap::from([(sender,nonce)]),
        Some(FeeDeclaration::new(sender,budget,0,0)),vec![]);
    let wire=signed_size(&m)?;
    let tx=PublicTransaction::new(m,WitnessSet::from_raw_parts(vec![]));
    let sim=Simulation{public_actor_states:states,admitted_accounts:Some(admitted)};
    let mut catalog=ProgramCatalog::default();catalog.programs.insert(program_id,Dependency{program,kind:ProgramKind::Disclosed});
    let (cycles,first)=simulate_public_transaction(&tx,&sim,&catalog,budget);
    first.map_err(|e|format!("{e:?}"))?;
    let gas=cycles.checked_mul(150).ok_or("gas overflow")?.div_ceil(100);
    if gas>budget{return Err("gas margin exceeds supported budget".into())}
    let (_,second)=simulate_public_transaction(&tx,&sim,&catalog,gas);
    second.map_err(|e|format!("{e:?}"))?;
    let estimate=fee_core::assess::fee_for(cycles,wire,0,exec,stor);
    let reserve=fee_core::assess::fee_for(gas,wire,0,exec,stor);
    let next=fee_core::assess::fee_for(gas,wire,0,next_exec,next_stor);
    // Neither actor is granted native balance authority. The fee reserve is checked separately.
    if balance<reserve{return Err("insufficient balance".into())}
    Ok(json!({"ok":true,"format":format,"height":height.to_string(),
       "cycles":cycles.to_string(),"gas_limit":gas.to_string(),"wire_bytes":wire.to_string(),
       "fee_at_head":estimate.to_string(),"reserve_at_head":reserve.to_string(),"next_reserve":next.to_string()}))
}
fn main(){
  let result=(||{let mut input=Vec::new();io::stdin().take(INPUT_LIMIT+1).read_to_end(&mut input).map_err(|e|e.to_string())?;
    if input.len() as u64>INPUT_LIMIT{return Err("input too large".into())}
    let v=serde_json::from_slice(&input).map_err(|e|e.to_string())?;quote(v)})();
  match result {Ok(v)=>println!("{v}"),Err(e)=>{println!("{}",json!({"ok":false,"error":e}));std::process::exit(1)}}
}

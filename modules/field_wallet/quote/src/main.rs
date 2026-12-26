// SPDX-License-Identifier: MIT OR Apache-2.0
//! Pure, bounded, unsigned, root-only generic quote over the pinned official LEZ library.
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
fn quote(v:Value)->Result<Value,String>{
    if v["format"]!="field-official-root-quote/1"{return Err("unsupported quote format".into())}
    let sender=id(&v["signer"])?;let program_id=id(&v["program"])?;
    if sender==program_id{return Err("unsupported actor shape".into())}
    let root=Actor::new(sender,program_id);
    let state=ActorState::from(hex(&v["actor_state"],STATE_BYTES)?);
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
    let m=Message::new(root,instruction,vec![(root,Authority::Signer)],BTreeMap::from([(sender,nonce)]),
        Some(FeeDeclaration::new(sender,budget,0,0)),vec![]);
    let wire=signed_size(&m)?;
    let tx=PublicTransaction::new(m,WitnessSet::from_raw_parts(vec![]));
    let sim=Simulation{public_actor_states:HashMap::from([(root,state)]),admitted_accounts:Some(BTreeSet::from([sender]))};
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
    // Root-only call cannot access native balance. The fee reserve is checked separately.
    if balance<reserve{return Err("insufficient balance".into())}
    Ok(json!({"ok":true,"format":"field-official-root-quote/1","height":height.to_string(),
       "cycles":cycles.to_string(),"gas_limit":gas.to_string(),"wire_bytes":wire.to_string(),
       "fee_at_head":estimate.to_string(),"reserve_at_head":reserve.to_string(),"next_reserve":next.to_string()}))
}
fn main(){
  let result=(||{let mut input=Vec::new();io::stdin().take(INPUT_LIMIT+1).read_to_end(&mut input).map_err(|e|e.to_string())?;
    if input.len() as u64>INPUT_LIMIT{return Err("input too large".into())}
    let v=serde_json::from_slice(&input).map_err(|e|e.to_string())?;quote(v)})();
  match result {Ok(v)=>println!("{v}"),Err(e)=>{println!("{}",json!({"ok":false,"error":e}));std::process::exit(1)}}
}

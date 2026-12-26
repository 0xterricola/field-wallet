// SPDX-License-Identifier: MIT OR Apache-2.0
//! Read-only receipt lookup using the exact official pinned LEZ RPC client.
//! No wallet files, key material, signing or submission. Only a local journal hash.
use std::{io::{self, Read}, time::Duration};
use common::HashType;
use lee::AccountId;
use sequencer_service_rpc::{RpcClient, SequencerClientBuilder};
use serde_json::{json, Value};
const ENDPOINT: &str = "https://testnet.lez.logos.co";
const ZONE: &str = "52a0e23142834d7fd34215a14622015982d3c0b2e5c0252a74addf9bb6671bcb";
const FORMAT: &str = "field-sequencer-receipt/1";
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
    Ok(json!({"ok":true,"format":FORMAT,"status":"found","hash":hash.to_string(),"zone":ZONE,"endpoint":ENDPOINT,
      "block":block.to_string(),"success":receipt.success,"charged":charged.to_string(),"fee_base":f.fee_base.to_string(),"tip":f.tip.to_string(),"refund":f.refund.to_string(),"gas_exec":f.gas_exec.to_string(),"gas_stor":f.gas_stor.to_string()}))
}
fn main() {
    let result = (|| { let mut input = Vec::new(); io::stdin().take(1025).read_to_end(&mut input).map_err(|_| "input failed")?;
        if input.len() > 1024 {return Err("input too large");}
        let v: Value = serde_json::from_slice(&input).map_err(|_| "invalid JSON")?;
        let rt = tokio::runtime::Builder::new_current_thread().enable_all().build().map_err(|_| "runtime unavailable")?;
        rt.block_on(lookup(v))
    })();
    match result { Ok(v)=>println!("{v}"), Err(e)=>{println!("{}",json!({"ok":false,"error":e}));std::process::exit(1)} }
}

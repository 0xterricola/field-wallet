use std::collections::BTreeMap;
use lee::{AccountId,Actor,Authority,FeeDeclaration,PublicAccountEvidence,PublicTransaction,public_transaction::{Message,WitnessSet},signature::{PublicAccountSecret,Signer,initial_key,public_account_id}};
use lee_core::{account::Nonce,native_token::Message as NativeMessage,signing_key::{KeyType,SigningKeyState}};
use common::transaction::LeeTransaction;

fn main() {
    let sender = PublicAccountSecret::new([13;32]);
    let recipient = PublicAccountSecret::new([27;32]);
    let from = public_account_id(&sender);
    let to = public_account_id(&recipient);
    let key = initial_key(&recipient);
    assert_eq!(AccountId::for_initial_key(&key),Some(to));
    for nonce in [0u128, 1, u128::MAX/2] {
        for (case, recipient, evidence, expected0, expectedn) in [
            ("present",to,vec![],587u64,554u64),
            ("absent_owned_key",to,vec![PublicAccountEvidence::Key(key)],621,588),
            ("self",from,vec![],522,489)
        ] {
            let mut actors = vec![(Actor::native_balance(from),Authority::Signer)];
            if recipient != from { actors.push((Actor::native_balance(recipient),Authority::None)); }
            let data = lee::program::Program::serialize_message(NativeMessage::Transfer{to:recipient,amount:42}).unwrap();
            let m = Message::new(Actor::native_balance(from),data,actors,BTreeMap::from([(from,Nonce(nonce))]),Some(FeeDeclaration::new(from,2_000_000,0,12345678)),evidence);
            let unsigned = LeeTransaction::Public(PublicTransaction::new(m.clone(),WitnessSet::from_raw_parts(vec![])));
            let u = unsigned.charged_bytes().unwrap();
            let w = WitnessSet::sign(&m,&[0;32],&[Signer::new(&sender,Nonce(nonce),KeyType::Schnorr,KeyType::Schnorr)]);
            let authlen = w.entries()[0].auth_data.len();
            // Mirrors pinned wallet/src/lib.rs signed_wire_bytes with the same Borsh sizing.
            let key_state = SigningKeyState{key_type:KeyType::Schnorr,key_commitment:[0;32]};
            let entry_bytes = borsh::object_length(&lee::public_transaction::WitnessEntry{
                auth_data:vec![0;std::mem::size_of::<lee::signature::SchnorrAuthData>()],next:key_state}).unwrap();
            let initial_key_bytes = borsh::object_length(&key_state).unwrap();
            let witness_bytes:usize = m.nonces.values().map(|nonce| if *nonce == Nonce(0){
                entry_bytes.saturating_add(initial_key_bytes)} else {entry_bytes}).sum();
            let estimate = u.saturating_add(u64::try_from(witness_bytes).unwrap());
            let signed = LeeTransaction::Public(PublicTransaction::new(m.clone(),w));
            let actual = signed.charged_bytes().unwrap();
            assert_eq!(actual,estimate);
            assert_eq!(actual,if nonce==0 {expected0} else {expectedn});
            println!("{case} nonce={nonce}: message={} unsigned_wire={u} auth_data={authlen} witness_entry={} signed_wire_bytes={estimate} charged_bytes={actual}",m.to_bytes().len(),actual-u);
        }
    }
}

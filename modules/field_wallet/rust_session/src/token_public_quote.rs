// SPDX-License-Identifier: MIT OR Apache-2.0
//! Public-source token send measurement WITHOUT signing, both clear-delivery
//! cases. Construct pinned unsigned wire shapes and execute only stock
//! simulations/unproven circuit execution. No WalletCore send API is called.
use std::collections::{BTreeMap,BTreeSet,HashMap};
use lee::{AccountId,Actor,Authority,FeeDeclaration,PublicTransaction,PrivacyPreservingTransaction,Simulation,
    execute_unproven,simulate_privacy_preserving_transaction,simulate_public_transaction,
    public_transaction::{Message as PublicMessage,WitnessSet as PublicWitnessSet,WitnessEntry},
    privacy_preserving_transaction::{message::Message as PrivateMessage,witness_set::WitnessSet as PrivateWitnessSet,circuit::{Proof,ProgramCatalog}},
    signature::SchnorrAuthData};
use lee_core::{account::Nonce,signing_key::{KeyType,SigningKeyState},ProvingInput,DummyInput,DummyOutput,
    NullifierPublicKey,EphemeralSecretKey,SenderPresentation,PublicationMode,PrivateAccountKind,RootCall,
    execution_state::{TransactionEntry,PublicExecutionContext},encryption::{ViewingPublicKey,EncryptedNote,Ciphertext},
    SharedSecretKey,Recipient,RecipientEncryption};
use common::transaction::LeeTransaction;
use wallet::{WalletCore,WalletSequencerClient,DryRunReport,FeeParams};
use sha2::{Digest,Sha256};
use crate::token_receive::{TokenReceiveRequest,TokenReceivePolicy,VerifiedReadiness,recheck,ReceiveError};

fn wire_size(tx:&LeeTransaction,nonce:Nonce)->Result<u64,ReceiveError>{
    let key=SigningKeyState{key_type:KeyType::Schnorr,key_commitment:[0;32]};
    let witness=borsh::object_length(&WitnessEntry{auth_data:vec![0;std::mem::size_of::<SchnorrAuthData>()],next:key}).map_err(|_|ReceiveError::Delivery)?;
    let init=borsh::object_length(&key).map_err(|_|ReceiveError::Delivery)?;
    tx.charged_bytes().map_err(|_|ReceiveError::Delivery)?.checked_add((witness+if nonce==Nonce(0){init}else{0}) as u64).ok_or(ReceiveError::Delivery)
}
pub async fn public_quote<C:WalletSequencerClient>(w:&WalletCore<C>,r:&TokenReceiveRequest,policy:&TokenReceivePolicy,ready:&VerifiedReadiness,
    source:AccountId,amount:u128,source_hash:[u8;32],bound:bool,programs:&ProgramCatalog,fees:FeeParams)->Result<DryRunReport,ReceiveError>{
    if amount==0||w.get_account_initial_key(source).is_none()||
        w.current_key_type(source).await.map_err(|_|ReceiveError::Network)?!=KeyType::Schnorr{return Err(ReceiveError::NotOwned)}
    let destination=r.recipient()?;
    if source==destination{return Err(ReceiveError::Amount)}
    let root=Actor::new(source,r.program);let native=Actor::native_balance(source);
    let a=w.get_account_public(source).await.map_err(|_|ReceiveError::Network)?.ok_or(ReceiveError::NotOwned)?;
    let data=a.data.actor_state(r.program);
    if data.len()!=49||data[0]!=1||&data[1..33]!=r.definition.value()||
        <[u8;32]>::from(Sha256::digest(&data[..]))!=source_hash||
        u128::from_le_bytes(data[33..49].try_into().expect("length"))<amount{return Err(ReceiveError::Amount)}
    let balance=a.data.native_balance().map_err(|_|ReceiveError::Amount)?;
    let quote=w.client().get_fee_state().await.map_err(|_|ReceiveError::Network)?;
    if quote.height!=ready.head_height(){return Err(ReceiveError::HeadChanged)}
    let budget=fees.gas_limit.unwrap_or(w.config().gas_limit).min(fee_core::market::MAX_GAS_EXEC);
    let nonce=a.nonce;
    let nonces=BTreeMap::from([(source,nonce)]);
    let mut msg=vec![2];msg.extend_from_slice(destination.value());msg.extend_from_slice(&amount.to_le_bytes());
    let actors=if bound {vec![(root,Authority::Signer)]} else {vec![(root,Authority::Signer),(native,Authority::None)]};
    let mut states=HashMap::from([(root,data.clone())]);
    if !bound {states.insert(native,a.data.actor_state(lee_core::native_token::NATIVE_TOKEN_PROGRAM_ID).clone());}
    let sim=Simulation{public_actor_states:states,admitted_accounts:Some(BTreeSet::from([source]))};
    let (cycles,wire,proof_gas)=if bound {
        let m=PublicMessage::new(root,msg.clone(),actors,nonces.clone(),Some(FeeDeclaration::new(source,budget,0,0)),vec![]);
        let tx=PublicTransaction::new(m,PublicWitnessSet::from_raw_parts(vec![]));
        let (cycles,result)=simulate_public_transaction(&tx,&sim,programs,budget);
        result.map_err(|_|ReceiveError::Delivery)?;
        (cycles,wire_size(&LeeTransaction::Public(tx),nonce)?,0)
    } else{
        // These dummy bytes are ONLY for measuring serialization and unproven
        // execution; never reused for actual transaction proof/signature/encryption.
        // Pinned wallet uses seven padding actions of 512 bytes.
        let vpk=ViewingPublicKey::from_bytes(r.vpk.to_vec()).map_err(|_|ReceiveError::Keys)?;
        let recoveries=vec![RecipientEncryption{recipient:Recipient{npk:NullifierPublicKey(r.npk),vpk:vpk.clone(),kind:PrivateAccountKind::Regular,opening:None},esk:EphemeralSecretKey([11;32])}];
        let input=ProvingInput{root:TransactionEntry::Sync(RootCall{to:root,message:msg}),claims:vec![],fee:None,
            public_context:PublicExecutionContext::new(actors,[source]),private_witnesses:vec![],
            dummy_inputs:(0..7).map(|i|DummyInput{nullifier_seed:[i+1;32],commitment_root:[1;32],output:DummyOutput{
                commitment_seed:[i+21;32],note:EncryptedNote{ciphertext:Ciphertext::from_inner(vec![i+40;512]),
                epk:SharedSecretKey::encapsulate_deterministic(&vpk,&EphemeralSecretKey([i+50;32])).1}}}).collect(),
            ciphertext_padding:Some(512),recoveries,private_promotions:BTreeSet::new()};
        let cycles=simulate_privacy_preserving_transaction(&input,&sim,programs,|_|SenderPresentation::Canonical,|_,_|false)
            .map_err(|_|ReceiveError::Delivery)?;
        let output=execute_unproven(input,&sim,programs,|_|SenderPresentation::Canonical,|_,_|false,
            |b|Ok(b.iter().map(|_|PublicationMode::Clear).collect())).map_err(|_|ReceiveError::Delivery)?;
        let msg=PrivateMessage{admission_evidence:vec![],fee:Some(FeeDeclaration::new(source,0,0,0)),..PrivateMessage::from_circuit_output(nonces,output)};
        let tx=PrivacyPreservingTransaction::new(msg,PrivateWitnessSet::from_raw_parts(vec![],Proof::from_inner(vec![])));
        (cycles,wire_size(&LeeTransaction::PrivacyPreserving(tx),nonce)?,fee_core::market::PRIVATE_VERIFY_GAS)
    };
    let margin=cycles.saturating_mul(w.config().public_gas_margin_percent.saturating_add(100)).div_ceil(100);
    let action_gas=fees.gas_limit.unwrap_or(if bound{margin.min(budget)}else{margin});
    if action_gas<cycles{return Err(ReceiveError::Delivery)}
    let gas=action_gas.saturating_add(proof_gas).min(fee_core::market::MAX_GAS_EXEC);
    if gas<cycles.saturating_add(proof_gas)||gas>quote.max_gas_exec||wire>quote.max_gas_stor{return Err(ReceiveError::Delivery)}
    let price=|g|fee_core::assess::fee_for(g,wire,0,quote.base_fee_exec,quote.base_fee_stor);
    let reserve=price(gas);let fee_at_head=price(cycles.saturating_add(proof_gas));
    let blocks=fees.headroom_blocks.unwrap_or(w.config().fee_headroom_blocks);
    let climb=|base,max,target,damping,lo,hi| (0..blocks).fold(base,|f,_|fee_core::market::next_base_fee(f,max,target,damping,lo,hi));
    let max_fee=fees.max_fee.unwrap_or_else(||fee_core::assess::fee_for(gas,wire,0,
        climb(quote.base_fee_exec,fee_core::market::MAX_GAS_EXEC,fee_core::market::TARGET_GAS_EXEC,fee_core::market::D_EXEC,fee_core::market::BASE_FEE_EXEC_MIN,fee_core::market::BASE_FEE_EXEC_MAX),
        climb(quote.base_fee_stor,fee_core::market::MAX_GAS_STOR,fee_core::market::TARGET_GAS_STOR,fee_core::market::D_STOR,fee_core::market::BASE_FEE_STOR_MIN,fee_core::market::BASE_FEE_STOR_MAX)));
    if balance<reserve||max_fee<reserve{return Err(ReceiveError::Amount)}
    recheck(w.client(),r,policy,ready).await?;
    if w.client().get_recovery_binding(destination).await.map_err(|_|ReceiveError::Network)?.is_some()!=bound{return Err(ReceiveError::HeadChanged)}
    Ok(DryRunReport::Public{fee:FeeDeclaration::new(source,gas,0,max_fee),quote,cycles,wire_bytes:wire,
        fee_at_head,reserve_at_head:reserve,revert_reason:None,signer_actors:vec![root]})
}

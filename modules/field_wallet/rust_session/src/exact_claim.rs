// Isolated feasibility probe only; NOT a product entrypoint. Caller must enforce
// persistent approval/attempt and fresh trusted deployment + wallet/zone/head/holding checks.
use lee::{AccountId, ProgramId};
use lee::privacy_preserving_transaction::circuit::{ProgramCatalog, ProgramKind};
use lee_core::{Commitment, CommitmentPosition, program::{MessageBody, Publication},
    native_token::NATIVE_TOKEN_PROGRAM_ID};
use wallet::{WalletCore, WalletSequencerClient, PendingMessage, AccountIdentity, AsyncDelivery,
    Promotions, FeeParams, DeclaredFee, ExecutionFailureKind, DryRunReport, account::AccountIdWithPrivacy};

pub(crate) struct ReviewedMessage {
    pub(crate) position: CommitmentPosition,
    pub(crate) commitment: Commitment,
    pub(crate) receipt_nullifier_hash:[u8;32],
    pub(crate) body: MessageBody, // from, destination presentation and exact bytes
    pub(crate) owned_destination: AccountId,
    pub(crate) token_program: AccountId,
    pub(crate) definition: AccountId,
    pub(crate) amount: u128,
    pub(crate) image: ProgramId,
    pub(crate) payer: AccountId,
    pub(crate) gas: u64,
    pub(crate) max_fee: u128,
}

#[derive(Debug, PartialEq, Eq)]
pub(crate) enum Refused { Mismatch, InvalidTypedBody, Catalog, Unowned, Missing, Transport }
struct Matched(PendingMessage);

pub(crate) fn receipt_hash(nullifier:&lee_core::Nullifier)->[u8;32]{
    use sha2::{Digest,Sha256};Sha256::digest(nullifier.to_byte_array()).into()
}
fn match_exact(expected: &ReviewedMessage, msg: PendingMessage) -> Result<Matched, Refused> {
    if msg.position != expected.position || msg.publication.commitment() != expected.commitment
        || receipt_hash(&msg.receipt)!=expected.receipt_nullifier_hash
        || msg.body != expected.body || msg.recipient.account_id() != expected.owned_destination
        || msg.recipient.address() != msg.body.to.account_id
    { return Err(Refused::Mismatch); }
    let authenticated_commitment = match (&msg.publication, &msg.rho) {
        (Publication::Clear(body), None) if body == &msg.body => Commitment::for_message(&msg.body),
        (Publication::Sealed(_), Some(rho)) => Commitment::for_sealed_message(&msg.body, rho),
        _ => return Err(Refused::Mismatch),
    };
    if authenticated_commitment != expected.commitment { return Err(Refused::Mismatch); }
    let data = &msg.body.message;
    let native=expected.token_program==NATIVE_TOKEN_PROGRAM_ID;
    if expected.amount==0 || msg.body.from.program_account_id != expected.token_program
        || msg.body.to.program_account_id != expected.token_program
        || if native {data.len()!=17 || data[0]!=1 || data[1..17]!=expected.amount.to_le_bytes()}
            else {data.len()!=49||data[0]!=0||&data[1..33]!=expected.definition.as_ref()||data[33..49]!=expected.amount.to_le_bytes()}
    { return Err(Refused::InvalidTypedBody); }
    Ok(Matched(msg))
}

fn strict_catalog(expected: &ReviewedMessage, catalog: &ProgramCatalog) -> Result<(), Refused> {
    if expected.token_program==NATIVE_TOKEN_PROGRAM_ID {
        return if catalog.programs.is_empty(){Ok(())}else{Err(Refused::Catalog)};
    }
    let Some(dep) = catalog.programs.get(&expected.token_program) else { return Err(Refused::Catalog) };
    if catalog.programs.len() != 1 || !matches!(dep.kind, ProgramKind::Disclosed)
        || dep.program.id() != expected.image
    { return Err(Refused::Catalog); }
    Ok(())
}

pub(crate) enum ResultKind {
    Refused(Refused),
    Quote(DryRunReport),
    Returned(common::HashType, Option<DeclaredFee>,usize),
    // Do not export raw ExecutionFailureKind or shared keys.
    Indeterminate,
    IndeterminateHash(common::HashType,Option<DeclaredFee>,usize),
}

// &mut WalletCore is the unique owner borrow under a field-owned session mutex,
// not obtained from core_ffi. Matching the exact object and moving it forward
// prevents a second lookup of the numerical position.
pub(crate) async fn exact_claim<C: WalletSequencerClient>(
    wallet: &mut WalletCore<C>, expected: &ReviewedMessage,
    packed_program: Vec<u8>, dry_run: bool
) -> ResultKind {
    let unpriced=dry_run&&expected.gas==0&&expected.max_fee==0;
    if !unpriced && (expected.gas < fee_core::market::PRIVATE_VERIFY_GAS || expected.gas > fee_core::market::MAX_GAS_EXEC || expected.max_fee == 0) {
        return ResultKind::Refused(Refused::InvalidTypedBody);
    }
    let native=expected.token_program==NATIVE_TOKEN_PROGRAM_ID;
    let catalog:ProgramCatalog=if native {
        if !packed_program.is_empty(){return ResultKind::Refused(Refused::Catalog);}
        ProgramCatalog::default()
    }else{
        let program=match lee::program::Program::new(std::borrow::Cow::Owned(packed_program)) {
            Ok(p) if p.id()==expected.image=>p,
            _=>return ResultKind::Refused(Refused::Catalog),
        };
        [(expected.token_program,program)].into_iter().collect()
    };
    if let Err(error) = strict_catalog(expected, &catalog) { return ResultKind::Refused(error); }
    if !matches!(wallet.resolve_private_account(expected.owned_destination),
                  Some(AccountIdentity::PrivateOwned(id)) if id == expected.owned_destination)
        || !wallet.storage().key_chain().public_account_ids().any(|(id, _)| id == expected.payer)
    { return ResultKind::Refused(Refused::Unowned); }
    let pending = match wallet.find_pending_message(expected.position).await {
        Ok(Some(msg)) => msg,
        Ok(None) => return ResultKind::Refused(Refused::Missing),
        Err(_) => return ResultKind::Refused(Refused::Transport),
    };
    let Matched(message) = match match_exact(expected, pending) {
        Ok(m) => m, Err(error) => return ResultKind::Refused(error),
    };
    let actors = vec![
        AccountIdentity::PrivateOwned(expected.owned_destination)
            .select_program_actor_state(expected.token_program).without_authorization(),
        if native {AccountIdentity::Public(expected.payer).balance()}
            else {AccountIdentity::Public(expected.payer).balance().without_authorization()},
    ];
    let delivery = AsyncDelivery { promotions: Promotions { listed_only: true, ..Default::default() }, ..Default::default() };
    let _ = wallet.take_declared_fee();
    wallet.set_allow_revert(false);
    wallet.set_dry_run(dry_run);
    wallet.set_fee_params(FeeParams {
        payer: Some(AccountIdWithPrivacy::Public(expected.payer)), gas_limit: (!unpriced).then(||expected.gas - fee_core::market::PRIVATE_VERIFY_GAS),
        max_fee: (!unpriced).then_some(expected.max_fee), tip: 0, ..Default::default()
    });
    let result = wallet.receive_pending_message_with(message, actors, &catalog, None, delivery).await;
    wallet.set_dry_run(false);
    wallet.set_fee_params(FeeParams::default());
    wallet.set_allow_revert(false);
    let fee = wallet.take_declared_fee();
    let reviewed_fee = lee::FeeDeclaration::new(expected.payer, expected.gas, 0, expected.max_fee);
    match result {
        Err(ExecutionFailureKind::DryRun(report)) if dry_run => {
            match report.as_ref() {
                DryRunReport::Public { fee, reserve_at_head, signer_actors, .. }
                    if (unpriced&&fee.payer==expected.payer&&fee.tip==0&&fee.gas_limit>=fee_core::market::PRIVATE_VERIFY_GAS
                        || *fee==reviewed_fee)
                        && *reserve_at_head<=fee.max_fee
                        && (native && signer_actors.as_slice()==[lee_core::account::Actor::native_balance(expected.payer)]
                            || !native && signer_actors.is_empty()) => ResultKind::Quote(*report),
                _ => ResultKind::Indeterminate,
            }
        }
        // Shared secrets are not exported; even malformed results are never retried.
        Ok((hash, secrets)) if !dry_run && fee == Some(DeclaredFee::Public(reviewed_fee)) => ResultKind::Returned(hash, fee,secrets.len()),
        Ok((hash,secrets))=>ResultKind::IndeterminateHash(hash,fee,secrets.len()),
        _ => ResultKind::Indeterminate,
    }
}

#[cfg(test)]
mod tests {
    use super::*;
    use lee::Recipient;
    use lee_core::{Nullifier, NullifierPublicKey, PrivateAccountKind, account::Actor, encryption::ViewingPublicKey};

    fn specimen(amount: u128) -> (ReviewedMessage, PendingMessage) {
        let recipient = Recipient { npk: NullifierPublicKey([3;32]), vpk: ViewingPublicKey::from_seed(&[4;32], &[5;32]), kind: PrivateAccountKind::Regular, opening: None };
        let own = recipient.account_id();
        let program = AccountId::new([8;32]);
        let definition = AccountId::new([9;32]);
        let mut data = vec![0]; data.extend(definition.as_ref()); data.extend(amount.to_le_bytes());
        let body = MessageBody { from: Actor::new(AccountId::new([10;32]), program), to: Actor::new(own, program), message: data };
        let commitment = Commitment::for_message(&body);
        let expected = ReviewedMessage { position: 42, commitment, receipt_nullifier_hash:receipt_hash(&Nullifier::default()),body: body.clone(), owned_destination: own, token_program: program, definition, amount, image: [1u32;8], payer: AccountId::new([11;32]), gas: 500000, max_fee: 10000000 };
        let msg = PendingMessage { position: 42, publication: Publication::Clear(body.clone()), body, recipient, rho: None, receipt: Nullifier::default() };
        (expected,msg)
    }
    #[test]
    fn original_object_matches() {
        let (expected,msg) = specimen(5);
        assert!(match_exact(&expected,msg).is_ok());
    }
    #[test]
    fn replacement_at_same_position_never_reaches_dispatch() {
        let (expected,_) = specimen(5);
        let (_,replacement) = specimen(6);
        let mut calls = 0;
        if let Ok(Matched(_)) = match_exact(&expected,replacement) { calls += 1; }
        assert_eq!(calls,0);
    }
    #[test]
    fn same_position_and_body_with_replaced_commitment_refused() {
        let (expected,mut msg) = specimen(5);
        let (_,replacement) = specimen(6);
        msg.publication = replacement.publication;
        assert!(matches!(match_exact(&expected,msg),Err(Refused::Mismatch)));
    }
    #[test]
    fn wrong_destination_identity_refused() {
        let (expected,mut msg)=specimen(5);
        msg.recipient.npk = NullifierPublicKey([44;32]);
        assert!(matches!(match_exact(&expected,msg),Err(Refused::Mismatch)));
    }
    #[test]
    fn message_shape_and_value_refused() {
        let (expected,msg) = specimen(0);
        assert!(matches!(match_exact(&expected,msg),Err(Refused::InvalidTypedBody)));
    }
    #[test]
    fn same_claim_wrong_position_refused() {
        let (expected,mut msg)=specimen(5); msg.position+=1;
        assert!(matches!(match_exact(&expected,msg),Err(Refused::Mismatch)));
    }
    #[test]
    fn replacement_after_match_fails_membership_root() {
        let (expected,msg) = specimen(5);
        let (_,replacement) = specimen(6);
        let Matched(held) = match_exact(&expected,msg).unwrap();
        // A synthetic Merkle path at position 42 for the alternate commitment.
        // Use upstream's actual compute_digest_for_path, which message_path_at calls.
        let path = vec![[0u8;32];6];
        let replacement_root = lee_core::compute_digest_for_path(
            &replacement.publication.commitment(), expected.position, &path).unwrap();
        let retained_root = lee_core::compute_digest_for_path(
            &held.publication.commitment(), expected.position, &path).unwrap();
        assert_ne!(retained_root, replacement_root);
        // The stock message_path_at predicate rejects this path for retained commitment.
        let mut dispatched = 0;
        if retained_root == replacement_root { dispatched+=1; }
        assert_eq!(dispatched,0);
    }
    #[test]
    fn changed_receipt_nullifier_is_refused(){
        let (expected,mut msg)=specimen(5);msg.receipt=Nullifier::from_byte_array([1;32]);
        assert!(matches!(match_exact(&expected,msg),Err(Refused::Mismatch)));
    }
    #[test]
    fn missing_catalog_refused() {
        let (expected,_) = specimen(5);
        assert!(matches!(strict_catalog(&expected,&ProgramCatalog::default()),Err(Refused::Catalog)));
    }
}

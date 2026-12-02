# Proposal: external hardware signers with nonce-based key rotation (LEZ v0.4)

Status: **draft for upstream discussion, not validated.** Nothing here has
been run against a Keycard, the LEZ state machine or testnet. Compatibility
claims below are design expectations, each listed with the check that would
confirm it. This proposal is not on the Field Wallet software-wallet release
path.

Reviewed against LEZ v0.4.1 (`3478211`), `lez_core` 0.8.0 (`bffb708`) and
`keycard_wallet` in the same tree.

## 1. Problem

LEZ v0.4 public accounts rotate keys. Each transaction carries, for every
public signer, a witness entry with:

- a signature by the account's key at its current nonce, over
  `message_with_keys = H(KEYED_PREFIX ‖ zone ‖ message_hash ‖ next_keys)`;
- the signer's committed next key (`SigningKeyState`) for nonce + 1.

At nonce 0 the entry also carries the initial key, and
`AccountId::for_initial_key(initial)` is the account ID.

The software wallet derives every key from a `PublicAccountSecret`:
`seed = SHA-256("/LEE/v0.3/KeySeed/" ‖ secret ‖ key_type ‖ nonce)`, then
`keygen(seed)`. A hardware signer that holds BIP-32 keys cannot reproduce
this, so LEZ v0.4.1 refuses hardware signing outright
(`keycard_support::unsupported`: "a Keycard key cannot rotate").

## 2. Observation

Rotation does not depend on that particular derivation. The chain checks
the signature against the account's current key and records whichever next
key the entry commits to. Any signer that can:

1. produce a valid signature of the account's key type at nonce `n`, and
2. commit to a public key for nonce `n + 1` whose private key it controls,

can operate a v0.4 public account. Public nonces increment by one
(`Nonce::public_account_nonce_increment`), so they can index a derivation
path.

## 3. Design: path-per-nonce

For an account with base path `P` (for example `m/44'/<coin>'/0'/0'`):

- **Key at nonce `n`:** the card key at `P/n'` (hardened), using x-only
  public keys for BIP340 Schnorr on secp256k1.
- **Initial key and account ID:** the key at `P/0'`; account ID is
  `AccountId::for_initial_key(key_state(pub(P/0')))`.
- **Signing at nonce `n`:**
  1. The host builds the transaction, fetches the x-only public key for
     `P/(n+1)'` from the card, and builds `next_keys` with it in the
     account's slot.
  2. The host computes `message_with_keys` under the wallet's bound zone.
  3. The card signs `message_with_keys` with `P/n'` using BIP340
     (`sign_with_path_and_algo(..., BIP340_SCHNORR)`).
  4. The host checks the signature against `pub(P/n')` and assembles the
     witness entry: the card signature plus `next = pub(P/(n+1)')`, and the
     initial key when `n = 0`.
- **Key type:** `KeyType::Schnorr` throughout. A different key type would
  need its own design.

Hardened indexes keep an exported extended public key from linking an
account's past and future keys. They cap the nonce at `2^31 - 1`, so a
signer must refuse beyond it.

## 4. Security assumptions

1. **Blind signing.** The card signs a 32-byte hash. It cannot show the
   recipient, amount, fee, zone or next key, so the host must be trusted to
   build what the user approved. Same trust model as the v0.3 integration;
   it needs to be stated plainly in any UI.
2. **Next-key substitution is the critical risk.** A compromised host can
   commit a next key it controls. After one signature it then owns the
   account permanently, which is worse than a single bad transfer. Without
   applet changes the card cannot prevent this. Mitigations:
   - the wallet derives and checks the next key from the card for every
     signature, and refuses any other;
   - recovery and every sync compare the on-chain current key with
     `pub(P/nonce')` and alarm on divergence (section 5);
   - longer term, an applet command that takes the message hash and the
     nonce, derives `P/(n+1)'` on the card and signs only when the
     committed next key matches. That requires the card to recompute
     `message_with_keys`, or at least to see the next key inside the signed
     preimage.
3. **Zone binding.** `message_with_keys` includes the zone, so signatures do
   not replay across zones, provided the host uses the reviewed zone (Field
   Wallet's zone pin and binding).
4. **Scheme equivalence (to be confirmed).** The card's BIP340 signatures
   and x-only keys must verify under lee's `Schnorr` scheme byte for byte.
   `keycard_wallet` assumes this (same curve, `is_valid_for` check), but no
   v0.4 witness has been built with it.
5. **No private-key export.** Nothing in this design reads private keys from
   the card. Private (shielded) accounts stay out of scope: they need
   nullifier and viewing secrets, and exporting those (the debug-only
   `get_private_keys_for_path`) breaks isolation.
6. **PIN handling.** The PIN is supplied per signing session, never
   persisted or logged.

## 5. Recovery behaviour

From the card (or its seed) and the base path alone:

1. Derive `pub(P/0')`, then the account ID.
2. Read the account's nonce `n` and current key from the chain.
3. Expect the current key to equal `pub(P/n')`:
   - **Equal:** recovered; continue at nonce `n`.
   - **Not equal:** the account rotated to a key outside the scheme
     (substitution, or a deliberate migration). Report it and refuse to sign.
4. No wallet-side state is needed beyond the base path, unlike software
   accounts, which need the `PublicAccountSecret` from encrypted storage.
5. Nonce gaps cannot occur (public nonces are sequential). A transaction
   that was signed but never included leaves the nonce unchanged, so the
   same key signs the retry.

Optional migration, not required by the core design: a software account at
nonce `n` could commit `pub(P/(n+1)')` as its next key, moving an existing
account onto a card. This needs explicit user intent; after the move,
software signing for that account must be disabled.

## 6. Required upstream changes

LEZ wallet (`lee` / `wallet` crates):

1. An external signer type, for example `ExternalSigner { account_id,
   initial: Option<SigningKeyState>, next: SigningKeyState, auth_data }`,
   accepted by `sign_entries`/`WitnessSet` beside `Signer`. Built in two
   phases, because the signature covers every signer's next key:
   1. collect all next keys;
   2. compute `message_with_keys`;
   3. obtain each external signature;
   4. assemble the witness set.
2. Replace `keycard_support::unsupported()` in
   `account_manager::prepare_account` with a `PublicKeycard` signing path
   that uses the external signer at `P/n'` and `P/(n+1)'`.
3. Agree on the path convention, hardened indexes and the nonce bound, and
   document the recovery check (section 5).

`core_ffi` (v0.4 shapes, the same result JSON as `transfer_public`):

- `wallet_ffi_keycard_available() -> bool`
- `wallet_ffi_keycard_get_public_account(pin, base_path, *out_account_id)`
- `wallet_ffi_transfer_public_keycard(handle, from, to, amount,
  fee_params_json, dry_run, pin, base_path, *out_result)`
- `wallet_ffi_keycard_verify_account(handle, pin, base_path, account_id,
  *out_status)`: the recovery and divergence check.

`lez_core`: methods wrapping each of the above. The current markers are in
`lez_core_module.cpp`.

Dry runs: upstream measures and simulates before signing, so
`dry_run = true` should need no PIN. Confirm, and make it explicit in the
FFI contract.

## 7. Validation needed before any claim of compatibility

1. A BIP340 signature from a Keycard verifies under lee's `Schnorr` for a
   v0.4 `message_with_keys`.
2. `AccountId::for_initial_key(pub(P/0'))` is accepted for a first
   transaction at nonce 0.
3. A sequence of transactions at nonces 0..k rotates through `P/0'..P/k'`
   on a local LEZ node.
4. The recovery check detects a substituted next key.
5. A dry run completes without card interaction.
6. Fee payer behaviour for a Keycard public sender matches
   `transfer_public`.

## 8. Field Wallet side (after upstream lands)

Small and local:

- restore `keycard_available` and `keycard_get_public_account` through
  `lez_core`;
- re-enable the v0.3 execution checks with v0.4 fee pinning (see
  `docs/KEYCARD_V04_REVIEW.md`);
- run the recovery check whenever a Keycard account is opened or synced.

Signing authority stays persisted per request, and there is no software
fallback for a Keycard account.

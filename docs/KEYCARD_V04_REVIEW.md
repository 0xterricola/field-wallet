# Keycard signing under LEZ v0.4.1: review

Status: hardware signing cannot be restored from Field Wallet alone. LEZ
v0.4.1 deliberately disables Keycard signing, and neither `core_ffi` nor
`lez_core` 0.8.0 exposes any Keycard entry point. Field Wallet keeps its
signing-authority guarantees and refuses Keycard execution
(`keycard_runtime_migration_required`). Reviewed against LEZ `3478211`
(v0.4.1) and `lez_core` `bffb708` (0.8.0).

## What the v0.3 integration did

From the preserved original checkout (`~/Developer/field-wallet`):

- `keycard_available()` called `wallet_ffi_keycard_available()` directly.
- `keycard_get_public_account(pin, key_path)` called
  `wallet_ffi_keycard_get_public_account` and cached the derived account ID
  and key path for the session. The PIN was never stored.
- Execution of a Keycard request (`signing_source = keycard`) required a PIN,
  allowed only public native transfers from a public account, re-derived the
  account from the card and compared it with the request before
  `beginExecution`, then called
  `lez_core.transfer_public_keycard(from, to, amount, pin, key_path)`.
- Private routes were never Keycard-signed.

## Why it no longer works

1. **No interface.** `core_ffi` v0.4.1 has no `wallet_ffi_keycard_*`
   functions. `lez_core` 0.8.0 has no Keycard methods (two `TODO: Add keycard
   support` markers in `lez_core_module.cpp`). The v0.4 transfer calls take
   `fee_params_json` and `dry_run`, which the old Keycard call never had.
2. **Upstream refuses Keycard signing.** `wallet/src/keycard_support.rs`
   returns "Keycard accounts are not supported: a Keycard key cannot rotate"
   unconditionally, and `account_manager::prepare_account` calls it for any
   `AccountIdentity::PublicKeycard` that must authorize a transaction.
3. **The cause is v0.4 key rotation.** A public account signs each
   transaction with its key at the current nonce and commits to its key at
   the next nonce (`lee::signature::Signer::new(secret, nonce, current,
   next)`). The wallet derives each key as
   `SHA-256("/LEE/v0.3/KeySeed/" ‖ secret ‖ key_type ‖ nonce)` from a
   `PublicAccountSecret`. A Keycard holds BIP-32 keys and cannot run that
   derivation, so upstream treats a Keycard account as unable to rotate.

## What is still sound

- The card can produce BIP340 Schnorr signatures over a 32-byte message at a
  BIP-32 path (`keycard_wallet::sign_message_for_path`, `BIP340_SCHNORR`) and
  export x-only public keys for any path. Schnorr is the v0.4 key type.
- Public account nonces increment by one
  (`Nonce::public_account_nonce_increment`), so they can index derivation
  paths.
- The chain verifies a signature against the account's current key and
  records the committed next key. It cannot see how keys were derived.

## Minimum change to restore hardware-backed signing

Upstream (LEZ wallet, `core_ffi`, `lez_core`), proposed in
`docs/UPSTREAM_REQUESTS.md`:

1. **Path-per-nonce rotation for Keycard accounts.** For base path `P`, the key
   at nonce `n` is the card key at `P/n`. Initial key and account ID come from
   `P/0`. To sign at nonce `n`, the card signs the transaction's
   message-with-keys hash at `P/n`, and the wallet commits to the x-only
   public key at `P/(n+1)` as the next key. This needs a `Signer` variant that
   takes an externally produced signature plus a next-key state, instead of a
   `PublicAccountSecret`. It needs no change to the state machine or to
   consensus. Upstream must agree on the path scheme (hardened or not, index
   bounds).
2. **FFI exports** with the v0.4 shapes: `keycard_available`,
   `keycard_get_public_account(pin, base_path)`, and
   `transfer_public_keycard(from, to, amount, fee_params_json, dry_run, pin,
   base_path)`, returning the same result JSON as `transfer_public`.
3. **`lez_core` methods** that wrap them.

Field Wallet, once those exist (small and local):

- Restore `keycard_available`/`keycard_get_public_account` through `lez_core`
  rather than direct FFI linkage.
- In `approval_execute_transaction_impl`, replace the
  `keycard_runtime_migration_required` refusal with the v0.3 checks, in this
  order:
  - PIN present;
  - card connected;
  - public native transfer only;
  - card-derived account equals the request;
  - fee review present and refreshed;
  - `beginExecution`;
  - `transfer_public_keycard` with `pinnedFeeParamsJson(review, route)`.
- Fee review for Keycard requests: upstream measures and simulates before it
  signs, so a Keycard dry run should not need the PIN. Confirm this upstream.
- Tests: a Keycard request is never executed by software, a software request
  never by the card, a different card is refused, and the PIN is never
  persisted or logged.

## Guarantees kept now and after restoration

- Signing authority is persisted with each request (`signing_source`), and
  `signingRouteError` refuses any route that does not match it. Connection
  state never chooses a fallback signer.
- A request signed by a Keycard account is never executed through software:
  the software path requires the account in lez_core's native inventory and
  refuses a connected Keycard account (`keycard_pin_required`).
- Private keys never leave the card. Private (shielded) accounts stay
  unsupported for Keycard: they would need nullifier and viewing secrets
  exported from the card (`get_private_keys_for_path`, a debug-only upstream
  feature), which breaks isolation.
- The submission master switch applies to every route.

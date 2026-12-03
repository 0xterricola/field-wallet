# Upstream requests for LEZ / lez_core (from Field Wallet)

Field Wallet is migrating to `lez_core` 0.8.0 (`logos-execution-zone-module`
`bffb708`) and LEZ `v0.4.1` (`3478211`). These requests come from building
fee review, conservative execution and status handling against that
contract. Each one cites the code it is based on. Field works around each
gap fail-closed today; the requests remove the ambiguity.

## 1. Wallet-side transaction status and receipts

**Current behavior.**

- `wallet_ffi_poll_transaction_status(handle, tx_hash, *bool)`
  (`lez/core_ffi/src/wallet/generic_transaction.rs`) sets
  `*transaction_status = block_on(wallet.poll_transaction(..)).is_ok()` and
  always returns `FfiOperationError::Success`. The code carries
  `// ToDo: Replace with status enum.`
- `Poller::poll_tx` (`lez/wallet/src/poller.rs`) calls `get_transaction` up
  to `polling_max_blocks_to_query` times, logs RPC errors as warnings,
  sleeps between rounds, and finally bails "Transaction not found in
  preconfigured amount of blocks".
- `lez_core::poll_transaction_status` returns that bool to modules.
- `get_transaction` returns `(LeeTransaction, BlockId)` and no receipt.
  `getTransactionReceipt` exists on the sequencer RPC
  (`lez/sequencer/service/rpc`), and `lez_core::getTransaction` attaches a
  receipt, but only through an embedded sequencer handle. A wallet client
  cannot reach it.

**Consequences for a wallet.**

- `false` cannot be told apart: "not included yet", "network error", "poll
  window elapsed" and "unknown hash" are the same value.
- `true` means included, not succeeded. A reverted public action is
  included and still pays its fee (`FfiDryRunReport::revert_reason`
  docs).
- The call blocks the wallet handle for the whole poll window, which stalls
  every other call on that module instance.

**Request.**

1. A non-blocking, single-shot query, e.g.
   `wallet_ffi_get_transaction_status(handle, tx_hash, *FfiTxStatus)`
   returning an enum: `NotFound`, `Included { block_id }`, `QueryFailed`.
   Query failures should be an error, not `false`.
2. A wallet-side receipt query backed by the sequencer's
   `getTransactionReceipt`:
   `wallet_ffi_get_transaction_receipt(handle, tx_hash, *FfiReceiptResult)`
   with `{found, block_id, success, gas_exec, gas_stor, fee_base, tip,
   refund}` (the fields `receiptToJson` already emits), exposed through
   `lez_core` for modules.
3. Optionally, let the blocking poll take a caller-supplied timeout or
   block budget instead of the config value.

**Field today:** a positive poll moves a request to `included`, which is
explicitly not shown as success. A negative poll changes nothing. A
hashless indeterminate outcome is never resolved automatically.

## 2. Spent-nullifier cache: integrity and privacy

**Current behavior.** `SpentNullifiers`
(`lez/wallet/src/storage/spent_nullifiers.rs`) keeps `storage.nullifiers`
next to the encrypted `storage.json`. During sync
(`lez/wallet/src/lib.rs`, `self.spent_nullifiers.append(spent_in(&block))`)
it appends, per block, a 4-byte little-endian count followed by every
nullifier spent in that block. The file is plaintext and unauthenticated,
and is re-read and trusted on open.

**Privacy.** The contents are public chain data, but the file itself
reveals that a LEZ wallet lives in that folder, its last synced block
(record count), and its sync activity (size and mtime). In a disposable
restore we observed 1,667 records (6,668 bytes) after a full sync.

**Integrity.** Anyone who can write the folder can:

- insert nullifiers so the wallet treats its own unspent notes as spent,
  hiding balance or making sends fail;
- truncate records so the wallet rescans (`keep`/`covered`), which is
  expensive but self-healing.

This cannot move funds or reveal keys.

**Request.**

1. Authenticate the cache under a key derived from the storage
   password/KDF (MAC per record or per file), or keep it inside the
   encrypted storage envelope.
2. On open, discard a cache that fails authentication and resync rather
   than trusting it.
3. Optionally, offer an option to keep the cache only in memory.

## 3. Public fee-cap semantics (`max_fee` and `tip`)

**What the code says.**

- `FeeParams::max_fee` (`lez/wallet/src/fees.rs`): "Public: the fee cap,
  else the reserve at the headroom's base fees plus the tip."
- `FfiFeeParams::max_fee` (`core_ffi.h`): "A cap below the dry run's
  `reserve_at_head` is rejected by the sequencer."
- `FfiDryRunReport::fee_at_head`: "Public: includes the tip."
- `FeeDeclaration { payer, gas_limit, tip, max_fee }`
  (`lee/state_machine/src/fees.rs`) carries the tip and the cap as separate
  fields.

**Ambiguity.** The default cap includes the tip, but the contract does not
say whether `max_fee` bounds *base fees + tip* in all cases. It also does not
say what happens when base fees + tip would exceed a caller-supplied
`max_fee`: refusal at admission, partial tip, or inclusion with the tip
reduced.

**Request.** Document, in `core_ffi.h` and the module header, that:

1. the total debited from the payer for a public transaction is at most
   `max_fee` (or what else bounds it);
2. how `tip` interacts with `max_fee` when base fees rise between the dry
   run and inclusion;
3. that the refund is `max_fee − charged` (or the exact formula), so wallets
   can state "you will pay at most X; any surplus is refunded" precisely.

**Field today:** shows `max_fee` as the maximum fee and the tip
separately, pins `gas_limit`, `max_fee` and `tip` from the reviewed dry run
for submission, and refuses a submission whose declared fee or cap
exceeds the review.

## 4. Smaller notes

- `transferResultToJson(nullptr, error)` returns `is_dry_run: false` for a
  failed dry run. Reporting the requested mode (`is_dry_run: true`) with the
  error would let callers tell "dry run failed" from "a real send was
  attempted" without relying on field order.
- FFI failures reach modules only as text (`"<op>: wallet FFI error 12"`).
  A numeric `error_code` field in transfer results would avoid string
  parsing; Field currently parses the trailing number.
- Payer selection (`payer`, `payer_is_public`, `refund_to`) applies only to
  privacy-preserving sends. Rejecting these keys for `transfer_public`,
  instead of ignoring them, would surface caller mistakes.

## 5. Restore: progress, start block and cancellation

`wallet_ffi_restore_data` runs `restore_keys`: key trees, a sync of the whole
chain from genesis, cleanup and the storage write, in one blocking call with
no progress, no starting block and no way to cancel. At block 3,737 it took
75 s to three minutes; it grows with the chain. A caller that times out
cannot stop it, and it writes storage afterwards. Field now allows 20 minutes
and marks unfinished restores (`e11c586`). We request:

1. a restore that accepts a starting block (wallet birthday) or checkpoint;
2. progress reporting (blocks synced of total);
3. cancellation, or a guarantee that nothing is written after an error is
   returned;
4. a close operation for the wallet handle, so a failed restore does not
   require a process restart.

## Keycard signing for v0.4 public accounts

LEZ v0.4.1 refuses Keycard signing ("a Keycard key cannot rotate"), and
`core_ffi`/`lez_core` expose no Keycard functions. The card can produce
BIP340 Schnorr signatures at any BIP-32 path, and public nonces increment by
one, so rotation could be path-per-nonce: the key at nonce `n` is `P/n`, and
each transaction commits to `P/(n+1)`. We request:

1. a `Signer` variant that takes an external signature and next-key state;
2. agreement on the path scheme;
3. `core_ffi` and `lez_core` Keycard calls with the v0.4 `fee_params_json`
   and `dry_run` shapes;
4. confirmation that dry runs complete before signing, so fee review needs
   no PIN.

Details: `docs/KEYCARD_V04_REVIEW.md`.

# Field Wallet experimental release: capability matrix

Target: LEZ testnet v0.4 (`lez_core` 0.8.0 at `bffb708`, LEZ v0.4.1 at
`3478211`). Platform validated: macOS arm64 through Nix (`darwin-arm64-dev`).
Released as Testnet Preview 4 (`field-wallet-testnet-preview-4`) on `main`.
Previews 2 and 3 (`3dc8c8f`, `cb88803`) were withdrawn; see
`SECURITY_ADVISORY_2026-12-QML_INSPECTOR.md`. Testnet only.

Status key:
- **Validated**: exercised live against testnet in the native app.
- **Tested**: covered by native unit, backend or QML tests, not exercised live.
- **Present**: implemented but not validated on the v0.4 runtime.
- **Disabled**: deliberately closed.
- **Unsupported**: not available.

## Wallet lifecycle

| Capability | Status | Notes |
| --- | --- | --- |
| Create v0.4 software wallet (encrypted) | Validated | Gate 3 approved. Recovery phrase shown once and confirmed by three random words. |
| Restore from recovery phrase | Validated | Full sync from genesis. The phrase field is cleared on submit. An interrupted or failed restore is quarantined and preserved, never opened or deleted. Sending stays blocked until the restored wallet's chain sync is proven. |
| Open, reopen, wrong-password rejection | Validated | FFI error 25 surfaced. |
| Switch between named wallets | Validated | Survives restart. |
| Legacy v0.3 wallets | Unsupported | Refused with `legacy_wallet_unsupported` on open, switch and create. No migration. |
| Lifecycle outside a disposable root | Tested | Verified mode (reviewed). A configured root still confines it, including the tester launcher. |
| Durable config and journal writes | Tested | Field-managed persistence only: anchored to a verified folder, no symlinks followed, unpredictable exclusive temporary files, flush, rename, directory flush. Fails closed. File operations inside upstream LEZ are not covered. |
| Single process per data folder and wallet | Tested | Exclusive locks between cooperating Field processes; a second instance reports `another_instance_running` or `wallet_in_use`. Programs using `lez_core` directly are not covered. |

## Accounts and balances

| Capability | Status | Notes |
| --- | --- | --- |
| Public accounts: create, list, rename, select | Validated | |
| Private (shielded) accounts: create, list | Validated | Created in a live wallet. |
| Private balance display | Present | Implemented; not validated live. |
| Public balance display | Validated | Exact base units with digit grouping. Upstream defines no decimal scale. |
| Receive (show and copy identifier) | Validated | |

## Zone integrity (Gate 2)

| Capability | Status | Notes |
| --- | --- | --- |
| Reviewed testnet zone pin | Validated | Independently verified from an operator-run Bedrock node's L1 genesis inscription. |
| Bind new wallets to the pinned zone | Tested | `zone_id` written at create and restore. |
| User-confirmed binding of existing wallets | Validated | Never overwrites an existing `zone_id`. Takes effect on reopen. |
| User-supplied or multiple zones | Unsupported | Future milestone. |

## Sending

| Capability | Status | Notes |
| --- | --- | --- |
| Prepare public transfer | Validated | Persisted as a pending request. |
| Fee review (dry run, nothing broadcast) | Validated | Unfunded: `fee_review_insufficient_funds`. Funded (2026-12-03): maximum fee, fee at current state, tip 0, paid by the sender; nothing broadcast. |
| Pinned-fee execution, outcome classification | Tested | Behind the master switch. |
| Public native transaction submission | Validated on compatibility baseline | Ordinary testnet package submitted request #2 in Basecamp without activation variables or a monitor. On-chain inclusion remains unconfirmed. |
| Private and shielded routes (deshielded, shielded, private-owned) | Present | Wired with v0.4 fee parameters. Not validated live. |
| Cancel pending request | Tested | |

### Ordinary public Send validation — 2026-12-11

Experimental testnet capability on PR #7, not a published release.

- Core regression tests: 418 passed.
- UI backend suite and 84 QML checks passed.
- Native ARM64 Core and UI LGX packaging passed.
- Existing pending request recovered and freshly fee-reviewed.
- Request #2 submitted once through Field's native module interfaces.
- Amount: 10,000 base units (self-transfer).
- Estimated fee: 4,176; maximum fee: 6,786; tip: zero.
- Transaction ID prefix: `698b8000ef`.
- Restart retained the submitted request and enabled Send.
- No duplicate execution or changes to regular wallet data.
- Restart inspector verification: nine checks passed.

The submission session had an inconclusive inspector sample when lsof
lost process visibility. No inspector listener was reported. The
subsequent restart passed the inspector checks.

The transaction remains submitted, not confirmed on-chain. Execution
success, actual charged fee and settlement are not established.

Validation used the pinned v0.4.1 compatibility dependencies.
Signed catalog installation and official upstream dependency alignment
remain pending. The shared LEZ session trust boundary still applies.

## Sync after restore

| Capability | Status | Notes |
| --- | --- | --- |
| Incomplete-sync gate | Tested; validated live | Fee review and every transaction-preparation path are refused until a restored wallet has synced to a positive chain tip. Submission remains subject to the release and execution gates. |

## Activity and status

| Capability | Status | Notes |
| --- | --- | --- |
| Activity panel, persistent across restarts | Validated | Conservative labels; inclusion is labelled as the sequencer's report and is never shown as success. |
| Manual "Check status" (inclusion poll) | Tested | Upstream reports inclusion only, not execution success. |
| Crash recovery (Executing recovered as indeterminate) | Tested | Indeterminate is never retried. A possible broadcast that cannot be journaled is quarantined in memory and in a durable sidecar applied after restart; if neither can be written, execution halts. |
| Execution receipts (success or revert) | Unsupported | Not exposed by the wallet FFI. Requested upstream. |

## Hardware and integrations

| Capability | Status | Notes |
| --- | --- | --- |
| Keycard account read and signing | Unsupported | The previous integration needs adaptation to LEZ v0.4 key rotation and the current upstream wallet interfaces, which expose no Keycard entry points; see `KEYCARD_V04_REVIEW.md`. Signing authority is still enforced. |
| Provider (dApp) permissions and proposals | Present | Backend infrastructure: wallet-scoped grants and proposals, durable revocation, fail-closed on save failure; unit-tested. Not validated with a live dApp. Provider execution remains disabled by the eligibility policy. |
| Wallet Provider SDK package | Unsupported | Not yet packaged or documented for third-party developers. |
| dApp connection and approval interface | Unsupported | Not yet implemented beyond inert controls. |
| Fungible tokens | Unsupported | Codec helpers exist but are not connected to balances, transfers or the interface. |
| Wallet CLI | Unsupported | Not yet implemented. |
| Basecamp runtime integration and catalog installation | Unsupported | Not verified. |
| Provider and approval execution | Disabled | Execution eligibility explicitly refuses provider-originated requests. |

## Privacy and diagnostics

| Capability | Status | Notes |
| --- | --- | --- |
| Opt-in diagnostics with allowlisted keys | Tested | Off by default. Never logs mnemonics, passwords or keys. |
| Nullifier cache | Known limitation | Plaintext and unauthenticated upstream. Accepted for testnet; reported upstream. |
| Deposits from L1 | External | Credited by the sequencer: fast path when pinned, otherwise after L1 finality. |

## Must be true before submission is enabled

1. Funded fee review and dry run validated live; max fee, payer, tip and
   refund semantics confirmed against upstream.
2. A reviewed change flips the master switch, and its test is updated in the
   same commit.
3. Zone pin re-verified against the live chain.
4. End-to-end execution validated on a disposable wallet, including
   indeterminate handling.

## Ordinary-package transaction reconciliation (T29)

Validated on December 11, 2026, using the existing installed
ordinary-package build in Logos Basecamp 0.4.0 on macOS ARM64.

This updates the pending-inclusion observation from T28.

- Request: #2
- Transaction ID prefix: `698b8000ef`
- Route: public native testnet self-transfer
- Transfer amount: 10,000 base units
- Estimated fee: 4,176 base units
- Balance before submission: 1,000,000 base units
- Observed balance after submission: 995,824 base units

T29.1 verified that the submitted request survived a Basecamp
restart. Activity initially retained its submitted state.

T29.2 verified explicit reconciliation through Check status.
The core recorded `poll_transaction ok=true`, and Activity
transitioned to:

> Reported included by sequencer · outcome not verified

The observed balance decrease of 4,176 base units is consistent
with the estimated fee for a self-transfer.

Both inspection sessions passed sandbox verification.
Neither session dispatched transaction preparation or execution.
Wallet storage remained unchanged during inspection, and real
Logos and LEZ wallet data remained unmodified.

This establishes sequencer-reported inclusion and successful
manual reconciliation for the existing submission. It does not
establish independently verified execution, finality, or the
actual charged fee from an authoritative receipt.

Persistence of the reconciled state across a further restart
was not tested. Official upstream dependency alignment and
distributed release validation remain separate milestones.

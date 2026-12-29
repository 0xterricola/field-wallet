# Field Wallet 0.2.0: capability matrix (release candidate)

Target: LEZ testnet v0.4 (official `lez_core` 0.8.1 at `6f12c25`, LEZ v0.4.1
at `3478211`). Earlier ordinary-package acceptance: macOS arm64. Linux amd64 catalog package and clean installation remain unverified.
First Basecamp release, not yet published. Earlier preview and security
history is kept in [Release history](RELEASE_HISTORY.md). Testnet only.
Evidence for the revised native Send path: [December 23 disposable-chain
run](validation/2026-12-23-native-send-loopback.md), DEV MODE, proofs skipped
(not live proof). Private Receive and ordinary-package Testimonial live
acceptance evidence are recorded in the canonical status below.

Status key:
- **Validated**: exercised live against testnet in the native app.
- **Tested**: automated unit/backend/QML/CLI tests; no final public-testnet GUI acceptance.
- **Disposable-chain pass**: real Field CLI execution on official pins in DEV MODE (proofs skipped), not public-testnet or Basecamp proof.
- **Present**: implemented but not validated on the v0.4 runtime.
- **Disabled**: deliberately closed.
- **Unsupported**: not available.

## Canonical status (2026-12-29 checkpoint; unreleased)

The signed macOS integration checkpoint `cc9a7e3` passed package checks, 211 backend, 247 QML and 26 CLI tests. These are build/test results, distinct from live acceptance. All seven fungible journeys passed across signed ordinary-package checkpoints, and the fresh Testimonial publication passed on this signed checkpoint. Final frozen-package smoke, exact-message native retest and catalog/CI qualification remain separate.

This matrix is the single status record for the release candidate. Other
documents summarize it; where they differ, this section and the linked
evidence records govern.

- **Stock Core limitation vs Field adapter.** The standalone official
  `lez_core` 0.8.1 generic public-transaction interface drops the signer's
  actor authorization (`c4a403de` is not in 0.8.1), so generic program calls
  and token writes cannot execute through that interface. Field's reviewed
  generic public-call path does not use that interface: it uses the
  Field-owned single Rust WalletCore session over unchanged official LEZ 0.4.1
  (`3478211`), with one owned public signer, an immutable registered
  program, a fresh registry entry with matching IDL, unsigned simulation,
  explicit fee review and one journaled submission. See
  [adapter design](FIELD_LEZ_ADAPTER_DESIGN.md) and
  [official Core blockers](OFFICIAL_CORE_BLOCKERS.md).
- **Testimonial.** Publication through that adapter path has passed live on
  the official testnet in guarded acceptance (successful receipt, exact
  state readback, app Published status). Guarded acceptance is historical evidence, not a user workflow. Fresh ordinary-package Testimonial publication passed on 2026-12-29 at signed checkpoint `cc9a7e3`: exact decoded review, one submission in Pending Activity, successful independently checked sequencer receipt at block 34289, and verified app readback of the approved entry. Estimated and charged network fee were both 0.000095256 TestToken, below the reviewed maximum of 0.000154819. This is developer acceptance, not independent adoption or independent consensus finality. Ordinary packages need no activation monitor, operator service or special launch flag. User-confirmed revocation recognition and reconnection of the same account recovered its verified record without a second publication request. Final catalog smoke remains separate.
- **Compact review UI.** The compact approval-review UI is in the signed
  checkpoints and ordinary token reviews were exercised.
  The fresh ordinary Testimonial compact review passed; final frozen-package smoke remains separate.
- **Receipts and gas.** Field's adapter supports verified execution receipts and actual receipt gas when available; the signed UI displays **Gas used**, **Estimated gas** and **Gas limit** as separate values. Fresh Testimonial receipt and fee reconciliation passed; full final gas-display smoke remains separate.
  The standalone stock Core 0.8.1 interface lacking a remote receipt/used-gas
  lookup does not make receipts or gas used unavailable in Field: known local
  transactions use read-only sequencer execution receipts through the adapter.
  Inclusion alone still does not prove execution success or recipient credit;
  a verified receipt, when available, is the evidence.
- **Private Receive.** Ordinary Basecamp packages passed official-testnet
  acceptance on 2026-12-25 for both foreign-private routes (see
  [Private Receive](PRIVATE_RECEIVE.md)). The current exact-message receipt
  implementation supersedes the historical position-only path; both foreign-private fungible-token claims passed live. Exact-message native retest remains pending.
- **Evidence levels.** "Live" means proof-enabled execution on the official
  testnet or in ordinary Basecamp packages, as stated per row. Disposable
  loopback runs in RISC0 DEV MODE (proofs skipped), mock SDK tests and
  package builds are not live proof and are labelled as such.
- **Fungible tokens.** All seven required transfer journeys have
  maintainer-observed ordinary Basecamp testnet acceptance at signed
  integration checkpoints. Both foreign-private deliveries and their exact
  recipient token Inbox claims passed. No final-release
  acceptance is claimed from a previous build, a submitted hash alone, or a
  DEV MODE fixture. See the dated matrix below.
- **Still open.** Final ordinary-package acceptance, latest integrated CI,
  rights and notice clearance, Linux/macOS catalog installation, and
  LP-0021 adoption evidence remain separate gates. Earlier ordinary native
  shield and both native foreign-private recipient claims were exercised;
  the complete final ordinary native matrix is not yet evidenced.

### Fungible token acceptance (official testnet, ordinary Basecamp)

The following is a redacted maintainer acceptance summary from the December
27–29 walkthrough. It records observed balances/receipts without publishing
wallet identifiers, receive requests, account links or transaction hashes.
Exact local evidence is retained for maintainer review. These are earlier
signed checkpoints, not results from the eventual frozen release tree.

| Journey | Evidence | Status |
| --- | --- | --- |
| 1. Public → public | Direct → associated, associated → direct, and cross-wallet associated → exact public holding; successful receipts and exact sender/recipient token balance changes, with native fee separately accounted. Dec 27–28. | Live passed |
| 2. Public → owned private | Dec 27, associated source, exact private credit from zero and exact public debit; receipt applied and public fee reconciled. No Inbox claim needed for this owned recipient. | Live passed |
| 3. Private → owned private | Dec 28, direct private source and initialized owned private destination; exact debit/credit and private fee/refund reconciled. No Inbox claim needed. | Live passed |
| 4. Private → owned public | Dec 27–28, both associated and direct public destinations; exact token balances, private native reserve and refund reconciled. | Live passed |
| 5. Private → foreign public | Dec 28, externally owned exact initialized public holding; successful checked receipt, exact sender debit and independent recipient balance increase; native fee/refund recorded. | Live passed |
| 6. Public → foreign private | Ordinary proof-enabled testnet sender and exact selected recipient Inbox claim both applied; exact token debit/credit and separate public native fee payer debit reconciled, selected Inbox credit cleared. Pending Activity and automatic Inbox entry UX corrections still need live retest. | Live functional pass |
| 7. Private → foreign private | Dec 29, ordinary proof-enabled sender receipt and exact selected recipient Inbox claim independently verified. Recipient received the exact token amount, native balance unchanged, Inbox cleared; public claim fee reconciled in the payer balance and separate Activity entry. Sender fee and refund reconciled from the receipt; post-send source balance not separately captured. Unsigned draft recovered after a sequencer RPC refusal without resending an uncertain transaction. | Live functional pass |

**Supporting live setup:** Base58 inspection, local tracking, public
associated initialization for two token definitions (including a verified zero
holding), private-funded initialization, and fresh private receive-link
initialization paid by an owned public account (successful receipt,
synchronized zero holding and request export) were observed. This does
not establish that both public associated definitions have funded balances,
that every supported holding combination was individually exercised on
testnet. Both foreign-private token transfers and exact claims have live evidence.
A prepared/unsigned draft is not a submitted payment.

**Remaining release acceptance:** all seven fungible transfer journeys have
live functional evidence at signed integration checkpoints. Do not repeat a
successful payment merely to recreate the evidence. Confirm the final ordinary
package/source identity and catalog/CI qualification; inspect the existing
records for the release smoke test. For each uncertain outcome check the
original request; never recreate, cancel or resend unless the wallet proves it
remained unsigned. A receipt is not independent consensus finality.

## Wallet lifecycle

| Capability | Status | Notes |
| --- | --- | --- |
| Create v0.4 software wallet (encrypted) | Validated | Gate 3 approved. Recovery phrase shown once and confirmed by three random words. |
| Restore from recovery phrase | Validated | Full sync from genesis. The phrase field is cleared on submit. An interrupted or failed restore is quarantined and preserved, never opened or deleted. Sending stays blocked until the restored wallet's chain sync is proven. |
| Restore batch size (large-history mitigation) | CLI mitigation verified; Field GUI acceptance pending | A new restore uses `seq_block_poll_max_amount = 10` before its wallet handle opens (LEZ default 100). The [Dec 22 read-only testnet scan](validation/2026-12-22-restore-chunks.json) at pinned LEZ 3478211 passed at 10; 100/25 exceeded the 10 MiB response limit (-32008), and 5 failed with a connection reset, not an oversized reply. Existing wallet configs are never rewritten; failed restore folders stay quarantined and are never reused. Not adaptive or resumable restore (upstream). |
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
| Private balance display | Tested | "Sync private balance" on a private account runs bounded incremental LEZ synchronization (`wallet_sync`), then reloads the balance; a failed or unproven sync is reported as possibly stale. Not validated live. |
| Private balance freshness (Last synced) | Tested | Assets shows Never synced, Syncing, Last synced, out of date (older than 15 min) or Sync failed for private accounts, from the last **verified** sync, persisted per wallet and zone in Field's own data folder. A balance read or a refresh click never moves it; a failure keeps the last good time. Hidden in Privacy Mode. Not a spending signal: Core rechecks private sync before every private route. |
| Automatic private sync | Tested (mock) | After the exact zone is verified, private account entry requests a bounded, serialized scan. Partial verified progress resumes while safe, keeping the last saved cursor and without marking balances fresh. Inbox discovery follows verified completion; opening an Inbox while catching up does not block that safe continuation. Other foreground operations, public selection or scope changes defer background work; old zone/account replies cannot publish into a new scope. A transport timeout does not prove the remote work stopped: a fresh available status is required before another scan. Manual Refresh stays. These entry and badge corrections are tested in the latest candidate but still need live retest. |
| Public balance display | Validated | Exact base units with digit grouping. Upstream defines no decimal scale. |
| Receive (show and copy identifier) | Validated | |
| Receive account details (public accounts) | Tested | Read only, official LEZ Core 0.8.1 (`get_account_public`, `get_balance`, `get_public_account_initial_key`) through `wallet_get_receive_details`, for the selected owned public account in the verified zone. Shows a funded balance, a known zero balance (only when the account object proves the account exists), or "unknown". Confirmed absence is never shown: LEZ Core returns the same empty answer for a missing account and a failed query, and the sequencer reports 0 for a missing account. "Copy account address" stays the primary action; "Copy verified initial public key" appears only when the key derives the account in a verified zone. Details are cleared on account, wallet or zone changes, when Receive closes and in Privacy Mode, and late replies are dropped. Not yet exercised live. |
| Wallet selector privacy | Tested | The wallet list shown before unlock and for wallets that are not open carries labels only (name, shared or separate storage, backup and restore state). No cached account address is shown or copied there, for a locked wallet or any other; the last selected account is remembered only to reselect it after that wallet is unlocked. The CLI `wallets` list follows the same rule. |
| CLI devnet demo (loopback only, not released) | Tested offline | Separate loopback-only all-routes Core and `cli-devnet-all-routes` package for one approval-gated Public Send on a disposable `127.0.0.1` chain (docs/CLI_DEVNET_DEMO.md). Field observes the loopback chain identity itself and requires an owner-only disposable root; the single-route demo exercises only Public Send. Release and catalog checks refuse the devnet plugin under any name. Not yet run against a real disposable sequencer. |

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
| Public Send unsigned network fee review | Disposable-chain pass | No signing dry run. Both distinct public accounts must be verified as admitted. Field derives the fee from pinned LEZ storage bytes and network pricing, then shows the user-controlled maximum and total debit. A missing or ambiguous account or fee response blocks the quote and send. See [Native Send fee review](NATIVE_SEND_FEE_REVIEW.md). |
| Fee review (unsigned dry run, shielding and privately funded routes) | Validated | Unfunded: `fee_review_insufficient_funds`. Funded (2026-12-03): maximum fee, fee at current state, tip 0, paid by the sender; nothing broadcast. |
| Pinned-fee execution, outcome classification | Tested | Behind the master switch. |
| Public native transaction submission | Disposable-chain pass | Enabled in ordinary packages for wallet-owned public native transfers on the reviewed testnet zone. Field sets no fee ceiling or review age: the user approves a maximum (network quote plus a buffer, or an exact maximum covering the quote), execution submits once at exactly that maximum, and the sequencer refuses a reserve above it; that refusal (FFI 21) and lost replies stay outcome-unknown and block resending. Tested on official Core 0.8.1; not yet exercised live on testnet with official Core. An earlier live testnet submission used a forked Core pin; see below. |
| Shielding to an owned private account (public → owned private) | Disposable-chain pass | Wallet-owned, software-signed, sender-paid public fee. The approved maximum is the unsigned reviewed reserve plus a user-selected buffer (10% default); Field sets no fixed fee ceiling or review age for this route. Execution pins the approved gas limit and maximum fee, which LEZ enforces for a publicly paid privacy transaction as for a public one; a gas-limit change or a network fee above the approved maximum sends nothing and needs a fresh review. LEZ Core's account inventory must show a public sender and an owned private recipient at review, before the execution barrier and immediately before submission. Confirmation also needs the core's explicit `shieldingSubmissionEnabled`. Not yet exercised live with this code on official Core. |
| Owned private → owned private | Disposable-chain pass | Wallet-owned, software-signed, from a private account to another of this wallet's private accounts (LEZ Core `transfer_private_owned`). The sender pays a private fee inside the proof: the review is an unsigned, unproven dry run (LEZ returns its report before signing), with the sender as payer, zero tip and no refund target. The reviewed reserve is shown as a reserve, never as a maximum: LEZ re-prices it at submission and may refund surplus depending on protocol settlement. Field sets no ceiling; it sends nothing if the final dry run returns a different reserve from the one reviewed, if the fee state moved backwards, or if amount + reserve exceeds the private balance. LEZ Core's inventory must show an owned private sender and recipient, and the private state must be synchronized to within 2 blocks of the chain tip, at review, before the execution barrier and immediately before submission. Confirmation needs the core's explicit `privateTransferSubmissionEnabled`. Exercised on a disposable official LEZ v0.4.1 / Core 0.8.1 sequencer on the release-candidate branch; not yet exercised live with this code. |
| Deshielding (owned private → owned public) | Disposable-chain pass | As above, with LEZ Core `transfer_deshielded` to one of this wallet's own public accounts that is already in the public state of the verified zone (no first credit). Confirmation needs `deshieldingSubmissionEnabled`. Reported live on signed Core 0.8.1 on the release-candidate branch; not yet exercised live with this code. |
| Private send to another user's private account (public → foreign private, owned private → foreign private) | Earlier live pass; final exact-claim retest pending | Wallet-owned, software-signed (LEZ Core `transfer_shielded` / `transfer_private` with recipient keys). The recipient's public receive keys are required: a nullifier public key (32 bytes) and an ML-KEM-768 viewing public key (1184 bytes, every coefficient checked below 3329); incomplete, zero or malformed keys are refused before anything is prepared, and Field never asks for or shows a viewing secret. The share text is fingerprinted in the review. Fees and safeguards as for the matching owned route (public fee: user-approved maximum; private fee: reviewed reserve); journal v8 records both keys and the identity binds both, so an unknown outcome is never resent. The credit is a pending message: status reports `recipientReceipt: pending_recipient_receive` and `senderCanConfirmCredit: false`, and the interface says the recipient must receive it. A Field recipient receives through the wallet-only Inbox claim flow (see [Private Receive](PRIVATE_RECEIVE.md)); the standalone Core 0.8.1 wrapper has no pending-receive call, so Field uses its own Rust session over unchanged pinned LEZ APIs. Protocol lifecycle script: `scripts/e2e/foreign-recipient-lifecycle.py`. Confirmation needs `foreignPrivateSendSubmissionEnabled`. |
| Deshielding to another user's public account (owned private → foreign public) | Disposable-chain pass | LEZ Core `transfer_deshielded` to a public account outside the wallet that is already in the public state of the verified zone (admission check; no first credit). Private fee reserve as for owned deshielding. The review states that amount and recipient become public. Confirmation needs `foreignDeshieldingSubmissionEnabled`, separate from owned deshielding. |
| Provider-origin execution | Not directly allowed | Apps can propose all seven native routes; the user adopts their exact terms into ordinary Send. App-origin signing/submission stays refused. |
| Cancel pending request | Tested | |

### Public Send evidence

The [December 23 real disposable-chain run](validation/2026-12-23-native-send-loopback.md)
passed all seven routes, including the updated unsigned Public Send quote
and public-funded buffers. Real fee debit matched the 4,432-base-unit Public
Send quote, below the 4,876 maximum. It used DEV MODE and did not exercise
the ordinary Basecamp packages. The earlier records below are historical;
neither is acceptance of the final release on public testnet.

**Official Core 0.8.1 (`6f12c25`), this change.** Native macOS arm64,
pinned Qt 6.9.2:

- Field Core: 340 unit, 4 isolated-build and 5 ordinary-release tests
  passed.
- UI backend and amount suites passed; QML: 58 passed.
- `field_wallet` module, UI release and release security check built.
- On a disposable local sequencer, a later development version of Field
  Wallet on the same official Core recorded a public native transfer as
  `included`. That run used different Field code. It does not establish
  testnet behaviour.

**Forked Core pin (`691c504`), 2026-12-11.** Experimental testnet run
from PR #7 with a forked `lez_core` pin, not official Core and not a
published release:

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

That transaction remains submitted, not confirmed on-chain. Execution
success, actual charged fee and settlement are not established.

**Later evidence:** ordinary-package Testimonial publication and compact review now passed (canonical status above). Final gas-display smoke and signed catalog installation remain separate.
Historical evidence above used earlier/forked pins and must not be read as
current adapter evidence; Field's adapter owns its own wallet session and
does not share a `lez_core` session.

## Sync after restore

| Capability | Status | Notes |
| --- | --- | --- |
| Incomplete-sync gate | Tested; validated live | Fee review and every transaction-preparation path are refused until a restored wallet has synced to a positive chain tip. Submission remains subject to the release and execution gates. |

## Activity and status

| Capability | Status | Notes |
| --- | --- | --- |
| Activity panel, persistent across restarts | Validated | Conservative labels; inclusion is labelled as the sequencer's report and is never shown as success. |
| Account-scoped Activity | Tested | Shows the selected account's own requests, outgoing and known incoming local requests; **All accounts** lists the whole wallet. Unknown-outcome and sync warnings stay wallet-wide. No remote incoming history or recipient credit is invented. |
| Transaction hash and explorer link | Tested | **Copy hash** for a reported 64-hex hash; **Copy explorer link** (`https://explorer.testnet.lez.logos.co/transaction/<hash>`, no 0x) only for the verified official testnet zone; other zones get no link. An unverified possible hash is copied only as such. Nothing is opened, fetched or sent; hidden in Privacy Mode. Inclusion is not proof of applied or final execution. |
| Manual "Check status" | Tested; final manual gas/UI acceptance pending | Checks the original request without resending. Inclusion alone is not execution success; where a verified execution receipt is available through the adapter, Field uses it as the success/revert and actual-gas evidence, displaying Gas used separately from Estimated gas and Gas limit. |
| Crash recovery (Executing recovered as indeterminate) | Tested | Indeterminate is never retried. A possible broadcast that cannot be journaled is quarantined in memory and in a durable sidecar applied after restart; if neither can be written, execution halts. |
| Execution receipts (success or revert) and actual receipt gas | Supported via Field adapter when available; final manual gas/UI acceptance pending | Known local transactions support verified read-only sequencer execution receipts through the Field adapter, and the signed UI displays Gas used, Estimated gas and Gas limit separately. This is distinct from the standalone stock Core 0.8.1 interface, whose remote transaction/receipt lookups remain open upstream ([Core #97](https://github.com/logos-blockchain/logos-execution-zone-module/pull/97), [LEZ FFI #1221](https://github.com/logos-blockchain/logos-execution-zone/pull/1221)). Full remote history discovery remains unavailable (next row). |
| Full on-chain history | Unsupported on pinned Core | Remote chain discovery is open upstream ([Core #98](https://github.com/logos-blockchain/logos-execution-zone-module/pull/98), [LEZ FFI #1223](https://github.com/logos-blockchain/logos-execution-zone/pull/1223)). As of 2026-12-24 these PRs are open; no compatible official release is established. Field displays its recorded activity and hides the network scan controls until the Core explicitly advertises the capability. |

## Hardware and integrations

| Capability | Status | Notes |
| --- | --- | --- |
| Keycard account read and signing | Unsupported | The previous integration needs adaptation to LEZ v0.4 key rotation and the current upstream wallet interfaces, which expose no Keycard entry points; see `KEYCARD_V04_REVIEW.md`. Signing authority is still enforced. |
| Provider (dApp) permissions and proposals | Present; connected-app journeys exercised in isolated Basecamp | Wallet- and zone-scoped grants and proposals, durable revocation, fail-closed on save failure; unit-tested. Dec 24 isolated Basecamp journeys exercised Testimonial connection/permission review and Native Routes proposals (no execution). Not yet validated with an independent third-party app. Direct provider execution remains disabled by the eligibility policy; app transfers run only as adopted wallet Sends, and reviewed generic program calls run only through the Field adapter path below. |
| Wallet Provider SDK package | Present | Header-only C++ SDK in `sdk/cpp` with documented permissions and worked examples (Testimonial, balance reader, poll vote, Native Routes for all seven proposal routes and private-account consent). Mock-tested through the real client and transport; not yet used by a third-party app. Not published as a separate package. |
| dApp connection and approval interface | Present; compact review UI in signed build, manual acceptance pending | Connection review in **Connected apps**. An app requests identity alone, or with any of balance reads, native transfer proposals and public program proposals. The user approves all requested scopes for one software public account, or rejects. Every grant is bound to the app, wallet, account and verified zone; zone-less grants from older state are revoked durably on open and never authorize access; disconnect or revocation is durable. Unit, backend and QML tested; isolated Basecamp connection journeys passed Dec 24; not validated with an independent third-party app. The compact review UI in the signed build still needs manual acceptance. |
| App transfer proposals (every supported native route) | Implemented, not live-validated | Zone-bound proposals for public → public, public → owned private, public → foreign private (receive keys), owned private → owned private, owned private → owned or admitted foreign public, and owned private → foreign private. A private source or an owned private recipient needs the app's separate **private-account approval** (`account.private.access`, approved in Connected apps for one private account, only after a public connection). The user adopts the exact proposal into a wallet Send (**Review in Send**); the wallet's own inventory decides the route; the route's fee review and consent apply; equivalent unresolved transfers block adoption; app authority (including the recipient's private approval) is rechecked before submission; single execution, unknown outcomes never resent. Apps never sign or submit. Mock evidence (unit, SDK, backend, QML); no live app transaction. |
| App access to private accounts | Implemented, not live-validated | Separate request (`account.private.access` + identity, optionally balance and/or transfer proposals; never program proposals), approved for one private account with an explicit disclosure; a private grant without it authorizes nothing (earlier private grants must be approved again); balances only from synchronized private state; disconnect or a new public connection revokes it. |
| App program-call proposals | Reviewed execution via Field adapter; ordinary-package live publication passed | App-neutral: app-encoded instruction, raw bytes shown, registry freshness and author claims displayed separately; decoded fields only from the program's registered, hash-checked IDL; no app-specific embedded decoder. Generic IDL decoding is available for fresh hash-matched entries; malformed, mismatched, stale or missing IDLs show raw bytes only. Publisher verification is separately unavailable at runtime. Execution through the standalone official Core 0.8.1 generic interface remains unavailable (actor authorization not preserved); Field's adapter path (one owned public signer, immutable registered program, fresh entry, matching IDL, unsigned simulation, explicit fee maximum, one journaled submission) passed live Testimonial publication in both historical guarded acceptance and fresh ordinary packages on 2026-12-29. Mutable/unregistered programs and unsupported actor shapes cannot execute. |
| Fungible tokens | All seven live journeys passed; frozen release qualification separate | Typed reviewed initialization, public direct/associated holdings, owned-private transfers and two foreign-private sends with token-specific receive request and exact Inbox claim. Public associated holdings coexist with direct holdings; each private holding is permanently bound to one definition. Known canonical mutable deployment only on testnet with explicit upgrade/async and initialization linkage disclosures. Source match is not publisher verification. Automated/disposable DEV MODE evidence and ordinary-package live walkthrough evidence above; both foreign-private exact claims passed. See [Tokens](TOKENS.md). |
| Generic program execution | Adapter path only; stock-Core path closed | The stock official Core 0.8.1 generic route stays closed (no actor authorization, signing quote path) and actor authorization is never weakened. Reviewed generic public calls execute only through the Field-owned adapter over the unchanged official LEZ 0.4.1 WalletCore APIs, under the constraints in the row above. Token writes use a separate typed path with its own authority and trust checks (see Fungible tokens). |
| Private-payment inbox (receive another wallet's private payment) | Earlier native live pass (2026-12-25); current exact token claim live pass, native retest pending | Field's Rust session on unchanged pinned LEZ WalletCore lists native pending credits, exports validated public receive-key pairs, reviews a public-funded claim, records one durable attempt per reviewed publication commitment and position, scoped to wallet and zone, and checks positive sequencer evidence and synchronization before reporting applied. No arbitrary program messages, private fee payer, silent claims, secret exports or app receipt API. Upstream Core #101 remains separate. Both foreign-private routes applied on the official testnet in ordinary packages and were claimed independently; live duplicate submission was not attempted. The historical FFI position-only limitation and current exact-message path are distinguished in [Private Receive](PRIVATE_RECEIVE.md). |
| Send design | Implemented | One Send: Public/Private and My account/Another wallet chosen independently; the route (Public send, Shield, Private payment, Deshield, …) is named in the title, review and confirm button and never changes silently; owned recipients come from a filtered picker; Drafts opens saved wallet requests; Requests shows app proposals for the selected account, with a wallet-wide notification and explicit switch to the named account for other proposals; durable cancellation. Backend and QML tested; no live screenshots. |
| Wallet CLI | Present | `field-wallet-cli` (`docs/CLI.md`): inspection and approval-gated sends on every supported native route (unsigned native fee review; public-funded user cap and private-funded read-only reserve with `--accept-max-charge` / `--accept-reserve`; foreign private by `--to-keys`). No receive, token or program transactions. |
| Basecamp runtime integration and catalog installation | Final acceptance pending | Latest integrated macOS LGX set built and verified unsigned; exact candidate GUI/SDK acceptance and fresh catalog installation still pending. |
| Provider and approval execution | Disabled | Execution eligibility refuses provider-originated requests; app transfers run only as adopted wallet Sends (above). |

## Privacy and diagnostics

| Capability | Status | Notes |
| --- | --- | --- |
| Opt-in diagnostics with allowlisted keys | Tested | Off by default. Never logs mnemonics, passwords or keys. |
| Nullifier cache | Known limitation | Plaintext and unauthenticated upstream. Accepted for testnet; reported upstream. |
| Deposits from L1 | External | Credited by the sequencer: fast path when pinned, otherwise after L1 finality. |

## Release acceptance gates

1. The supported seven software native routes are enabled with explicit
   approval, unsigned review and route capability gates; no blocked feature
   is opened merely by publishing.
2. Final ordinary packages, Basecamp GUI (including manual acceptance of the
   signed compact review UI) and SDK review, restore and privacy controls
   checked in a safe profile. Guarded/monitored acceptance runs are
   historical evidence only and do not substitute for this step.
3. Complete token journeys 6 and 7 and the ordinary SDK/Testimonial lifecycle, including exact receipt, gas and balance checks. Re-verify the zone pin; do not infer public-testnet execution from DEV MODE evidence.
4. Freeze signed source revision and tree, all four metadata versions, clean default-branch CI (real standalone sequencer E2E), current README/CLI/SDK documentation and evaluator demo. Review precise catalog artifacts, notices, signing identity and publisher
   attestations; publish only via the documented catalog workflow. Catalog
   publication, licensing clearance and LP-0021 adoption evidence remain
   open gates until each is separately evidenced.

### Redistribution inventory gate (unresolved)

[Third-party notices](../THIRD_PARTY_NOTICES.md) is the evidence inventory, not
a clearance determination. The repository's MIT/Apache license files and
pinned LEZ/Core license texts have been verified. Separate upstream license
documentation remains incomplete for five Logos dependencies used by the
build/runtime or generated output (plugin-qt, protocol, qt-sdk, view-module,
lidl); the reusable release action declares MIT but does not include a
standalone license file. Testimonial's local builder extension and deployed
artifact-specific dependency notices, artwork/input provenance, legacy code
provenance, Qt and the CLI closure require final inventory review. Earlier
darwin-arm64 archives carried matching license and notice members, but those
were older signed builds. Before publication, inventory the exact frozen
four-module macOS and Linux dependency closures, confirm matching source
license and notice members, and resolve remaining rights questions. A
successful build, a source match, or embedded notices alone does not
establish redistribution rights.

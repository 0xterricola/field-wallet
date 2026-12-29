# Release readiness: fresh v0.4 software wallets (experimental)

Scope: Field Wallet on LEZ testnet v0.4 with software wallets created or
restored under v0.4. Out of scope: Keycard
(`docs/proposals/EXTERNAL_SIGNER_NONCE_ROTATION.md`), legacy v0.3 wallets,
multi-zone. `[x]` = done with evidence in `docs/TESTNET_V04_MIGRATION.md`;
`[ ]` = open. Capability details: `docs/RELEASE_CAPABILITIES.md`.

## Status: independent GO (2026-12-03)

Daybreak issued an independent **GO** for the experimental v0.4
software-wallet preview at `ce83c3e7caf66b39a285eab5fc794e2afbd3f73d` (code
`3b678c3`); see `docs/DAYBREAK_REVIEW_REMEDIATION.md`. Development is frozen
for this preview. Remaining release steps (zone-pin recheck, second-machine
validation, merge and tag, each only when authorized):
`docs/history/RELEASE_CHECKLIST_PREVIEW_3.md`. Transaction submission stays disabled.
Items marked *deferred* belong to the separate submission milestone and do
not block this preview.

## A. Wallet lifecycle and storage

- [x] Create, restore (full sync), open, reopen, wrong-password rejection,
  switching across restart: validated live (Gate 3).
- [x] Legacy v0.3 configs refused (`legacy_wallet_unsupported`).
- [x] Recovery phrase cleared from the UI after restore; diagnostics never log
  secrets.
- [x] Journal and wallet configs written durably (temp file, flush, rename,
  directory flush); filesystems without directory flush fail closed.
- [x] Lifecycle writes confined to the approved paths (disposable root
  until lifecycle verification is enabled).
- [x] Verified lifecycle enabled for fresh v0.4 wallets outside a disposable
  root (reviewed, `bb648a0`). A configured root still confines it, and the
  tester launcher always configures one (its data folder).
- [x] Recovery-phrase backup: numbered words, not selectable, confirmed by
  three random words before the phrase is cleared.
- [x] Per-wallet recovery confirmation across restarts and switching
  validated live on the packaged release (2026-12-03).
- [x] New accounts saved and synced before their IDs are shown; a failed
  save hides the inventory until restart (`392ac56`, validated live).
- [x] Seed restore completes on the current testnet (full-chain scan, 75 s
  at block 3,737; `e11c586`, validated live).
- [x] An interrupted or failed restore is quarantined: preserved unchanged,
  listed with its state, never opened, switched to or reused, and never
  deleted by Field, automatically or by any action (`93a1e48`, `3aa5e32`,
  `80e4c40`; validated live with planted, malformed and interrupted
  markers).
- [x] A restored wallet's chain sync must be proven (positive tip reached)
  before fee review or any send path; the state is reported on every wallet
  response and an absent value is unverified (`eea9b89`, `288076d`,
  `04b64b2`, `3b678c3`; validated live offline and online).
- [x] Documented: seed restoration recovers discovered, initialized accounts,
  not necessarily the full encrypted inventory.

## B. Zone integrity

- [x] Testnet zone pin independently verified from an operator-run Bedrock
  node.
- [x] New wallets written with the pinned `zone_id`.
- [x] Existing wallets bound only after user confirmation; never
  overwritten; validated live.
- [x] Zone-pin recheck before release: the sequencer's channel, genesis
  (recomputed from block 1's bytes) and zone still equal the pin (2026-12-04,
  height 4,264; `docs/history/RELEASE_CHECKLIST_PREVIEW_3.md`, section 2).
- [ ] *Deferred to the submission milestone:* repeat the independent
  verification from an operator-run Bedrock node before enabling submission.

## C. Fee review and dry run

- [x] Unfunded dry run: specific failure surfaced
  (`fee_review_insufficient_funds`); nothing broadcast.
- [x] **Funded fee review and dry run validated live** (2026-12-03): maximum
  fee 8,073, fee at current state 4,968, tip 0, paid by the sender; nothing
  broadcast.
- [ ] *Deferred to the submission milestone:* reviewed max fee, payer, tip
  and refund semantics confirmed against upstream for public sends. The
  preview only displays a dry-run review; nothing is submitted.
- [x] Fee review shows grouped exact base units, the maximum fee, amount plus
  maximum fee, and a warning when the balance may not cover it. No decimal
  scale is invented: upstream defines none for the native token.

## D. Execution safety (submission still disabled)

- [x] Master switch `kTransactionSubmissionEnabled = false`, asserted by a
  test.
- [x] Executing journaled durably before any submit; restart recovers it as
  indeterminate; indeterminate never retried.
- [x] Only pre-send errors and explicit refusals count as "not sent"; all
  other failures are indeterminate.
- [x] A possible broadcast that cannot be journaled is quarantined in memory
  and in a durable sidecar applied at the next start. If neither can be
  written, all execution halts for the process.
- [x] UI surfaces `executionUnsafe` and `unmatchedQuarantine` with recovery
  guidance (red, non-dismissible banner).
- [ ] *Deferred to the submission milestone:* end-to-end execution
  validated on a disposable wallet with the switch flipped in a local,
  unpushed build only, including the indeterminate path.
- [ ] *Deferred to the submission milestone:* reviewed commit flips the
  switch, updates its test, and records the evidence.

## E. Status and activity

- [x] Activity panel persists across restarts; inclusion never shown as
  success.
- [x] Manual, single-flight status checks.
- [x] Release notes state that inclusion is not execution success, pending
  upstream receipts.

## F. Privacy and disclosures

- [x] Diagnostics off by default with allowlisted keys.
- [x] Release notes disclose the plaintext, unauthenticated nullifier cache
  (upstream) and that this is testnet-only software.
- [x] Clear "experimental, testnet only" labelling in the app (always-visible
  badge, window title, launcher banner).

## G. Build, test and distribution

- [x] Native regression on macOS arm64: core, UI backend, QML, `ui-dev`.
- [x] Release build target `.#release` with tester instructions
  (`docs/history/TESTER_GUIDE.md`).
- [x] Clean-checkout build and startup from the pushed branch
  (`scripts/validate-clean-checkout.sh`, `2ae6d43`): local and GitHub clones
  produced the identical release store path.
- [x] Launcher refuses shared and Logos folders (aliases included) before
  any change, verified against the real `~/Library/Application Support/Logos`
  (`c8e5194`).
- [x] Two packaged instances on one data folder: the second is refused for
  every call it makes and the first's files stay byte-identical.
- [x] Native regression and clean GitHub checkout of the GO code `3b678c3`:
  core 266/266, backend, amount, QML 23/23, `ui-dev`, `.#release`, launcher
  isolation; release
  `/nix/store/ndwqrr5daazrlrmik64a3pfcp2258ch5-field-wallet-testnet`.
- [x] Independent security review: GO at `ce83c3e`
  (`docs/DAYBREAK_REVIEW_REMEDIATION.md`).
- [ ] *Deferred to external testers:* same validation on a second machine
  (`docs/history/SECOND_MACHINE_VALIDATION.md`); the release notes disclose
  single-machine Apple Silicon validation.
- [ ] PR #2: reviewed (GO); the open items of sections C and D are explicitly
  deferred with submission disabled. Merge only when explicitly authorized.

## H. Future submission blockers (Daybreak Phase C)

These must be resolved before the submission master switch can be turned on.
None of them is addressed by checks made after a transaction is sent:
those cannot prevent the harm.

- [ ] **Private fee reserve caps enforced upstream.** The wallet cannot
  bound a privacy-preserving transfer's reserve on its own. LEZ must enforce
  the reviewed cap before signing.
- [ ] **Explicit authorization of fee-paying accounts.** The account that
  pays the fee must be confirmed by the user, not inferred.
- [ ] **Remote "Incorrect fee" responses treated as indeterminate.** A
  sequencer refusal reported through a client error cannot prove nothing was
  accepted. Today code 21 counts as "not sent".
- [ ] **Cross-process journal serialization and wallet-directory locking.**
  In place for cooperating Field processes (`flock` on the persistence and
  wallet folders). Other programs that use lez_core directly are not covered.
- [ ] **Atomic quarantine and execution checks under one lock.** The
  quarantine check and `beginExecution` take the state lock separately.
- [ ] **Halt execution when unmatched quarantine records exist.** Today
  they are surfaced with a warning, but other requests can still execute.
- [ ] **Inclusion reconciliation, reorganization handling and execution
  receipts.** Inclusion is the sequencer's report. Reorgs and revert
  outcomes are not reconciled.

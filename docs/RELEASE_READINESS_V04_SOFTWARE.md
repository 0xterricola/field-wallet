# Release readiness: fresh v0.4 software wallets (experimental)

Scope: Field Wallet on LEZ testnet v0.4 with software wallets created or
restored under v0.4. Out of scope: Keycard
(`docs/proposals/EXTERNAL_SIGNER_NONCE_ROTATION.md`), legacy v0.3 wallets,
multi-zone. `[x]` = done with evidence in `docs/TESTNET_V04_MIGRATION.md`;
`[ ]` = open. Capability details: `docs/RELEASE_CAPABILITIES.md`.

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
- [ ] Decide whether the release enables verified lifecycle mode outside a
  disposable root (prepared on `review/v04-lifecycle-verified`, validated from
  a clean clone), and document the user data location.
- [ ] Recovery-phrase backup confirmation reviewed in the UI for fresh
  wallets.

## B. Zone integrity

- [x] Testnet zone pin independently verified from an operator-run Bedrock
  node.
- [x] New wallets written with the pinned `zone_id`.
- [x] Existing wallets bound only after user confirmation; never
  overwritten; validated live.
- [ ] Re-run `lez_genesis_from_l1.py` immediately before release and
  confirm the pin still matches.

## C. Fee review and dry run

- [x] Unfunded dry run: specific failure surfaced
  (`fee_review_insufficient_funds`); nothing broadcast.
- [ ] **Funded fee review and dry run validated live** (blocked on deposit).
- [ ] Reviewed max fee, payer, tip and refund semantics confirmed against
  upstream for public sends.
- [ ] Fee review UI shows values a user can act on (units, cap versus
  expected charge).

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
- [ ] End-to-end execution validated on a disposable wallet with the switch
  flipped in a local, unpushed build only, including the indeterminate path.
- [ ] Reviewed commit flips the switch, updates its test, and records the
  evidence.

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
  (`docs/TESTER_GUIDE.md`).
- [x] Clean-checkout build and startup from the pushed branch
  (`scripts/validate-clean-checkout.sh`, `2ae6d43`): local and GitHub clones
  produced the identical release store path.
- [ ] Same validation on a second machine.
- [ ] PR #2 reviewed; merge only after sections C and D are complete or
  explicitly deferred with submission still disabled.

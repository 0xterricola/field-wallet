> Historical preview record, superseded by Field Wallet 0.2.0. Do not follow this as the current Basecamp install guide. See [current guide](../GETTING_STARTED.md).

# Release checklist: field-wallet-testnet-preview-3 (experimental)

Status: **independent GO** from Daybreak at
`ce83c3e7caf66b39a285eab5fc794e2afbd3f73d` (code `3b678c3`), 2026-12-03.
Development is frozen for the v0.4 software-wallet preview. Everything after
`ce83c3e` on this branch is documentation only; nothing here changes code.

Proposed tag: **`field-wallet-testnet-preview-3`** (annotated), on the head of
`chore/testnet-v04-migration` once the release documentation is committed. It
continues the existing `field-wallet-testnet-preview-N` series after
`field-wallet-testnet-preview-2`; the network and version are in the tag
message and release title.

Neither the merge of PR #2 nor the tag is done until explicitly authorized.
Transaction submission stays disabled (`kTransactionSubmissionEnabled = false`).

## 1. Frozen revision

- [x] Independent GO at `ce83c3e` (`docs/DAYBREAK_REVIEW_REMEDIATION.md`,
  "Final verdict: GO").
- [x] Native regression on `3b678c3`: core 266/266, backend and amount suites,
  QML 23/23, standalone `ui-dev`, `.#release`, launcher isolation test.
- [x] Clean GitHub checkout of `3b678c3`: release
  `/nix/store/ndwqrr5daazrlrmik64a3pfcp2258ch5-field-wallet-testnet`, core
  266/266, every startup check passed.
- [x] Code unchanged since the GO revision: `git diff --stat ce83c3e
  ac5ed83 -- . ':!docs'` prints nothing (2026-12-04).
- [x] Clean GitHub checkout of `ac5ed83` (`VALIDATE_TESTS=1`,
  2026-12-04T06:38Z): release
  `/nix/store/ndwqrr5daazrlrmik64a3pfcp2258ch5-field-wallet-testnet`, the same
  store path as the GO code `3b678c3`; core 266/266; every startup check
  passed. Later commits on the release head are documentation only and are
  expected to produce the same path.

## 2. Zone pin recheck (immediately before tagging)

The shipped pin (`modules/field_wallet/src/zone_binding.h`, `kZonePins`):

| Field | Value |
|---|---|
| Sequencer | `https://testnet.lez.logos.co` |
| Channel | `0404040404040404040404040404040404040404040404040404040404040404` |
| Genesis hash | `ecf7242b99f61c56286c0007d13189dca873f142f46487a3c45f7dfeff37096e` |
| Zone | `52a0e23142834d7fd34215a14622015982d3c0b2e5c0252a74addf9bb6671bcb` |

- [x] **Quick recheck (sequencer-asserted, detects a re-genesis).** Read-only
  JSON-RPC: `getChannelId`, `getZoneId`, `getBlock(1)`. Recompute block 1's
  hash from its bytes
  (`SHA-256("/LEE/v0.3/Message/Block/" ‖ 8 zero bytes ‖ block_id ‖ prev_hash ‖
  timestamp ‖ body)`), derive the zone
  (`SHA-256("/LEZ/v0.4/GenesisZone" ‖ channel ‖ genesis_hash)`) and compare
  all three with the pin. The operator's script
  `.v04-validation/zone-recheck.py` does exactly this and prints
  `RESULT: PIN MATCHES`. Passed 2026-12-04 at sequencer height 4,264: channel
  `0404…04`, genesis `ecf7242b…f37096e` (hash recomputed from block 1's bytes)
  and zone `52a0e231…6671bcb` all equal the pin.
- *Not repeated for this preview:* the independent recheck from an
  operator-run Bedrock node (`lez_genesis_from_l1.py`,
  `docs/TESTNET_V04_MIGRATION.md`, "Gate 2"). The pin was verified that way on
  2026-12-02; the quick recheck rules out a re-genesis since; wallets sign only
  for the pinned zone; and submission is disabled. It is required again before
  any decision to enable submission (submission milestone).
- If the quick recheck disagrees, **stop**: do not tag. A re-genesis means
  bound wallets fail closed by design; the pin is updated only by a reviewed
  change.

## 3. Second-machine validation

- *Deferred to external testers* (maintainer decision, 2026-12-04):
  `docs/SECOND_MACHINE_VALIDATION.md` against the tag. The release notes
  disclose single-machine Apple Silicon validation.

## 4. Documentation

- [x] Final GO recorded (`docs/DAYBREAK_REVIEW_REMEDIATION.md`,
  `docs/RELEASE_READINESS_V04_SOFTWARE.md`).
- [x] Release notes for preview 3 (`docs/RELEASE_NOTES_TESTNET_PREVIEW.md`).
- [x] Tester guide and second-machine procedure describe the current restore
  behaviour (quarantined, never removed).
- [x] Release store path of the release head added to the release notes.

## 5. PR #2 merge (only when authorized)

- [x] PR description updated (`.v04-validation/pr-body-final.md`).
- [ ] Merge approval recorded by the maintainer.
- [ ] Merge without squashing, so the reviewed commits and their hashes stay
  in history.
- [ ] After merging, the merged tree equals the release head
  (`git diff <release-head> <merge-commit>` prints nothing).

## 6. Tag and GitHub release (only when authorized)

Run from the worktree, on the release head, after sections 1 to 3 pass:

```sh
git tag -a field-wallet-testnet-preview-3 <release-head> \
  -m "Field Wallet testnet preview 3: LEZ v0.4 software wallets (experimental)

Independent Daybreak GO at ce83c3e7caf66b39a285eab5fc794e2afbd3f73d.
Transaction submission disabled. Testnet only."
git push git@github-0x:0xterricola/field-wallet.git field-wallet-testnet-preview-3
```

- [ ] Existing preview tags (including `field-wallet-testnet-preview-2`) left
  unchanged: never moved, deleted or re-pushed.
- [ ] GitHub release created from the tag, marked **pre-release**, with
  `docs/RELEASE_NOTES_TESTNET_PREVIEW.md` as its body and the tagged commit
  hash and release store path filled in.
- [ ] Clean checkout of the tag (`validate-clean-checkout.sh ... field-wallet-testnet-preview-3`)
  passes and reports the recorded store path.

## Out of scope (separate milestones)

- Transaction submission: the Phase C blockers in
  `docs/RELEASE_READINESS_V04_SOFTWARE.md` section H, end-to-end execution
  validation and the reviewed commit that flips the master switch.
- Keycard and other hardware signers (disabled upstream in LEZ v0.4.1).

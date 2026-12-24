> Historical preview record, superseded by Field Wallet 0.2.0. Do not follow this as the current Basecamp install guide. See [current guide](../GETTING_STARTED.md).

# Release checklist: field-wallet-testnet-preview-4 (security release)

Preview 4 replaces the withdrawn Previews 2 and 3
(`docs/SECURITY_ADVISORY_2026-12-QML_INSPECTOR.md`). Application code is the
remediation that received Daybreak's independent **GO** at
`aff581a15ddf20a3386b38d673965d03d95b3578`; later commits are the merge into
`main` and documentation. Transaction submission stays disabled.

## Before tagging

- [x] Final GO at `aff581a` recorded in the advisory.
- [x] Native validation at `aff581a`: validator self-tests 13/13,
  `.#release-security-check`, release build, launcher isolation, packaged
  release with hostile debugging variables and a fail-closed no-listener check,
  core 266/266, UI backend and amount suites, QML 23/23.
- [x] Clean GitHub checkout of `aff581a` passed, including the no-listener
  checks. Release
  `/nix/store/p4qsf2bs5zwl7kcz1cw68kbcgipzxi38-field-wallet-testnet`.
- [x] `security/disable-qml-inspector` merged into `main` with a merge commit;
  application code equal to `aff581a`
  (`git diff aff581a <tag> -- . ':!docs' ':!README.md'` prints nothing).
- [x] README, tester guide, release notes and second-machine procedure point
  to Preview 4 and install only with `.#release`.
- [x] Disclosures: single-machine Apple Silicon validation; development builds
  still include the inspector; shipped Basecamp runtime behaviour unverified.
- [ ] Clean GitHub checkout of the tag passes and reports the store path above.

## Tag and release (authorized 2026-12-04)

- [ ] Annotated tag `field-wallet-testnet-preview-4` on the release commit,
  pushed; the withdrawn Preview 2 and 3 tags are not recreated.
- [ ] GitHub pre-release from the tag with
  `docs/RELEASE_NOTES_TESTNET_PREVIEW.md`, the tagged commit hash and the
  release store path.
- [ ] Published links, tag target and clean-checkout installation verified.

## After release

- [ ] Upstream reports to `logos-standalone-app` and `logos-qt-mcp`.
- [ ] Second-machine validation by external testers
  (`docs/SECOND_MACHINE_VALIDATION.md`).

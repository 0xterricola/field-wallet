# Field Wallet: LEZ testnet v0.4 preview (experimental)

Release tag `field-wallet-testnet-preview-3`, merged to `main` from
`chore/testnet-v04-migration` (pull request #2). The tagged commit hash is
published with the GitHub release. Independent security review: GO at
`ce83c3e7caf66b39a285eab5fc794e2afbd3f73d`; the release head differs from it
only in documentation. Release build (macOS Apple Silicon):
`/nix/store/ndwqrr5daazrlrmik64a3pfcp2258ch5-field-wallet-testnet`. The
testnet zone pin was rechecked against the live network before release. Targets `lez_core` 0.8.0 (`bffb708`) and LEZ v0.4.1
(`3478211`). Install: `docs/TESTER_GUIDE.md`. Full status of every feature:
`docs/RELEASE_CAPABILITIES.md`.

**Testnet only and experimental. Sending is disabled.**

## What you can do

- Create, restore, open and switch encrypted v0.4 software wallets, with a
  recovery-phrase check before the phrase is cleared.
- Create public and private accounts, view public balances, copy
  addresses.
- Bind a wallet to the independently verified testnet zone (shown before
  you confirm).
- Prepare a transfer and review its fee with a dry run that broadcasts
  nothing.
- Follow requests in Activity across restarts.

## Safety behaviour

- Transaction submission is switched off in code for every route.
- The testnet zone is pinned. Wallets are bound to it only with your
  confirmation, and an existing zone is never overwritten.
- Records of transactions are written durably before anything could be
  sent. Anything whose outcome is uncertain is marked "Unknown outcome · do
  not resend" and is never retried. If such a record cannot be saved,
  sending halts and a red banner explains what to do.
- Diagnostics are off by default and never log recovery phrases, passwords
  or keys.
- Field never deletes wallet data to recover from a failed or interrupted
  restore. Such a wallet is kept unchanged, listed with its state and never
  opened; restore again under a new name.
- After a restore, sending stays blocked and a banner is shown until the
  wallet has provably synced to the chain tip.

## Changes since preview 2

- New accounts are saved and synced to disk before their IDs are shown; if a
  save cannot be confirmed, accounts are hidden until restart.
- Seed restores finish on the current testnet (a full chain scan, about
  75 seconds to a few minutes) instead of timing out.
- A restore that is interrupted or fails is quarantined and preserved. Field
  never promotes it to a usable wallet and offers no action that deletes it;
  the dialog names its folder for manual handling.
- A restored wallet whose chain sync is not proven (for example offline, or
  the sequencer reports height 0) shows a warning, and fee review and every
  send path are refused until a sync to a positive chain tip succeeds. The
  state is reported on every wallet response, and the app treats a missing
  value as unverified.
- Every wallet entry point refuses to run unless this process holds the data
  folder; failure cleanup never follows symlinks; the release launcher loads
  only its packaged interface and checks the data folder before changing
  anything.

## Changes in preview 2 (first Daybreak review)

- Recovery-phrase confirmation is scoped to each wallet, including after a
  restart. Opening and switching both refuse an unconfirmed wallet.
- Wallet metadata writes are confined to a verified folder. Symlinks are
  never followed, and temporary files have unpredictable names.
- The release launcher accepts no arguments and drops environment
  overrides.
- Permission revocations are durable, or fail closed.
- Only one Field Wallet process can use a data folder or a wallet at a time.
- Create-wallet passwords are cleared immediately. Provider approval
  controls are inert while sending is disabled.

## Known limitations

- Sending is disabled; fee review is a dry run only.
- "Reported included by sequencer" means the sequencer reported the
  transaction in a block. The wallet does not verify this independently and
  cannot yet tell whether a transaction succeeded or reverted (upstream
  limitation).
- Keycard and other hardware signers are unavailable. LEZ v0.4.1 disables
  them upstream.
- Wallets created with LEZ v0.3 cannot be opened.
- Wallet data is limited to the preview's own data folder. Display names and
  the last selected account identifiers are kept in the Logos standalone
  app's user settings (see the tester guide).
- Amounts are shown as exact base units (grouped digits). Upstream defines
  no decimal scale for the native token yet.
- The LEZ wallet's nullifier cache is stored unencrypted and
  unauthenticated (upstream, reported).
- A restore that completed but was interrupted before Field confirmed it
  must be repeated under a new name; the earlier folder is kept for you to
  remove by hand.
- **Validated on a single machine (macOS, Apple Silicon) only.** Validation
  on other machines is deferred to external testers
  (`docs/SECOND_MACHINE_VALIDATION.md`); please report results.
- Deposits from L1 are credited by the sequencer: quickly when it pins them,
  otherwise after L1 finality, which can take hours.

# Field Wallet: LEZ testnet v0.4 preview (experimental)

Release tag `field-wallet-testnet-preview-2` on `chore/testnet-v04-migration`.
The tagged commit hash is published with the release announcement and on
pull request #2. Targets `lez_core` 0.8.0
(`bffb708`) and LEZ v0.4.1 (`3478211`). Install: `docs/TESTER_GUIDE.md`.
Full status of every feature: `docs/RELEASE_CAPABILITIES.md`.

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

## Changes since the first preview (Daybreak review)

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
- Validated on macOS Apple Silicon only.
- Deposits from L1 are credited by the sequencer: quickly when it pins them,
  otherwise after L1 finality, which can take hours.

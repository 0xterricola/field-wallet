> Historical preview record, superseded by Field Wallet 0.2.0. Do not follow this as the current Basecamp install guide. See [current guide](../GETTING_STARTED.md).

# Field Wallet testnet preview: install and run

**Experimental. LEZ testnet v0.4 only. Do not use real funds or a recovery
phrase that protects anything of value.** Sending transactions is disabled
in this preview.

## Requirements

- macOS on Apple Silicon (the only validated platform). Linux may build but
  is untested.
- [Nix](https://nixos.org/download) with flakes enabled. The Determinate
  Systems installer enables them by default.
- Several GB of free disk space. The first build compiles the LEZ core
  locally, which can take a long time.
- Read access to the `0xterricola/field-wallet` repository.

The flake asks Nix to use the Logos binary cache
(`https://cache.nix.logos.co/public`). Accept it when prompted, or build
everything locally.

## Install

Install the reviewed release revision, not the moving branch. Each preview
is a tag. Its commit hash is published with the release announcement and on
pull request #2.

```sh
git clone https://github.com/0xterricola/field-wallet.git
cd field-wallet
git checkout --detach field-wallet-testnet-preview-4
git rev-parse HEAD
cd modules/field_wallet_ui
nix build .#release --accept-flake-config -o ~/field-wallet-testnet
```

`git rev-parse HEAD` must print the commit hash published on the release page.
Install only with `.#release`. Do not use `ui-dev` or `nix run` for testing:
they are development builds and include a debugging inspector reachable over
the network. Testnet Previews 2 and 3 were withdrawn for that reason
(`docs/SECURITY_ADVISORY_2026-12-QML_INSPECTOR.md`); if you installed one,
quit it and rebuild from this preview.

Every dependency is pinned by the committed `flake.lock` files, so the same
commit builds the same app.

## Run

```sh
~/field-wallet-testnet/bin/field-wallet-testnet
```

The launcher takes no arguments and ignores the caller's environment except
for locale, display and diagnostics settings, so the data folder cannot be
redirected by accident. Only one Field Wallet instance can use a data folder
at a time. A second one reports `another_instance_running`.

The launcher always uses a dedicated data folder:

- macOS: `~/Library/Application Support/FieldWallet-testnet-v04`
- Linux: `${XDG_DATA_HOME:-~/.local/share}/field-wallet-testnet-v04`

To use a different folder, set `FIELD_WALLET_TESTNET_HOME` to an empty or
new folder (the launcher refuses a folder that already holds other files, your
home folder, Application Support and the Logos folders). Wallets live
inside this folder. Deleting the folder deletes them, so write down each
recovery phrase when it is shown.

## What to try

1. Create a wallet, write down the recovery phrase, then quit and reopen.
2. Restore a wallet from that phrase into a second named wallet. The
   restore scans the whole chain from the start and can take several
   minutes. Keep Field open until it finishes. If Field is closed or the
   restore fails, restart Field: the unfinished wallet stays listed with its
   restore state and cannot be opened. Field never deletes it. Restore again
   under a new name, and remove the old folder yourself only if you are sure
   you no longer need it.
3. Create public and private accounts; copy an address with **Receive**.
4. If a banner says the wallet is not bound to a verified zone, open
   **Review zone**, check the details, bind it, then reopen the wallet.
5. With a funded public account, use **Send → Prepare → Review fee**.
   This runs a dry run only. Nothing is broadcast.
6. Watch **Activity**. Requests survive restarts. "Reported included by
   sequencer · outcome not verified" is the sequencer's report, not the
   wallet's own check of the chain, and is not the same as success.

## Warnings you may see

- **Red banner about a transaction that may have been sent:** do not send
  it again. Follow the instructions in the banner, and keep
  `transactions.quarantine.json` from the data folder if you report it.
- **"Unknown outcome · do not resend"** in Activity: the wallet cannot tell
  whether a transaction went through. Check the recipient's balance before
  doing anything else.

## What is stored outside the data folder

Field Wallet's interface keeps a few preferences in the Logos standalone
app's per-user settings, which the launcher cannot redirect:

- each wallet's display name;
- the last selected account identifier for each wallet;
- the account type.

A recovery phrase restores the accounts the wallet can discover on chain,
not necessarily every account you created. An account that was created but
never used may not come back. Keep the data folder, not just the phrase.

If Field reports that account persistence could not be verified, restart it
and check which accounts survived before giving out any address.

Account identifiers are public addresses, but they could link your test
wallets to this computer. No recovery phrases, passwords or keys are stored
there. To remove the settings:

- macOS: `defaults delete com.logos.LogosStandalone` (this also clears other
  settings of the Logos standalone app);
- Linux: delete `~/.config/Logos/LogosStandalone.conf`.

If a wallet was created but Field closed before you confirmed its recovery
phrase, the wallet list shows "backup not confirmed". Opening it asks you to
confirm for that wallet only. If you did not write the phrase down, do not
keep funds in that wallet.

## Reporting a problem

Run with diagnostics, which never include recovery phrases, passwords or
keys:

```sh
FIELD_WALLET_DIAGNOSTICS=basic ~/field-wallet-testnet/bin/field-wallet-testnet 2>&1 | tee field-wallet.log
```

Include `field-wallet.log`, the commit (`git rev-parse HEAD`) and what you
did. Never share your recovery phrase, password or the `storage.json` files
in the data folder.

## Uninstall

Delete `~/field-wallet-testnet` (a Nix result link) and, if you no longer
need the test wallets, the data folder above.

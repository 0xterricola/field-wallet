> Historical preview record, superseded by Field Wallet 0.2.0. Do not follow this as the current Basecamp install guide. See [current guide](../GETTING_STARTED.md).

# Second-machine validation (external testers)

Purpose: confirm that the pushed preview builds, starts and behaves the same
on a machine other than the developer's. It takes about 15 minutes plus the
first build. Use throwaway test wallets only.

## 1. Record the machine

```sh
sw_vers; uname -m; nix --version
```

## 2. Automated checks from a clean clone

Use the release tag `field-wallet-testnet-preview-4`. The validator also
checks that the running release holds no network listener (no debugging
inspector) on loopback or any active interface.

```sh
REF=field-wallet-testnet-preview-4
git clone --branch "$REF" https://github.com/0xterricola/field-wallet.git fw-validate
cd fw-validate
git rev-parse HEAD
VALIDATE_TESTS=1 bash scripts/validate-clean-checkout.sh \
  https://github.com/0xterricola/field-wallet.git "$REF"
```

Expected: `RESULT: PASS`. The summary is copied to the clipboard. Keep it.

The summary prints the release store path
(`PASS  nix build .#release -> /nix/store/...-field-wallet-testnet`). On the
same commit and the same platform (Apple Silicon macOS), it should match the
path published with the release for that commit. A
different path means the inputs differ: report it, but it is not by itself a
failure.

## 3. Manual checks in the release app

Build and start it as in `docs/TESTER_GUIDE.md`, then:

1. The window title and the bottom-left badge say testnet and experimental.
2. Create a wallet. The recovery phrase appears as numbered words. Choose
   **I've written it down**:
   - entering a wrong word shows a mismatch and keeps the phrase;
   - entering the right words clears the phrase.
3. Quit and reopen. The wallet opens with the right password and refuses a
   wrong one.
4. Restore the same phrase into a second named wallet. The restore scans
   the chain and can take several minutes; keep Field open. The same public
   account appears. Optionally, quit during a restore and restart: the
   unfinished wallet stays listed with its restore state, opening it shows an
   explanation and its folder instead of unlocking, there is no button that
   deletes it, and its files are unchanged.
5. No zone banner appears for these new wallets: they are created bound to
   the verified zone.
6. Balances and amounts show grouped digits in base units (for example
   `5,000,000`).
7. **Send → Prepare → Review fee** on an unfunded account reports
   insufficient funds. Nothing is sent, and "Submission not enabled" stays
   disabled.
8. Activity lists the prepared request after a restart.
9. The data folder (`~/Library/Application Support/FieldWallet-testnet-v04`)
   holds the wallets. `~/Library/Application Support/Logos` was not created
   or changed by this run.

## 4. Report

Send:
- the commit (`git -C fw-validate rev-parse HEAD`);
- the machine details from step 1;
- the validator summary;
- pass or fail for each manual step, with notes.

If something failed, add a diagnostics log
(`FIELD_WALLET_DIAGNOSTICS=basic`, see the tester guide). Never include
recovery phrases, passwords or `storage.json` files.

# Fresh wallet fixture for Field journeys (development only)

Verified against Field source `2d9143c57e095b5fb75d7412d0ac3e64df4c453f`, using existing LEZ `347821138182b9daf09b5a8472ef003d959f51b2` prebuilt standalone sequencer and wallet CLI, plus existing r0vm 3.1.0. The fixture runner is independent of the production UI and never launches Basecamp. No cargo build, dependency fetch, user wallet, old test wallet, signing, transfer, testnet write or real profile was used. Synthetic keys are repository-provided test keys; genesis provides their public balances. An owned public and private account are created locally. Only the public sender/foreign recipient balances are funded; private is unfunded. The fixture contains a freshly generated **disposable-only** local password file; never print or copy any password/mnemonic/storage outside its isolated path.

### Run verified on this Mac

The provisioning run wrote a nonsecret `readiness.json` in its local output directory. The sequencer was stopped by the script, which retained owner-only fixture files. This is fixture provisioning evidence, not a passed dashboard or UI fee journey. Earlier attempts failed closed due missing explicit RISC0 runtime under isolated HOME, then an overly strict listener check during transient local executor connection. The revised check requires both literal loopback RPC/metrics listeners and rejects any nonloopback process socket.

### Prepare fresh for future UI runs

From this repo (the two helper files use existing `scripts/e2e` and `scripts/demo` helpers):

```bash
python3 scripts/journeys/prepare-loopback-fixture.py \
  --lez-checkout /path/to/pinned-lez-checkout \
  --r0vm /path/to/r0vm-3.1.0 \
  --out /absolute/new/dedicated/output --hold
```

`--hold` supervises the local sequencer until Ctrl-C. Without it the command verifies provisioning and stops the sequencer. Each phase needs a new fixture output directory; never reuse an old fixture. For eventual inspector run, use `HEADLESS_ROOT=<output>/headless`, fresh package-only stage (verified all four release archives + explicit official Core 0.8.1 files), and a new `RUN=field-journey-...`. The first isolated inspector start does not import a wallet; open the Field sidebar once so official Core creates its own `module_data/lez_core/<instance>/wallet` directory. Stop the isolated kit run before invoking:

```bash
python3 scripts/journeys/stage-loopback-wallet.py --fixture-run /absolute/new/dedicated/output --run field-journey-EXACT-RUN
```

This helper refuses arbitrary wallet paths, reused/nonempty wallet directories, unverified chain or running app/module hosts; it stages only the fresh verified synthetic fixture into a single expected empty LEZ module wallet directory. The output includes nonsecret environment values, including **FIELD_WALLET_V04_DISPOSABLE_ROOT** pointing to the staged folder, not the user's home. Restart (not start) the same isolated kit run with these values in `ENV` to retain the newly staged wallet with the kit's existing fake HOME/XDG/prefs isolation. Set `OFFSCREEN=1`, match the known trusted inspector binary/framework, use an unused loopback inspector port, and check its actual listener before any journey. Run the kit isolation snapshot/check around the whole sequence. The staging helper and actual UI phase have not yet run; verify the path discovery and exact visible controls first in that isolated run, never on a real profile. The ordinary shared-wallet recommendation should read “Unlock wallet”; use it and the disposable fixture password file instead of the native folder chooser (which is not controllable by the offscreen QML inspector). Do not bypass backup or recovery paths.

Two different phases, **not interchangeable**:

- **Ordinary release packages:** official-only zone pin rejects loopback as `zone_pin_missing`. `wallet_open` still permits a v0.4 file pair and reports open with submission gated (source inspection only). Verify dashboard, account switch, Receive, empty Drafts/Requests, activity scope, sync affordance, private-only inbox and disabled future actions. App connection should fail closed if its program zone differs. Do not expect a live registry-backed review, trusted fee quote or submission. The previous `dashboard-readonly.journey` can follow successful unlock; adjust eligibility assertions to match zone-unverified status. Account selection and actual installed UI remain unrun here.
- **Development `devnet-all-routes` Field Core package:** build from the exact reviewed source using `modules/field_wallet#devnet-all-routes-lgx-portable`, keep ordinary Field UI; explicitly identify it as non-release, never feed it to release check/sign/catalog. The fixture's `FIELD_WALLET_DEVNET_SEQUENCER`, `_CHANNEL_ID`, `_GENESIS_HASH` control independent loopback verification. The staged owner-only marker and files pass local devnet guard; confirm actual status says verified devnet before any fee review. Test Public Send to the distinct genesis-funded foreign address, owned-recipient selection and shielding quote; cancel or save draft, never click Confirm. No private-funded route can be meaningfully executed without synthetic funding, which requires a separately approved disposable-chain transaction. Keep all production live registry checks separate.

Close the isolated kit run and Ctrl-C the fixture supervisor after each phase. Keep receipts; do not launch concurrent GUI during manual user acceptance.

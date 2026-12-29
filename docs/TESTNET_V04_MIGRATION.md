# Testnet v0.4 migration checkpoint

Reviewed 2026-12-01 against the upstream `lez_core` module at
[`bffb708`](https://github.com/logos-blockchain/logos-execution-zone-module/commit/bffb7082b15a942055e7f0e0f4f847baa3d37396)
(module version `0.8.0`, pinning LEZ `v0.4.1`). Field's existing Keycard-enabled
module pins `b89e5d24` and LEZ `411adc8f` from the 0.3 line. The release-set
number, LEZ version, and `lez_core` package version are independent.

This is an interface inventory, not a claim that Field builds or operates on
testnet v0.4. The later checkpoints record the core build separately from UI
and runtime validation. Do not update the Nix pins alone. Do not open or rewrite an
existing wallet with the new runtime until a copy and recovery path have been
validated using disposable wallet data.

| Boundary | Current Field call or assumption | Upstream `lez_core` 0.8.0 | Required change |
| --- | --- | --- | --- |
| Create | `create_new(config, storage, password)` | Adds `force_rpc: bool` | Choose and document RPC policy; test the returned mnemonic and storage behavior. |
| Open/switch | `open(config, storage)` with no unlock prompt | `open(config, storage, password, force_rpc)` | Add password entry and an explicit unlock/switch flow. Never persist or log the password. Handle incorrect password and an already-open wallet without losing the current wallet. |
| Storage | Field previously passed a password to LEZ but did not encrypt storage itself | LEZ 0.4 encrypts storage using a password; empty password may leave it unencrypted | Test migration of disposable 0.3 wallets and fresh encrypted wallets, including save/restart/recovery. Never perform an automatic in-place conversion of user data. |
| Transfers | `transfer_public`, `transfer_deshielded`, `transfer_shielded_owned`, `transfer_private_owned` with three arguments | Each adds `fee_params_json` and `dry_run` | Carry fee policy and a dry-run result into the approval review. Revalidate before submission; report reserve, charge/refund, and execution outcome accurately. |
| Keycard | Field calls `wallet_ffi_keycard_*` and patches `transfer_public_keycard` into the old `lez_core` | The current module depends on `core_ffi`, not the old `wallet_ffi`; its public API has no `transfer_public_keycard` | Port signer support against the new FFI and transaction format as a separate workstream. Keep the persisted signer boundary; fail closed until the hardware path is validated. |
| Programs and token codec | Token codec is based on LEZ `v0.2.5-rc2`; Field has no connected token UI | Transaction, fee, actor, and image-ID formats changed in LEZ 0.4 | Reinspect official program ABI and regenerate fixtures before enabling tokens or generic calls. |
| Network identity | A selected sequencer URL is treated as enough context | LEZ `v0.4.1` binds signatures to a zone ID; earlier-chain transactions are refused | Prove target zone identity and wallet sync on the current testnet. Do not replay or reuse pending requests from an old chain. |

The current `fix/keycard-signing-authority` worktree also contains uncommitted
wallet-owned send preparation, restart recovery, and cancellation. Preserve that
state when porting. Submission is disabled in QML. The provider approval
execution path is distinct from the new wallet-origin execution path, and the
UI backend does not yet call the latter.

## Safe implementation order

Each numbered checkpoint is a separate review. Record the focused diff, tests,
observed UI behavior, and unresolved risks before moving to the next one. Keep
transaction submission unavailable until the wallet context and fee review
checks pass. Use disposable wallet data for every migration or live test.

1. Preserve the 0.3 Keycard baseline and separate the uncommitted send work
   into core journal, backend, and QML changes. Keep the QML submission button
   disabled while reviewing those changes. The old core test artifact is not
   fresh validation of a later source change.
2. Bind grants and pending requests to the selected wallet and target zone.
   The current journal is module-instance scoped, and identical pending
   requests can be reused without checking wallet or chain identity. Make
   pre-migration requests ineligible for execution on a new chain.
3. Pin a specific upstream 0.4.1 module revision and inspect its generated
   interface with a clean, disposable build. Port create/open/switch and
   password handling. Open a fresh encrypted wallet, then validate a copied
   0.3 wallet migration without touching original files. Only after those
   checks expose account and balance views on 0.4.
4. Port software native transfers with fee estimation and dry-run review.
   Compare the reviewed request and the submitted request, then wire
   wallet-origin execute/status handling. Cover restart, timeout, and
   indeterminate outcomes before enabling Send.
5. Port the Keycard FFI and signing path against the new transaction format,
   verifying account identity and no software fallback. Keep it unavailable
   until physical-card and restart tests pass.
6. Test public/private account persistence, all four native transfer routes,
   fee reporting, and sequencer interruption on a disposable 0.4.1 testnet
   wallet. Revisit program/token compatibility and provider SDK exposure only
   after the native path is verified. Update the README with observed evidence.

Sources: [LEZ v0.4.0 release notes](https://github.com/logos-blockchain/logos-execution-zone/releases/tag/v0.4.0),
[LEZ v0.4.1 release notes](https://github.com/logos-blockchain/logos-execution-zone/releases/tag/v0.4.1),
[storage encryption change](https://github.com/logos-blockchain/logos-execution-zone/pull/987),
and the upstream module header at the reviewed commit.

## 2026-12-01 checkpoint: preserved send baseline and wallet scope

The October send work is preserved as separate core journal, UI backend, and
QML commits. Send still prepares a request and can cancel it; QML does not
submit. A fresh local helper build ran 153 core tests, the UI backend and
amount codec test suites passed, and the QML account suite passed 7 tests.

Wallet-origin requests written from this checkpoint forward record the
canonical wallet storage path. Reuse, listing, status lookup, cancellation,
and execution require the same open wallet path. Earlier v3 entries have no
scope and are ineligible for those operations; the journal is preserved for
inspection and a later explicit cleanup path.

This is only the wallet-origin path boundary. A storage path can contain a
different wallet after restore, and it does not identify the execution zone.
At this checkpoint, provider requests and grants remained module-scoped.
Before any v0.4 submission, bind both origins and grants to wallet identity
and verified zone ID, quarantine old entries, and test that a replaced storage file cannot
inherit pending authorization. The full module build still needs its
Keycard-enabled generated SDK and Nix daemon; helper and UI tests do not
establish v0.4 runtime compatibility.

## 2026-12-01 checkpoint: provider wallet scope

Grants now use wallet storage path as part of their key. Version 1 grant files
still load, but their empty scope cannot authorize a dApp. Approving a new
grant requires an open wallet. Account reads and all four provider proposal
routes check that same scope; new proposals persist it. Provider request
listing, status, rejection, and execution reject requests from another path
and older unbound journal entries. The core helper suite passes 159 tests,
including round trips and legacy data cases.

Authorized wallet and provider execution requests now return
`zone_identity_unavailable` before signing or submission while the runtime
cannot supply a verified zone ID. This is an intentional migration gate in
this branch; it also disables the older 0.3 provider execution path here.

The scope is only a path boundary, not cryptographic wallet identity. It
cannot detect a different wallet restored over the same storage file or a
zone change at the same endpoint. The reviewed upstream module interface
does not expose a verified zone ID. The next implementation step is to port
the v0.4.1 runtime or add an upstream accessor for wallet identity and zone
ID, then make both mandatory for grants and requests before submission.

## 2026-12-01 checkpoint: unlock contract before runtime port

Field's `wallet_open` and `wallet_switch` interfaces now accept a password.
The UI prompts for it on cold-open, passes it through the backend, and clears
the text field after submission or cancellation. An empty value is allowed
for a legacy unencrypted wallet. While the pinned LEZ 0.3 module remains in
place, Field explicitly rejects a nonempty unlock password with
`wallet_runtime_migration_required`; it never discards one and reports a
successful open. The UI backend suite and 8 QML tests pass.

This does not unlock v0.4 storage yet. The next dependency change should
pin a separate software-only v0.4.1 `lez_core` target, adapt the
create/open/restore signatures, and leave Keycard unavailable in that target.
The old Keycard patch binds to `wallet_ffi`; upstream now uses `core_ffi`.
Port hardware signing after the disposable software wallet lifecycle works.
Keep existing wallet files untouched during that validation.

## 2026-12-01 checkpoint: software-only v0.4 source port

The Field core flake now declares upstream `lez_core` at `bffb708` (module
`0.8.0`, LEZ `v0.4.1`) and removes the legacy Keycard `wallet_ffi` link. The
core source uses upstream's password-aware create/open API, RPC mode, restore
signature, and transfer fee/dry-run arguments. Keycard presence and account
derivation return unavailable; the Keycard execution route fails closed.
This branch keeps the old patch files only as historical implementation
references, outside the new dependency graph.

Wallet create, restore, open, and switch return
`wallet_migration_review_required` before touching storage. Transaction
execution remains gated on a verified
zone ID. `nix-instantiate --parse`, metadata JSON parsing, C++ syntax checking
against a temporary header adapted to the reviewed upstream signatures,
159 core helper tests, and the UI backend suite passed. This is source-level
validation only. The real generated SDK, Nix lock refresh, complete module
build, fresh encrypted wallet create/save/restart/open, incorrect-password
case, and copied 0.3 wallet recovery have not been run. Nix cannot reach its
daemon socket in this sandbox; do not deploy this branch or use real wallet
files until those checks pass.

## 2026-12-01 checkpoint: macOS core build

The refreshed `modules/field_wallet/flake.lock` resolves `lez_core` at
`bffb708` and LEZ at upstream `v0.4.1` revision `3478211`. The macOS Nix
build compiled and linked `field_wallet_plugin.dylib`; its `result` symlink
points to the installed module. The Boost policy and macOS deployment-target
messages in the build log are warnings. This supersedes the prior lock/build
limitation for the core module only. The app bundle, runtime lifecycle,
encrypted storage, copied 0.3 wallet migration, Keycard, and live network
behavior are still unvalidated. The create/restore/open/switch and execution
review gates remain active.

## 2026-12-01 checkpoint: UI lock and simulated checks

The UI flake references `path:../field_wallet`, but its committed lock still
contains the old `nix/lez-core-keycard` input and LEZ `411adc8f`. It does not
establish a UI build against the migrated core. The backend test executable
built and passed using the available Qt 6.9.2 development packages; all 8 QML
checks passed using Qt 6.11.2. Both suites use a simulated transport. No real
wallet or testnet interaction occurred.

The workspace cannot connect to the Nix daemon. A host run of `nix flake lock`
followed by `nix build` produced a UI artifact, but `nix flake lock` did not
update the already-locked `field_wallet` input. The resolved graph still has
`keycard_wallet_ffi`, `nix/lez-core-keycard`, and LEZ `411adc8f`: that build
used the old core. Force an update of the UI's `field_wallet` input on the host
Mac before building again:

```sh
cd modules/field_wallet_ui
nix flake update field_wallet --accept-flake-config
nix build -L --accept-flake-config
```

Review the changed lock before committing it. Confirm the resolved Field core
uses the upstream `bffb708` module and LEZ `3478211` release pin, then inspect
the UI build artifact. The wallet lifecycle and execution gates stay closed.

## 2026-12-01 checkpoint: macOS UI build against migrated core

After `nix flake update field_wallet`, the UI lock resolves the Field core's
upstream `lez_core` at `bffb708` and LEZ at `3478211` (`v0.4.1`). The old LEZ
`411adc8f` and Keycard FFI input are absent from the resolved graph. The host
Nix build installed `field_wallet_ui_plugin.dylib`, its replica factory, and
the QML view in `logos-field_wallet_ui-module`. Linker deployment-target
messages are warnings. This verifies the UI module build, not an app launch or
a real wallet lifecycle. The lifecycle and execution review gates remain active.

## 2026-12-01 checkpoint: disposable-root lifecycle gate (gate 3)

Create, restore, open, and switch no longer refuse unconditionally. They stay
closed (`wallet_migration_review_required`) unless the module process sees
`FIELD_WALLET_V04_DISPOSABLE_ROOT`, set to an absolute path of a real directory
(not a symlink) holding a regular file `.field-wallet-v04-disposable`. The
first line of that file must be `field-wallet-v04-disposable`. With that root
set, every config and storage path a lifecycle call would touch must resolve
strictly inside it after following existing symlinks. If one does not, the
call returns `wallet_outside_disposable_root` before writing a file or calling
LEZ `open`. The root and marker are re-read on each call. `wallet_status`
reports `lifecycleMode` as `closed`, `disposable_validation`, or `verified`.
`wallet_lifecycle_verified_` is still `false`, and execution still returns
`zone_identity_unavailable`.

Validation: 167 core helper tests pass (159 existing plus 8 new gate tests).
They cover a missing, relative, or unmarked root, a wrong or symlinked marker,
a symlinked root, `..` escapes, sibling-prefix paths, and symlinks inside the
root that point outside it. These helper tests were built with g++ 11 on
Linux against a minimal local stand-in for `logos_test.h`, not the Logos SDK
harness. `field_wallet_module.cpp` type-checks with `-Wall -Wextra` against
stand-in SDK headers. The real macOS Nix module build, an app launch, and
the propagation of the variable into the module process have not been run.

Disposable lifecycle checks still to run on the host (never against real
wallet files):

1. Create the root and marker, for example
   `mkdir -p ~/fw-v04-disposable && printf 'field-wallet-v04-disposable\n' > ~/fw-v04-disposable/.field-wallet-v04-disposable`.
   Point LEZ's wallet directory inside it and export the variable for the app
   that launches the module. Confirm `wallet_status` reports
   `disposable_validation` and a `storagePath` inside the root. If that path is
   outside the root, lifecycle calls must fail with
   `wallet_outside_disposable_root`.
2. Fresh encrypted wallet: create with a password, save, restart, and open it
   with the correct password. Then confirm that an incorrect password fails
   and leaves the wallet closed. Confirm that switching while another wallet
   is open reports `wallet_switch_requires_restart`.
3. Copied 0.3 wallet: copy a disposable 0.3 `config.json` and `storage.json`
   into the root with `cp`, recording checksums of the source files first.
   Open the copy (an empty password for an unencrypted 0.3 wallet), save,
   restart, and reopen. Confirm that the source checksums are unchanged.
4. Record the results here. Only after steps 2 and 3 pass, consider setting
   `wallet_lifecycle_verified_` and exposing account and balance views on 0.4.

The zone half of gate 2 is still open. The reviewed upstream interface
exposes no verified zone ID, so grants and requests are still bound only by
storage path.

## 2026-12-01 checkpoint: native macOS Phase 1 results

Host: macOS 27.2.1 arm64, Determinate Nix 3.22.5 (Nix 2.35.2), HEAD `3ddf9d7`.

| Check | Result |
| --- | --- |
| Core module `nix build` | Passed; includes the disposable-root gate. |
| UI module `nix build` | Passed. |
| UI backend suite (Qt 6.9.2, native) | 1/1 ctest passed. |
| Send amount suite (native) | 1/1 ctest passed. |
| Core `.#unit-tests` | Failed in an upstream dependency, before Field tests ran. |
| UI `.#ui-dev` bundle | Failed on the same upstream dependency. |
| QML account suite | Failed to load the view (test environment, below). |

Both failed builds stop at `logos-execution-zone-core-ffi-deps-0.1.0`. The
`risc0-sys` 1.5.1 build script compiles Metal kernels and fails because the
Xcode Metal Toolchain is missing (`xcodebuild -downloadComponent
MetalToolchain`). The target needs the full `logos-lez_core-module` runtime
(core module and UI builds only need its headers). It is built locally because
Nix rejects the Logos cache substitutes for `lez_core-module-lib`, `core-ffi`,
and the Logos SDK: they are not signed by a key in the daemon's
`trusted-public-keys`, and the flake's `extra-trusted-public-keys` does not
take effect on this host. Fixing either host prerequisite (trust the Logos
cache key, or install the Metal Toolchain) unblocks both targets. Field code
is not involved.

The QML failure is the test harness. The dev shell's `qmltestrunner` is not
Qt-wrapped and searches only `<qtdeclarative>/bin/qml`, so `QtQuick.Controls`
and `QtQuick.Layouts` are "not installed" and `Wallet.FieldWalletView` is
unavailable. `modules/field_wallet_ui/tests/run-native-tests.sh` passes the
real import directories.

`nix flake update field_wallet` left the UI lock byte-identical. The UI's
`field_wallet` input is a relative `path:` input with no narHash, so it always
evaluates the current core source. The lock still resolves `lez_core`
`bffb708` and LEZ `3478211`, with no `411adc8f` or Keycard nodes.

Config schema defect found by tracing LEZ v0.4.1 `lez/wallet/src/config.rs`:
`WalletConfig` requires one `sequencer` object and ignores unknown keys, while
Field wrote the 0.3 `sequencers` array. Field-created configs would fail to
parse. Fixed in `walletConfigForV04` (5 helper tests, 172 total). A copied 0.3
wallet's own `config.json` still has the 0.3 shape and will not open on v0.4
until its copy is converted; Field's open path does not rewrite configs.

`~/.field-wallet-basecamp-test-20260929-211033` is a Basecamp sandbox HOME
(staged UI plugin, Logos Storage node data, logs). Phase 1 found no
`config.json`/`storage.json` wallet pair within four levels. A deeper names-only
search is part of the rerun. No disposable 0.3 wallet is confirmed yet.

### Upstream zone identity (LEZ `3478211`, `lez_core` `bffb708`)

- A zone ID is `SHA-256("/LEZ/v0.4/GenesisZone" || channel_id || genesis_block_hash)`
  (`lez/chain_state/src/apply.rs`, `genesis_zone`). A re-genesis on the same
  channel produces a new zone, so old signatures do not replay.
- The sequencer serves JSON-RPC `getZoneId` (`lez/sequencer/service/rpc`),
  returning the head state's zone as 32 bytes hex.
- The wallet signs for `WalletConfig.zone_id` when set; otherwise it uses the
  sequencer's `getZoneId` ("Unset, the sequencer's is trusted",
  `lez/wallet/src/lib.rs` `zone()`).
- Neither `core_ffi.h` nor the `lez_core` 0.8.0 module API exposes a zone,
  channel, or genesis getter to Field. The only config accessor is
  `get_sequencer_addr`.
- The pinned source publishes no testnet zone ID. `networks/testnet.json` is a
  sequencer operator template: its `channel_id` (`0101…01`) matches the local
  and docker configs, and the genesis hash exists only after the chain starts.

Conclusion: `getZoneId` is asserted by the endpoint, not independently
verified. The authoritative binding upstream supports is pinning `zone_id` in
the wallet config, which makes LEZ refuse to sign for any other zone. Field
still needs an out-of-band verified value to pin, such as a published testnet
zone ID or a cross-check of `channel_id` and the genesis hash against Bedrock.
Until that source is chosen, `verified_zone_id_` stays empty and execution
stays closed.

## 2026-12-01 checkpoint: native rerun passes

The focused rerun on the same host (HEAD `d58cd3d` plus the QML runner, since
committed as `dee7cce`) passed every target:

| Check | Result |
| --- | --- |
| Core module `nix build` | Passed (includes the v0.4.1 config schema fix). |
| Core `.#unit-tests` | Passed: **172/172** in the Logos test harness. |
| UI `.#ui-dev` standalone bundle | Passed; `run-logos-standalone-ui` installed. |
| QML account suite (`run-native-tests.sh qml`) | Passed: **8/8**, Qt 6.9.2. |

The `lez_core` runtime was **built locally, not substituted**. The Metal
Toolchain is now installed, and `core-ffi-deps` (`risc0-sys` with Metal
kernels), `core-ffi`, `lez_core-module-lib`, and `logos-lez_core-module` were
all built on the host. Nix still printed "ignoring substitute ... not signed by
any of the keys in 'trusted-public-keys'" for `lez_core-module-lib`,
`core-ffi`, and `core-ffi-deps` from `cache.nix.logos.co`.

The rerun preflight reported `host prerequisite: cache` because its check
found the Logos key string in `nix config show trusted-public-keys` and was
tested before the Metal check. That check proved configuration, not
substitution. The daemon nevertheless rejected those cache paths' signatures,
so the build fell back to the local Metal toolchain. The signing key on the
cache's narinfo is checked in Phase 2. The rerun scripts now report both
prerequisites instead of choosing one.

The deeper names-only search of `~/.field-wallet-basecamp-test-20260929-211033`
found only staged Basecamp plugins (`field_wallet_ui`, `lez_wallet_ui`), a
`field_wallet` module, a 0.3 `lez_core` `libwallet_ffi.dylib`, an empty
`module_data/field_wallet`, and Logos Storage data. It contains no
`storage.json`, so it is **not a v0.3 wallet fixture**. Copied-0.3 migration
validation is deferred until a disposable 0.3 wallet exists. Fresh v0.4
lifecycle validation does not depend on it.

## 2026-12-01 checkpoint: Phase 2 launch, isolation gap found before any wallet action

The standalone `ui-dev` app launched from HEAD `befb9ba` with `HOME` and
`FIELD_WALLET_V04_DISPOSABLE_ROOT` pointed at a marked disposable root.

- **Environment propagation: confirmed.** `ps -E` showed
  `FIELD_WALLET_V04_DISPOSABLE_ROOT` and the disposable `HOME` in the
  launcher and in every spawned host: `capability_module`, `modules_state`,
  `lez_core`, `field_wallet` (`logos_host`), and `field_wallet_ui` (`ui-host`).
  All modules loaded and the UI plugin came up.
- **Filesystem isolation: failed for host persistence, so no wallet was
  created.** The host logged `Session directory:
  "~/Library/Application Support/Logos/LogosStandalone"`. On macOS, Qt's
  application-data location ignores `$HOME`. Each module's
  `instancePersistencePath()`, and with it `lez_core`'s `wallet_dir()`
  (`<instance persistence>/wallet`), therefore resolves outside the
  disposable root. Field's gate would refuse create/restore/open/switch there
  with `wallet_outside_disposable_root`. No lifecycle action was attempted.
  Whether this launch modified files in the real session directory is checked
  by the post-run step when the app exits.
- **Fix (launch configuration, no code change):** `logos-standalone-app`
  accepts `--user-dir <dir>` ("Session data directory; isolates module state
  for this instance") and reads `LOGOS_USER_DIR`. `run-field-wallet` forwards
  extra arguments. The Phase 2 script now launches with
  `--user-dir <root>/session` and `LOGOS_USER_DIR`, and kills the app before
  any wallet action unless the logged session directory is inside the root.
  `logos_host` receives the per-module path as `--instance-persistence-path`.
- **Logos cache signatures:** the narinfo for `core-ffi` and
  `lez_core-module-lib` carries `Sig: public:...`. The configured key named
  `public` exactly matches the flake's key (it comes from
  `/etc/nix/nix.custom.conf`, and the operator account is a trusted user), yet Nix rejects
  those paths as unsigned by a trusted key. There is no narinfo for
  `core-ffi-deps`. Likely causes: the cache now signs with a different
  key under the same name, or the running daemon has not reloaded
  `nix.custom.conf`. Local Metal builds make this non-blocking.

## 2026-12-01 checkpoint: isolated relaunch and fresh encrypted wallet (manual UI)

**Isolation.** The relaunch used `--user-dir <root>/session` and
`LOGOS_USER_DIR`. The host logged its session directory inside the
disposable root, and all module data (`capability_module`, `modules_state`,
`lez_core`, `field_wallet`) was created under `<root>/session/module_data/`.
`lez_core`'s `wallet_dir()` resolved to
`<root>/session/module_data/lez_core/<instance>/wallet`.

**Earlier unisolated launch (17:56).** A read-only listing of the real
`~/Library/Application Support/Logos/LogosStandalone` showed one change: an
empty `module_data/lez_core/<instance>/wallet/` folder, created at startup by
`wallet_dir()`. Existing wallets there (`wallets/main`, `wallets/switchtest`)
kept their October timestamps. No wallet file was written, consistent with
the gate refusing every lifecycle call outside the root. Those wallets are
real development data, not disposable fixtures, and were not used.

**Fresh encrypted wallet.** In the Field UI the operator created the default
wallet with a throwaway password and a blank sequencer (Logos testnet), then
confirmed the recovery phrase backup. The phrase and password were not
written to any log, file, or screenshot.

- Result: wallet open, "Field core connected", `Accounts (2)` (1 public,
  1 private, initialized by LEZ), LEZ balance `0`, no activity. Send stays
  preparation-only; execution is still closed by `zone_identity_unavailable`.
- Files: only `config.json` (205 B) and `storage.json` (11,456 B) appeared in
  the disposable `lez_core` wallet folder. The recovery-pending marker was
  removed after confirmation. The redacted app log gained no lines and no
  redactions.
- Config: the v0.4.1 shape written by `walletConfigForV04`. It has
  `sequencer.sequencer_addr = https://testnet.lez.logos.co`, no `sequencers`
  array, no `zone_id`, and Field's poll settings. LEZ parsed it and created
  the wallet. This validates the schema fix at runtime.
- Storage encryption (structure only; values not read): a JSON envelope
  `{version, kdf{salt, memory_kib, iterations, parallelism}, nonce,
  ciphertext}`. The ciphertext is 11,248 hex characters at 4.0 bits/char, and
  no key-material field names occur in plaintext.

A balance of `0` for a new public account comes back without error. That
does not alone prove sequencer reachability, because LEZ returns a default
account for unknown IDs. The connectivity check follows.

### Observed testnet identifiers (2026-12-02T02:13:24Z)

Read-only JSON-RPC against `https://testnet.lez.logos.co` (resolved
`65.21.205.58`) from the host:

| Method | Result |
| --- | --- |
| `checkHealth` | `null` (healthy) |
| `getSequencerStatus` | `online`, height `1483`, `isOurTurn: false` |
| `getLastBlockId` | `1483` |
| `getChannelId` | `0404040404040404040404040404040404040404040404040404040404040404` |
| `getZoneId` | `52a0e23142834d7fd34215a14622015982d3c0b2e5c0252a74addf9bb6671bcb` |

These are **observed values asserted by the endpoint, not independently
verified trust anchors**. Field does not pin or trust them, and
`verified_zone_id_` stays empty. The channel ID differs from the `0101…01`
template in the pinned `networks/testnet.json`, which confirms that file is
not the deployed testnet's identity.

Wallet connectivity is **not yet passed**. At the time of the RPC check the
`lez_core` host process had no open TCP sockets, so these results show
only host-to-sequencer reachability. Wallet-originated requests are measured
next with a per-process socket and byte watcher during reopen and balance
retrieval.

## 2026-12-01 checkpoint: restart, wrong-password rejection, reopen, wallet connectivity

The app was relaunched twice into the same disposable root
(`--user-dir <root>/session`, `ISOLATION OK` both times) with the per-process
network watcher running. The operator drove the UI.

**Wrong password (22:46:36).** The UI showed `open: wallet_open_failed` and
stayed on the wallet chooser with the wallet closed. `lez_core` logged
`open: wallet_ffi_open FFI error 25`. The line before it contained a sensitive
keyword and was replaced with `[REDACTED line: sensitive keyword]` before
reaching disk.

**Correct password.** The same wallet reopened after a full app restart with
`Accounts (2)` (1 public, 1 private), the same public account ID as at
creation, and balance `0`. The encrypted `storage.json` and `config.json`
SHA-256 checksums were identical before Step 3, after the wrong-password
attempt, and after reopening; no other file in the root changed. This shows
encrypted persistence across restart, and that a rejected unlock writes
nothing.

**Wallet-originated network traffic: passed.** The `lez_core` `logos_host`
process (not the shell or UI) held `TCP <LAN address>:* -> 65.21.205.58:443
ESTABLISHED`: 23 samples in the first relaunch and 118 in the second.
`65.21.205.58` is the address `testnet.lez.logos.co` resolved to in the
netcheck. `nettop` counted about 4.7 KB in and 604 B out for that process.
The connection first appeared after a successful unlock (22:46:52, after the
22:46:36 rejection) and was present while the balance was displayed. TLS
hides individual RPC calls, so balance retrieval is shown by the UI value
together with this traffic, not by per-request capture. A new public account's
balance of `0` is consistent with an unfunded account.

**Result logging.** `d6ff9d9` adds allowlisted, non-secret result lines to
the UI backend. They did not appear in these runs: on macOS, Qt writes `qInfo`
to unified logging unless `QT_FORCE_STDERR_LOGGING=1`. The launch script now
sets it for later steps. Validation: UI backend suite (including a
no-secrets log test) passed, QML 8/8, `ui-dev` rebuilt.

Remaining in this gate: seed restoration into a named wallet and switching
between wallets. Copied-0.3 migration stays deferred, because no disposable
0.3 fixture exists.

## 2026-12-01 checkpoint: seed restoration into a named wallet

After an isolated relaunch (`ISOLATION OK`, same disposable root), the
operator used **Import wallet** with the name `restoretest`, the recovery
phrase recorded at creation, a new throwaway password, and a blank sequencer.

- **Deterministic restore: passed.** `restoretest` opened with
  `Accounts (2)` (1 public, 1 private) and the same public account ID as the
  original wallet (`5c79098f…b9922c`), balance `0`.
- **Chain sync over the wallet's own connection: passed.** `lez_core` logged
  "Syncing to block 1666 … Synced to block 1666 in 32.3 s", then synced to
  1667 and cleaned up its trees. Its `logos_host` process held
  `TCP -> 65.21.205.58:443` (127 samples) and received about 2.97 MB and sent
  9.3 KB in that window. This is wallet-originated testnet traffic tied to a
  wallet operation.
- **Files, all inside the root:**
  `<root>/session/module_data/lez_core/<instance>/wallet/wallets/restoretest/`
  holds `config.json` (205 B, v0.4.1 schema, testnet sequencer, no
  `zone_id`), `storage.json` (11,450 B, the same encrypted envelope
  `{version, kdf, nonce, ciphertext}`), and `storage.nullifiers` (6,668 B).
  The original wallet's checksums were unchanged.
- **`storage.nullifiers` is plaintext.** It is LEZ's spent-nullifier cache
  (`lez/wallet/src/storage/spent_nullifiers.rs`): per synced block, a 4-byte
  count followed by 32-byte nullifiers. Here it is 1,667 zero counts. It holds
  public chain data, not key material, but it is unencrypted wallet metadata
  next to the encrypted store.
- **No secrets in logs:** the redacted app log had no redactions and no
  phrase or password.

**UI defects found:**

1. The busy overlay said "Creating wallet…" during import. `runOperation`
   clears `operationLabel` about 60 ms after dispatch, and the overlay then
   fell back to a hard-coded "Creating wallet…" for the rest of the
   asynchronous restore (~35 s).
2. The recovery phrase stayed visible during import. The import action read
   the fields inside the deferred operation, and the overlay is translucent
   (`#cc0b0d10`), so the phrase remained legible behind "Creating wallet…" for
   the whole restore. An operator screenshot captured it.
   **The phrase for this disposable wallet is therefore exposed. The wallet
   and `restoretest` must never be funded or reused.**

Both are addressed in the next commit, pending its native QML test.

## 2026-12-01 checkpoint: wallet switching across restart

Two isolated launches into the same disposable root (`ISOLATION OK`; the
disposable-root variable reached the `lez_core` and `field_wallet` hosts).

**Switch while a wallet is open (refused, as designed).** With `restoretest`
open, the operator chose LEZ Wallet from the wallet menu. The chooser marked
LEZ Wallet **Restart required** and kept `restoretest` as **Current**, with
its accounts unchanged. LEZ keeps one live wallet handle per module instance
and has no close operation, so Field returns `wallet_switch_requires_restart`
instead of pretending to switch. All five wallet files (both wallets'
`storage.json`/`config.json` and `restoretest`'s `storage.nullifiers`)
were byte-identical before and after. The post-run check found no
modified files under the real user directories, and the redacted log had no
redactions.

**Restart into the other wallet: passed.** After quitting and relaunching,
the operator opened LEZ Wallet directly with its own password. It loaded with
`Accounts (2)` (1 public, 1 private), the same public account
(`5c79098f…b9922c`), and balance `0`; the wallet menu read LEZ Wallet. File
checksums were unchanged and no new files appeared. The `lez_core` host
connected to the testnet sequencer (`-> 65.21.205.58:443`, 50 samples) from
the moment the wallet opened.

**Observations:**
- Both wallets derive from the same seed, so they show the same public account.
  This is the expected result of the restore test, not cross-wallet leakage.
- The allowlisted result lines from `d6ff9d9` still did not appear with
  `QT_FORCE_STDERR_LOGGING=1`: the standalone host forwards output from
  `logos_host` modules (`[out] [lez_core] …`) but not from `ui-host`, where
  the UI backend runs. Next: emit the same allowlisted outcomes from the
  `field_wallet` core module, whose output is forwarded.
- `FieldWalletView.qml:2368` logs `TypeError: Cannot read property
  'keycardAccountId' of null` when the backend is not yet attached. It is
  harmless; it is fixed with a null guard in the next UI commit.

**Gate 3 status.** Disposable v0.4 lifecycle checks are complete for fresh
wallets: encrypted create, wrong-password rejection, reopen after restart,
deterministic seed restore with testnet sync, account discovery, balance
retrieval over the wallet's own connection, and refused in-session switching
with switching across restart. Still open before lifting the lifecycle gate:
copied-0.3 migration (no disposable fixture), reviewer sign-off on this
evidence, and a decision on `storage.nullifiers` being plaintext.
`wallet_lifecycle_verified_` stays `false`; Send and execution stay closed.

## Gate 3 sign-off proposal: fresh v0.4 software wallet lifecycle

**Scope.** LEZ v0.4.1 software-only wallets created or restored by Field,
exercised in disposable mode on native macOS (standalone `ui-dev` host,
`--user-dir` confined to a marked root). Not in scope: Keycard, legacy
v0.3 wallets, transaction submission, provider execution.

### Evidence (checkpoints above)

| Requirement from gate 3 | Result | Checkpoint |
| --- | --- | --- |
| Pin and build upstream 0.4.1 module | `bffb708` / LEZ `3478211`; core, UI, `ui-dev` build; core 177/177, UI backend pass, QML 9/9 | native reruns |
| Port create/open/switch and password handling | Password-aware API; unlock prompt; wrong password rejected without writes | restart / wrong-password |
| Fresh encrypted wallet | KDF + nonce + ciphertext envelope; v0.4.1 config accepted by LEZ | fresh encrypted wallet |
| Persistence across restart | Same accounts after restart; checksums unchanged | restart / reopen |
| Restore | Same seed gives the same public account; 1,667-block testnet sync | seed restoration |
| Switching | Refused in-session (`wallet_switch_requires_restart`); works across restart | wallet switching |
| Account and balance views on 0.4 | Discovery and balance over the `lez_core` process's own testnet connection | connectivity |
| Original files untouched | All runs isolated; one empty `wallet/` folder in the real session dir from the single unisolated launch | isolation checkpoints |
| Copied 0.3 wallet migration | **Not validated; explicitly unsupported** | below |

### Legacy v0.3 wallets: unsupported

No disposable v0.3 wallet fixture exists, so no migration path has been
validated. Field therefore refuses them explicitly: `wallet_open` and
`wallet_switch` return `legacy_wallet_unsupported` when the wallet's
`config.json` has the 0.3 shape (`sequencers` array, no `sequencer` object),
before LEZ is called and before any file is touched. Field never converts
or rewrites a legacy wallet in place (validated natively with the core
suite, 177/177). Lifting this requires a disposable 0.3
fixture, a copy-based migration that leaves originals byte-identical, and
its own checkpoint.

### Privacy and integrity of the plaintext nullifier cache

LEZ v0.4.1 writes `storage.nullifiers` next to the encrypted
`storage.json` (`lez/wallet/src/storage/spent_nullifiers.rs`). During sync
it appends, for every block, a 4-byte count followed by every nullifier spent
on chain in that block (`spent_in(&block)`). It is not filtered to the
wallet's own notes, and it is neither encrypted nor authenticated.

- **Content.** Only public chain data. The cache does not by itself reveal
  which nullifiers belong to the wallet, any key, address, balance, or note.
- **What it reveals at rest.** It shows that a LEZ wallet exists in that
  folder and has synced; its record count equals the last synced block, and
  file size and mtime track sync activity. Someone with read access to the
  folder learns usage and sync timing, not holdings.
- **Integrity.** Anyone who can write the folder can add nullifiers, making
  the wallet treat unspent notes as spent (a hidden balance or denial of
  service), or truncate it to force a rescan. This cannot move funds or
  reveal keys, but it can mislead the balance view until a resync. LEZ
  re-reads the cache on open and does not authenticate it.
- **Field's position.** The file stays where LEZ puts it; Field does not
  log or read it. Before any non-disposable release: document it in user-facing
  backup guidance (copy it, but it holds no secrets); treat the wallet folder
  as sensitive for metadata; and raise authenticated or encrypted storage of
  the cache with upstream. This is accepted for gate 3 as a known metadata
  exposure, not a key or funds exposure.

### Diagnostics

Outcome logging is opt-in through `FIELD_WALLET_DIAGNOSTICS` (`basic`:
codes only; `metadata`: plus wallet name, account count, balance), in the
core module (forwarded by the Logos host) and the UI backend. It is off by
default. Paths, account IDs, mnemonics and passwords are never logged at any
level.

### What sign-off unlocks, and what stays locked

Signing off gate 3 means fresh v0.4 software wallets have a validated
lifecycle. It does **not** flip anything by itself:

- `wallet_lifecycle_verified_` stays `false` in this branch. Enabling
  lifecycle operations outside the disposable root is a separate, reviewed
  change, and must keep the legacy refusal.
- Send stays preparation-only, and execution stays behind
  `zone_identity_unavailable` until gate 2 (authoritative zone binding) and
  gate 4 (fee review, dry run, reviewed-vs-submitted check, uncertain-outcome
  handling) pass.

### Reviewer checklist

- [ ] Evidence above is sufficient for fresh software wallets.
- [ ] Nullifier cache exposure accepted as metadata-only for now.
- [ ] Legacy v0.3 stays refused until a fixture-based migration checkpoint.
- [ ] The follow-up change enabling lifecycle outside disposable mode is
      scheduled as its own review.

## Gate 4 start: fee review, dry run, and execution outcomes

**Upstream contract (lez_core 0.8.0, `bffb708`).** Every native transfer
takes `fee_params_json` (`""` for wallet defaults, or any of `gas_limit`,
`max_fee`, `tip`, `headroom_blocks` as decimal strings, `payer`,
`refund_to`, `payer_is_public`, `allow_revert`) and `dry_run`. Every result
is `{success, tx_hash, error, is_dry_run, dry_run, fee}`:

- `dry_run`: `null` on a real send; on a dry run, a report with `fee_state`,
  `cycles`, `fee_at_head`, `reserve_at_head`, `wire_bytes`,
  `revert_reason`, `headroom_blocks`, `exec_ceiling`, `stor_ceiling`,
  `headroom_reserve`, `claims`, `swept`.
- `fee`: public `{kind, payer, gas_limit, tip, max_fee}`, private
  `{kind, payer, reserve, tip, refund_to}`, or `null`. The surplus over the
  fee settled at inclusion is refunded.

Field still calls every transfer with `"", false` (wallet defaults, no dry
run). Execution remains closed by `zone_identity_unavailable`.

**First increment: `fee_review.h` (pure, tested, not yet wired).**
- `parseFeeReview` accepts only a successful dry run. It refuses a result
  with a transaction hash (`fee_review_has_tx_hash`), a non-dry-run, an
  error, a revert reason, a missing or malformed fee, or a missing report.
  Amounts must be u128 decimals.
- `maxCharge` is what the user is shown as the most they can pay: public
  `max_fee`, private `reserve`.
- `pinnedFeeParamsJson` fixes the reviewed fee for submission (public:
  `payer`, `tip`, `gas_limit`, `max_fee`; private: `payer`, `tip`,
  `headroom_blocks`, `refund_to`), so LEZ cannot re-estimate higher.
- `checkSubmittedFee` requires the same kind, payer, tip, gas limit and
  refund target, and a chargeable maximum no higher than reviewed.
- `classifyExecutionOutcome` reports Accepted only for success with a hash
  and no error, and Rejected only for an explicit pre-broadcast failure with
  no hash. A transport error, an unparseable result, a hash with an error,
  or success without a hash is Indeterminate and is never retried
  automatically.

**Next increments (submission stays locked throughout):**
1. Persist the fee review with the prepared request (journal schema bump;
   pre-review requests become ineligible for execution).
2. Add a wallet-origin `wallet_review_transfer` that runs the dry run for the
   exact prepared request, stores the review, and shows `maxCharge`,
   `fee_at_head`, the tip and the payer in the Send review screen.
3. Execution path: re-run the dry run immediately before submission and
   refuse if the review would change. Submit with `pinnedFeeParamsJson`,
   run `checkSubmittedFee` on the declared fee, and map
   `classifyExecutionOutcome` onto the existing
   `Succeeded`/`ExecutionFailed`/`Indeterminate` journal states.
4. Status handling for Indeterminate and Accepted: poll by hash
   (`poll_transaction_status` / receipt), restart recovery, and a
   timeout that remains Indeterminate rather than failing.
5. Unlock order: gate 2 zone pinning first, then the gate 4 end-to-end
   checks on a disposable funded testnet account, then a reviewed change that
   enables Send.

## 2026-12-02: Gate 3 approved (fresh v0.4 software wallets)

The project owner approved gate 3 for the **fresh v0.4 software wallet
lifecycle**, on the evidence in the sign-off proposal above. Conditions of
the approval:

- **Legacy v0.3 wallets stay explicitly unsupported.** `wallet_open` and
  `wallet_switch` keep returning `legacy_wallet_unsupported` for 0.3-shaped
  configs. Any future migration needs a disposable fixture, a copy-based
  path that leaves originals byte-identical, and its own gate.
- **The plaintext nullifier cache is accepted for experimental testnet
  validation only.** Upstream concerns to raise with LEZ before any
  non-experimental release:
  1. *Privacy:* `storage.nullifiers` is unencrypted next to the encrypted
     `storage.json`. Its size and record count disclose wallet presence, the
     last synced block, and sync timing to anyone who can read the folder.
  2. *Integrity:* it is unauthenticated and re-read on open. A writer can add
     nullifiers so unspent notes look spent (hidden balance, denial of
     service) or truncate it to force a rescan. It cannot move funds or
     reveal keys.
  3. *Request:* encrypt or MAC the cache under the storage key (or derive it
     at runtime), and verify it against chain state on open.
- **Unchanged locks.** `wallet_lifecycle_verified_` stays `false` in this
  branch. Lifecycle outside disposable mode is a separate reviewed change.
  Send stays disabled until gate 2 (authoritative zone binding) and gate 4
  end-to-end execution validation pass.

## 2026-12-02 checkpoint: Gate 4 review, pinned execution and polling (submission still locked)

**Contract review of `fee_review.h` before wiring** (against
`lez_core_ffi_marshalling.cpp` and `core_ffi.h`) found and fixed:
`success` was not required for a dry run; payer selection was pinned for
public transactions, where upstream ignores it (it applies to
privacy-preserving sends, which may also declare a public fee); a public
`max_fee` below `reserve_at_head` was not refused; and u64 fields were
only bounded at u128.

**Implemented:**

- **Journal v5.** Each request can carry its fee review; a tampered review
  rejects the journal. Requests from v4 and earlier have none and cannot
  execute. A new `Included` status is valid only in v5.
- **`wallet_review_transfer(requestId)`** dry runs the exact pending wallet
  request and stores the review. A dry run that returns a hash is recorded
  as indeterminate.
- **Execution path** (unreachable while `zone_identity_unavailable` is
  enforced): requires a stored review; re-runs the dry run and refuses
  with `fee_review_changed` if kind, payer, tip, gas limit or refund
  target change or the chargeable maximum rises; submits with the pinned
  parameters; Accepted → `Succeeded`, Rejected → `ExecutionFailed`,
  anything ambiguous → `Indeterminate`. An accepted send whose declared fee
  differs from the review is recorded as indeterminate
  (`submitted_fee_mismatch`). The old path marked a failed result
  `ExecutionFailed` even when it carried a hash; that is gone.
- **`wallet_poll_transaction(requestId)`** polls a submitted or hash-bearing
  indeterminate request with `poll_transaction_status`. Only a positive
  poll changes state (to `Included`). `false` means "not found or query
  failed" upstream and changes nothing. Hashless indeterminate requests
  are never resolved automatically. Restart recovery is unchanged:
  `Executing` requests load as `Indeterminate`.
- **UI.** The Send review screen can run "Review fee" and shows the maximum
  fee, the fee at current state, the tip and the payer, with a note that
  any surplus is refunded. "Submission not enabled" remains disabled.

**Validation (native macOS):** core 192/192 (including adversarial tests for
malformed fees, low caps, reverts, stale and changed reviews, changed
payers, exceeded limits, tampered journal reviews and ambiguous outcomes),
UI backend suite (4 fee-review tests), QML 9/9, and the `ui-dev` build
compiling the new core methods against the generated SDK. The review and
poll paths have not yet run against testnet.

**Known limits and open items:**

1. Inclusion is not success: `poll_transaction_status` reports presence
   only. Receipts (`getTransaction`) need an embedded sequencer and are not
   reachable from the wallet client in lez_core 0.8.0. Ask upstream for a
   wallet-side receipt query.
2. Whether a public `max_fee` includes the tip is to be confirmed end to end.
   The UI labels it "Maximum fee" and shows the tip separately.
3. The UI does not yet poll submitted or indeterminate requests, or list
   them after restart with a poll action.
4. No live dry run yet: the next runtime step is a disposable-root session
   that prepares a send and runs "Review fee" against testnet. An unfunded
   account is expected to fail review (`fee_review_dry_run_failed`), which
   is itself a useful check. A funded disposable account is needed to see a
   successful review.
5. Unlock order is unchanged: gate 2 zone pinning, then gate 4 end-to-end on
   a disposable funded testnet account, then a reviewed change that enables
   submission.

## 2026-12-02 checkpoint: live unfunded dry run against testnet

The rebuilt app (`24407f6` failure-code mapping) ran in the disposable root
with `FIELD_WALLET_DIAGNOSTICS=basic`. The operator opened LEZ Wallet
(unfunded, burned test wallet) and prepared a public send of 1 base unit to a
placeholder recipient (`bb…bb`). They then ran **Review fee**.

- UI: "Prepared and verified · Request 1 · Pending · Software signing", then
  `review: fee_review_insufficient_funds`. "Submission not enabled" stayed
  disabled.
- Log chain: `op=prepare_public_transfer ok=true`, then `lez_core`
  `[ffi] Transfer failed: InsufficientFundsError` and
  `transfer_public: wallet FFI error 12`, then
  `op=review_transfer ok=false code=fee_review_insufficient_funds`. No
  redactions; diagnostics carried codes only.
- No broadcast: the journal (`transactions.json`, version 5) holds one
  wallet-origin request in `pending`, with `feeReview: null` and an empty
  result. No `tx_hash` appears anywhere.
- The `lez_core` process kept its connection to the testnet sequencer
  throughout (228 socket samples), so the simulation was evaluated against
  live chain state.

This validates the live dry-run path, the upstream failure shape (failed dry
runs report `is_dry_run: false` with the FFI error text), Field's specific
error mapping, and the guarantee that a failed review attaches nothing and
leaves the request pending. A successful review needs a newly created,
never-exposed disposable wallet funded on testnet. The burned test wallets
must not be funded.

## 2026-12-02 checkpoint: wallet history, Activity panel, Gate 2 pin, execution hardening

Submission remains closed. PR #2 remains unmerged.

### Wallet history and Activity panel (`884a6e1`, `ad8376d`, `9c3d10a`)

- `wallet_list_transactions` returns scoped request summaries from the v5
  journal; the UI backend rejects the whole list on any malformed entry.
- The Activity panel lists requests newest first and survives restarts. Labels:
  pending "Prepared · not submitted" (plus "fee reviewed"), submitted
  "Submitted · waiting to appear on chain", included "On chain · outcome not
  verified", rejected "Rejected", failed "Not sent", indeterminate "Unknown
  outcome · do not resend". Inclusion is never shown as success, because
  `poll_transaction_status` reports inclusion only.
- Chain status checks run only from a per-row "Check status" action, one at a
  time. Natively validated: UI backend, 12/12 QML, `ui-dev`.

### Gate 2: independently verified testnet zone pin

Upstream derivation: the genesis block is LEZ `block_id` 1; its hash is
`SHA-256("/LEE/v0.3/Message/Block/" ‖ 8 zero bytes ‖ borsh(HashableBlockData))`;
the zone is `SHA-256("/LEZ/v0.4/GenesisZone" ‖ channel_id ‖ genesis_hash)`.
The sequencer inscribes every block, genesis included (bundled with channel
creation), on its L1 channel as `borsh(Block)`.

Verification (`.v04-validation/lez_genesis_from_l1.py`, read-only, resumable)
on the operator's own Bedrock node, which runs no LEZ software:

- scanned immutable L1 blocks descending from LIB slot 4659978 via
  `/cryptarchia/blocks_range`; 1993 inscriptions on channel `0404…04`;
- genesis inscription at L1 slot 4518176: block_id 1, zero parent, timestamp 0,
  stored hash equal to the hash recomputed from its bytes:
  `ecf7242b99f61c56286c0007d13189dca873f142f46487a3c45f7dfeff37096e`;
- inscription bytes and hash equal the sequencer's `getBlock(1)` (status byte
  excluded);
- derived zone `52a0e23142834d7fd34215a14622015982d3c0b2e5c0252a74addf9bb6671bcb`
  equals the sequencer's `getZoneId`; re-derived separately during review.

The pin is the single entry in `kZonePins` for `https://testnet.lez.logos.co`
(exact endpoint match). `isValidZonePin` re-derives the zone at runtime. New
wallets get `zone_id` written; existing configs without `zone_id` report
`wallet_zone_unpinned` until an explicit, user-confirmed binding step exists.
If the testnet re-geneses, bound wallets fail closed until the pin is
re-verified. Re-run the scanner before any decision to enable submission.

### Submission master switch

A valid pin would previously have been the last lock on execution.
`submission_gate.h` adds `kTransactionSubmissionEnabled = false`, checked first
in the execution path (`submission_disabled`), independent of zone binding and
fee review. A unit test asserts it stays closed.

### Execution pipeline review

Sound already: `Executing` is journaled before any submit; restart converts
`Executing` to indeterminate; execution starts only from `Pending` under the
store lock; indeterminate is never retried. Fixed:

- Failed submits were all classified "not sent". Upstream maps sequencer
  client errors (including lost responses) to FFI error 8, and storage or
  unknown failures to other codes, which can follow a broadcast. Only
  pre-send errors (10, 11, 12, 25, 26) and the sequencer's explicit fee
  refusal (21) now count as rejected; everything else is indeterminate.
- Journal writes are now flushed to stable storage before the rename
  (`F_FULLFSYNC` on macOS, else `fsync`), with a best-effort directory sync.
- A result that cannot be journaled is reported as `persistence_failed` with
  status indeterminate, never as a clean failure.

### Deposits: fast path and finality fallback

LEZ v0.4.1 sequencers mint a deposit observed on the current L1 branch before
finality in a "pinned" block, whose L1 transaction re-spends the deposit notes
so it is valid only on a branch containing them. If the channel committee does
not sign the pin within half a block interval, the block goes out unpinned and
the deposit waits for L1 finality. A pinned mint is itself reversible by an L1
reorg until final.

## 2026-12-02 checkpoint: user-confirmed zone binding for existing wallets

Submission remains closed (`submission_gate.h`). PR #2 remains unmerged.

Wallets created before the testnet pin have no `zone_id`, so lez_core signs
for whatever zone its sequencer reports. Binding is explicit and confirmed:

- `wallet_zone_binding_preview` reports what binding would do and the pin
  details (network, sequencer, channel, genesis hash, zone, verification
  source). The UI rejects the preview whole if any field is malformed, and
  shows a banner only for an unbound wallet on a pinned endpoint, a conflict,
  or a binding awaiting reopen.
- The user reviews the full zone in a dialog and confirms. `wallet_bind_zone`
  takes the zone ID the user saw and binds only if it equals the reviewed pin
  for the config's exact sequencer endpoint and the config has no `zone_id`.
  An existing `zone_id`, matching or not, valid or not, is never replaced
  (`zone_already_bound` / `wallet_zone_conflict`). Unknown endpoints report
  `zone_pin_missing`; legacy v0.3 configs report `legacy_wallet_unsupported`.
- The config is replaced with a durable atomic write and re-read to confirm.
  Encrypted storage is never opened. The same lifecycle path gate as every
  other lifecycle write applies.
- lez_core reads `zone_id` only at open and caches the zone, and its FFI never
  rewrites config.json (only its CLI does). So after binding the module reports
  `zone_bound_reopen_required` and nothing counts as verified until the wallet
  is reopened and re-evaluated.

Regression tests cover binding and reload, idempotent rebinding, unknown and
near-miss endpoints, inexact confirmations, conflicting and malformed existing
zones, legacy and torn configs, write failure leaving the config intact, and
interrupted binding (stale temporary before rename; completed rename before
success was recorded).

### Durability review

`durable_file.h` is now shared by the journal and wallet configs (configs were
previously rewritten in place). Each write goes to a sibling temporary file,
is flushed (`F_FULLFSYNC` on macOS, else `fsync`), renamed over the target, and
the parent directory is then flushed. A failed directory flush now fails the
write: without it the rename can be lost on power failure, and a journal that
reverted from `Executing` to `Pending` could permit a second submit. Callers
keep their prior in-memory state on failure, which is conservative in every
case (a failed `beginExecution` submits nothing; failed result records recover
as indeterminate). Filesystems that do not support directory flushes
(`EINVAL`/`ENOTSUP`) are accepted, as no stronger guarantee exists there.

## Future milestone: multi-zone wallet (out of scope for this migration)

Bedrock hosts many independent zones, each with its own channel, genesis and
zone ID; a re-genesis also yields a new zone. This migration keeps one zone per
wallet but leaves room for:

- zones as a first-class setting (name, sequencer, pin), either shipped and
  reviewed or added and explicitly trusted by the user, clearly distinguished;
- adding a zone only with a pin from outside the sequencer: shipped, entered by
  the user, or verified against the user's own Bedrock node (as
  `lez_genesis_from_l1.py` does);
- wallets or account sets owned by a zone, with the target zone shown on every
  review screen;
- cross-zone movement designed separately, since signatures are zone-bound.

Already compatible: pins are a list keyed by endpoint, `zone_id` lives in each
wallet config, binding fails closed, and the submission switch is independent
of zone state.

### Live validation: binding the disposable "LEZ Wallet" (2026-12-02)

Isolated session, disposable root `disposable-20261201-180458`. Before binding,
the wallet's config had no `zone_id` (config SHA-256 `ff982f1f…`, storage
SHA-256 `00ff4121…`). The banner offered review; the dialog showed zone
`52a0e231…6671bcb`, genesis `ecf7242b…f37096e` and channel `0404…04`;
confirming reported "Bound. Close and reopen". After reopening, the banner was
gone (`zone_already_bound`) and lez_core opened the bound config normally. On
disk the only config change is the added
`"zone_id": "52a0e23142834d7fd34215a14622015982d3c0b2e5c0252a74addf9bb6671bcb"`;
encrypted storage is byte-identical (`00ff4121…`). Nothing was signed or sent.

## 2026-12-02 review: directory flush failure after rename

Question: if the rename succeeds but the directory flush fails, the save
reports failure and memory keeps the prior state while the disk may hold the
new one. Could that permit duplicate execution?

- `beginExecution` fails: memory stays `Pending`, nothing is sent. Disk may
  hold `Executing` (recovered as indeterminate) or `Pending`. Either is safe
  because no submit happened. A later retry writes `Executing` again and
  sends at most once.
- A result record fails after a send: memory stays `Executing`, which blocks
  re-execution. Disk falls back to the durable `Executing` record and is
  recovered as indeterminate.
- Gap found: when a dry run returned a transaction hash (a possible
  broadcast), the request was moved to indeterminate only if both writes
  succeeded. If either failed, it stayed `Pending` in memory and could have
  been reviewed and executed again. Fixed: such a request is quarantined in
  memory. It cannot be executed, reviewed, cancelled or rejected, and it is
  listed as indeterminate for the rest of the process.
- Gap found: filesystems without directory flush support (`EINVAL`/`ENOTSUP`)
  were accepted, so a durable-looking `Executing` record could be lost on
  power failure. Such filesystems now fail closed.
- `beginExecution` failures now report `persistence_failed` or
  `request_quarantined` rather than `request_not_pending`.

## 2026-12-02 review: quarantine across process restarts

The in-memory quarantine (`3469f9c`) did not survive a restart. If a dry run
returned a hash and the indeterminate record could not be journaled, the
journal still said `Pending`, and after a restart the request could have been
reviewed and executed again. Fixed:

- `quarantine(id, evidence)` also writes a durable sidecar,
  `transactions.quarantine.json`, holding the request's ID, wallet scope,
  sender, recipient, amount and the evidence (the dry-run result).
- `initialize()` applies the sidecar after the usual `Executing` recovery. A
  matching request that is still `Pending` or `Executing` becomes
  indeterminate, and the journal is saved. A record whose request is missing
  or differs is never applied to another request; it is counted
  (`unmatchedQuarantine`) and kept. A sidecar that cannot be parsed fails
  initialization closed.
- If neither the journal nor the sidecar can be written, `executionUnsafe`
  is set and every `beginExecution` is refused for the rest of the process.
  `wallet_list_transactions` reports both values.

Residual risk: losing the record entirely needs all of these at once — an
upstream dry run that returns a hash, journal and sidecar writes both
failing, then a restart. The process halts execution in that case, but a
fresh start has nothing to recover from. Submission is disabled in any case.

Tests: blocked journal with a writable sidecar, recovered as indeterminate
after restart, idempotent on a second start; both writes blocked, all
execution halted even after storage recovers; a mismatched record never
applied; a corrupt sidecar fails closed.

## 2026-12-02 checkpoint: tester release and clean-checkout validation

- `05dbd64`: safety banner for halted execution and unmatched quarantine
  (recovery guidance, non-dismissible), plus the always-visible
  "EXPERIMENTAL · TESTNET ONLY" badge.
- `89eee0f`, `2ae6d43`: `nix build .#release` in `modules/field_wallet_ui`
  produces `field-wallet-testnet`. It uses a dedicated, absolute testnet data
  folder, never hot-reloads QML and never touches an existing Logos user
  directory. `scripts/validate-clean-checkout.sh` validates a ref from a fresh
  clone.
- `0a07ffa`: tester guide, preview release notes, README status.

Clean-checkout results (`scripts/validate-clean-checkout.sh`):

- Local clone of `2ae6d43`: release built from scratch, core 215/215, startup
  passed every check (modules loaded, session isolated, no hot-reload,
  lifecycle `disposable_validation`, existing Logos data untouched).
- GitHub clone of `2ae6d43` after the push: same checks passed. The release
  store path was identical to the local build
  (`/nix/store/2xm2xy5sx72dxf4qr0i8vy89nlkx7wzm-field-wallet-testnet`).
- Local clone of `review/v04-lifecycle-verified` (`59e5684`): core 216/216 and
  startup passed with lifecycle `verified`.
## Fresh v0.4 lifecycle outside the disposable root (reviewed, integrated)

Prepared on `review/v04-lifecycle-verified` and reviewed. Fixes in `bb648a0`.
A clean clone passed: core 218/218, launcher startup confined
(`disposable_validation`), existing Logos data untouched. Fast-forwarded into
the migration branch on 2026-12-02.

- `kWalletLifecycleVerified = true` in `wallet_lifecycle_gate.h`, based on
  Gate 3 approval. Create, restore, open, reopen and switch then work on wallet
  paths outside a disposable root, such as the standard Logos user directory.
  The disposable-root mode remains for the switch-off state. A unit test
  asserts the switch, so changing it is a reviewed change.
- Legacy refusal is unchanged and independent of the switch: open and
  switch refuse v0.3 configs. Default-wallet creation now also refuses a
  leftover legacy config instead of rewriting it into v0.4 form
  (`legacy_wallet_unsupported`). Named create and restore already refuse
  any existing config.
- Unaffected: submission master switch (still closed), zone pin and binding,
  durable writes, quarantine.
- Tester release: the launcher keeps its dedicated data folder either way.

Review (2026-12-02) of every lifecycle write path with the switch on:

- Named create and restore refuse any existing config or storage. Default
  create refused existing storage but rewrote a leftover config. It now
  refuses any existing config: `legacy_wallet_unsupported` for v0.3, else
  `wallet_already_exists`. Cleanup after a failed create or restore only
  removes files that the same call created.
- Open and switch refuse v0.3 configs and write nothing to the wallet folder.
  Zone binding never replaces a `zone_id`. Wallet display names live in UI
  settings, not in wallet folders.
- **Fixed:** with the switch on, a configured disposable root was ignored,
  so the release launcher's folder no longer confined lifecycle paths. Worse,
  an invalid root (missing or wrong marker) fell back silently to the
  unconfined mode. Now a configured root always confines, even when verified,
  and a configured but invalid root closes the lifecycle
  (`disposable_root_invalid`). Only a run with no root configured gets
  unconfined verified mode (`lifecycleMode=verified`). The launcher reports
  `disposable_validation`.
- Known limit: UI settings (wallet display names, last selected account) use
  Qt's per-user preferences, which `--user-dir` does not isolate. They hold
  no secrets or keys.

Review points:
- the real-user data location this enables (developer `ui-dev` runs without
  `--user-dir` would use the standard Logos user directory);
- whether any v0.3 wallet may already sit at the default path on testers'
  machines. It would be refused, never opened or converted.

## 2026-12-02 checkpoint: experimental software-wallet preview ready for testers

The preview ships with sending disabled, so the pending deposit does not
block user testing. Pushed commit `eb568bf` validated from a GitHub clone
(`scripts/validate-clean-checkout.sh`, `VALIDATE_TESTS=1`): release built,
core 218/218, startup passed every check (modules loaded, session isolated,
no hot-reload, lifecycle `disposable_validation` under the launcher, existing
Logos data untouched).

Reference release store path for `eb568bf` on Apple Silicon macOS, for
`docs/history/SECOND_MACHINE_VALIDATION.md`:
`/nix/store/n64cldvv5c0w9kwan4vlnz2zp06ly7sr-field-wallet-testnet`.
Later commits change it. Compare against the entry for the commit you built.

Included since the previous checkpoint:
- reviewed lifecycle activation (`0d271c4`, `bb648a0`);
- confirmed recovery-phrase backup;
- exact grouped amounts and fee totals (`0a2ddcf`);
- second-machine procedure and updated release docs (`eb568bf`).

Still waiting on the deposit: funded fee review and dry run, and
confirmation of the max fee, payer, tip and refund semantics.

## 2026-12-02: Daybreak review remediation (Phase A and B)

Daybreak's source-level review of `922e1e8` returned NO-GO for the preview.
Each finding was verified before it was fixed:
- `f985e97`: per-wallet recovery confirmation; anchored no-follow writes;
- `df83363`: durable permission revocation;
- `0263e6c`: process locks;
- `89639fe`: launcher isolation;
- `2bfe5bb`: UI fixes.

The finding-by-finding record, with evidence and remaining limits, is in
`docs/DAYBREAK_REVIEW_REMEDIATION.md`. Phase C items (future submission
blockers) are tracked in `docs/RELEASE_READINESS_V04_SOFTWARE.md` section H.
Submission remains disabled.

Release for re-review: tag `field-wallet-testnet-preview-2` at commit `3dc8c8f`.
A GitHub clean checkout of the tag passed: core 232/232, every startup check,
release store path `/nix/store/3cz3i07h880vz44j6ihrab4crglslmbz-field-wallet-testnet`.

## 2026-12-03 checkpoint: runtime validation, account persistence, seed restore

Runtime validation of the re-review baseline `8bd360a` on macOS arm64 with the
packaged release. Recovery confirmation, cross-process isolation, launcher
overrides and the unfunded send flow passed unchanged. Three defects were
found, reported before changes, and fixed in separate commits:

- `392ac56`: new accounts are saved and synced before their IDs are returned
  (they were lost on restart); a failed save latches the process.
- `c8e5194`: the launcher validates the data folder before any mkdir or
  chmod (it changed a Logos folder before refusing it); `87c3158` adapts the
  clean-checkout validator.
- `e11c586`: seed restores get enough time for the full-chain scan, are
  guarded while running, and an unfinished restore is marked, never opened
  and removed at the next start (it previously failed at two minutes and
  left an orphaned wallet).

The testnet deposit arrived (5,000,000 base units). Funded fee review on the
restored wallet: maximum fee 8,073, fee at current state 4,968, tip 0, paid
by the sender; nothing broadcast. Seed restoration recovers discovered,
initialized accounts, not necessarily the whole encrypted inventory.

Clean checkout of `e11c586` from GitHub passed (core 254/254, every startup
check). Release store path on Apple Silicon:
`/nix/store/5a615vafr78y4yjkj9lzqzg96z7k6792-field-wallet-testnet`.

Evidence, limits and observations: `docs/DAYBREAK_REVIEW_REMEDIATION.md`,
section "Runtime validation of 8bd360a and fixes".

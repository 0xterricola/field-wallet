# Basecamp integration (P1)

Goal: run Field Wallet inside Logos Basecamp, then make it installable from
a module catalog, without changing wallet behaviour or weakening the
Preview 4 security guarantees. Branch: `basecamp/p1-integration`, from `main`
at `7f932dc`. Stable reference: `field-wallet-testnet-preview-4`.

Constraints for all P1 work: transaction submission stays disabled; no QML
inspector or debugger in anything packaged; no downgrade of installed
Basecamp modules; validation only in a disposable Basecamp profile with
disposable wallets; no catalog or release publication without explicit
authorization.

## What already worked (recovered, 2026-09-29)

An earlier Field build ran inside Basecamp. The evidence is preserved in
`~/.field-wallet-basecamp-test-20260929-211033/`:

- Basecamp **0.3.1-rc.1** (portable build) from
  `/Applications/LogosBasecamp.app`, started with `HOME` set to that folder,
  so its whole profile lived under
  `<HOME>/Library/Application Support/Logos/LogosBasecamp` and the real
  profile was untouched.
- The Field UI was installed from a local package
  (`logos-field_wallet_ui-module.lgx`; manifest version 0.6.0, type
  `ui_qml`, variant `darwin-arm64`, dependency `field_wallet`). The core
  modules `field_wallet` and `lez_core` sat in the profile's `modules/`.
- Clicking Field Wallet loaded `lez_core`, then `field_wallet`, then the UI.
  Basecamp configured its QML sandbox for the plugin
  (`Sandbox configured for plugin=field_wallet_ui ... untrustedRoots=2`) and
  reported `Successfully loaded UI module: "field_wallet_ui"`.

That build predates the v0.4 migration (LEZ 0.3, Keycard branch). P1 reuses
the method, not the binaries.

## Reused from Observer

Observer (`~/Developer/observer`) already ships through Basecamp:

- Packages are each module flake's `lgx-portable` output, checked with
  `nix run github:logos-co/logos-package#lgx -- verify` and a content
  listing of `variants/darwin-arm64/<plugin>.dylib`.
- Installation is documented for Basecamp's Package Manager
  (`docs/INSTALL_BASECAMP.md`): add the repository, install core then UI,
  load them in the Module and Apps inspectors.
- Catalog: `logos-repo.json` (schema 1) points at a signed `index.json`
  release asset with a `trustedSigners` DID, produced by GitHub workflows
  (`observer-release-core.yml`, `observer-release-candidates.yml`,
  `observer-rebuild-index.yml`, `observer-catalog-validate.yml`).

Field's two modules are built with the same `logos-module-builder`
functions (`mkLogosModule`, `mkLogosQmlModule`), so the same outputs apply.
The catalog architecture is adopted later in P1 (see P1.4), not now.

## Dependencies and compatibility

| Item | Field pin | Installed in Basecamp | Status |
|---|---|---|---|
| Basecamp | packages built with `logos-module-builder` `4b79982` | 0.4.0 | to verify (checkpoint 1) |
| LEZ Core (`lez_core`) | `logos-blockchain/logos-execution-zone-module` `bffb708` (0.8.0, LEZ v0.4.1 `3478211`) | 0.8.0 | revision to compare (inventory) |
| JSON-RPC Bridge | not a dependency | installed | trust boundary below |
| Observer | not a dependency | core 0.1.5, UI 0.1.4 | coexistence to verify |

Module boundaries are Logos IPC calls by method name, so Field needs a
`lez_core` with the same method surface it was generated against, not the
same binary. `scripts/basecamp/inventory.sh` records the installed LEZ Core
manifest, hashes and library details for the comparison.

## Trust boundaries

- **Basecamp QML sandbox.** Basecamp loads `ui_qml` plugins with a sandbox
  that marks the plugin's install and entry folders as untrusted roots.
  Field's UI must work within it; it needs no additional permissions.
- **QML inspector.** Field's packages contain no inspector (checked by
  `package.sh`). Inside Basecamp the host decides: Basecamp's distributed
  build configuration disables the inspector according to its source, and
  `sandbox.sh` checks at runtime that port 3768 never listens while Field
  runs in Basecamp.
- **JSON-RPC Bridge.** The bridge exposes the methods of listed modules over
  loopback HTTP and WebSocket. Its own documentation describes it as a
  confused deputy whose `expose.modules` list is a containment filter, not
  authorization. **Field's `field_wallet` module must never be added to the
  bridge's exposed modules.** Through the bridge, every request arrives with
  the bridge's module identity: wallet and approval methods would still be
  refused (they accept only the `field_wallet_ui` caller), but provider
  methods would treat the bridge as one dApp shared by every local client.
  `lez_core` must never be exposed either: it would hand every local client
  the shared wallet session.
- **Shared LEZ Core session.** By default any module can call `lez_core`
  directly and bypass Field's approvals; the hardened policy restricts it to
  Field. User-facing explanation and launch steps:
  [BASECAMP_SECURITY.md](BASECAMP_SECURITY.md).
- **Data location.** Under Basecamp, Field's provider and journal state lives
  in the profile's `module_data/field_wallet/`, and LEZ wallet files follow
  the LEZ module's configuration. Both are inside the disposable profile
  when Basecamp runs with a disposable `HOME`. P1.1 records the exact paths.

## Packaging

```sh
bash scripts/basecamp/package.sh
```

It builds `modules/field_wallet#lgx-portable` and
`modules/field_wallet_ui#lgx-portable`, writes `field_wallet.lgx` and
`field_wallet_ui.lgx` to `.basecamp-out/`, and checks each with
`lgx verify`, for the `darwin-arm64` plugin, for portable library paths and
for the absence of inspector code.

## Disposable validation environment

```sh
bash scripts/basecamp/inventory.sh .basecamp-out/inventory
bash scripts/basecamp/sandbox.sh
```

`inventory.sh` reads the installed Basecamp, LEZ Core, JSON-RPC Bridge and
Observer manifests (configuration files only).

`sandbox.sh` requires Basecamp to be quit and a new sandbox path (default
`~/.field-wallet-basecamp-p1-<timestamp>`) that does not exist, contains no
symlink and does not overlap `HOME` or the real Logos data. It:

- confirms from the installed binary's `--help` that it supports
  `--user-dir` (Basecamp 0.4.0 `app/main.cpp`: the path becomes
  `LOGOS_USER_DIR` and is used as-is for plugins, modules, module data, logs
  and the single-instance socket);
- starts Basecamp with `--user-dir <sandbox>/profile` and
  `LOGOS_USER_DIR=<sandbox>/profile`, plus `HOME` and `LEE_WALLET_HOME_DIR`
  inside the sandbox so LEZ wallet files stay out of the real home;
- stages only the installed LEZ Core in `<sandbox>/profile/modules`;
- confirms the logged "Base data directory" is the sandbox profile before
  anything is installed, and stops Basecamp otherwise;
- backs up the per-user Logos preference files under
  `~/Library/Preferences`, because Qt preferences on macOS are keyed by the
  application identity rather than the data directory, and fails if they
  change;
- checks for the QML inspector fail-closed: no inspector markers in the
  Basecamp bundle; while it runs, Basecamp's process is found and visible to
  `lsof`, holds no listener on port 3768, and 3768 is refused on loopback and
  every active interface. Other Basecamp listeners are recorded but not
  failed, since Basecamp has legitimate networking components;
- after Basecamp quits, checks that Field loaded from the sandbox profile and
  that the real Logos data, LEZ wallet folder and preferences are unchanged,
  and exits nonzero if any check failed.

Each session can declare what it is for: `SANDBOX_STEPS` is printed once the
profile is confirmed, `EXPECT_OPS` lists wallet operations that must appear
in Field's diagnostic outcomes (for example
`create_named=ok open=fail:wallet_open_failed open=ok`), and `FORBID_OPS`
lists operations that must never reach the core. A session without
`EXPECT_OPS` is reported as runtime-only. `--resume <sandbox>` reopens a
sandbox the script created, for restart and restore tests.

## Local installation (sandbox)

1. Quit Basecamp.
2. Run `bash scripts/basecamp/package.sh`, then
   `bash scripts/basecamp/sandbox.sh`, and wait for it to confirm the
   sandbox data directory.
3. In the sandboxed Basecamp, open **Package Manager** and install from a
   local file: first `.basecamp-out/field_wallet.lgx`, then
   `.basecamp-out/field_wallet_ui.lgx`.
4. Load Field Wallet Core in **Settings > Module Inspector** and Field Wallet
   in **Settings > Apps Inspector** if Basecamp has not loaded them, then
   open **Field Wallet** from the sidebar.
5. For checkpoint 1, do not create a wallet. Quit Basecamp; the script then
   reports the acceptance checks and exits nonzero if any failed.

Installing into the real Basecamp profile, and from a catalog, comes later
(P1.4) and needs explicit authorization.

## P1.0 results (2026-12-04, Basecamp 0.4.0)

Native run at `cad21bc`, sandbox `~/.field-wallet-basecamp-p1-20261204-103845`:

- Both portable packages built, passed `lgx verify`, installed from local
  files and loaded in a disposable `--user-dir` profile. Basecamp loaded
  `lez_core`, `field_wallet` and the `field_wallet_ui` view inside its QML
  sandbox; the Field backend answered status. Real Logos data and LEZ wallet
  folders were unchanged.
- **QML debugging.** Basecamp ships Qt's standard `qmltooling` plugins
  (`libqmldbg_*`), but its 0.4.0 source and the installed executable contain
  no `QQmlDebuggingEnabler`, and the executable has no logos-qt-mcp markers.
  Started with `-qmljsdebugger=port:39731` and `QML_DEBUG_ARGS=port:39732`,
  Basecamp logged `Ignoring "-qmljsdebugger=port:39731". Debugging has not
  been enabled.`; ports 39731, 39732 and 3768 stayed closed. Port 3768 also
  stayed refused through 33 checks of the integration session.
- **Preferences.** macOS stores Qt and AppKit preferences per user and
  application identity, so `--user-dir` does not isolate them. The session
  changed only `co.logos.LogosBasecamp:NSOSPLastRootDirectory` (the Open
  panel's last folder). Field's display metadata (`walletDisplay.*`: wallet
  and account names, last selected account) lives in the shared
  `co.logos.ui-host` domain; Field now honours `FIELD_WALLET_SETTINGS_FILE`
  (`40ea734`), which the sandbox points into the profile, and the sandbox
  fails on any preference change other than the allowlisted key.
- **Port 49562.** A wildcard TCP listener owned by a `logos_host` process:
  Basecamp's bundled Logos Storage node (libp2p TCP transport, network
  `logos.test`, started at launch, before Field loaded). It speaks libp2p,
  not Logos IPC; module calls, including Field's, use local sockets. The
  sandbox now attributes every listener to its process and fails if a
  process with Field's plugins loaded holds one.
- **LEZ Core.** The installed 0.8.0 package comes from
  `logos-co/logos-modules-release` release `lez_core-v0.8.0` (published
  2026-11-30T20:16Z), whose `logos-execution-zone-module` submodule is
  `bffb708`, Field's pin; the repin landed at 14:32Z the same day. The P1.1
  runner confirms this from the immutable release tag and workflow run.

## P1.1 results (2026-12-04)

Native sessions at `f7916dd`, sandbox `~/.field-wallet-basecamp-p1-20261204-111959`:
wallet creation with recovery-phrase confirmation; public and private
accounts; wallet and account renaming; names and selected account persisting
across a Basecamp restart; a wrong password refused and the right one
accepted; restore into `p1-restore` with the original public account ID; the
original wallet preserved; wallet storage and display metadata inside the
sandbox; all runtime inspector checks passing; real Logos and LEZ data
unchanged.

Defect found: returning to the wallet selection screen leaves the backend
wallet open (LEZ has no close), yet Import stayed available and then failed
with `wallet_already_open`. Fixed in `30ae461`: create and import are refused
unless the core confirms no wallet is open, and the selection screen dims both
actions and shows the restart notice while a wallet is open.

### Lifecycle remediation review (`30ae461`, `42fcdf2`)

The single-wallet session restriction stays. The remediation narrows what the
UI offers; it does not change what the core allows.

- Core guards unchanged: `wallet_create_requires_restart`,
  `wallet_already_open` (create and restore), `wallet_open_requires_restart`
  and `wallet_switch_requires_restart` still refuse while Field holds a wallet.
- Backend (`confirmNoWalletOpen`): create, create-named and import ask
  `wallet_status` first and proceed only on a readable `ok` reply whose state
  is not `open`. A failed or unreadable status refuses locally. This is a
  convenience check in front of the core, not a replacement for it.
- UI: `walletLifecycleLocked` (`walletState === "open"`) dims
  "+ Create wallet" and "Import wallet" and shows the restart notice instead of
  opening a flow. Choosing another saved wallet already showed the
  switch-requires-restart notice; returning to the open wallet still works.
- `recovery_pending` takes precedence over `open` in `wallet_status`, so the
  lock does not apply in that state. This is not reachable from the selection
  screen: the recovery-backup screen covers it while the state is
  `recovery_pending`, and the core guard still refuses if it were reached.
- Field's checks see only Field's own handle. A wallet opened in the shared
  `lez_core` by another app is not visible to `wallet_status`; see
  [BASECAMP_ECOSYSTEM.md](BASECAMP_ECOSYSTEM.md), finding E2.
- `42fcdf2`: `sandbox.sh` takes per-session `SANDBOX_STEPS` and checks
  `EXPECT_OPS` / `FORBID_OPS` against the wallet-operations log, so a session
  that performed no wallet operation reports itself as runtime-only rather
  than passing silently.

Automated: `checks.py` tests pass; the backend and QML tests for the lock run
first in the native regression (`.v04-validation/bc3.sh`), which stops before
the Basecamp session if any fails.

Native regression (bc3, one disposable session): install both packages; create
one wallet and confirm its phrase; click the wallet name pill at the top right
of the Field header to return to the selection screen; confirm "+ Create
wallet" and "Import wallet" are dimmed and each click shows the restart notice
without opening a form; click the open wallet's row to return to it; quit.
Expected operations: `create_named` (or `create`) ok and `recovery_backup` ok;
`restore_named` must not appear.

### P1.1 completion (2026-12-04, `46d30b7`)

Native regression passed, sandbox `~/.field-wallet-basecamp-p1-20261204-175936`:
QML 24/24 (after `46d30b7`, which makes the lock test wait for the selection
layout before clicking; the production lock was unchanged), backend and amount
suites passing, 1,582 inspector checks passing, Create and Import dimmed with
the restart notice while a wallet was open and the open wallet reachable from
its row, storage and display metadata confined to the sandbox, real Logos data
unchanged. P1.1 is complete; the evidence stays in place, alongside the
earlier sessions in `~/.field-wallet-basecamp-p1-20261204-111959`.

### Deferred: safe wallet closure (upstream)

Switching wallets without a restart is deferred. Findings (2026-12-04):

- LEZ v0.4.1 `wallet_ffi_destroy` releases a wallet in-process; the shared
  Tokio runtime survives, wallet code spawns no background tasks, and destroy
  does not save.
- LEZ Core 0.8.0 (`bffb708`, upstream HEAD) has no close method. It calls
  `wallet_ffi_destroy` only from its destructor, and `open` / `create_new`
  refuse while a handle exists. `reset_storage` deletes wallet storage and the
  sequencer database without releasing the handle: it is not a close and Field
  must never use it as one.
- Basecamp 0.4.0 can unload a module with its dependents (graceful exit, up to
  10 s for `aboutToUnload()`, destructor, then SIGKILL at 12 s). Only the user
  can trigger it, other `lez_core` dependents are unloaded too, a kill skips
  the destructor, and atomic saves are unverified. Not a safe switch.

Requirements before in-process switching:

1. Upstream `lez_core` `close()`: save, then `wallet_ffi_destroy`, clear the
   handle; refuse while a sync, restore or sequencer operation runs; report
   whether a handle is open and who opened it (see the ecosystem findings).
2. Field resets every wallet-scoped state on close: provider grants and the
   transaction journal re-scoped, pending provider requests rejected (not
   dropped), restore gate, sync-incomplete and recovery markers, quarantine,
   cached accounts and balances, display state.
3. Tests: close during sync or restore is refused; reopen yields no state from
   the previous wallet; a native session switches two disposable wallets.

## P1 roadmap and acceptance criteria

Publication requires explicit authorization. On 2026-12-06, the
maintainer authorized experimental P1.3 distribution with P1.1b, B4 and B5
accepted within their documented evidence scope. Full P1.2 acceptance
remains outstanding and is required before production readiness. Ecosystem findings and the native
interoperability plan are in [BASECAMP_ECOSYSTEM.md](BASECAMP_ECOSYSTEM.md).

### P1.0 Runtime integration — done

- Inventory recorded: Basecamp version and build commits, LEZ Core version and
  manifest, JSON-RPC Bridge and Observer versions.
- Both packages build with `lgx-portable`, pass `lgx verify`, contain the
  `darwin-arm64` plugin, have no `/nix/store` references and no inspector
  markers.
- In a disposable profile `lez_core`, `field_wallet` and `field_wallet_ui`
  load, the backend answers, port 3768 never listens, and the real profile is
  unchanged.

### P1.1 Wallet lifecycle — done (2026-12-04)

- Done natively: create with phrase confirmation, public and private
  accounts, renames, persistence across restart, wrong password refused,
  restore with matching identity, storage and display metadata confined to the
  sandbox, and the lifecycle-lock regression at `46d30b7`.
- One wallet per session stays; safe closure is deferred upstream (see above).

### P1.1b Existing wallet and ecosystem compatibility — accepted (2026-12-06)

- The consolidated native regression (B6, `scripts/basecamp/bc5.sh`) passed
  end to end on macOS on 2026-12-05 at `d92b3ac` (run 20261205-200339,
  `.basecamp-out/bc5.txt`, archived in
  `.basecamp-out/bc5-runs/20261205-200339-pass/`), without the JSON-RPC
  Bridge, from the existing portable packages:
  - an official-style wallet opens in Field without its phrase;
  - a Field wallet reads through LEZ Core alone;
  - the policy controls behave as expected;
  - **B1:** Field reports `wallet_open_elsewhere` while another native module
    holds a wallet open in the same LEZ Core, and nothing of Field's
    lifecycle reaches the core;
  - **native caller authorization:** Field refuses a second native module's
    metadata-location, named-wallet and status requests
    (`approval_not_authorized`), as well as the operator CLI's;
  - **B2:** the default wallet is shown as shared, its label survives restart,
    and a named wallet is listed separately;
  - **B3:** display metadata lives in the profile's Field instance folder,
    persists, stays out of a second profile opening the same wallet path, and
    leaves shared preferences unchanged.
- B1-B4 and B6 accepted by independent review at `3ee96ef`.
- B5 signed candidates verified and installed at `5ef3ae1`, with the
  preference exception resolved by offline replay; see RELEASE_SIGNING.md.
- A balance read
  failed once (`get_balance` `lez_error`, launch A5, after the named wallet
  was created); it is recorded as an outstanding observation for balance
  validation. See [BASECAMP_ECOSYSTEM.md](BASECAMP_ECOSYSTEM.md).
- Standalone behaviour and LP-0021 scope unchanged; Create and Import remain.

### P1.2 Module interoperability and authorization

- E1 documented for users and providers, the `lez_core` access-policy
  mitigation tested natively (T6 with and without the policy), and the
  upstream request for caller restrictions on key and signing methods filed.
- Field never exposed through the JSON-RPC Bridge, and `lez_core` exposure
  warned against (E7).
- No network listener attributable to Field; port 3768 closed; diagnostics off
  by default; submission disabled.
- A second Basecamp instance on the same profile cannot operate the wallet.
- Coexistence with Observer, the JSON-RPC Bridge, the official LEZ Wallet and
  Accounts verified (T1–T8).
- Decision recorded on Basecamp intents for connect and approval hand-off
  (E8); Field keeps its own authorization either way.

### P1.3 Catalog distribution — accepted for experimental Preview 1

> Historical preview evidence, not current installation instructions. Use the
> [v0.2.0 catalog](RELEASE_CATALOG.md) for ordinary Field and Testimonial installation.

Accepted on 2026-12-06 with explicit maintainer authorization.

- Release: [Field Wallet Basecamp Preview 1](https://github.com/0xterricola/field-wallet/releases/tag/field-wallet-basecamp-preview-1).
- Release source: `5ef3ae1d4ee48fa827508fe31cc7e263dffdd768`.
- Catalog branch revision: `06f1665287f288a4f5d77865b6a77b7c1fa378eb`.
- Repository: https://0xterricola.github.io/field-wallet/logos-repo.json
- Published LGX assets matched the locally verified signed candidates.
- Hosted repository descriptor and package index matched the validated
  local catalog byte-for-byte.
- LGX packages are signed. The catalog index is not independently signed.
- Catalog installation resolved Field Core 0.1.0, Field UI 0.1.1
  and LEZ Core 0.8.0 on Basecamp 0.4.0, macOS ARM64.
- Native acceptance: PASS, resumed session `20261206-031229`.
- Field core and UI loaded, backend status succeeded, inspector checks
  passed, and existing Logos and LEZ data remained unchanged.
- No wallet lifecycle operations or transaction submissions were performed.

Local evidence: `.basecamp-out/catalog-validation-20261206/`.
The initial discovery-only session failed installation checks; the resumed
catalog installation session passed.

#### Installation

Add the repository URL in Basecamp Settings, enable the repository,
open Package Manager and install Field Wallet with its dependencies.

#### Deferred requirements

Full P1.2 acceptance is not claimed. Broader coexistence testing,
same-profile second-instance validation and the provider intent design
remain outstanding. The maintainer elected not to file the upstream
LEZ Core caller-restriction request.

Transaction submission remains disabled. This is an experimental
testnet preview, not a production wallet release.

### P1.4 Regression and independent security review

- Full native regression on the catalog build (lifecycle, interoperability,
  isolation, inspector).
- Independent review of packaging, trust boundaries, E1–E7 and the catalog
  before any public entry.

### P1.5 Public Basecamp release (requires authorization)

- Release notes stating the single-wallet session, the shared `lez_core`
  model and its limits; release only after P1.4 sign-off.

## Native onboarding acceptance (2026-12-06)

Implementation revisions: `665608b`, `809daab`.
Native package source: `d39a839`.

- Independent source review: GO.
- Native Qt 6.9.2 backend suite: PASS.
- Native QML suite: 41 passed, zero failed.
- Portable UI package build and verification: PASS.
- Native shared wallet creation and recovery backup: PASS.
- Existing wallet discovery and failed unlock followed by successful retry:
  PASS, resumed session `20261206-125829`.
- Wallet configuration and storage unchanged during unlock validation.
- Runtime isolation and inspector checks: PASS.
- Existing personal Logos and LEZ data unchanged.

Local evidence: `.basecamp-out/onboarding-d39a839/`.

The unsigned UI candidate was tested with Field Core 0.1.0,
LEZ Core 0.8.0 and Basecamp 0.4.0 on macOS ARM64.

UI candidate SHA-256:
`7764e979c4590d7ad466d9be85ca4e7e8d59c2189e1d2d6ccf95cf624e97187c`.

Native runtime evidence was operator-produced. Rendered usability was
not independently reviewed. Backend disconnection recovery remains
deferred. Transaction submission remains disabled.

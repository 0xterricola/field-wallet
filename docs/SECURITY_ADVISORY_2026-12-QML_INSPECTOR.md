# Security advisory: network-reachable QML inspector in Testnet Previews 2 and 3

Status: **fixed in Testnet Preview 4; affected releases withdrawn.** Daybreak
issued an independent **GO** for the remediation at
`aff581a15ddf20a3386b38d673965d03d95b3578` (2026-12-04), merged to `main` and
released as `field-wallet-testnet-preview-4`. The GitHub releases and tags for
Previews 2 and 3 were deleted on 2026-12-04 and will not be recreated.
Severity: **High.** Discovered and confirmed 2026-12-03.

## Summary

The packaged Field Wallet testnet release starts a QML inspector server that
listens on **every network interface, TCP port 3768, without
authentication**. Anyone who can reach that port can evaluate QML and
JavaScript inside the wallet's user interface. That gives them access to the
wallet backend the interface uses: the recovery phrase while it is on screen,
passwords while they are typed, account and balance data, and the wallet
actions the interface can trigger.

The inspector can invoke the UI backend's methods, and those calls reach
Field's core wallet module exactly as the interface's own calls do. No
transaction could be sent this way, because the core module refuses every
submission at its disabled submission gate
(`kTransactionSubmissionEnabled = false`), whoever calls it.

## Affected releases

| Release | Commit | Affected | Status |
|---|---|---|---|
| Testnet Preview 3 | `cb88803a0e25ff1e126afaef9aaece21d6bc01d3` | Yes (confirmed natively) | Withdrawn: release and tag deleted |
| Testnet Preview 2 | `3dc8c8fcbc36c347d8e431fa7a6424b135165d20` | Yes (same pinned host and inspector) | Withdrawn: release and tag deleted |
| Release build of any commit before the fix | before `aff581a` | Yes | Do not distribute |
| Testnet Preview 4 | `field-wallet-testnet-preview-4` | **No** (fixed) | Current pre-release |
| Development builds (`.#ui-dev`, `nix run`) | all | Yes, by design for debugging; see below | Developer use only |

The commits remain in the repository history, so a release built from them
would still contain the inspector. Do not build or distribute release
packages from them.

Earlier previews have not been checked.

## Confirmed behaviour (macOS, Apple Silicon, 2026-12-03)

Native diagnostic run of the Preview 3 release as published at the time
(`/nix/store/ndwqrr5daazrlrmik64a3pfcp2258ch5-field-wallet-testnet`) with an
empty, disposable data folder:

- The standalone host process (`logos-standalone-app`) listened on `*:3768`
  over IPv6 with IPv4 mapping, so on all interfaces.
- Over both `127.0.0.1` and the machine's LAN address (`192.168.1.124`), with
  no authentication, `evaluate` succeeded: `1 + 1` returned `2`;
  `typeof backend` returned `object`; `backend.recoveryPhrase` (string),
  `backend.openWallet` and `backend.executeTransaction` (functions) were
  reachable; `Qt.openUrlExternally` was available.
- No wallet existed in the diagnostic instance and no values were read.

## Root cause

- Field's release runs the Logos standalone host
  (`logos-co/logos-standalone-app` at `fdc5ff1`), built by
  `logos-module-builder` (`4b79982`) from the host's default package.
- That package defaults to `enableInspector = true` and configures
  `-DENABLE_QML_INSPECTOR=ON` even for `CMAKE_BUILD_TYPE=Release`
  (`nix/app.nix`). The host then calls `InspectorServer::attach(&window)`
  (`app/main.cpp`).
- The inspector comes from `logos-co/logos-qt-mcp` (`1fea509`).
  `InspectorServer::start` calls `listen(QHostAddress::Any, port)` with port
  3768 by default and no authentication. Its commands include `getTree`,
  `getProperties`, `setProperty`, `callMethod`, `screenshot`, `click`,
  `sendKeys`, `evaluate` and file-dialog actions
  (`qt-plugin/inspectorserver.cpp`).
- The inspector can be switched off only at build time. `QML_INSPECTOR_PORT`
  changes the port, and Field's launcher already drops it, so no runtime
  setting disables it.
- Qt's own QML debugger is not involved: the host compiles in neither
  `QQmlDebuggingEnabler` nor `QT_QML_DEBUG`, and the launcher refuses
  `-qmljsdebugger`.

## Impact

- **Confidentiality:** recovery phrases while displayed, passwords as they
  are typed (a risk beyond testnet if a password is reused), screenshots,
  account identifiers, balances and activity.
- **Integrity:** a remote party can drive the interface as the user and
  invoke UI backend methods, which call into the core wallet module, for
  example creating wallets or accounts, confirming a recovery-phrase backup
  without the check, preparing transfers or binding the pinned zone. The
  core's disabled submission gate still refuses any transaction submission,
  including one requested this way.
- **Reach:** any device that can route to the Mac on TCP 3768, including
  other devices on the same Wi-Fi network, unless a firewall blocks it. The
  macOS application firewall is off by default.

## Immediate mitigation for testers

1. **Stop running Preview 2 and Preview 3.** Both have been withdrawn. Quit
   Field Wallet and remove the build (for example the `~/field-wallet-testnet`
   link created by the install instructions).
2. Wait for Preview 4. If you must run an affected build in the meantime,
   use it only on a network you fully trust, with the macOS firewall on
   (System Settings → Network → Firewall) and incoming connections denied for
   `logos-standalone-app`.
3. Treat any recovery phrase displayed, and any password typed, in an
   affected release while on a shared network as exposed. These are testnet
   wallets; do not reuse those passwords or phrases elsewhere.

## Remediation (branch `security/disable-qml-inspector`)

- The release is built with the same pinned host source and inputs, but with
  `enableInspector = false` and without `logos-qt-mcp`, through the module
  builder's `logosStandalone` override. Only the release changes;
  development outputs keep the inspector for intentional debugging.
- Regression checks:
  - `nix build .#release-security-check`: the release closure contains
    exactly the inspector-free host, no `logos-qt-mcp`, no inspector markers
    in any Logos or Field path, and no QML debugging enabler in the host.
  - `nix build .#release-launcher-test`: `-qmljsdebugger` variants are
    refused; `QML_INSPECTOR_PORT`, `QT_QML_DEBUG`, `QML_DEBUG_ARGS` and
    `QT_QML_DEBUG_NO_WARNING` never reach the app.
  - `scripts/validate-clean-checkout.sh`: the release starts with those
    variables set; after its backend answers, `scripts/check-no-listeners.sh`
    must find the application process, see open files of every process in
    its tree, report no TCP listener and no bound UDP socket, and get a
    definite refusal on port 3768 at loopback and every active interface
    address. The check fails closed on missing tools, missing processes,
    inspection errors or incomplete visibility, and has its own positive and
    negative tests (`scripts/tests/test-check-no-listeners.sh`). (Added after
    Daybreak's review: the first version discarded lsof errors and treated
    an empty result as proof.)
- Loopback-only binding was rejected as the fix: the release has no need for
  an inspector at all.

## Remediation validation (macOS, Apple Silicon, 2026-12-04)

Fix commit `b3639d2`, branch head `de6d641`:

- `.#release-security-check` passed:
  - the release closure contains only the inspector-free host
    `/nix/store/az935cf7fsf0633w0xd9gxfkj4nql9hd-logos-standalone-app-1.0.0`;
  - `logos-qt-mcp` is not in the closure;
  - no Logos or Field path in the closure contains inspector markers;
  - the host binaries contain no QML debugging enabler.
- Release `/nix/store/p4qsf2bs5zwl7kcz1cw68kbcgipzxi38-field-wallet-testnet`
  built. The development build still uses the inspector-enabled host
  (`/nix/store/vfzdcnscq2pssd29khd6462g0p04vdiy-logos-standalone-app-1.0.0`,
  the same host as Preview 3); the release host is different and contains no
  inspector.
- `.#release-launcher-test` passed, including the new `-qmljsdebugger`
  variants and the dropped debugging variables.
- Runtime test of the packaged release with an empty disposable data folder,
  started with `QML_INSPECTOR_PORT=3768`, `QT_QML_DEBUG=1`,
  `QML_DEBUG_ARGS=port:3768,block` and `QT_QML_DEBUG_NO_WARNING=1`:
  - three `-qmljsdebugger` launches were refused (exit 64) and created no
    data folder;
  - the app started and `field_wallet` answered status; the module and UI
    plugin loaded;
  - none of the 6 processes in the app tree held a TCP listening socket or a
    UDP socket;
  - port 3768 was closed on `127.0.0.1` and on the LAN address
    `192.168.1.124`;
  - no inspector or Qt QML debugger message was logged.
- Full native regression: core 266/266, UI backend and amount suites, QML
  23/23, `ui-dev` build, release build, launcher isolation test.
- Clean GitHub checkout of `security/disable-qml-inspector` at `de6d641`
  (`VALIDATE_TESTS=1`, 2026-12-04T08:02Z): release
  `/nix/store/p4qsf2bs5zwl7kcz1cw68kbcgipzxi38-field-wallet-testnet`, core
  266/266, every startup check passed, including the new checks: no TCP
  listening sockets in the app process tree, and port 3768 closed.

## Final verification (aff581a, 2026-12-04)

Daybreak's conditions on the first remediation (fail-closed socket
validation, advisory corrections, native evidence) were addressed in
`3597650` and `aff581a`, and Daybreak issued a final **GO** at `aff581a`.

Native run on macOS (Apple Silicon) at `aff581a`, disposable data only:

- Validator self-tests 13/13 (`scripts/tests/test-check-no-listeners.sh`),
  including the active-interface case.
- `.#release-security-check`, release build
  (`/nix/store/p4qsf2bs5zwl7kcz1cw68kbcgipzxi38-field-wallet-testnet`), the
  development build keeping the inspector on a separate host, and
  `.#release-launcher-test` all passed.
- Packaged release started with the hostile debugging variables: three
  `-qmljsdebugger` launches refused (exit 64, no data created); the backend
  answered status; module and UI plugin loaded from the store; the fail-closed
  check found the application process, saw open files of all 6 processes in
  its tree, reported no TCP listener and no bound UDP socket without error,
  and port 3768 was refused on `127.0.0.1`, `::1`, `192.168.1.124` and three
  global IPv6 interface addresses; no inspector or Qt QML debugger message.
- Core 266/266, UI backend and amount suites, QML 23/23.
- Clean GitHub checkout of `aff581a` (`VALIDATE_TESTS=1`): release
  `/nix/store/p4qsf2bs5zwl7kcz1cw68kbcgipzxi38-field-wallet-testnet`, core
  266/266, every startup check passed, including "no network listeners
  (fail-closed inspection of the app process tree)" and "port 3768 refused on
  loopback and active interfaces".

## Development builds

`.#ui-dev` and `nix run` still include the inspector, and it still listens on
every interface without authentication, because that is how the upstream
library behaves. Use development builds only on trusted networks or behind
a firewall, and never with wallets that matter.

## Basecamp

According to the inspected source (`logos-co/logos-basecamp` `flake.nix` at
`7c10276`), Basecamp's distributed build configuration (`appDistributed` and
the mock variants) sets `enableInspector = false`. That indicates Field
running inside a distributed Basecamp build would not expose this
inspector, but the runtime behaviour of the Basecamp packages actually
shipped to users has **not** been verified (for example, by checking a
released Basecamp app for a listener on port 3768). Basecamp's development
and test variants (`appDistributedWithInspector`, `appStandalonePortable`,
the macOS test app) enable the inspector and, by the same source, have the
same network exposure. The Field module itself contains no inspector.

## Upstream

Field is reporting to Logos (drafts prepared; not published with exploit
details):

- `logos-standalone-app`: default `enableInspector` to `false` for the
  default package, provide an explicit inspector variant for development and
  tests, and document the exposure.
- `logos-qt-mcp`: listen on loopback only, require a per-session token, and
  make `evaluate` and other state-changing commands opt-in.

Disclosure should describe the risk without a ready-to-use exploit until
Logos and Basecamp developers have been informed.

## Independent review scope

For the reviewer, on `security/disable-qml-inspector`:

1. Confirm the release closure contains no inspector: review
   `modules/field_wallet_ui/flake.nix` (`standaloneNoInspector`,
   `baseRelease`) and `nix/release-security-check.nix`, and that the
   inspector-free host is built from the same pinned source and inputs as
   upstream's default.
2. Confirm development outputs are unchanged and the release cannot be
   switched back to an inspector-enabled host by environment variables or
   arguments (`nix/release.nix`, `nix/release-launcher-test.nix`).
3. Confirm the native evidence: the packaged release holds no TCP listening
   socket while running with hostile debugging variables, and the release
   functions normally with disposable data.
4. Check for any other network listener or debugging entry point in the
   release closure (Qt remote objects use local sockets; verify).
5. Review this advisory for accuracy and for safe disclosure wording.

Out of scope: transaction submission, Keycard, and Preview 4 publication
(which follows the review, with explicit authorization). The withdrawn
releases and tags are not recreated.

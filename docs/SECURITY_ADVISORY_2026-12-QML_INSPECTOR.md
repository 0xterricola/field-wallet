# Security advisory: network-reachable QML inspector in Testnet Previews 2 and 3

Status: **remediation prepared, pending independent review.** No fixed
release has been published yet.
Severity: **High.** Discovered and confirmed 2026-12-03.

## Summary

The packaged Field Wallet testnet release starts a QML inspector server that
listens on **every network interface, TCP port 3768, without
authentication**. Anyone who can reach that port can evaluate QML and
JavaScript inside the wallet's user interface. That gives them access to the
wallet backend the interface uses: the recovery phrase while it is on screen,
passwords while they are typed, account and balance data, and the wallet
actions the interface can trigger.

Transaction submission is disabled in Field's core module, which the
inspector cannot reach, so no transaction could be sent through this
exposure.

## Affected releases

| Release | Commit | Affected |
|---|---|---|
| `field-wallet-testnet-preview-3` | `cb88803` | Yes (confirmed natively) |
| `field-wallet-testnet-preview-2` | `3dc8c8f` | Yes (same pinned host and inspector) |
| Development builds (`.#ui-dev`, `nix run`) | all | Yes, by design for debugging; see below |

Earlier previews have not been checked.

## Confirmed behaviour (macOS, Apple Silicon, 2026-12-03)

Native diagnostic run of the published Preview 3 release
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
- **Integrity:** a remote party can drive the interface as the user, for
  example creating wallets or accounts, confirming a recovery-phrase backup
  without the check, preparing transfers or binding the pinned zone.
  Submission stays disabled in the core module.
- **Reach:** any device that can route to the Mac on TCP 3768, including
  other devices on the same Wi-Fi network, unless a firewall blocks it. The
  macOS application firewall is off by default.

## Immediate mitigation for testers

1. **Stop using Preview 2 and Preview 3**, or quit Field Wallet whenever you
   are on a network you do not fully trust.
2. If you must run it, turn on the macOS firewall (System Settings →
   Network → Firewall) and deny incoming connections for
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
    variables set and must hold no TCP listening socket, with port 3768
    closed.
- Loopback-only binding was rejected as the fix: the release has no need for
  an inspector at all.

## Development builds

`.#ui-dev` and `nix run` still include the inspector, and it still listens on
every interface without authentication, because that is how the upstream
library behaves. Use development builds only on trusted networks or behind
a firewall, and never with wallets that matter.

## Basecamp

Basecamp's shipping builds (`appDistributed` and the mock variants in
`logos-co/logos-basecamp` `flake.nix` at `7c10276`) set
`enableInspector = false`, so Field running inside a shipped Basecamp is not
exposed by this inspector. Basecamp's development and test variants
(`appDistributedWithInspector`, `appStandalonePortable`, the macOS test app)
enable it and have the same network exposure. The Field module itself
contains no inspector.

## Upstream

Field plans to report to Logos:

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

Out of scope: transaction submission, Keycard, and changes to existing tags
or the published Preview 3 release.

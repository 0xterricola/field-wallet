# Historical README: Testnet Preview era (archived)

> **Archived.** This is the project README as it stood before the first official
> Basecamp release, kept unchanged below for the record of the Testnet Previews:
> release status, preview build instructions, validation and roadmap. It is not
> current guidance. Previews 2 and 3 were withdrawn; see the
> [security advisory](../SECURITY_ADVISORY_2026-12-QML_INSPECTOR.md). Current README:
> [../../README.md](../../README.md). Release index: [../RELEASE_HISTORY.md](../RELEASE_HISTORY.md).

---

<p align="center">
  <img src="../../modules/field_wallet_ui/src/qml/assets/branding/field-hero.png" alt="Field" width="100%">
</p>

<h1 align="center">
  <img src="../../modules/field_wallet_ui/src/icons/field_wallet.png" alt="" width="48" valign="middle">
  Field Wallet
</h1>

<p align="center">
  A self-custodial wallet for Logos Execution Zones (LEZ), with public and
  private accounts, a wallet CLI and a Wallet Provider SDK.
</p>

<p align="center">
  <a href="https://github.com/0xterricola/field-wallet/releases/tag/field-wallet-testnet-preview-4"><b>Latest release: Testnet Preview 4</b></a>
  ·
  <a href="docs/SECURITY_ADVISORY_2026-12-QML_INSPECTOR.md">Security advisory</a>
  ·
  <a href="docs/GETTING_STARTED.md">Getting started</a>
  ·
  <a href="docs/TESTER_GUIDE.md">Tester guide</a>
  ·
  <a href="docs/RELEASE_NOTES_TESTNET_PREVIEW.md">Release notes</a>
  ·
  <a href="docs/RELEASE_CAPABILITIES.md">Capabilities</a>
</p>

> **Experimental, testnet only.** Do not use real funds or a recovery phrase
> that protects anything of value. The latest published release (Testnet
> Preview 4) cannot send. `main` has since added guarded testnet sending and
> more (see [Status on `main`](#status-on-main)); it is not yet released.
> Testnet Previews 2 and 3 were withdrawn for a security issue fixed in
> Preview 4 ([advisory](../SECURITY_ADVISORY_2026-12-QML_INSPECTOR.md)); do
> not run them.

Field is a desktop wallet for Logos Execution Zones, packaged as Logos
modules. It manages password-encrypted software wallets holding multiple
public and private accounts, with keys stored locally, and exposes a permissioned provider interface through which other Logos modules
can request account access and propose transactions for user approval. Key
storage, private execution, proof generation and transaction construction
are delegated to the official `lez_core` module; Field implements wallet
lifecycle, account management, application permissions and the approval
boundary. Field targets LEZ testnet v0.4 and is being developed toward
[Logos λPrize LP-0021: LEZ Wallet and Provider SDK](https://github.com/logos-co/lambda-prize/blob/master/prizes/LP-0021.md);
see [LP-0021 alignment](../LP-0021_ALIGNMENT.md) for status.

## Release status

| Preview | Commit | Status |
| --- | --- | --- |
| [Testnet Preview 4](https://github.com/0xterricola/field-wallet/releases/tag/field-wallet-testnet-preview-4) | published with the release | **Current** (GitHub pre-release) |
| Testnet Preview 3 | `cb88803a0e25ff1e126afaef9aaece21d6bc01d3` | Withdrawn (release and tag deleted) |
| Testnet Preview 2 | `3dc8c8fcbc36c347d8e431fa7a6424b135165d20` | Withdrawn (release and tag deleted) |

- Targets LEZ testnet v0.4: Logos LEZ v0.4.1 (`3478211`) through `lez_core`
  0.8.0 (`bffb708`). Software wallets only; transaction submission is
  switched off in code.
- Preview 4 builds the release without the QML inspector that made Previews
  2 and 3 reachable over the network, and adds release checks that keep it
  out. Daybreak issued an independent **GO** for this fix at
  `aff581a15ddf20a3386b38d673965d03d95b3578`
  ([advisory](../SECURITY_ADVISORY_2026-12-QML_INSPECTOR.md)).
- Validated on a single machine (macOS, Apple Silicon). Results from other
  machines are welcome: see [Contributing and testing](#contributing-and-testing).

## Status on `main`

What is merged, what automated tests and macOS (Apple silicon) validation
runs cover, and what still needs Basecamp or live proof. "Live" means
exercised on the public LEZ v0.4 testnet or in Basecamp with this code on
official `lez_core` 0.8.1 (`6f12c25`) and LEZ v0.4.1 (`3478211`). Per-feature
detail: [docs/RELEASE_CAPABILITIES.md](../RELEASE_CAPABILITIES.md).

| Feature | In `main` | Tested (unit, UI and macOS runs) | Still needs live or Basecamp proof |
| --- | --- | --- | --- |
| Wallets, recovery, accounts, zone binding, balances | Yes | Yes | Validated live earlier (Previews 3-4); re-check in Basecamp |
| Public Send (unsigned review at your maximum fee, guarded submission) | Yes | Yes | A live testnet send with official Core |
| Shielding, owned private-to-private transfer, deshielding | Yes | Yes | A live send with this code on official Core |
| Sending to another wallet's private account (public receive keys) | This branch | Yes | Disposable-chain run (`scripts/e2e/field-devnet-all-routes.py`); receiving needs LEZ module PR #101 |
| One Send design (Public/Private × My account/Another wallet, named routes, Requests) | This branch | Yes (QML) | Basecamp review |
| App proposals on all seven native routes, separate private-account approval, Review in Send | This branch | Yes (Core, backend, QML, SDK, CLI) | An app in Basecamp |
| Activity, unknown-outcome handling, Requests | Yes | Yes | Live network drops with sending enabled |
| Network Activity (read-only history) | Yes | Yes | Refresh needs block discovery, which official Core 0.8.1 does not expose |
| Provider SDK and scoped app permissions | Yes | Yes, incl. the SDK against Field's generated bindings | An app in Basecamp |
| Testimonial app: connect, account choice, review | Yes (publication disabled) | Yes | Publication needs a Core release that can submit it |
| Connected Apps: list and disconnect app grants (wallet menu) | This branch | Yes | Basecamp |
| CLI (reviewed sends on every route) and loopback devnet demo | Yes (macOS packages) | Yes, offline | A run against a real disposable sequencer (automatic Linux CI job added, not yet run) |
| Release packages and catalog preparation | Yes | Packages built and checked on macOS | Signing, catalog publication, a fresh Basecamp install |
| Fungible tokens: discovery and balances in Assets | This branch (read-only) | Yes | A verified token program on the zone; sends stay disabled ([docs/TOKENS.md](../TOKENS.md)) |
| Dec 20 candidate interface: onboarding, unified dashboard, wallet menu, startup reveal, original icon | This branch | Yes | Basecamp review |

## Current capabilities

| | |
| --- | --- |
| **Encrypted wallets** | Create, open and switch between named, password-encrypted v0.4 software wallets. Cooperating Field processes cannot use the same data folder or wallet at the same time. |
| **Recovery** | The recovery phrase is shown once as numbered words and confirmed with three random words before it is cleared. Restore from a phrase with a full chain sync; a restore that fails or is interrupted is kept unchanged and never opened. Until a restored wallet's chain sync is proven, fee review and transaction preparation are refused. |
| **Public and private accounts** | Create, name and select multiple public and private (shielded) accounts per wallet; public and private account creation is validated live. New accounts are saved to disk before their IDs are shown. Private balances and private transfer routes are implemented but not yet validated live. |
| **Verified zone binding** | New wallets are bound to an independently verified testnet zone. Existing wallets are bound only after you review and confirm the zone, and an existing zone is never overwritten. |
| **Balances and receive** | Public balances shown as TestToken (10^9 base units, as the official LEZ Wallet shows them); exact base units remain selectable (`nativeAmountStyle`). Show and copy an account address to receive. |
| **Fee review** | Prepare a transfer and review its fee with a dry run that broadcasts nothing. |
| **Activity** | Requests persist across restarts. Uncertain outcomes are marked "do not resend" and are never retried. |
| **Privacy screen** | Hide the interface with the privacy toggle or **Cmd+L / Ctrl+L**. This is a visual screen; it does not lock or encrypt the wallet. |
| **Provider SDK and app approvals** | Apps use the C++ SDK (`sdk/cpp`, [worked examples](../../sdk/cpp/README.md)) to request least-privilege, wallet- and zone-bound scopes, ask separately for one private account, and propose transfers on every native route or program calls. You approve in **Connected apps**, review each proposal in Send and approve once; apps never sign or submit. Not yet validated with a live third-party app. |

Feature-by-feature status, including what is validated live and what is
covered by tests only: [docs/RELEASE_CAPABILITIES.md](../RELEASE_CAPABILITIES.md).

## Quick start

Requirements: macOS on Apple Silicon (the validated platform),
[Nix](https://nixos.org/download) with flakes enabled, several GB of free disk
space and patience for the first build.

```sh
git clone https://github.com/0xterricola/field-wallet.git
cd field-wallet
git checkout --detach field-wallet-testnet-preview-4
git rev-parse HEAD
cd modules/field_wallet_ui
nix build .#release --accept-flake-config -o ~/field-wallet-testnet
~/field-wallet-testnet/bin/field-wallet-testnet
```

`git rev-parse HEAD` must print the commit published on the
[release page](https://github.com/0xterricola/field-wallet/releases/tag/field-wallet-testnet-preview-4).
Install only with `.#release`. Never use `ui-dev` or `nix run` for testing:
those are development builds and include a network-reachable debugging
inspector.

The launcher keeps wallets in its own data folder,
`~/Library/Application Support/FieldWallet-testnet-v04` on macOS, and refuses
to use your Logos folders. What to try, warnings you may see and how to report
problems: [docs/TESTER_GUIDE.md](../TESTER_GUIDE.md).

## Security and privacy

- **Security advisory.** A network-reachable QML inspector in the packaged
  Logos standalone host led to the withdrawal of Previews 2 and 3
  ([advisory](../SECURITY_ADVISORY_2026-12-QML_INSPECTOR.md)). Preview 4 removes it from the release, and
  every release validation now fails if the app holds any network listener.
- **Independent reviews.** Daybreak issued two scoped verdicts, neither of
  which is a comprehensive security certification: a **GO** for the v0.4
  migration and its remediation at
  `ce83c3e7caf66b39a285eab5fc794e2afbd3f73d`
  ([record](../DAYBREAK_REVIEW_REMEDIATION.md)), and a final **GO** for the
  Preview 4 inspector remediation at
  `aff581a15ddf20a3386b38d673965d03d95b3578`
  ([advisory](../SECURITY_ADVISORY_2026-12-QML_INSPECTOR.md)).
- **Experimental testnet submission.** Ordinary packages enable guarded
  wallet-owned public native transfers on the reviewed LEZ testnet only.
  Other execution routes remain disabled. Never use real funds.
- **Nondestructive recovery.** Field never deletes wallet data to recover from
  a failed or interrupted restore. Such a wallet is quarantined: listed with
  its state, never opened, switched to or reused, and left for you to handle.
  After a restore, fee review and transaction preparation are refused until
  the wallet has provably synced to the chain tip. Execution remains
  subject to the submission, eligibility and fee safeguards.
- **Process isolation.** Cooperating Field processes hold exclusive locks, so
  only one can use a data folder or wallet at a time; programs that use
  `lez_core` directly are not covered. The release launcher loads only its
  packaged interface and refuses shared and Logos folders.
- **Basecamp shares the LEZ wallet session.** In Basecamp, every module can
  reach the wallet open in LEZ Core and, by default, call it without Field's
  approval. Trust every module with LEZ Core access and every operator
  capability holder. Field does not isolate wallet keys from these callers.
  Basecamp can be started in a hardened mode that lets only Field
  call LEZ Core, at the cost of other LEZ apps. Never expose Field or LEZ Core
  through the JSON-RPC Bridge. See
  [Basecamp security boundaries](../BASECAMP_SECURITY.md).
- **Field-managed persistence.** Field's own writes (wallet configs, the
  transaction journal, restore and recovery markers) are anchored to a
  verified folder, never follow symlinks, and are flushed before they replace
  anything. File operations performed inside upstream LEZ are not covered by
  these guarantees.
- **Durable, conservative transaction records.** Requests are journaled before
  anything could be sent; an outcome that cannot be proven is treated as
  "may have been sent" and never retried.
- **Opt-in diagnostics.** Off by default; when enabled they log allowlisted
  outcome codes and never recovery phrases, passwords or keys.
- **Known privacy limitations.** The upstream LEZ wallet stores its nullifier
  cache unencrypted and unauthenticated. Display names and the last selected
  account are kept unencrypted in Field's data folder for the Basecamp
  profile. Names from earlier versions stay in the shared settings and are not
  migrated
  ([details](../BASECAMP_SECURITY.md#wallet-names-from-earlier-versions)).
  Field has no analytics, price feeds or remote backup.

## Current limitations

- **Sending:** the published Preview 4 cannot send. On `main`, wallet-owned
  testnet sends are guarded and not yet exercised live with official Core.
- **Keycard is unavailable.** The previous integration has to be adapted to
  LEZ v0.4 key rotation and the current upstream wallet interfaces, which
  expose no Keycard entry points ([review](../KEYCARD_V04_REVIEW.md)).
- **Read-only tokens:** token holdings and a transfer preview; token writes
  and Testimonial publication stay disabled on official Core 0.8.1
  (actor authorization `c4a403de` is not in 0.8.1).
- **Receiving a private payment from another wallet** needs the pending-message
  calls of LEZ module PR #101, which official Core 0.8.1 does not have.
- **Basecamp:** Field runs in Basecamp 0.4.0, validated in disposable
  profiles from locally built packages; it is not yet installable from a
  module catalog, and Basecamp shares the LEZ wallet session between apps
  ([security boundaries](../BASECAMP_SECURITY.md)).
- **Legacy v0.3 wallets are not supported** and are refused; there is no
  migration.
- **Seed restore recovers discovered accounts.** Restoring from a phrase
  brings back the accounts the chain scan discovers and initializes, not
  necessarily every account the original wallet held.
- **Large-history restore:** a new restore scans in batches of 5 blocks to stay under the
  sequencer's 10 MiB response limit. This mitigation is unverified until the restore-chunk test
  passes; adaptive or resumable restore needs upstream Core.
- **Plaintext nullifier cache** in the upstream LEZ wallet (reported upstream).
- **Single-machine validation.** Validated on one Apple Silicon Mac. The CLI is
  packaged for macOS only; Linux is not yet built or tested.
- Inclusion shown in Activity is the sequencer's report; the wallet cannot yet
  tell whether a transaction succeeded or reverted.

## Architecture

Two C++20 Logos modules and a Qt Quick interface:

```text
FieldWalletView.qml
        |
field_wallet_ui — Qt backend / Qt Remote Objects (.rep)
        |
        | generated Logos module calls
        v
field_wallet — wallet lifecycle, accounts, zone binding, permissions,
               transaction journal, restore quarantine
        ^                                      |
        | authenticated provider calls         | LEZ module calls
        |                                      v
Third-party Logos modules (Field SDK)       lez_core 0.8.1
                                               |
                                      LEZ v0.4.1 testnet sequencer
```

`field-wallet-cli` runs the same `field_wallet` Core headlessly (`docs/CLI.md`).

- `field_wallet` (core module, `mkLogosModule`) depends on `lez_core` and
  delegates wallet storage, accounts, balances and transfers to it. Field does
  not implement its own LEZ cryptography, proving system or token program.
- `field_wallet_ui` (`ui_qml` module, `mkLogosQmlModule`) depends on
  `field_wallet`. The release target packages both with the Logos standalone
  host and an isolating launcher.
- Provider callers are identified by the Logos runtime, not by anything an
  application claims. Grants and proposals are scoped to the open wallet, and
  granting access never authorizes a transaction.

| Path | Purpose |
| --- | --- |
| [modules/field_wallet/src/](../../modules/field_wallet/src/) | Wallet lifecycle, restore guard, zone binding, provider permissions, transaction journal and submission gate. |
| [modules/field_wallet/tests/](../../modules/field_wallet/tests/) | Core unit tests. |
| [modules/field_wallet_ui/src/](../../modules/field_wallet_ui/src/) | Qt backend, remote-object interface, QML and artwork. |
| [modules/field_wallet_ui/tests/](../../modules/field_wallet_ui/tests/) | Backend, amount and QML tests against a simulated Logos transport. |
| [scripts/validate-clean-checkout.sh](../../scripts/validate-clean-checkout.sh) | Clean-checkout build, test and isolated startup check. |
| [docs/](../) | Release, review, migration and design documents. |

Design direction: [docs/ARCHITECTURE.md](../ARCHITECTURE.md) and
[docs/PROVIDER.md](../PROVIDER.md). Migration evidence:
[docs/TESTNET_V04_MIGRATION.md](../TESTNET_V04_MIGRATION.md).

## Development and testing

Each module has its own flake and lock file; there is no root flake. Use Nix
with flakes enabled.

```sh
cd modules/field_wallet
nix build '.#unit-tests' -L -o result-tests
./result-tests/bin/field_wallet_tests
```

```sh
cd modules/field_wallet_ui
bash tests/run-native-tests.sh
nix build '.#ui-dev' -o result-ui-dev
./run-field-wallet
nix build '.#release' -o result-release
nix build '.#release-launcher-test' --no-link
```

`tests/run-native-tests.sh` runs the backend, amount and QML suites inside the
UI flake's dev shell ([details](../../modules/field_wallet_ui/tests/README.md)).
`./run-field-wallet` starts the development app with QML reloading.

Development outputs (`ui-dev`, `nix run`, `./run-field-wallet`) include the
Logos QML inspector for debugging, and it listens on every network interface
without authentication. Use them only in an isolated development environment
with disposable wallets. The release build (`.#release`) is built without the
inspector; it is the only output to install or test.

Release checks:

```sh
cd modules/field_wallet_ui
nix build '.#release-security-check' --no-link
cd ../..
bash scripts/tests/test-check-no-listeners.sh
```

`.#release-security-check` fails if the release contains the inspector or a
QML debugging enabler. The second command runs the self-tests of the
fail-closed no-listener check used by the validator below.

Clean-clone validation takes a repository URL and a branch or tag name (not
a commit hash; the default is a historical branch, so always pass one):

```sh
VALIDATE_TESTS=1 bash scripts/validate-clean-checkout.sh \
  https://github.com/0xterricola/field-wallet.git field-wallet-testnet-preview-4
```

Validation of the Preview 4 code (macOS, Apple Silicon): **266 core tests**,
the backend and amount suites, **23 QML tests**, 13 validator self-tests, the
release security check, the standalone `ui-dev` build, the release build and
the launcher isolation test all pass, and a clean GitHub checkout builds,
starts in isolation and holds no network listener. There is no CI
workflow yet.

## Roadmap

A proposed order, not a committed schedule:

1. **Release security hardening (done in Preview 4).** The release is built
   without the QML inspector, and release checks keep it out.
2. **Basecamp integration and module catalog publication (next).** Run Field inside
   Basecamp and publish installable modules through a Logos module catalog.
3. **Safe transaction execution.** Resolve the submission blockers (upstream
   fee caps, explicit fee-payer authorization, reconciliation and receipts),
   validate end to end on disposable wallets, then enable sending through a
   reviewed change.
4. **Fungible token support.** Token holdings and transfers for public and
   private accounts.
5. **Wallet Provider SDK and dApp approval flows.** Package and document the
   provider interface and connect it to connection, account-selection and
   approval prompts with readable transaction effects.
6. **On-chain testimonial mini-app.** A reference application built on the
   SDK.
7. **Program source verification.** Show whether a called program's source is
   verified before approval.
8. **CLI, platform compatibility and integration CI.** A wallet CLI, Linux
   validation alongside macOS, and real-sequencer integration tests in CI.
9. **Hardware signing (optional, later).** Keycard support adapted to LEZ
   v0.4 key rotation and the upstream wallet interfaces
   ([proposal](../proposals/EXTERNAL_SIGNER_NONCE_ROTATION.md)).

## Contributing and testing

Testers and developers are very welcome.

- **Try Preview 4** with the [tester guide](../TESTER_GUIDE.md) and report
  what you see.
- **Validate on your machine** with the
  [second-machine procedure](../SECOND_MACHINE_VALIDATION.md): about
  15 minutes plus the first build. Reports from other Macs and from Linux are
  especially useful.
- **Report issues** on [GitHub Issues](https://github.com/0xterricola/field-wallet/issues).
  Never include recovery phrases, passwords or `storage.json` files.
- **Build on Field**: the provider design is in [docs/PROVIDER.md](../PROVIDER.md);
  reach out through an issue if you want to integrate an application.

## License

Field Wallet's original code is licensed under either of

- the [MIT license](../../LICENSE-MIT), or
- the [Apache License, Version 2.0](../../LICENSE-APACHE),

at your option (SPDX: `MIT OR Apache-2.0`). Copyright 2026 0xterricola.

Some files are not covered by that grant, including:

- the patches applied to upstream LEZ code;
- the compiled Testimonial program bytes;
- the images.

They are listed, with their known notices and the questions still open, in
[THIRD_PARTY_NOTICES.md](../../THIRD_PARTY_NOTICES.md). Dependencies fetched at build
time keep their own licenses.

Unless you state otherwise, any contribution you intentionally submit for
inclusion is dual-licensed as above, without additional terms or conditions.

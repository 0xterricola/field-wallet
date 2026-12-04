<p align="center">
  <img src="modules/field_wallet_ui/src/qml/assets/branding/field-hero.png" alt="Field" width="100%">
</p>

<h1 align="center">
  <img src="modules/field_wallet_ui/src/icons/field_wallet.png" alt="" width="48" valign="middle">
  Field Wallet
</h1>

<p align="center">
  A self-custodial wallet for Logos Execution Zones (LEZ), with public and
  private accounts and a Wallet Provider SDK in development.
</p>

<p align="center">
  <a href="https://github.com/0xterricola/field-wallet/releases/tag/field-wallet-testnet-preview-3"><b>Latest release: Testnet Preview 3</b></a>
  ·
  <a href="docs/TESTER_GUIDE.md">Tester guide</a>
  ·
  <a href="docs/RELEASE_NOTES_TESTNET_PREVIEW.md">Release notes</a>
  ·
  <a href="docs/RELEASE_CAPABILITIES.md">Capabilities</a>
</p>

> **Experimental, testnet only.** Sending transactions is disabled in this
> preview. Do not use real funds or a recovery phrase that protects anything
> of value.

Field is a desktop wallet for Logos Execution Zones, packaged as Logos
modules. It manages password-encrypted software wallets holding multiple
public and private accounts, with keys stored locally, and exposes a permissioned provider interface through which other Logos modules
can request account access and propose transactions for user approval. Key
storage, private execution, proof generation and transaction construction
are delegated to the official `lez_core` module; Field implements wallet
lifecycle, account management, application permissions and the approval
boundary. Field targets LEZ testnet v0.4 and is being developed toward
[Logos λPrize LP-0021: LEZ Wallet and Provider SDK](https://github.com/logos-co/lambda-prize/blob/master/prizes/LP-0021.md);
see [LP-0021 alignment](docs/LP-0021_ALIGNMENT.md) for status.

## Latest release

**[Testnet Preview 3](https://github.com/0xterricola/field-wallet/releases/tag/field-wallet-testnet-preview-3)**
(`field-wallet-testnet-preview-3`, commit
`cb88803a0e25ff1e126afaef9aaece21d6bc01d3`), published as a GitHub
pre-release.

- Targets LEZ testnet v0.4: Logos LEZ v0.4.1 (`3478211`) through `lez_core`
  0.8.0 (`bffb708`).
- Software wallets only. Transaction submission is switched off in code.
- Received an independent security review verdict of **GO**
  ([review record](docs/DAYBREAK_REVIEW_REMEDIATION.md)).
- Validated on a single machine (macOS, Apple Silicon). Results from other
  machines are welcome: see [Contributing and testing](#contributing-and-testing).

## Current capabilities

| | |
| --- | --- |
| **Encrypted wallets** | Create, open and switch between named, password-encrypted v0.4 software wallets. Only one Field process can use a data folder or wallet at a time. |
| **Recovery** | The recovery phrase is shown once as numbered words and confirmed with three random words before it is cleared. Restore from a phrase with a full chain sync; a restore that fails or is interrupted is kept unchanged and never opened. |
| **Public and private accounts** | Create, name and select multiple public and private (shielded) accounts per wallet. New accounts are saved to disk before their IDs are shown. |
| **Verified zone binding** | New wallets are bound to an independently verified testnet zone. Existing wallets are bound only after you review and confirm the zone, and an existing zone is never overwritten. |
| **Balances and receive** | Public balances in exact base units with digit grouping. Show and copy an account address to receive. |
| **Fee review** | Prepare a transfer and review its fee with a dry run that broadcasts nothing. |
| **Activity** | Requests persist across restarts. Uncertain outcomes are marked "do not resend" and are never retried. |
| **Privacy screen** | Hide the interface with the privacy toggle or **Cmd+L / Ctrl+L**. This is a visual screen; it does not lock or encrypt the wallet. |
| **Provider infrastructure** | Logos modules request separate, wallet-scoped capabilities (account identity, balance, transfer proposals) that the user grants and can revoke. Execution stays disabled with submission. |

Feature-by-feature status, including what is validated live and what is
covered by tests only: [docs/RELEASE_CAPABILITIES.md](docs/RELEASE_CAPABILITIES.md).

## Quick start

Requirements: macOS on Apple Silicon (the validated platform),
[Nix](https://nixos.org/download) with flakes enabled, several GB of free disk
space and patience for the first build.

```sh
git clone https://github.com/0xterricola/field-wallet.git
cd field-wallet
git checkout --detach field-wallet-testnet-preview-3
git rev-parse HEAD
cd modules/field_wallet_ui
nix build .#release --accept-flake-config -o ~/field-wallet-testnet
~/field-wallet-testnet/bin/field-wallet-testnet
```

`git rev-parse HEAD` must print `cb88803a0e25ff1e126afaef9aaece21d6bc01d3`.
Accept the Logos binary cache when Nix asks, or let it build everything
locally.

The launcher keeps wallets in its own data folder,
`~/Library/Application Support/FieldWallet-testnet-v04` on macOS, and refuses
to use your Logos folders. What to try, warnings you may see and how to report
problems: [docs/TESTER_GUIDE.md](docs/TESTER_GUIDE.md).

## Security and privacy

- **Independent review.** Daybreak reviewed the migration through several
  rounds and issued a **GO** for this preview at
  `ce83c3e7caf66b39a285eab5fc794e2afbd3f73d`. Every finding, its reproduction,
  fix and tests are recorded in
  [docs/DAYBREAK_REVIEW_REMEDIATION.md](docs/DAYBREAK_REVIEW_REMEDIATION.md).
- **Submission is off in code.** `kTransactionSubmissionEnabled = false`
  closes every send route, and a test asserts it.
- **Nondestructive recovery.** Field never deletes wallet data to recover from
  a failed or interrupted restore. Such a wallet is quarantined: listed with
  its state, never opened, switched to or reused, and left for you to handle.
  After a restore, sending stays blocked until the wallet has provably synced
  to the chain tip.
- **Process isolation.** One process per data folder and wallet; wallet file
  writes are confined to a verified folder, never follow symlinks, and are
  flushed before they replace anything. The release launcher loads only its
  packaged interface and refuses shared and Logos folders.
- **Durable, conservative transaction records.** Requests are journaled before
  anything could be sent; an outcome that cannot be proven is treated as
  "may have been sent" and never retried.
- **Opt-in diagnostics.** Off by default; when enabled they log allowlisted
  outcome codes and never recovery phrases, passwords or keys.
- **Known privacy limitations.** The upstream LEZ wallet stores its nullifier
  cache unencrypted and unauthenticated. Display names and the last selected
  account are kept in the Logos app's settings. Field has no analytics, price
  feeds or remote backup.

## Current limitations

- **Sending is disabled.** Fee review is a dry run only.
- **Keycard and other hardware signers are unavailable**; LEZ v0.4.1 disables
  them upstream.
- **Legacy v0.3 wallets are not supported** and are refused; there is no
  migration.
- **Seed restore recovers discovered accounts.** Restoring from a phrase
  brings back the accounts the chain scan discovers and initializes, not
  necessarily every account the original wallet held.
- **Plaintext nullifier cache** in the upstream LEZ wallet (reported upstream).
- **Single-machine validation.** Validated on one Apple Silicon Mac; Linux may
  build but is untested.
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
Third-party Logos modules                   lez_core 0.8.0
                                               |
                                      LEZ v0.4.1 testnet sequencer
```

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
| [modules/field_wallet/src/](modules/field_wallet/src/) | Wallet lifecycle, restore guard, zone binding, provider permissions, transaction journal and submission gate. |
| [modules/field_wallet/tests/](modules/field_wallet/tests/) | Core unit tests. |
| [modules/field_wallet_ui/src/](modules/field_wallet_ui/src/) | Qt backend, remote-object interface, QML and artwork. |
| [modules/field_wallet_ui/tests/](modules/field_wallet_ui/tests/) | Backend, amount and QML tests against a simulated Logos transport. |
| [scripts/validate-clean-checkout.sh](scripts/validate-clean-checkout.sh) | Clean-checkout build, test and isolated startup check. |
| [docs/](docs/) | Release, review, migration and design documents. |

Design direction: [docs/ARCHITECTURE.md](docs/ARCHITECTURE.md) and
[docs/PROVIDER.md](docs/PROVIDER.md). Migration evidence:
[docs/TESTNET_V04_MIGRATION.md](docs/TESTNET_V04_MIGRATION.md).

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
UI flake's dev shell ([details](modules/field_wallet_ui/tests/README.md)).
`./run-field-wallet` starts the development app with QML reloading.

From a clean clone of any branch or tag:

```sh
VALIDATE_TESTS=1 bash scripts/validate-clean-checkout.sh \
  https://github.com/0xterricola/field-wallet.git field-wallet-testnet-preview-3
```

Validation of the release code (macOS, Apple Silicon): **266 core tests**,
the backend and amount suites, **23 QML tests**, the standalone `ui-dev`
build, the release build and the launcher isolation test all pass, and a
clean GitHub checkout builds and starts in isolation. There is no CI
workflow yet.

## Roadmap

A proposed order, not a committed schedule:

1. **Release security hardening.** Remove development-only functionality
   from release builds and add release checks that keep it out.
2. **Basecamp integration and module catalog publication.** Run Field inside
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
9. **Hardware signing (optional, later).** Keycard support once upstream LEZ
   re-enables external signers
   ([proposal](docs/proposals/EXTERNAL_SIGNER_NONCE_ROTATION.md)).

## Contributing and testing

Testers and developers are very welcome.

- **Try the preview** with the [tester guide](docs/TESTER_GUIDE.md) and
  report what you see.
- **Validate on your machine** with the
  [second-machine procedure](docs/SECOND_MACHINE_VALIDATION.md): about
  15 minutes plus the first build. Reports from other Macs and from Linux are
  especially useful.
- **Report issues** on [GitHub Issues](https://github.com/0xterricola/field-wallet/issues).
  Never include recovery phrases, passwords or `storage.json` files.
- **Build on Field**: the provider design is in [docs/PROVIDER.md](docs/PROVIDER.md);
  reach out through an issue if you want to integrate an application.

<p align="center">
  <img src="modules/field_wallet_ui/src/qml/assets/branding/field-hero.png" alt="Field" width="100%">
</p>

<h1 align="center">
  <img src="modules/field_wallet_ui/src/icons/field_wallet.png" alt="" width="48" valign="middle">
  Field Wallet
</h1>

<p align="center">
  A self-custodial wallet and application provider for Logos Execution Zones.
</p>

<p align="center">
  <a href="docs/GETTING_STARTED.md">Getting started</a>
  ·
  <a href="sdk/cpp/README.md">Developer SDK</a>
  ·
  <a href="docs/ARCHITECTURE.md">Architecture</a>
  ·
  <a href="docs/RELEASE_CAPABILITIES.md">Capabilities</a>
</p>

Field Wallet is a native application for Logos Basecamp that brings public and
private accounts, asset management, payments, and application approvals into
one interface. It gives users control of their wallets and gives developers a
consistent way to request wallet access and transactions without handling
private keys.

Field builds on the official Logos Execution Zone (LEZ) wallet stack. It
focuses on the experience of using LEZ and building applications for it,
rather than introducing a separate execution or cryptography layer.

> **Release status:** Field Wallet 0.2.0 targets the official LEZ v0.4 testnet.
> The release candidate is undergoing final CI and catalog qualification.
> Use testnet funds and a dedicated testnet recovery phrase only.

## Wallet

| Feature | What you can do |
| --- | --- |
| **Wallet management** | Create, restore, and switch locally stored, password-encrypted software wallets. |
| **Public and private accounts** | Manage multiple accounts, check balances, and move assets between your own accounts or other wallets. |
| **Native payments** | Send and receive TestToken, shield funds into private accounts, transfer privately, and deshield to public accounts. |
| **Fungible tokens** | Discover and track token holdings, initialize supported holdings, and send or receive tokens through the normal wallet flow. |
| **Private Inbox** | Discover incoming private payments and review individual claims, including the account paying the network fee. |
| **Transaction review and activity** | Review the amount, recipient, network fee, and relevant risks before approval; follow submissions and verified receipts in Activity. |
| **Connected apps** | Choose which accounts and capabilities apps may access, review each transaction proposal, and revoke access at any time. |

Public and private accounts are part of the same wallet experience. Private
balances are synchronized with the verified zone, with freshness and progress
made visible. The sender and fee payer are identified separately when they
differ. Private payment requests and claims preserve the boundaries of the
selected account.

For detailed usage and current protocol limits, see
[Getting started](docs/GETTING_STARTED.md),
[Fungible tokens](docs/TOKENS.md), and [Private Receive](docs/PRIVATE_RECEIVE.md).

## Getting started

Field is designed to run inside [Logos Basecamp](https://docs.logos.co/basecamp/install-logos-basecamp),
with no separate wallet service or browser extension.

Once the catalog release is published and verified:

1. Install Logos Basecamp and open its Package Manager.
2. Add the Terricola catalog and verify the Field Wallet release signer.
3. Install Field Wallet and create or restore a dedicated testnet wallet.
4. Choose an account, fund it using testnet assets, and explore Send, Receive, and connected applications.

The [installation guide](docs/GETTING_STARTED.md) contains the configured
catalog URL, signer identity, supported platform targets, and the full
walkthrough. Only install from a trusted, verified release.

## Build applications with Field

Field exposes an application-facing wallet provider through a header-only
C++20 SDK for native Logos modules. Applications ask for permission and
propose transactions; Field manages account selection, review, signing, and
submission.

An application can:

- Request scoped access to a user-selected account and its balance.
- Propose supported native and fungible-token transfers.
- Propose supported generic public program calls, with registered IDL data
  for human-readable review.
- Read the status of its requests and recover pending program proposals.

Connecting an app does not authorize a transaction. Private-account access
requires separate consent, and each transaction remains subject to explicit
wallet approval.

### Provider SDK

The SDK is available as the CMake target `Field::Provider` and requires
C++20 and `nlohmann_json` 3.11 or newer.

```sh
cmake -S sdk/cpp -B /tmp/field-provider-sdk -DBUILD_TESTING=ON
cmake --build /tmp/field-provider-sdk
ctest --test-dir /tmp/field-provider-sdk --output-on-failure
```

Start with the [SDK integration guide](sdk/cpp/README.md) and
[provider specification](docs/PROVIDER.md).

### Testimonial reference application

[Testimonial](sdk/cpp/examples/testimonial-demo/README.md) is a separate
Basecamp application built with the Field Provider SDK. It demonstrates
connecting a wallet, preparing an app-defined program instruction, reviewing
its decoded inputs and fee in Field, and reading back the resulting on-chain
record. The app does not hold wallet keys or submit transactions itself.

The [Testimonial V2 program](programs/testimonial-v2/README.md) and its
registry and deployment evidence are included in this repository.

## Architecture

```text
  Field Wallet UI     Native Logos applications     Field CLI
         |                     |                       |
         |              Field Provider SDK            |
         +---------------------+-----------------------+
                               |
                      Field Wallet Core
                Accounts · Permissions · Review
                               |
                   Field-owned LEZ adapter
                               |
                 Official LEZ WalletCore 0.4.1
                               |
                         LEZ sequencer
```

Field is composed of two Basecamp modules, `field_wallet` and
`field_wallet_ui`. The wallet owns one Rust WalletCore session through its
adapter over unchanged official LEZ 0.4.1 APIs, pinned to revision
`3478211`. It does not depend on a separate catalog `lez_core` module.
The adapter provides the supported wallet and application operations while
preserving the official execution and proof primitives.

The [architecture](docs/ARCHITECTURE.md) and [adapter design](docs/FIELD_LEZ_ADAPTER_DESIGN.md)
explain the integration boundary, including compatibility with official
Core 0.8.1.

## Security and privacy

- **Self-custody:** software wallet keys stay local, and wallet storage is
  password-encrypted. Applications never receive private keys.
- **Explicit approval:** connections, private-account disclosure, and
  transaction approvals are distinct decisions. Fee and program evidence
  are presented before supported execution.
- **Transaction safety:** requests are journaled before submission; ambiguous
  outcomes are checked against the original request, not automatically retried.
- **Privacy:** Field does not include analytics, price feeds, or remote backup.
  Private execution uses LEZ's official primitives. It does not promise
  absolute anonymity; public fee payments, shared receive information, and
  protocol metadata can expose relationships.

Use only trusted native Basecamp modules. The host permission boundary is not
an operating-system sandbox, and the upstream LEZ nullifier cache is not
encrypted. Never open the same vault in two active runtimes or expose the
wallet through a shared JSON-RPC Bridge.

See the [security boundaries](docs/BASECAMP_SECURITY.md),
[release history and security advisories](docs/RELEASE_HISTORY.md), and
[wallet migration guide](docs/FIELD_WALLET_MIGRATION.md).

## Development and verification

This repository includes the wallet modules, C++ provider SDK, reference
applications, LEZ program sources, CLI, and test and packaging infrastructure.
Development uses Nix with flakes enabled.

From the repository root:

```sh
cd modules/field_wallet
nix build '.#unit-tests' -L -o result-tests
./result-tests/bin/field_wallet_tests
cd ../field_wallet_ui
bash tests/run-native-tests.sh
```

The [Field CLI](docs/CLI.md) is a headless development and acceptance tool
for inspecting disposable wallets and exercising reviewed native payment
routes. Do not point it at an active Basecamp vault. Development UI targets
may expose a debugging inspector; use them only in an isolated environment.

A Linux CI workflow exercises all seven native payment routes against a real
disposable standalone LEZ sequencer in RISC0 DEV MODE. This is separate
from proof-enabled official-testnet validation. All seven fungible-token
journeys and the Testimonial publication lifecycle passed live in ordinary
Basecamp integration checkpoints. Final CI, platform installation, and
catalog qualification remain separate; the
[capability matrix](docs/RELEASE_CAPABILITIES.md) documents evidence and
remaining limitations, including native exact-message claim retesting,
unadmitted public recipients, and incomplete remote history discovery.

## Documentation

| Audience | Resources |
| --- | --- |
| Wallet users | [Getting started](docs/GETTING_STARTED.md) · [Tokens](docs/TOKENS.md) · [Private Receive](docs/PRIVATE_RECEIVE.md) · [Fee review](docs/NATIVE_SEND_FEE_REVIEW.md) |
| Application developers | [Provider SDK](sdk/cpp/README.md) · [Provider interface](docs/PROVIDER.md) · [Testimonial example](sdk/cpp/examples/testimonial-demo/README.md) |
| Contributors | [Architecture](docs/ARCHITECTURE.md) · [Adapter design](docs/FIELD_LEZ_ADAPTER_DESIGN.md) · [CLI](docs/CLI.md) · [Package verification](docs/RELEASE_REBIND.md) |
| Security and release reviewers | [Capabilities](docs/RELEASE_CAPABILITIES.md) · [Security](docs/BASECAMP_SECURITY.md) · [Upstream limitations](docs/OFFICIAL_CORE_BLOCKERS.md) · [Release history](docs/RELEASE_HISTORY.md) |
| Logos ecosystem | [LP-0021 alignment](docs/LP-0021_ALIGNMENT.md) · [Evaluator walkthrough](docs/EVALUATOR_DEMO.md) |

Field Wallet is developed toward
[Logos λPrize LP-0021](https://github.com/logos-co/lambda-prize/blob/master/prizes/LP-0021.md).
Feedback and contributions are welcome through
[GitHub Issues](https://github.com/0xterricola/field-wallet/issues).
Never include recovery phrases, passwords, private keys, or wallet storage files
in an issue.

## License

Field Wallet's original code is licensed under either the [MIT License](LICENSE-MIT)
or [Apache License 2.0](LICENSE-APACHE), at your option
(SPDX: `MIT OR Apache-2.0`). Copyright 2026 0xterricola.

Upstream patches and images are excluded from that grant. Dependencies retain
their own licenses. [Third-party notices](THIRD_PARTY_NOTICES.md) document
bundled and host-provided components, license texts, and outstanding
licensing questions. Unless stated otherwise, contributions intentionally
submitted for inclusion are dual-licensed on the same terms.

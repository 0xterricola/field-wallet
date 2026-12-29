<p align="center">
  <img src="modules/field_wallet_ui/src/qml/assets/branding/field-hero.png" alt="Field" width="100%">
</p>

<h1 align="center">
  <img src="modules/field_wallet_ui/src/icons/field_wallet.png" alt="" width="48" valign="middle">
  Field Wallet
</h1>

<p align="center">
  A self-custodial Basecamp wallet for Logos Execution Zones (LEZ), with public and
  private accounts, a wallet CLI and a Wallet Provider SDK.
</p>

<p align="center">
  <a href="docs/GETTING_STARTED.md">Getting started</a>
  ·
  <a href="docs/RELEASE_CAPABILITIES.md">Capabilities</a>
  ·
  <a href="sdk/cpp/README.md">Provider SDK</a>
  ·
  <a href="docs/CLI.md">CLI</a>
  ·
  <a href="docs/RELEASE_HISTORY.md">Release history and security advisories</a>
</p>

> **Field Wallet 0.2.0, the first official Basecamp release, is being prepared and is
> not yet published.** It targets the LEZ testnet v0.4. Use testnet funds only, and never a
> recovery phrase that protects anything of value.

Field runs inside Basecamp as two Logos modules: `field_wallet` (Core) and
`field_wallet_ui` (view). It keeps password-encrypted software wallets with several public
and private accounts, with keys stored locally. Other Basecamp apps can ask, with your
approval, to see an account or to propose a transfer or program call. Field holds one Rust wallet session through a Field-owned adapter over unchanged official LEZ 0.4.1 WalletCore APIs
(`3478211`, the revision pinned by official `lez_core` 0.8.1); it does not share a
`lez_core` module session. Field handles the wallet lifecycle, accounts, app permissions
and the approval boundary. The standalone official Core 0.8.1 generic interface drops
actor authorization, so Field's reviewed generic program calls use the adapter path, not
that interface (see [capabilities](docs/RELEASE_CAPABILITIES.md)). It is built toward
[Logos λPrize LP-0021](https://github.com/logos-co/lambda-prize/blob/master/prizes/LP-0021.md)
([alignment](docs/LP-0021_ALIGNMENT.md)).

## Install in Basecamp

When the release is published, Field is installed from its Basecamp catalog.
Field does not depend on a catalog `lez_core` module: its adapter owns its own
single Rust wallet session over unchanged official LEZ 0.4.1 WalletCore APIs. The steps are in
[Getting started](docs/GETTING_STARTED.md): add the catalog, check the release signer, install
**Field Wallet**, then create or restore a wallet. The guide lists the configured catalog address and
signer; verify them against the final publication before installing.

## What 0.2.0 does

- **Wallets:** create, restore, open and switch encrypted v0.4 wallets, with a recovery-phrase
  check, verified zone binding and nondestructive recovery. A failed restore is quarantined,
  never reused.
- **Accounts:** several public and private accounts. Private balances show when they were last
  synced, and private state syncs one bounded batch at a time while a private account is
  selected and the wallet is idle.
- **Send:** one dialog for every route official Core 0.8.1 supports:
  - Public send, Shield, Private transfer, Deshield;
  - Private payment to another wallet by its public receive keys.

  You choose Public or Private and My account or Another wallet. The route is named and
  never changes silently. Check the network fee without signing; public-funded routes use a user-selected fee
  buffer (10% by default), while private-funded routes approve a read-only reserve,
  not an enforceable maximum. [Fee review](docs/NATIVE_SEND_FEE_REVIEW.md).
- **Activity:** scoped to the selected account. You can copy a transaction hash, and on the
  official testnet the explorer link. An unknown outcome is never resent.
- **Apps:** apps connect with least-privilege, wallet- and zone-bound scopes. Private accounts
  need a separate approval. App transfer proposals are reviewed in Send and approved once;
  apps never sign or submit ([provider](docs/PROVIDER.md), [SDK](sdk/cpp/README.md)).
- **Tokens:** tracked fungible holdings, public associated/direct holdings and private token-specific receiving. All seven transfer journeys passed in ordinary-package testnet walkthroughs at signed checkpoints, including both foreign-private sends and exact recipient Inbox claims. [Token trust and limits](docs/TOKENS.md).
- **CLI:** `field-wallet-cli` sends on every route, with the same reviews
  ([CLI](docs/CLI.md)).

Feature-by-feature status and evidence: [docs/RELEASE_CAPABILITIES.md](docs/RELEASE_CAPABILITIES.md).

**Private Receive:** a private recipient shares both public receive keys and explicitly
claims native credits in Inbox using an owned public fee payer. Ordinary Basecamp packages
passed official-testnet acceptance for both foreign-private routes on 2026-12-25. See
[Private Receive](docs/PRIVATE_RECEIVE.md) for the evidence and the remaining
historical receipt-identity limitation and the current exact selected claim path.

## Limits and open gates

The standalone official Core 0.8.1 generic interface cannot execute
actor-authorized program calls (`c4a403de` is not in 0.8.1). Field keeps that
route closed and uses its own adapter over unchanged official LEZ 0.4.1 for
reviewed generic public calls. Open items, kept explicit
([details](docs/OFFICIAL_CORE_BLOCKERS.md)):
- ordinary-package token journey acceptance: all seven passed at signed checkpoints, including both foreign-private sends and exact Inbox claims; final frozen package, CI and catalog qualification remain separate; token initialization and receive-link preparation also have live evidence ([matrix](docs/RELEASE_CAPABILITIES.md#fungible-token-acceptance-official-testnet-ordinary-basecamp));
- Testimonial V2 publication: live publication and exact app readback passed through the adapter in ordinary packages on 2026-12-29, including the signed compact review UI
  ([design and remaining work](docs/FIELD_LEZ_ADAPTER_DESIGN.md));
- a first credit to an external public account that is not yet on chain (initial-key send);
- discovery of full remote transaction history and adaptive or resumable restore. Known local transactions support verified read-only sequencer execution receipts and actual receipt gas through the Field adapter when available; the signed UI displays Gas used, Estimated gas and Gas limit separately. Testimonial execution receipt and fee reconciliation passed live; a complete final frozen-package gas-display smoke check remains separate.

New restores scan in small block batches to stay under the sequencer's response limit. This is
a mitigation, not resumable restore.

## Security and privacy

[User product contract](docs/USER_RELEASE_CONTRACT.md): acceptance tests use the ordinary Basecamp package, with no special operator or activation workflow.

- **Advisories:** [release history and security advisories](docs/RELEASE_HISTORY.md). Release
  builds exclude the QML inspector, and validation fails if the app holds a network listener.
- **Reviews:** scoped independent reviews, not a comprehensive certification
  ([record](docs/DAYBREAK_REVIEW_REMEDIATION.md)).
- **Field-owned wallet session:** the direct adapter holds its own private LEZ wallet handle,
  separate from any official `lez_core` instance. It uses Field-managed storage with cooperative
  exclusive locks. Move legacy vaults offline; never open the same vault or seed in two active
  runtimes. Only install trusted native modules; host caller identity and advisory locks are not
  an OS sandbox. Do not expose Field or Core through a JSON-RPC Bridge
  ([boundaries](docs/BASECAMP_SECURITY.md), [migration](docs/FIELD_WALLET_MIGRATION.md)).
- **Persistence and records:** Field's own writes are anchored, never follow symlinks and are
  flushed before they replace anything. Requests are journaled before anything could be sent,
  and an unproven outcome is treated as "may have been sent".
- **Privacy:** no analytics, price feeds or remote backup. Diagnostics are opt-in and never log
  phrases, passwords or keys. The upstream LEZ nullifier cache is unencrypted.

## Architecture

```text
FieldWalletView.qml → field_wallet_ui (Qt backend) → field_wallet (Core) → Field-owned Rust WalletCore → official LEZ 0.4.1 APIs → LEZ sequencer
                                                          ↑
                         Basecamp apps (Field Provider SDK): authenticated provider calls
```

[docs/ARCHITECTURE.md](docs/ARCHITECTURE.md) · [docs/PROVIDER.md](docs/PROVIDER.md) ·
`field-wallet-cli` runs the same Core headlessly.

## Development

Each module has its own flake and lock file. Use Nix with flakes enabled.

```sh
cd modules/field_wallet && nix build '.#unit-tests' -L -o result-tests && ./result-tests/bin/field_wallet_tests
cd ../field_wallet_ui && bash tests/run-native-tests.sh
```

- **Packages:** reproducible package builds from a committed revision with
  `scripts/release/build-packages.sh` ([rebind and verification](docs/RELEASE_REBIND.md)).
- **CI:** a Linux job runs every native route through Field on a disposable standalone
  sequencer (`.github/workflows/field-linux-all-routes-e2e.yml`).
- **Evaluator walkthrough:** [docs/EVALUATOR_DEMO.md](docs/EVALUATOR_DEMO.md).
- **Development outputs:** `ui-dev`, `nix run` and `./run-field-wallet` include a debugging
  inspector reachable over the network. Use them only in isolated environments with disposable
  wallets.

Report issues on [GitHub Issues](https://github.com/0xterricola/field-wallet/issues). Never
include recovery phrases, passwords or `storage.json` files.

## License

Field Wallet's original code is licensed under either of the [MIT license](LICENSE-MIT) or the
[Apache License, Version 2.0](LICENSE-APACHE), at your option (SPDX: `MIT OR Apache-2.0`).
Copyright 2026 0xterricola.

Some files are not covered by that grant: the patches applied to upstream LEZ code and the
images. Dependencies keep their own licenses.
[THIRD_PARTY_NOTICES.md](THIRD_PARTY_NOTICES.md) is the one inventory of all of these. It lists
what each package bundles and what the host provides, the upstream license texts, and the
questions still open. Unless you state otherwise, any
contribution you intentionally submit for inclusion is dual-licensed as above, without
additional terms or conditions.

# Field Wallet 0.2.0 release notes

Published December 30, 2026 through the [Terricola catalog](RELEASE_CATALOG.md).
All four v0.2.0 packages are signed and contain macOS ARM64 and Linux AMD64
variants. The release uses Field's single Rust WalletCore session over
unchanged official LEZ `3478211` (pinned by official Core 0.8.1 `6f12c25`),
without a separate catalog `lez_core` dependency. The exact released source
is [9d05c31](https://github.com/0xterricola/field-wallet/tree/9d05c3139cb1731c495afa55bf9bd60a797c811a).
Official standalone Linux CI passed. Published-package installation and
runtime qualification, licensing questions and LP-0021 adoption remain
separate from publication.

## New

- **Send:** one design for every route. Choose Public or Private, then My
  account or Another wallet. The dialog names the route (Public send, Shield,
  Private transfer, Private payment, Deshield) and never changes it silently.
  Requests lists saved and app requests; Cancel request is durable.
- **Payments to another wallet's private account** by its two public receive
  keys, from public or private accounts. Shown as waiting for the recipient's
  wallet, never as received.
- **Apps:** proposals on all seven native routes; a separate private-account
  approval with its own disclosure; every proposal is reviewed in Send and
  approved once; apps never sign or submit.
- **SDK:** `PrivateAccountAccess`, foreign private routes with
  `RecipientKeys`, and the Native Routes worked example. Fixed: the SDK now
  accepts Field's acknowledgement of a private-access request (it was
  rejected as an unknown outcome).
- **CLI:** reviewed sends on every route (`--to-keys`,
  `--accept-max-charge`, `--accept-reserve`).
- **Tokens:** ordinary Send/Receive, reviewed fungible holding initialization and transfers, public associated/direct holdings, private one-token holding and token-specific receive request. All seven journeys passed in ordinary testnet packages at signed checkpoints, including both foreign-private deliveries and their exact token Inbox claims. Canonical testnet mutable-program and linkability disclosures remain explicit.
- **Private Receive:** wallet-only Inbox claim through Field's adapter;
  ordinary packages passed official-testnet acceptance 2026-12-25 for both
  native foreign-private routes on the earlier position-only receipt path.
  Current exact-message fungible-token claim passed live; exact-message native retest remains pending (PRIVATE_RECEIVE.md).
  PR #101 remains a separate upstream wrapper.
- **Program calls:** reviewed generic public calls execute through Field's
  adapter over unchanged official LEZ 0.4.1; the standalone Core 0.8.1
  generic interface stays closed. Live Testimonial publication passed in
  guarded acceptance and ordinary packages on 2026-12-29, including the signed compact review UI and verified app readback.
- **CI:** an automatic Linux job runs every native route through Field on a
  disposable standalone sequencer.

## Final correction

- **Private balances:** Assets shows when private state was last synced successfully (never,
  syncing, synced, out of date, failed), persisted per wallet and zone; only a verified sync moves
  it. Field syncs in the background in bounded, serialized steps that back off on failure.
- **Activity:** scoped to the selected account (with Show all accounts); Copy hash, and Copy
  explorer link for the verified official testnet zone only.
- **Restore:** new restores scan in 10-block batches against the 10 MiB response limit.
  The pinned LEZ CLI read-only testnet restore succeeded with 10 blocks; Field GUI acceptance remains pending.
- **Docs:** sending to and receiving from another wallet's private account
  work through Field's adapter; only the standalone Core wrapper (#101)
  lacks the pending-receive call.

## Unchanged limits

- Native fee review is unsigned on all seven routes. Public-funded routes
  use the network quote plus a configurable buffer (10% default); private
  fees remain reserves, not enforceable maximums. Generic program quotes
  remain unavailable on stock Core. See [fee review](NATIVE_SEND_FEE_REVIEW.md).
- Ordinary-package evidence covers initialization, link preparation and all seven transfer journeys; published-package runtime qualification remains separate; see the [canonical matrix](RELEASE_CAPABILITIES.md#fungible-token-acceptance-official-testnet-ordinary-basecamp). First credit to an unadmitted
  external account through Field and resumable restore need upstream changes
  (`docs/OFFICIAL_CORE_BLOCKERS.md`). Verified execution receipts and actual
  receipt gas are adapter-supported when available, with Gas used, Estimated
  gas and Gas limit displayed separately in the signed UI; fresh Testimonial receipt and fee reconciliation passed; final gas-display smoke remains separate. Licensing clearance and adoption evidence remain open.

## Correction

Earlier notes listed three `test_testnet_release` failures. They came from a
local harness that compiled the test with the wrong define; with the CMake
define (`FIELD_WALLET_TESTNET_RELEASE_BUILD=1`) the test passes 5/5. No code
was changed.

## December 23 acceptance
All seven native routes passed through the Field CLI on the hardened
disposable loopback chain (DEV MODE, proofs skipped). Public Send charged
exactly the reviewed 4,432 base units, below the 4,876 cap. Final CLI parser
hardening passed focused tests. [Run record](validation/2026-12-23-native-send-loopback.md).
This is historical disposable-chain evidence, not proof-enabled acceptance of the published binaries.

## Post-integration cleanup

Field does not include a Testimonial composer, program identifier, decoder or ELF. Program reviews are generic and show exact instructions and registry claims; approved supported calls execute through the adapter path above; decoded fields come only from a program's registered IDL, hash-checked against its fresh LEZ Program Registry entry. Preview journal v7 is unsupported and must be preserved without rewrite when refused. Testimonial stays a separate app, bound to the Testimonial V2 program deployed and registered on the LEZ testnet (`6styXkgQQfpLAMsdXUheLntaMGvmbMRSjVv7SmLB5d23`, [receipt](../programs/testimonial-v2/deployments/lez-testnet/RECEIPT.json)).

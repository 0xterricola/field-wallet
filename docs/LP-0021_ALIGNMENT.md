# LP-0021 alignment

Field is being built toward
[Logos λPrize LP-0021: LEZ Wallet and Provider SDK ($20,000)](https://github.com/logos-co/lambda-prize/blob/master/prizes/LP-0021.md),
with context in the
[prize announcement](https://forum.logos.co/t/new-prize-lp-0021-lez-wallet-and-provider-sdk-20-000/1949).
The specification is authoritative. This document is a development checklist,
not a claim of acceptance or a submission.

History: the requirements below were first assessed against the
specification as supplied and reviewed on 2026-09-29 (initial repository
review at commit `42d0f17`), when it targeted LEZ testnet 0.3. They were
corrected on 2026-12-04 for the revised specification, which targets testnet
v0.4, no longer requires a dedicated faucet application, requires adoption
coverage on Linux and macOS, and recommends Windows and Android support.
Updated 2026-12-28 for the release integration checkpoints; the final source is not frozen. Canonical capability
status is in [RELEASE_CAPABILITIES.md](RELEASE_CAPABILITIES.md); this matrix
summarizes prize alignment only. Check the linked specification for its
current terms before relying on this list.

Evidence levels used below:
- **Merged:** in `main`.
- **Tested:** unit, backend and QML tests, plus automated macOS (Apple
  silicon) validation runs, including package builds and checks.
- **Live:** exercised on the public LEZ v0.4 testnet or in Basecamp with this
  code on official `lez_core` 0.8.1 and LEZ v0.4.1. Only live evidence
  demonstrates an outcome; most of the rows below still lack it.

## Network

The revised specification targets LEZ testnet v0.4 explicitly. Field targets
LEZ v0.4.1 (`3478211`) through Field's single Rust WalletCore session over unchanged official APIs (the revision pinned by official `lez_core` 0.8.1 `6f12c25`); Field does not depend on a catalog `lez_core` module.
Wallet lifecycle, accounts, balances and zone binding were validated live on
the public v0.4 testnet with earlier releases. Legacy v0.3 wallets are refused.

## Alignment matrix

Updated 2026-12-29. Unified seven-journey token candidate: all seven live operator-confirmed journeys, including both foreign-private sender and exact recipient claims, at signed checkpoints. See the canonical redacted matrix; no final package release is claimed. Compact review
UI is in the signed build with manual acceptance pending; catalog,
licensing and adoption gates remain open. Columns: **Implemented** (in this
branch), **Tested** (automated; "mock" means a recorded stand-in, never a
live chain), **Live proof** (only what was actually run on a chain or in
Basecamp with this code), **Upstream blocked** (named official-Core gaps).

| Required outcome | Implemented | Tested | Live proof | Upstream blocked |
| --- | --- | --- | --- | --- |
| Native assets on public/private accounts | Public and private accounts and balances; every wallet-owned native route: Public Send, shield, owned private → private, deshield to owned or admitted foreign public, public → foreign private and private → foreign private by public receive keys. One Send design: independent Public/Private and My account/Another wallet choices, explicit route names, no silent route change. | Core unit, backend, QML (`test_sendDesignContractRoutesPickerAndReviewActions`), CLI. | Earlier testnet validation of wallet lifecycle, accounts and balances (earlier releases). Field CLI R1–R7 passed on official pins in a disposable loopback chain (DEV MODE, proofs skipped), including the updated unsigned fee review. [Run record](validation/2026-12-23-native-send-loopback.md). Earlier ordinary live native shielding and both foreign-private native receipt journeys observed; complete final candidate native matrix pending. | Receiving another wallet's private payment: Field adapter Inbox claim, live-accepted in ordinary packages 2026-12-25 (PR #101 remains separate). First credit to an unadmitted foreign public account: initial-key send (LEZ #1199) not exposed. |
| Fungible tokens | Typed initialization and all seven user journeys; foreign-private token-specific request, sender receipt and exact Inbox claim with testnet disclosures. | Core, SDK, QML and verified disposable DEV MODE sender/receiver loops (proofs skipped). | All seven ordinary-package journeys passed at signed checkpoints, including both foreign-private sends and exact Inbox claims. See [canonical matrix](RELEASE_CAPABILITIES.md#fungible-token-acceptance-official-testnet-ordinary-basecamp). | Standalone Core wrapper limitations remain; Field owns one Rust WalletCore session using unchanged pinned source. |
| Multiple accounts, easy switching | Named wallets and accounts, owned-account picker in Send filtered by privacy and excluding the source, restart persistence. | Backend and QML. | Earlier testnet validation (earlier releases). | — |
| Documented Provider SDK (access, balances, transfers, contracts) | Header-only C++ SDK matching Field's methods; least-privilege scopes incl. separate `account.private.access`; all seven route proposals (`requestTransfer`, `RecipientKeys`); program-call proposals; worked examples: Testimonial, balance reader, poll vote, **Native Routes** (all routes + private consent). | SDK ctest (12 suites incl. `native_routes_flow`, mock Field through the real client and transport). | None with a third-party app. | — |
| Connection → account selection → approval before signing | Public connection for one account; separate private-access approval with disclosure; every app transfer is adopted into a wallet Send (**Review in Send**), fee-reviewed, approved once; authority rechecked before submission; apps never sign or submit. | Core (`test_app_native_routes`), backend, QML, SDK. | Ordinary Testimonial public connection and scoped account approval observed; fresh publication passed; generic third-party adoption remains pending. | — (app transfers are no longer a Core blocker). |
| Program verification and costs | Generic program registry freshness and author claims; raw instruction review and decoded fields only from a fresh hash-matched IDL. Publisher verification unavailable at runtime. Native Send and reviewed generic calls show unsigned fee review (public maximum or private reserve as applicable); generic execution runs through Field's adapter, not the stock Core interface. Signed UI displays Gas used, Estimated gas and Gas limit separately; adapter supports verified execution receipts and actual receipt gas when available. Fresh Testimonial receipt and exact fee reconciliation passed; final gas-display smoke remains separate. | Core and QML; `test_lp21_readiness` proves the gate refuses on 0.8.1 capabilities. | None. | Stock Core interface only: actor authorization and remote receipt lookup (Field adapter provides verified receipts/actual gas for known local transactions). |
| Testimonial reference app | Separate SDK app for the deployed, registered Testimonial V2 program (`6styXkgQ…d23`): connect, account selection, V2 instruction, registered IDL attached, decoded review in Field; submission ID SHA-256("LP-0021:github.com/0xterricola/field-wallet") = `f0b52a48…c0fc` in program, IDL and app encoder. | SDK `testimonial_encoding` and `testimonial_flow`, Core `test_program_idl_review`, lezreg 0.2.1 codec cross-check, `test_testimonial_provenance.py`. | V2 deployed and registered on official testnet; recorded locally extended builder image and IDL retrieved directly from a Logos Storage node; label updated and independently matched to the LNS owner. [Provenance](../programs/testimonial-v2/deployments/lez-testnet/CANONICAL_VERIFICATION.json). Live publication through Field's adapter passed in guarded acceptance and fresh ordinary-package acceptance on 2026-12-29, including scoped connection, exact review, successful receipt and verified app readback. User-confirmed revocation and reconnect recovered the same verified entry without a duplicate request. Developer test is not independent adoption. Disposable DEV MODE proof does not count as live evidence. | Standalone Core interface: `c4a403de` backport (Field uses its adapter instead). |
| GUI, CLI, installable releases | Basecamp GUI; `field-wallet-cli` with reviewed sends on every route (`--to-keys`, `--accept-max-charge`, `--accept-reserve`, v2 receipts); reproducible package builds; catalog preparation. | CLI tests; release-script offline tests. | Earlier LP-0021 packages verified on macOS from a signed source tree; latest integrated macOS package build and checks passed; installation/acceptance of that exact candidate and Linux CI remain pending. | — (signing, catalog publication and licensing are release gates, not Core blockers). |
| Durable, permission-safe transactions | Encrypted wallets, conservative journal, unknown outcomes never resent, equivalent-unresolved protection, durable cancellation, durable revocation. Private balance freshness from verified syncs only, bounded serialized auto-sync. Account-scoped Activity with hash and official-explorer link copies. New restores scan in 10-block batches (configured before the handle opens). | Core (`test_sync_activity_restore`), backend, QML, CLI, SDK. | Disposable CLI Send duplicate protection and exact credit passed; Basecamp session behavior pending. Read-only pinned LEZ CLI restore on official testnet passed with 10 blocks; Field GUI restore remains to be verified. | Full remote history discovery, genuine lock and adaptive/resumable restore. Verified receipts/actual gas for known local transactions are adapter-supported. |
| Private-payment inbox | Native pending payments, public receive-key copy, wallet-only list/review/claim/check, public fee payer, durable exact-message and position barrier and receipt reconciliation. | Core model and UI tests; see [Private Receive](PRIVATE_RECEIVE.md). | Ordinary-package official-testnet acceptance passed 2026-12-25; earlier position-only receipt implementation; current exact-message fungible-token claims passed live for both foreign-private routes; exact-message native retest remains pending. | Stock Core #101 not merged; Field owns a Rust session using unchanged official LEZ APIs. |
| Real-sequencer tests in CI | `.github/workflows/field-linux-all-routes-e2e.yml` (push/PR, Linux standalone sequencer) plus the manual Public Send job. | Offline: harness unit tests (simulated, labelled). | Mac all-routes run passed on the revised fee flow (DEV MODE); final Linux CI on the integrated branch is pending. | — |
| Setup, CLI, Basecamp docs, worked SDK examples | README, Getting started, CLI all-routes walkthrough, SDK examples, evaluator demo (`docs/EVALUATOR_DEMO.md`), FURPS self-assessment, release notes. | Docs reviewed against code. | — | — |
| Public, rights-cleared submission | MIT/Apache-2.0 source. [THIRD_PARTY_NOTICES.md](../THIRD_PARTY_NOTICES.md) is the canonical inventory: bundled libraries, host dependencies, upstream license texts, Testimonial provenance. | — | — | Licensing clearance is an open release gate; open items listed in the inventory. |

## Adoption is required alongside the build

No adoption evidence is recorded in this repository yet. LP-0021 requires all
of the following, with adoption covering both Linux and macOS users (Windows
and Android support is recommended):

- **10 independent third-party developers**, independent of one another and
  the submitting team, each shipping a functional SDK-based Basecamp UI app
  with a public repository, genuine development history, and catalog
  publication under the specification's installation requirement.
- **150 on-chain testimonials from at least 150 distinct accounts**, submitted
  through the reference app on the official Logos zone and identifying this
  wallet/submission. Prior unrelated testnet activity matters to evaluation.
- Those testimonials spread over **at least two months**, with **at least 30
  new testimonials in each month**, attributable by submission identifier and
  on-chain timestamps.
- **30 Discord testimonials and 30 Twitter/X testimonials** describing actual
  use, supported by credible account histories.

Start developer onboarding and real user feedback as soon as a usable SDK and
reference flow ship. Keep app and repository links, testimonial transaction
references, monthly counts and social links as evidence. Meeting numerical
thresholds alone does not establish acceptance; the specification also
evaluates authenticity and the full functionality, usability, reliability,
performance and supportability criteria.

## Publication versus submission

The first release starts adoption; it is not a qualifying prize submission.
The catalog is still unpublished. Final source must be merged into the
default branch, ordinary package and exact live matrix accepted, rights/notices
inventory closed or accurately scoped, and real standalone-sequencer CI green.
Use the official catalog route with all four matching modular releases and
both macOS arm64 and Linux amd64 variants, then verify actual installations.
The specification recommends wider platform support but does not establish
a separate Windows/Android build gate.

## Submission requirements

LP-0021 is a first-qualifying-submission prize. The specification requires a
narrated demo, a clean-environment demo script and a FURPS self-assessment,
and limits submissions to three per team with at most one submission or
review per week.

The narrated walkthrough must demonstrate key and multi-account setup
including a private account, account funding, sending and receiving,
fungible-token usage, and the testimonial app's full connect → account
selection → approval → on-chain creation flow. A dedicated faucet
application is no longer required; check the specification for how funding
should be shown.

## Scope notes

A signer abstraction and Keycard integration are part of Field's own vision,
but hardware wallets are outside LP-0021's required scope. NFTs are optional;
the existing decoder does not make them a supported wallet feature.
Blockchain-layer accounts, staking, bridging and multi-zone management belong
to the follow-up LP-0022 scope. Price feeds, portfolio analytics, fiat ramps
and a new token program are not priorities for this prize.

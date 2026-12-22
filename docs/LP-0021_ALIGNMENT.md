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
Updated 2026-12-21 for `main` at `6e7356f` (after #19, #21 and #22) plus the
Connected Apps and release-packaging branch. Check the linked specification
for its current terms before relying on this list.

Evidence levels used below:
- **Merged:** in `main`.
- **Tested:** unit, backend and QML tests, plus automated macOS (Apple
  silicon) validation runs, including package builds and checks.
- **Live:** exercised on the public LEZ v0.4 testnet or in Basecamp with this
  code on official `lez_core` 0.8.1 and LEZ v0.4.1. Only live evidence
  demonstrates an outcome; most of the rows below still lack it.

## Network

The revised specification targets LEZ testnet v0.4 explicitly. Field targets
LEZ v0.4.1 (`3478211`) through the official `lez_core` 0.8.1 (`6f12c25`).
Wallet lifecycle, accounts, balances and zone binding were validated live on
the public v0.4 testnet with earlier releases. Legacy v0.3 wallets are refused.

## Alignment matrix

| Required outcome | Merged and tested | Still needed (live proof or work) |
| --- | --- | --- |
| Native and fungible-token assets on public/private accounts | Public and private accounts, balances, Receive details. Native routes: Public Send (unsigned review at the user's maximum fee), shielding, owned private-to-private and deshielding, behind guarded testnet submission. | Live sends with this code on official Core; fungible-token holdings and transfers (not in `main`). |
| Multiple public/private accounts with easy switching | Multiple named wallets and accounts, verified wallet discovery on setup, restart persistence. | Fuller account management as the specification needs. |
| Documented Provider SDK for access, balances/state, transfers and contract interactions | Typed C++ SDK (`sdk/cpp`) matching Field's provider methods exactly, compiled against Field's generated bindings; scoped, zone-bound permissions; the Testimonial app as a worked example. | Third-party apps built on it in Basecamp; transfer and contract surfaces beyond the Testimonial flow. |
| Connection → account selection → approval before signing/submission | Connection requests with one-account choice, Testimonial review in Field, Connected Apps list and disconnect (this branch). Provider execution stays refused. | Live consent in Basecamp; approval and submission of app transactions once Core can carry them. |
| Program verification and transaction costs | Testimonial program artifact checked against a pinned reference before review; fee review rows: estimate, enforced limit or reserve (never shown as a limit), payer, maximum debit. | Registry-based source verification for other programs; used gas once receipts exist upstream. |
| Testimonial reference app | Separate SDK app: connect, account selection, review in Field. Publication disabled. | On-chain publication, which needs a Core release that can submit it. |
| Basecamp GUI, CLI, and installable catalog releases | Basecamp GUI; `field-wallet-cli` (macOS); reproducible package builds from the committed revision (`scripts/release/build-packages.sh`); catalog preparation from verified signed packages. | Signed packages, catalog publication and a fresh Basecamp install from it; Linux CLI. |
| Testnet v0.4 operation | Earlier live validation of wallet lifecycle, accounts, balances, zone binding and fee review. | End-to-end transactions with official Core on the public testnet. |
| Durable keys/accounts and permission-safe transactions | Encrypted wallets; durable confined writes; conservative journal (unknown outcomes never retried); malformed submission replies treated as unknown; revocations that survive restart. | Network-drop testing with sending enabled. |
| No mandatory third-party services or unapproved disclosure | No analytics, price feeds or remote backup; Field contacts only the configured LEZ sequencer through `lez_core`. Known limitation: the upstream nullifier cache is unencrypted. | A full runtime and dependency network review. |
| Encrypted Logos Storage for remote persistence, if needed | No remote persistence. | If introduced, encrypt before upload and use Logos Storage. |
| Polished, responsive Linux and macOS experience | macOS (Apple silicon) tested; asynchronous operations with busy, error and unknown-outcome states. | Linux build and validation; multi-machine validation; Windows and Android as recommended. |
| Real-sequencer integration tests in green default-branch CI | Large unit, backend and QML suites; offline tests for release scripts; a loopback devnet CLI demo with offline tests; a clean-checkout validation script. | Standalone-sequencer end-to-end tests in default-branch CI. |
| Setup/CLI/Basecamp docs and worked SDK examples | CLI and devnet-demo docs, release-catalog guide, Testimonial walkthrough in the SDK example. | Basecamp install guide from the catalog; a reproducible clean-environment demo script. |
| Public, rights-cleared MIT and Apache-2.0 submission | Public repository. | Licensing, narrated walkthrough, adoption evidence and FURPS self-assessment. |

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

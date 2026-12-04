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
coverage on Linux and macOS, and recommends Windows and Android support. The
evidence column reflects the published Testnet Preview 3
(`field-wallet-testnet-preview-3`, commit
`cb88803a0e25ff1e126afaef9aaece21d6bc01d3`). Check the linked specification
for its current terms before relying on this list.

## Network

The revised specification targets LEZ testnet v0.4 explicitly. Field targets
LEZ v0.4.1 through `lez_core` 0.8.0 and has been validated live on the public
v0.4 testnet. Legacy v0.3 wallets are refused.

## Alignment matrix

| Required outcome | Evidence at Testnet Preview 3 | Remaining work / evidence |
| --- | --- | --- |
| Native and fungible-token assets on public/private accounts | Public and private account creation validated live; public balance display validated; four native-transfer routes implemented with v0.4 fee parameters; public transfer preparation and dry-run fee review validated. Token codec helpers exist but are not connected. | Enable submission (see `docs/RELEASE_READINESS_V04_SOFTWARE.md`, section H), working send/receive end to end, private balances, fungible-token holdings and transfers, and demonstrations for public and private paths. |
| Multiple public/private accounts with easy switching | Multiple named wallets and multiple public/private accounts per wallet; creation, naming, selection and restart persistence validated live; accounts are saved to disk before their IDs are shown. | Fuller account management (for example, hiding or archiving) as needed by the specification. |
| Documented Provider SDK for access, balances/state, transfers and contract interactions | Permissioned module APIs: separate capabilities for account identity, balance and transfer proposals; wallet-scoped grants; durable revocation; proposals for four native routes; request status. Design notes in `docs/PROVIDER.md`. Not validated live. | Package and document the SDK, add state and contract-interaction surfaces, and provide integration examples. |
| Connection → account selection → approval before signing/submission | Backend request, grant, revoke, proposal, reject and execute operations; approval controls are inert while submission is disabled. | Real dApp prompts wired to those operations, showing caller, account, asset, amount, destination and decoded contract effects, including token approvals. |
| Program verification and transaction costs | Dry-run fee review shows the maximum fee, the fee at current state, tip and payer for public transfers (validated live). No program registry integration. | Program source verification from a registry meeting or similar to LP-0023's requirements; fees for every route; used gas once execution is enabled. |
| Testimonial reference app | Does not exist yet. A dedicated faucet application is no longer required by the revised specification. | An on-chain testimonial program and SDK-based app with text, optional username and a submission identifier. |
| Basecamp GUI, CLI, and installable catalog releases | Desktop GUI packaged as a reproducible Nix release with an isolating launcher; published as a tagged GitHub pre-release. No CLI and no catalog publication. | Wallet CLI; publish through a `logos-modules-release-base` catalog using `logos-modules-release-action` and supply its `logos-repo.json` URL. |
| Testnet v0.4 operation | Live validation on the public v0.4 testnet: create, restore, open, switch, accounts, balances, zone binding, fee review. Zone pin independently verified from L1 and rechecked before release. | End-to-end transactions once submission is enabled. |
| Durable keys/accounts and permission-safe transactions | Encrypted wallets; durable, confined config and journal writes; single process per data folder and wallet; nondestructive restore quarantine; conservative journal (uncertain outcomes never retried); separate permission and approval operations; independent security review GO. | Live consent integration, network-drop testing with submission enabled, and the remaining submission blockers. |
| No mandatory third-party services or unapproved disclosure | No analytics, price feeds or remote backup in Field; diagnostics off by default with allowlisted keys. Field itself contacts no service other than the configured LEZ sequencer, through `lez_core`. Known limitation: the upstream nullifier cache is stored unencrypted. | A full runtime and dependency network review. Any optional service must be disclosed and disableable without loss of wallet function; analytics must be strictly opt-in; sharing addresses, balances or transaction contents requires explicit opt-in. |
| Encrypted Logos Storage for remote persistence, if needed | No remote persistence feature. | If introduced, encrypt before upload and use Logos Storage. |
| Polished, responsive Linux and macOS experience (Windows and Android recommended) | macOS (Apple Silicon) release validated on one machine; asynchronous long operations with busy and error states; recovery-phrase confirmation; sync and quarantine messaging. Linux untested; Windows and Android not attempted. | Linux and multi-machine validation, remaining navigation and transaction previews, installation polish; Windows and Android support as recommended. |
| Real-sequencer integration tests in green default-branch CI | 266 core unit tests, backend, amount and 23 QML tests; manual live validation recorded in `docs/TESTNET_V04_MIGRATION.md`; clean-checkout validation script. No CI workflow. | Standalone-sequencer end-to-end tests and CI on the default branch, including restart and drop scenarios. |
| Setup/CLI/Basecamp docs and worked SDK examples | Tester guide, release notes, capability matrix, second-machine procedure and clean-checkout script. | CLI and Basecamp instructions, a reproducible clean-environment demo script, and testimonial-app SDK tutorials. |
| Public, rights-cleared MIT and Apache-2.0 submission | Public repository; no license files yet; no submission bundle. | Required licensing, narrated walkthrough, adoption evidence and FURPS self-assessment. |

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

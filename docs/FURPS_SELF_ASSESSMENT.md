# FURPS self-assessment (LP-0021 integration branch)

Self-assessment by the submitter (0xterricola), updated 2026-12-28. It is not
an acceptance claim. "Mock" means automated tests against recorded stand-ins;
"live" means proof-enabled execution on the official testnet or in ordinary
Basecamp packages, as stated. Disposable DEV MODE runs (proofs skipped) are
not live proof. Canonical status: [RELEASE_CAPABILITIES.md](RELEASE_CAPABILITIES.md).

## Functionality

- Wallets, recovery, multiple public and private accounts, verified zone
  binding: implemented; earlier releases validated live on testnet v0.4.
- Native transfers on every route official Core 0.8.1 supports, in one Send
  design with named routes: implemented and tested; all seven routes passed
  on a real disposable LEZ chain (DEV MODE, proofs skipped). See
  [run record](validation/2026-12-23-native-send-loopback.md).
- Provider SDK: least-privilege scopes, separate private-account approval,
  proposals on all seven native routes and program calls, four worked
  examples. Mock-tested; no third-party app yet.
- Tokens: typed reviewed initialization and all seven public/private transfer
  journeys, token-specific receipt and readiness verification; all seven ordinary-package live journeys passed at signed checkpoints, including both exact foreign-private claims. Final frozen-package acceptance remains separate. [Evidence matrix](RELEASE_CAPABILITIES.md#fungible-token-acceptance-official-testnet-ordinary-basecamp).
- Testimonial: connect, account choice, review and publication through
  Field's adapter over unchanged official LEZ 0.4.1 (the standalone Core
  0.8.1 generic interface drops actor authorization and is not used); live
  publication passed in guarded acceptance and fresh ordinary packages on 2026-12-29, including verified app readback. Submission identifier embedded and checked; registry
  entry revision 2.
- Private Receive: ordinary packages passed official-testnet acceptance
  2026-12-25 for both foreign-private routes, with the recorded
  earlier receipt-identity limitation; current exact-message fungible-token claim passed live; exact-message native retest remains pending.
- Not available: first credit to unadmitted external accounts
  through Field, generic execution through the standalone Core interface.

## Usability

- One Send dialog: two independent choices (Public/Private, My
  account/Another wallet), a filtered account picker, explicit route names,
  confirm buttons that name the route, and messages when a choice can't work
  ("This is one of your accounts. Choose My account.").
- Send, Receive and Requests share the dark styling; Requests lists saved and
  app requests in one place.
- Fees: unsigned Check fee with the user-controlled public-funded buffer
  (10% default), or a read-only private reserve, never a private maximum.
  Public Send calculates an exact network reserve for two admitted accounts
  from pinned LEZ wire-size vectors; ambiguous state refuses safely.
  [Fee review](NATIVE_SEND_FEE_REVIEW.md).
- Compact review UI is in signed checkpoints; final manual acceptance
  is pending and it is not claimed complete.
- Gaps: no Basecamp user study; final screenshots/video for this revision
  are release-only updates.

## Reliability

- One dispatch per request; unknown outcomes never resent; equivalent
  unresolved requests block a duplicate; durable cancellation and
  revocation; restart reconciliation; app authority rechecked just before
  submission.
- Private state synchronized before private preparation, approval and
  balance reads; stale private balances are reported as such.
- Gaps: no network-drop test with sending enabled on this revision.

## Performance

- No benchmarks are claimed. The new restore scan size of 10 blocks passed the
  pinned LEZ CLI read-only testnet test; Field GUI restore still needs acceptance.
  Adaptive/resumable restore needs a Core API.

## Supportability

- Pins: unchanged official LEZ 3478211 (pinned by official `lez_core` 0.8.1
  `6f12c25`) via Field's adapter, which owns its own session; Field does not
  depend on a catalog `lez_core` module. No forks.
- Receipts/gas: adapter supports verified execution receipts and actual
  receipt gas when available; signed UI displays Gas used, Estimated gas and
  Gas limit separately. Fresh Testimonial receipt and fee reconciliation passed; final gas-display smoke remains separate.
- Tests: Core unit suites, backend, QML, SDK (12 suites), CLI, Python
  harness tests; automatic Linux all-routes CI job.
- Docs: README, Getting started, CLI, SDK examples, provider, tokens,
  capabilities, Core blockers, evaluator demo, release rebind.
- Gaps: Linux release installation and actual cross-platform use are not yet validated. Wider platform support is recommended, not a separate Windows/Android build gate; licensing clearance, catalog publication and LP-0021
  adoption evidence are open gates.

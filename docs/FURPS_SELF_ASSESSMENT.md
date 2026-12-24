# FURPS self-assessment (LP-0021 integration branch)

Self-assessment by the submitter (0xterricola). It is not an acceptance
claim. "Mock" means automated tests against recorded stand-ins; "live" means
a real chain. No public-testnet native Send was made with this revision; Testimonial V2 registry deployment and provenance are separate evidence.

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
- Tokens: read-only holdings and a transfer effect preview; writes blocked
  upstream.
- Testimonial: connect, account choice and review; publication blocked
  upstream; submission identifier embedded and checked.
- Not available on 0.8.1: private-payment receiving (#101), token and generic
  program writes (`c4a403de`), first credit to unadmitted external accounts.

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
- Gaps: no Basecamp user study; no screenshots recorded for this revision.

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

- Pins: official `lez_core` 0.8.1 (`6f12c25`), LEZ 3478211; no forks.
- Tests: Core unit suites, backend, QML, SDK (12 suites), CLI, Python
  harness tests; automatic Linux all-routes CI job.
- Docs: README, Getting started, CLI, SDK examples, provider, tokens,
  capabilities, Core blockers, evaluator demo, release rebind.
- Gaps: Windows and Android are not built; licensing clearance and catalog
  publication are open release gates.

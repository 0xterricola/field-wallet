# Testimonial app-origin integration boundary

This main-based SDK/example bundle is **not a publication release**. It does
not change either Field dependency lock, route default, or release catalog.

The base is Field main `5631a2b84d33a1b793d20d877310e3f83c02039a`.
The isolated local proof used a different Field candidate: committed ancestor
`fe3442252cac396b2fee1584eabae1947530ddfd` plus uncommitted integration
work. Its app-origin SDK proposal, Field approval, applied local-sequencer
receipt and exact fee reconciliation were observed with official Core 0.8.1
plus the exact upstream actor-authorization correction `c4a403de` on pinned
LEZ `3478211`. That fixture used test-only identities and overrides. None
are dependencies or constants in this branch. It did not exercise Basecamp.

## What this branch contains

- A typed provider SDK contract and strict response decoder.
- A separate Testimonial core module and UI that compose text, ask for a
  scoped connection, select an authorized public account, and propose through
  the SDK. They do not sign, set a fee, or submit a transaction.
- Reconciliation regressions for a status read returning
  `operation_in_progress` after Field's publication attempt. The original
  request remains held, a later status read can update it, and no second
  proposal is sent. The UI does not call an included transaction published
  without an effect check.

## Main-branch prerequisites

Current main has transfer-approval infrastructure but lacks the connection
session, Testimonial proposal, source-verification and publication APIs used
by the example. In particular, it does not implement
`provider_request_connection`, `provider_get_connection_status`,
`provider_propose_testimonial`, `approval_review_testimonial`,
`approval_publish_testimonial`, or `wallet_verify_testimonial_effect`.
The existing transfer Requests view cannot safely stand in for the
Testimonial review: it lacks the authenticated app origin, immutable source
result, exact post, selected payer and user-selected maximum fee as one
context-bound approval. The candidate implementation also extends the
transaction journal and connection generation. Copying the candidate's
whole Core or QML files would import unrelated unfinished routes.

The Field-side port must be a separate, reviewable change after those
prerequisites are integrated. It must retain the verified program and zone
binding, explicit one-time approval, exact enforceable fee maximum, durable
journal barrier, equivalent-send protection, and unknown-outcome quarantine.
A fee reserve or simulation estimate is not an enforceable maximum.

Stock official Core 0.8.1 drops explicit actor authorization in its generic
adapter. Keep Testimonial Publish disabled until an official Core package
containing `c4a403de` or an equivalent reviewed fix is available and the
Field dependency pin is deliberately updated in a separate integration step.
No fallback signer or looser authorization check is acceptable.

## Validation and acceptance

At this base, six standalone SDK CTest suites pass. The focused Testimonial
backend suite passes with pinned Qt RemoteObjects, and 12 QML cases pass on
native macOS Qt. These are contract, example and presentation tests. They do
not prove a main-branch Field package can accept an app proposal.

After the Field APIs and fixed official Core package are integrated, validate
one disposable Basecamp session: connect the separate app; grant one public
account; submit one SDK proposal; inspect app identity, immutable source,
exact post, account and maximum fee in Field Requests; prove no submission
before approval; approve once; and independently match the applied receipt,
post state, zone, submission identifier and charged fee. Do not infer effect
success from inclusion alone. Keep the local CLI-host shutdown timeout as a
separate runtime observation if it recurs.

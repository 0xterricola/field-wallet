# Native Send fee review

After composing a native transfer, check its fee and confirm the reviewed
transaction explicitly. Checking signs nothing, proves nothing and submits
nothing. Do not resend an unknown outcome. A hash or included block is not
evidence a foreign private recipient has received a payment.

- **Public to public:** Field requires successful account-state responses for
  two distinct admitted accounts in the verified zone. An empty response
  cannot distinguish a missing account from a network error; it never
  authorizes a fee quote or a send. Field uses the pinned network storage fee
  and verifies the sender nonce, fee state and maximum before submission.
  An optional exact maximum must cover that same verified network fee.
- **Public to owned private:** the unsigned, unproven dry run provides the
  current reserve and gas. Field pins measured gas and the approved public maximum.
- **Public to another wallet's private account:** the first payment introduces
  a recovery binding using a proof; subsequent payments can reuse an existing
  binding and deliver a pending credit as a public transaction. Field derives
  the canonical recipient account ID from both receive keys and verifies the
  binding on the selected zone. On pinned LEZ 3478211, the admitted public
  sender's first-credit fee prices 409,764 verification gas and 236,752 wire
  bytes (236,785 at nonce zero); the bound credit prices zero gas and 489 bytes
  (522 at nonce zero). These models are verified against the pinned native
  unsigned serialization vectors. A missing or failed binding lookup is not
  evidence of an unbound recipient. Before approval Field never calls the
  automatic shield dry-run, which can sign when a binding already exists.
  After approval it checks the route and current reserve again, then runs the
  pinned native final simulation before submitting. If the route, wire size,
  or approved fee changes, it requires fresh review; a public maximum remains
  the enforceable cap. The stock API selects the wire route again at actual
  submission; an intervening binding change is not an authorization to
  exceed the cap or resend. A cheaper route selected by LEZ in that narrow
  interval still leaves the same pending credit; receipt evidence governs
  the final outcome. No alternate Core or consensus change is introduced.
- For public-funded privacy routes, Field compares the approved cap with the
  next-block reserve ceiling when the fee state exposes consistent prices
  and signed wire size. Missing or inconsistent data is unavailable.
- **Private-funded routes:** review is an unsigned, unproven dry run. It holds
  no funds. If the reserve changes in either direction at the final check,
  review again. The wallet may reprice at submission; the final fee can be
  higher and refunds are not guaranteed.

The default public-funded buffer is 10%, with integer rounding up. Users
can choose 0%, 25%, or another whole percentage. A 10% buffer may not
cover a full next-block increase. CLI sends accept an optional
`--fee-buffer PERCENT` on public-funded routes, then a separate
`approve REQUEST_ID --accept-max-charge MAX` with the reviewed cap (or
`--accept-reserve` for private-funded routes).

## Pinned wire proof and acceptance status

Official LEZ Core `6f12c25` does not expose an unsigned Public Send transfer
preview. Public Send's stock dry run signs before returning; Field does not
use it here. Pinned LEZ `3478211` measures exact serialized bytes separately.
Disposable-key Rust fixtures using the upstream transcript and Borsh types
matched actual `charged_bytes` in 9/9 cases. See
`modules/field_wallet/tests/fixtures/native_public_wire_vectors.txt`.
The matching source for the wire libraries was verified identical to the
pin. The implementation accepts only the two-distinct-admitted-accounts
rows: 587 bytes at nonce 0 and 554 otherwise. No absent or self-send
quote is offered. Older signed-preview/manual-only review evidence is not evidence for this
flow. On December 23 the updated fee flow passed all seven native routes
on the official pins in a hardened disposable loopback sequencer
(RISC0_DEV_MODE, proofs skipped). The independently measured Public Send
charge matched its 4,432-base-unit quote and was below the 4,876 cap.
See [the run record](validation/2026-12-23-native-send-loopback.md).
A final CLI receipt-parser-only correction passed its focused tests after the
run. Final Basecamp, public-testnet and catalog acceptance remain separate.

## Gas, actual fee and Activity

- **Before approval**, review shows the fee terms for the route: for
  public-funded routes the verified network fee/reserve, the user-approved
  enforceable maximum and the maximum total debit; for private-funded routes
  the reviewed reserve, which is not an enforceable maximum. Where the
  unsigned dry run reports gas (for example shielding), that gas figure is an
  estimate for the reviewed transaction, not a guarantee of the final charge.
- **After submission**, Activity is scoped to the selected account (with an
  all-accounts view) and labels outcomes conservatively: submitted means a
  hash is known, included means the sequencer reports the transaction in a
  block, and neither proves successful execution, the final charged fee, or
  that a foreign private recipient has received a payment. Copy hash and, on
  the verified official testnet zone only, Copy explorer link are available;
  nothing is opened or fetched by copying.
- **Gas used / execution receipts:** Field's adapter supports verified
  execution receipts and actual receipt gas when available for known local
  transactions. The signed UI displays **Gas used**, **Estimated gas** and
  **Gas limit** as separate values; do not conflate them, and do not infer
  Gas used from inclusion alone. The standalone stock Core 0.8.1 interface
  lacking a remote receipt/used-gas lookup is a stock-Core limitation, not a
  Field limitation. Fresh Testimonial receipt and exact fee reconciliation passed live; final gas-display smoke remains separate.
- **Unknown outcome:** use Check status on the original request in Activity.
  Never resend, and never approve an equivalent transfer to replace it;
  equivalent unresolved transfers block adoption of a duplicate.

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
- **Public to private:** the unsigned, unproven dry run provides the current
  reserve and gas. Field pins measured gas and the approved public maximum.
  Where that same dry run returns consistent prices, Field compares the cap
  with the next-block reserve ceiling using total gas (including verification)
  and signed wire bytes. Missing or inconsistent data is shown as unavailable.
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

> **Historical evidence from the release-candidate branch.** This run used
> LEZ Core 0.8.0 and that branch's packages. It is kept as a record of the
> route's behaviour, not as evidence for this code on official LEZ Core 0.8.1;
> see `docs/RELEASE_CAPABILITIES.md` for the current status.

# T30-A — Native public-to-owned-private shielding

Validated on December 12, 2026, with Basecamp 0.4.0
on macOS ARM64 and LEZ Core 0.8.0.

## Implementation

- Enable wallet-origin, software-signed native shielding
  to an owned private account.
- Preserve explicit recipient ownership, fee review,
  public fee payer and execution eligibility checks.
- Account for the FFI private verification gas overhead.
- Extend shielding-specific proving and UI deadlines.
- Preserve pending and indeterminate transaction recovery.
- Add authorized, serialized wallet synchronization.
- Add native Assets Refresh for public and private accounts.
- Adapt incremental synchronization batch sizes to RPC
  response limits and verify cursor advancement.
- Save synchronized wallet state before reporting success.

## Native acceptance

Request #6:
- Route: public_to_owned_private_native_transfer
- Wallet: Development
- Sender: CZeGrsfN...pUnumw
- Recipient: D2ZfTXbG...H3Dv1d
- Amount: 0.001 TestToken
- Estimated fee: 0.0051634 TestToken
- Reviewed maximum fee: 0.008390525 TestToken
- Tip: zero
- Transaction hash prefix: 335a86f4a2

T30.37: prepare, review and native execution succeeded.

T30.38: sequencer reported inclusion. Transaction and
account inventory survived restart. Private balance
was still zero.

T30.44: initial synchronization failed because the
sequencer rejected a response exceeding 10 MiB.

T30.45: confirmed RPC error -32008 and verified that
the transaction journal retained all six requests.

T30.47: adaptive synchronization reached block 15212,
persisted wallet state and recovered the private credit.
No additional transaction was submitted.

T30.48: restarted Basecamp without synchronization
or submission. All three accounts and Activity persisted.

Observed balances after restart:

| Account | TestToken |
| --- | ---: |
| Public account 1 | 0.244832424 |
| Private account 1 | 0 |
| Private account 2 | 0.001 |

Development storage fingerprint remained unchanged
during the final restart verification.

Sandbox isolation checks passed during successful
acceptance and restart sessions.

## Regression evidence

- Core: 431 tests passed.
- UI: 85 QML tests passed.
- Backend, amount and address suites passed.
- Native Core and UI LGX packages compiled.
- Dependency locks unchanged.

Core LGX SHA-256:
9bde30e2456e7ce6b893675c30e9edeaf856d97087db3910fb173e5e9a4a2007

UI LGX SHA-256:
e0d02641f0161e5aa5278d9f5774ccea1263935ad137e2ef6960269df48fc121

## Remaining limitations

- Independent transaction receipt and actual fee
  verification are not implemented.
- Request #4 remains indeterminate and must not be resent.
- Adaptive batching is validated for explicit synchronization;
  restore synchronization retains its existing implementation.
- Private balance freshness and automatic synchronization
  remain follow-up work.
- Account-scoped Activity, transient empty Activity states,
  Add account menu contrast and Refresh styling remain
  follow-up work.
- Private-to-private transfers, deshielding and custom-token
  execution are outside this milestone.

This validates the owned-private shielding credit and
its persistence on testnet, not general release readiness.

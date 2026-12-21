> **Historical evidence from the release-candidate branch.** This run used
> LEZ Core 0.8.0 and that branch's packages. It is kept as a record of the
> route's behaviour, not as evidence for this code on official LEZ Core 0.8.1;
> see `docs/RELEASE_CAPABILITIES.md` for the current status.

# T30-B: Native private-to-private transfers

Validated December 13, 2026.

## Scope

Wallet-originated native transfers between two distinct
owned private accounts using software signing.

Provider execution, Keycard execution, foreign private
recipients and deshielding remain outside this scope.

## Implementation

- Private transfer preparation, fee review and execution.
- Sender-paid private fees with zero tip.
- Ownership and account-kind validation against LEZ inventory.
- Chain synchronization checks before execution.
- Durable request persistence and duplicate protection.
- Transaction hash preservation when submitted fees differ.
- Private fee reserve disclosure rather than a guaranteed cap.
- Route-specific recipient guidance.
- macOS isolation monitor compatibility with modern lsof.

## Automated validation

- Core: 433 + 4 + 5 tests passed.
- QML: 86 passed.
- Backend, amount and address suites passed.
- Isolation monitor: 34 passed.
- Dependency pins unchanged.

macOS isolated validation requires Homebrew lsof with -Q
support. Version 4.99.7 was validated. Missing tooling,
inspection errors, malformed evidence and foreign holders
remain fail-closed conditions.

## Native testnet validation

Basecamp 0.4.0 portable, macOS ARM64.
Field Core 0.1.0, Field UI 0.1.2, LEZ Core 0.8.0.

Development wallet, request #7.

Route: owned private account 2 to owned private account 1.
Amount: 0.0001 TestToken.
Transaction hash prefix: 2dadc745e4.

| Account | Before | After restart |
|---|---:|---:|
| Private sender | 0.051000000 | 0.042488142 |
| Private recipient | 0 | 0.000100000 |

Observed debit excluding transfer amount: 0.008411858.
This matches an earlier reviewed reserve. Final charged fee
and any later reserve refund are not independently verified.

T30-B.25:
- Synchronization, fee review and execution succeeded.
- Recipient credit observed.
- Authorization maintained across 148 isolation checks.
- No access-policy denials or operator clients observed.
- Authorization revoked normally on Basecamp exit.
- Harness returned failure because a transaction polling
  operation occurred despite the test restriction.

T30-B.26:
- Both private balances persisted across restart.
- Request and transaction hash prefix persisted.
- No execution, polling or synchronization occurred.
- Wallet storage remained unchanged.
- Sandbox checkpoint passed.

Real wallet data remained unchanged in both sessions.

## Limitations

- Independent transaction receipt verification outstanding.
- Activity may lag synchronized private balance state.
- Private fee reserve is not an enforceable submission cap.
- Earlier RPC timeout and teardown crash remain unresolved.
- Corrected native execution validated with the isolated
  submission package, not a newly rebuilt ordinary Core package.
- Existing indeterminate requests must not be resent.

This completes the initial private-to-private testnet
milestone, not production release acceptance.

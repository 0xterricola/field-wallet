> **Historical evidence from the release-candidate branch.** This run used
> LEZ Core 0.8.0 and that branch's packages. It is kept as a record of the
> route's behaviour, not as evidence for this code on official LEZ Core 0.8.1;
> see `docs/RELEASE_CAPABILITIES.md` for the current status.

# T30-C: Native deshielding

Validated December 13, 2026.

## Scope

Wallet-originated native transfers from an owned private
account to an owned, already-admitted public account using
software signing.

Foreign recipients, first-credit deshielding, provider
execution, Keycard execution and custom tokens remain
outside this scope.

## Implementation

- Native transfer_deshielded integration.
- Dedicated preparation endpoint and submission capability.
- Owned-account and recipient admission validation.
- Sender-paid private fee policy.
- Private synchronization and final state revalidation.
- Durable request persistence and duplicate protection.
- Submitted hash preservation and fee discrepancy reporting.
- Explicit disclosure that recipient and amount become public.
- Route-aware recovery of interrupted private fee reviews.
- Legacy provider request execution remains disabled.

No upstream modifications or dependency pin changes.

## Automated validation

macOS ARM64:

- Core: 440 + 4 + 5 tests passed.
- Seven focused deshielding regression tests passed.
- QML: 88 passed, zero failures.
- Backend, amount and address suites passed.
- Isolated Core and UI packages compiled successfully.

Core package SHA-256:
4f16c01871a809324439cf4612b7e98bce536836cafa5c0b9aa984d7e8e0cfc7

UI package SHA-256:
38bdf133147ccabb97a6aebc2cb5840c10fda0940b12b38ce85fd0229df14488

## Native testnet validation

Basecamp 0.4.0 portable.
Field Core 0.1.0, Field UI 0.1.2, LEZ Core 0.8.0.

Development wallet, request #9.
Route: private account 2 to public account 1.
Amount: 0.001 TestToken.
Transaction hash prefix: 21aaf1a32f.

| Account | Before | After restart |
|---|---:|---:|
| Private sender | 0.042488142 | 0.036308702 |
| Public recipient | 0.189669024 | 0.190669024 |
| Other private account | 0.000100000 | 0.000100000 |

## Observed fee accounting

| Item | TestToken |
|---|---:|
| Estimated fee | 0.005178320 |
| Reviewed reserve | 0.008414770 |
| Observed sender debit | 0.006179440 |
| Transfer amount | 0.001000000 |
| Implied fee debit | 0.005179440 |

The observed debit is consistent with an unused-reserve
refund. Exact charged fee and refund are not independently
verified by a transaction receipt.

## Acceptance evidence

T30-C.3.2:
- Package integrity verified and installation passed.
- Public recipient reported on-chain ready.
- Submission disabled.
- Wallet storage unchanged.

T30-C.3.3:
- Preparation, fee review and execution succeeded.
- Exactly one execution operation observed.
- Public disclosure and variable fee reserve displayed.
- Recipient credited the exact requested amount.
- Sender balance decreased accordingly.
- All 93 live isolation checks passed.
- No policy denials, listeners or operator clients observed.
- Authorization revoked normally on Basecamp exit.
- Sandbox checkpoint passed.

T30-C.4.1:
- All three balances persisted across restart.
- Request #9 and transaction hash prefix persisted.
- No execution, polling or synchronization occurred.
- Both wallet storage files remained unchanged.
- Sandbox checkpoint passed.

Real Logos and LEZ wallet data remained unchanged.

## Remaining limitations

- Independent receipt and outcome verification outstanding.
- Activity still reports request #9 as submitted.
- Private fee reserve is not an enforceable submission cap.
- Earlier polling and teardown instability remains unresolved.
- Account-specific Activity and dark-theme styling remain
  separate backlog items.
- Native acceptance used the isolated submission package.
- Existing indeterminate requests must not be resent.

This completes initial native deshielding acceptance and
the scoped native privacy transfer milestone.

It does not constitute production release acceptance.

# T31.4 — Public token transfer acceptance

Date: 2026-12-14

## Result

Functional live transfer acceptance: PASS.

Full sandbox-monitor acceptance: OPEN.

No additional transfer is required to demonstrate the
observed successful token execution.

## Validated dependencies

- LEZ FFI: c1302d8d4
- LEZ Core: 0560905
- Temporary build overrides only.
- Persistent dependency pins unchanged.

## Regression evidence

- Core and isolated regression assertions: 467/467.
- Native UI backend CTest: 1/1.
- QML regression tests: 93/93.
- All three portable package checksums verified.
- All three installed manifest roots verified.

## Live testnet transfer

- Request: 12
- Network: LEZ testnet
- Zone: 52a0e23142834d7fd34215a14622015982d3c0b2e5c0252a74addf9bb6671bcb
- Token program: FWX7CEBW3fkYDYgrJUVvuhDgEP1XEk7QmnVkAjAbaK2Y
- Token definition: 044b4d1cae0af8fc3ab2adf709be6159f40e01bd2ebb04ffd6befb509fc537a8
- Transaction hash: 39f21e617aa2b9ee9cd222f2a36975f8a2cabdc2e422cbcb8c63e36afda529db
- Transfer amount: 1000 raw integer token units.
- No assumed token decimal precision.

| Accounting | Before | After |
|---|---:|---:|
| Sender token raw | 10000000000000000000000 | 9999999999999999999000 |
| Recipient token raw | 0 | 1000 |
| Sender native base units | 180327152 | 180098848 |

- Estimated native fee: 228304 base units.
- Explicitly reviewed maximum fee: 461942 base units.
- Actual charged fee: 228304 base units.
- Tip: zero.
- Sender debit and recipient credit reconcile exactly.
- Native balance delta matches the receipt fee.
- Sequencer reports successful execution.
- Cryptographic finality remains unproven.

## Sandbox monitor exception

The submission operation reported success at 19:03:31.128.

The live isolation checkpoint passed at check 1 and
was last renewed at check 89.

At 19:07:14, check 90 revoked authorization because
Basecamp was not fully visible to lsof.

All other reported sandbox isolation checks passed.

The overall sandbox checkpoint nevertheless FAILED.
The chronology is consistent with process teardown,
but clean shutdown classification is not established.

Do not waive the failed checkpoint or weaken runtime
visibility requirements. Track the monitor correction
and its regression tests separately.

## UI follow-up

- Improve token inspection and transfer discoverability.
- Replace dense fee-review text with structured fields.
- Expose the complete transaction hash for copying.
- Improve post-submission balance freshness.
- Integrate receipt-backed Activity execution status.

Submission, inclusion, execution and finality must
remain distinct states.

## Evidence integrity

Pre-transfer snapshot SHA-256:
dc130fa41078798edb78dad15e4d67b9c8c5749d31d06837705f97ba860bc848

Outcome reconciliation SHA-256:
b33bc1cc391125c449036818b577dd4373da56532fbb6ef2c12de3870ff74db7

Sandbox report SHA-256:
4fa1539a9a9ba64bb7c854d8bc64874d5f373f55a5d016d46833b33ccff4a7c6

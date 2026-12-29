# Native route parity (official Core 0.8.1)

This page maps every supported native route to each surface and to its
evidence.

**Legend:**
- "mock": unit, backend, QML, SDK or CLI tests with a stubbed core.
- "harness": `scripts/e2e/field-devnet-all-routes.py`. This is real execution on
  a disposable loopback sequencer (DEV MODE, proofs skipped). All seven routes
  passed on December 23 using the updated unsigned-fee flow; see
  [run record](validation/2026-12-23-native-send-loopback.md).
- "LEZ CLI": independent recipient measurement and foreign-private receipts
  within that Field CLI harness; proof does not extend to the Field inbox.

| Route | GUI | SDK (app proposes, user adopts) | CLI | Real lifecycle evidence |
| --- | --- | --- | --- | --- |
| public → public | Send (unsigned quote + user cap) · mock | `PublicToPublic` · mock | `send … --max-fee` / `approve --accept-max-charge` · mock | harness R1 passed (DEV MODE). An earlier public testnet run used a forked Core and is not counted. |
| public → own private | Send · mock | `PublicToPrivate` (recipient approved via `account.private.access`) · mock | `send --to` / `--accept-max-charge` · mock | harness R2 passed (DEV MODE) |
| public → foreign private (keys) | Send "Private" recipient · mock | `PublicToForeignPrivate` + `RecipientKeys` · mock | `send --to-keys` / `--accept-max-charge` · mock | harness R6, LEZ CLI passed (DEV MODE) |
| own private → own private | Send · mock | `PrivateToPrivate` (both approved) · mock | `send --to` / `--accept-reserve` · mock | harness R3 passed (DEV MODE) |
| own private → own public | Send · mock | `PrivateToPublic` · mock | `send --to` / `--accept-reserve` · mock | harness R4 passed (DEV MODE) |
| own private → admitted foreign public | Send (own capability) · mock | `PrivateToPublic` (adopted as foreign deshielding) · mock | `send --to` / `--accept-reserve` · mock | harness R5 passed (DEV MODE) |
| own private → foreign private (keys) | Send "Private" recipient · mock | `PrivateToForeignPrivate` + `RecipientKeys` · mock | `send --to-keys` / `--accept-reserve` · mock | harness R7, LEZ CLI passed (DEV MODE) |

## Named genuine blockers (not routes Field can offer on 0.8.1)

- **Receiving a foreign private payment in Field.** Official Core 0.8.1 has no
  pending-receive wrapper, and #101 is not official. Field reports
  `pending_recipient_receive` and never claims credit. Only the LEZ CLI can
  receive.
- **Standalone generic program execution and token writes.** Official Core 0.8.1 lacks the authorization fix. Field instead uses reviewed adapter paths over unchanged LEZ; the separate typed token routes still require final ordinary-package acceptance.
- **First credit to a new external public account.** Unsupported on official
  Core 0.8.1. The recipient must already exist on chain.
- **Hardware signing.** Out of scope for 0.2.0; use software accounts.

R1–R7 have real disposable-chain CLI evidence on the official pins. GUI and
SDK evidence is automated/mock; Basecamp acceptance, public testnet execution
on the final release, and independent SDK adoption remain to be verified.

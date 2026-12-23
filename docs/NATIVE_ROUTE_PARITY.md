# Native route parity (official Core 0.8.1)

This page maps every supported native route to each surface and to its
evidence.

**Legend:**
- "mock": unit, backend, QML, SDK or CLI tests with a stubbed core.
- "harness": `scripts/e2e/field-devnet-all-routes.py`. This is real execution on
  a disposable loopback sequencer. It is not yet run: it needs the LEZ
  toolchain and a nix build on your machine.
- "LEZ CLI": `foreign-recipient-lifecycle.py`, protocol evidence only. Not yet
  run.

| Route | GUI | SDK (app proposes, user adopts) | CLI | Real lifecycle evidence |
| --- | --- | --- | --- | --- |
| public → public | Send (user maximum) · mock | `PublicToPublic` · mock | `send … --max-fee` / `approve --accept-max-charge` · mock | harness R1 (pending run). An earlier public testnet run used a forked Core and is not counted. |
| public → own private | Send · mock | `PublicToPrivate` (recipient approved via `account.private.access`) · mock | `send --to` / `--accept-max-charge` · mock | harness R2 (pending run) |
| public → foreign private (keys) | Send "Private" recipient · mock | `PublicToForeignPrivate` + `RecipientKeys` · mock | `send --to-keys` / `--accept-max-charge` · mock | harness R6, LEZ CLI (pending run) |
| own private → own private | Send · mock | `PrivateToPrivate` (both approved) · mock | `send --to` / `--accept-reserve` · mock | harness R3 (pending run) |
| own private → own public | Send · mock | `PrivateToPublic` · mock | `send --to` / `--accept-reserve` · mock | harness R4 (pending run) |
| own private → admitted foreign public | Send (own capability) · mock | `PrivateToPublic` (adopted as foreign deshielding) · mock | `send --to` / `--accept-reserve` · mock | harness R5 (pending run) |
| own private → foreign private (keys) | Send "Private" recipient · mock | `PrivateToForeignPrivate` + `RecipientKeys` · mock | `send --to-keys` / `--accept-reserve` · mock | harness R7, LEZ CLI (pending run) |

## Named genuine blockers (not routes Field can offer on 0.8.1)

- **Receiving a foreign private payment in Field.** Official Core 0.8.1 has no
  pending-receive wrapper, and #101 is not official. Field reports
  `pending_recipient_receive` and never claims credit. Only the LEZ CLI can
  receive.
- **Token writes and generic program execution.** These need a compatible
  official Core (actor authorization c4a403de; token loader). Both stay
  disabled on every surface.
- **First credit to a new external public account.** Unsupported on official
  Core 0.8.1. The recipient must already exist on chain.
- **Keycard signing.** Keycard signs Public Send only. App proposals and the
  other routes need a software account.

Parity is **not complete** until the harness receipt shows R1–R7 passing on
your machine. Until then, every route has mock evidence on all three surfaces,
plus a ready real-execution harness.

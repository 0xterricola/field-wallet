# Testimonial V2 app-origin integration

The separate Testimonial app proposes calls to the Testimonial V2 program, which is deployed and
registered on the official LEZ testnet. Field reviews them generically, using the LEZ Program
Registry as the source of truth, and keeps them review-only on official Core 0.8.1 (`6f12c25`,
LEZ `3478211`).

| | |
|---|---|
| Program | `6styXkgQQfpLAMsdXUheLntaMGvmbMRSjVv7SmLB5d23`, immutable, image `31d20c27…d6c5` |
| Registry entry | `6yM4pBfz…CiCP`, `field_testimonial` 2.0.0, deployer entry, revision 2, fresh, `lns:terricola` |
| IDL | SPEL v2, 808 bytes, sha256 `5900a0d8…71eb`, CID `zDvZRwzm…zhtLu` |
| Receipt | [programs/testimonial-v2/deployments/lez-testnet/RECEIPT.json](../programs/testimonial-v2/deployments/lez-testnet/RECEIPT.json) |

## What each side does

**Testimonial app** (`sdk/cpp/examples/testimonial-demo`): requests `account.identity.read` and
`public_program.propose`, lists only the public accounts Field granted, encodes the V2 `publish`
instruction itself, proposes it with `provider_propose_program_call`, and attaches the program's
registered IDL with `provider_attach_program_idl`. It never signs, sets a fee or resends; an unclear
proposal reply locks it as an unknown outcome. After a restart it recovers the pending request with
`provider_get_my_pending_program_call` and attaches the IDL again.

**Field** has no Testimonial endpoint, program ID, decoder or IDL:

1. It validates the generic call (the app's zone is the wallet's verified zone, a zone-bound
   `public_program.propose` grant, a 64-hex program ID, 1 to 2048 instruction bytes, not a trusted
   token deployment) and durably records a pending review bound to the caller, wallet, account,
   zone, program and exact instruction.
2. For an attached IDL, it resolves the program's registry deployer entry (the registry's pinned
   image is checked before and after the read) and keeps the bytes only if the entry is fresh and
   their SHA-256 and size equal the entry's IDL reference.
3. The review shows the exact bytes, the registry status and author claims (never a verified
   rebuild), and, when the stored IDL still hashes to the fresh entry, the decoded fields. Anything
   malformed, unknown, stale, mismatched, truncated or oversized is shown raw with its reason.
4. Execution stays unavailable: the decoded review states that the IDL describes the data and does
   not authorize publishing.

## Official Core gate

Official Core 0.8.1's generic transaction adapter drops explicit actor authorization, which the
program requires. Publication stays disabled until an official Core release preserves it, and
Field's approval, fee and effect-verification route for program calls is separately reviewed and
accepted.

## Release

1. Build `scripts/release/build-packages.sh <dir> --with-testimonial` from the committed revision.
   It builds `field_wallet`, `field_wallet_ui`, `testimonial` and `testimonial_ui`, runs `lgx verify`
   and `check-lgx.sh` on each (portability, devnet exclusion, inspector absence and the license
   notices in `variants/<platform>/notices/`), and pins the Testimonial icon by hash.
2. Install the four packages in a disposable Basecamp profile and run the acceptance checklist
   below.
3. Publication through the Terricola catalog follows [RELEASE_CATALOG.md](RELEASE_CATALOG.md) and
   stays held until the publication gates and maintainer approval.

## Acceptance on stock Core (disposable Basecamp profile)

- Connect: the app's request names only `account.identity.read` and `public_program.propose`;
  only public accounts can be chosen; the app lists only the granted account.
- Propose: the app shows `awaiting_approval` and "Field Wallet holds the program's registered IDL";
  nothing is signed, and no fee is shown in the app.
- Review in Field: the app, the account, the exact bytes, the decoded `publish` fields (submission
  ID `f0b52a48…c0fc`, timestamp, text, username) and "Registry image matches · Not executable".
  Approval and publishing are unavailable.
- Generic decoding: a second program with a registered IDL decodes the same way; a program without
  a fresh entry, or a wrong IDL copy, shows raw bytes only with the reason.
- Cancellation: rejecting the request in Field moves the app to `rejected` and nothing is sent;
  disconnecting the app closes its pending proposals.
- Recovery: restarting the app recovers the same request and never proposes again.

These checks are not run by the offline tests.

# Testimonial V2 app-origin integration

The separate Testimonial app proposes calls to the Testimonial V2 program, which is deployed and
registered on the official LEZ testnet. Field reviews them generically using the LEZ Program
Registry. The standalone official Core 0.8.1 interface cannot execute this call safely; Field
uses its own adapter over the unchanged official LEZ 0.4.1 WalletCore APIs (`3478211`).

| | |
|---|---|
| Program | `6styXkgQQfpLAMsdXUheLntaMGvmbMRSjVv7SmLB5d23`, immutable, image `31d20c27…d6c5` |
| Registry entry | `6yM4pBfz…CiCP`, `field_testimonial` 2.0.0, deployer entry, revision 2, fresh, `lns:terricola` |
| IDL | SPEL v2, 808 bytes, sha256 `5900a0d8…71eb`, CID `zDvZRwzm…zhtLu` |
| Deployment receipt | [programs/testimonial-v2/deployments/lez-testnet/RECEIPT.json](../programs/testimonial-v2/deployments/lez-testnet/RECEIPT.json) |

## What each side does

**Testimonial app** (`sdk/cpp/examples/testimonial-demo`): requests `account.identity.read` and
`public_program.propose`, lists only the public accounts Field granted, encodes the V2 `publish`
instruction itself, proposes it with `provider_propose_program_call`, and attaches the program's
registered IDL with `provider_attach_program_idl`. It never signs, sets a fee or resends. An
unclear proposal reply locks the app; inspect Field's existing request rather than proposing
again. After a full app-module restart, reconnect with the same account and refresh status:
`provider_get_my_pending_program_call` finds the latest non-rejected request under the current
grant, wallet and zone, and the app attempts to attach the IDL again. It polls the existing
request. Included does not mean Published: the app requires the exact canonical V2 public
record to match the instruction returned by Field.

**Field** has no Testimonial-specific endpoint, program ID, decoder or IDL:

1. It validates the generic call (the app's zone is the wallet's verified zone, a zone-bound
   `public_program.propose` grant, a 64-hex program ID, 1 to 2048 instruction bytes, not a trusted
   token deployment) and durably records a pending review bound to the caller, wallet, account,
   zone, program and exact instruction.
2. For an attached IDL, it resolves the program's registry deployer entry (the registry's pinned
   image is checked before and after the read) and keeps the bytes only if the entry is fresh and
   their SHA-256 and size equal the entry's IDL reference.
3. The review shows the exact bytes, registry freshness, source/build status and author claims
   separately, and decodes fields only from a fresh hash-matched IDL. Anything malformed,
   unknown, stale, mismatched, truncated or oversized is shown raw with its reason. Registry
   freshness and a hash-matched descriptor do not prove a source rebuild or verify arbitrary
   program effects. Runtime publisher identity verification is unavailable.
4. The adapter restricts reviewed generic public execution to one owned public Schnorr signer,
   that signer's record in a distinct immutable registered program, and network fees. A
   successful unsigned simulation of the exact instruction and image is required. Field shows
   fee and gas estimates; the user approves the exact call and maximum fee before one journaled
   submission. Native asset movement beyond the fee is not authorized. An IDL does not establish
   what arbitrary program-owned state represents or whether it grants permissions.
5. Field distinguishes submission from inclusion and supplies the app with exact public actor
   readback for its own included request under the current grant. The app reports Published only
   when the readback matches its canonical V2 instruction. For acceptance, separately verify a
   successful execution receipt, actual fee/gas and exact stored record; use the canonical
   inclusion timestamp for adoption evidence.

## Official Core gate and evidence

Official Core 0.8.1's standalone generic transaction interface drops explicit actor authorization,
which the program requires. That interface remains blocked; Field's adapter does not weaken
authorization or use the stock signing quote path.

Historical guarded Basecamp acceptance on the official testnet verified a successful receipt,
exact 63-byte state readback, estimated and charged fees of 94,992 base units under an approved
maximum of 175,600, and the app's Published status. See
[Field adapter design](FIELD_LEZ_ADAPTER_DESIGN.md) and the canonical
[release capabilities](RELEASE_CAPABILITIES.md). This is historical live execution evidence,
not final ordinary-package acceptance. Ordinary packages do not require an activation monitor,
special launch flag or competing Core module. Ordinary public connection and account-specific approval for the two documented capabilities have been observed. Recovery of a previously published record under an ordinary-package connection was observed; the updated record display and explicit reconnect action have automated coverage. Fresh ordinary-package Testimonial publication passed on 2026-12-29 at signed checkpoint `cc9a7e3`: exact decoded review, one submission in Pending Activity, successful independently checked sequencer receipt at block 34289, and verified app readback of the approved entry. Estimated and charged network fee were both 0.000095256 TestToken, below the reviewed maximum of 0.000154819. This is developer acceptance, not independent adoption or independent consensus finality. User-confirmed revocation recognition and reconnection of the same account recovered its existing verified record without a second publication request. Final catalog smoke remains separate.

## Release

1. Build `scripts/release/build-packages.sh <dir> --with-testimonial` from the committed revision.
   It builds `field_wallet`, `field_wallet_ui`, `testimonial` and `testimonial_ui`, runs
   `lgx verify` and `check-lgx.sh` on each (portability, devnet exclusion, inspector absence and
   license notices), and pins the Testimonial icon by hash.
2. Install the four ordinary packages in an isolated Basecamp instance using the canonical
   official-testnet zone; follow the acceptance checklist below.
3. Catalog installation and publication follow [RELEASE_CATALOG.md](RELEASE_CATALOG.md) and
   remain subject to the release gates.

## Ordinary-package acceptance (official testnet)

- Connect: the app requests only `account.identity.read` and `public_program.propose`; approve a
  funded, previously unpublished public account in Field's Connected apps. The app lists only
  the granted account. Each account can publish one permanent public testimonial. Select an account you used and enter your own honest feedback in the blank text field; username is optional and public. The prompts invite users to describe what they tried, what worked or could improve, and whether they shared feedback.
- Propose: the app shows `awaiting_approval` and attaches the registered IDL; no transaction
  is signed and no fee is chosen by the app. Reject a test proposal in Field and refresh its
  status in Testimonial: it should become `rejected`, with nothing submitted.
- Propose again after confirmed rejection. Review the requesting app, exact account and
  instruction, decoded `publish` fields (submission ID `f0b52a48…c0fc`, timestamp, text and
  username), source status and effect scope. Check Registry and fee; verify estimated gas,
  expected fee and the approved maximum. The source/build and publisher status must not be
  overstated. If the instruction or fee cannot be verified, do not confirm.
- Confirm once. Follow Submitted and Included separately. Check the successful transaction
  receipt and Gas used in Field Activity; verify the exact stored testimonial and Published
  in the app. Preserve the transaction reference, exact submission identifier and inclusion
  timestamp. A pending or unknown outcome requires a status check, never a second proposal.
- Restart the app module, reconnect with the same grant and refresh the original request;
  verify it remains associated with the same publication and shows the verified stored text and optional username. After disconnect/revoke in Field, stale grant access must fail. Use Check connection; reconnect is available only after current grant absence is verified and no unresolved proposal remains. Recheck the original durable request under the new grant. Do not interpret a missing grant or an unknown outcome as permission to resend.
- Generic decoding: a wrong IDL copy or a program with no fresh registry entry is raw-only
  with its reason; it cannot execute through the generic adapter. Do not use a new live
  transaction to test this refusal.

The SDK and Core automated tests cover encoding, proposal and status handling, IDL checks,
permissions and review boundaries. Historical isolated Basecamp review-only journeys proved
connection, selection, registry-backed decoding and rejection, not execution. The guarded
publication above supplies separate live evidence; the full ordinary-package checklist and
independent third-party SDK app acceptance are not yet recorded.

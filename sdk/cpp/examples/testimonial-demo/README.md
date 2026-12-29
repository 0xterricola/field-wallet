# Testimonial (app for the registered Testimonial V2 program)

A separate Basecamp application, `testimonial` and `testimonial_ui` (0.2.0), that writes a
Testimonial and sends it to Field Wallet for review. It is an ordinary consumer of Field's
app-neutral provider SDK: Field has no Testimonial endpoint, program ID, decoder or IDL.

The program is Testimonial V2, deployed immutable on the official LEZ testnet and registered in
the LEZ Program Registry:

| | |
|---|---|
| Program | `6styXkgQQfpLAMsdXUheLntaMGvmbMRSjVv7SmLB5d23` (hex `57543e36…d0ec`) |
| Zone | `52a0e231…1bcb` (LEZ testnet) |
| Image | `31d20c271b8328c6b22b59932c7ef2a1e1157e273a71d834e8764b0e2a2ad6c5` |
| Registry | `6yM4pBfzJfKFXGzrnUF4GPurGfCnVDYRJfdnCqDLGiCP`, deployer entry `field_testimonial` 2.0.0, revision 2 |
| IDL | SPEL v2, 808 bytes, sha256 `5900a0d8…71eb`, CID `zDvZRwzm75VqgGGEYM6irAn37xkaj37iUHzrJ4SkrujeMoKzhtLu` |
| Source | `programs/testimonial-v2` at `55c1042514e3f89b76aebdd8a760368fd24259d3` |

See [the deployment receipt](../../../../programs/testimonial-v2/deployments/lez-testnet/RECEIPT.json)
for the deploy transaction, the registry readback and what is still unverified.

**Publishing does not use the standalone official LEZ Core 0.8.1 generic interface**: that
interface does not preserve the signer's actor authorization (`c4a403de` is not in 0.8.1).
Field reviews the exact call and, after explicit user approval, executes it through its
adapter over the unchanged official LEZ 0.4.1 ABI. Live publication through this path passed
in guarded acceptance; final manual acceptance of the ordinary user packages, including the
signed compact review UI, is pending.

## Flow

1. `connect()` asks Field for `account.identity.read` and `public_program.propose`. Approve the
   connection in Field (**Connected apps**).
2. `refresh_connection()` until the stage is `connected`; this loads the public accounts Field
   authorized for this app.
3. `select_account(id)` picks one of them.
4. `propose(text, username)` checks the input as the program would, encodes the V2 `publish`
   instruction in the app (`src/testimonial_encoding.hpp`) and calls
   `provider_propose_program_call` with the testnet zone, the program ID and those exact bytes.
   Stage: `awaiting_approval`.
5. The app attaches the program's registered IDL (`src/testimonial_idl.hpp`) with
   `provider_attach_program_idl`. Field reads the program's registry entry and keeps the bytes only
   if the entry is fresh and they hash to its IDL reference. `idlStatus` reports `attached`, or why
   not (for example `registry_not_fresh`); a refusal never touches the proposal, and the next
   `refresh_status()` tries again.
6. In Field, **Requests** shows the app, the account, the exact bytes, the fields decoded with the
   registered IDL (submission ID, timestamp, text, username), the registry check (revision 2,
   fresh entry, IDL hash match — separately labelled from any source-rebuild or publisher
   claim), and the fee estimate with the enforceable maximum and maximum total debit beside
   approval, with Estimated gas and Gas limit shown separately from any later Gas used.
   The user approves or rejects; approval submits once through Field's adapter path.
   A verified execution receipt, when available, provides actual receipt gas (Gas used);
   fresh ordinary-package Testimonial receipt and fee reconciliation passed; final gas-display smoke remains separate.
7. `refresh_status()` reads the request's state; it never resends. Published is reported only
   after Field verifies the exact on-chain record for this request; inclusion alone is not
   proof of publication, and an unknown outcome must not be reproposed. After an app restart, reconnect
   to recover the pending request (`provider_get_my_pending_program_call`); the IDL is attached
   again. A temporary `operation_in_progress` refusal keeps the same request. An unclear proposal
   reply is an unknown outcome: the app never proposes it again.

The app never signs and never resends. It does not set the fee: Field's review shows the
fee terms and the user approves the maximum.

## Wire format

The registered IDL's `publish` message (standard Borsh): tag `2`, `submission_id` `[u8; 32]`
(SHA-256 of `LP-0021:github.com/0xterricola/field-wallet`), `timestamp_ms` `u64` LE, `text`
`string` (u32 LE length, at most 512 bytes), `username` `option<string>` (at most 64 bytes). Text is
strict UTF-8, not blank, without control or bidi-override characters; the program refuses
anything else, and so does the app.

## Files

- `src/testimonial_encoding.hpp`: the app's encoder and the program binding.
- `src/testimonial_idl.hpp`: the registered IDL, exactly the canonical bytes the registry names.
- `src/testimonial_flow.hpp`: the flow, unit tested in `sdk/cpp/tests/test_testimonial_flow.cpp`.
- `src/testimonial.h/.cpp`: the Logos module wrapper (JSON results with `stage` and `idlStatus`).
- `ui/`: the `ui_qml` module `testimonial_ui`: `ui/src/qml/TestimonialView.qml` (connect, account
  picker, text with its 512-byte limit, optional username, Propose, Refresh status, the IDL status;
  no fee, cap, approval or signing controls) and `ui/src/TestimonialBackend.*` (one module call per
  button, never retried).
- `metadata.json`, `ui/metadata.json`, `ui/icon.png`, `CMakeLists.txt`, `flake.nix`, `flake.lock`,
  `build.sh`, `ui/build.sh`: packaging. The locks carry `modules/field_wallet_ui/flake.lock`'s
  reviewed pins (`scripts/release/tests/test_testimonial_flake_locks.py`).

## Tests

- `sdk/cpp/tests/test_testimonial_encoding.cpp`: the app's bytes equal the registry codec's
  (lezreg 0.2.1 vectors), its IDL copy is the registered one, and Field's generic review decodes
  what the app proposes.
- `sdk/cpp/tests/test_testimonial_flow.cpp`: connection, account selection, proposal, IDL
  attachment, restart recovery, unknown outcomes and refusals.
- `ui/tests/backend` (CTest, stubbed module) and `ui/tests/qml/tst_testimonial.qml`
  (qmltestrunner).
- `programs/testimonial-v2/check-registry-codec.py <lezreg>`: lezreg, this encoder and the
  deployed guest's parser agree byte for byte.
- `scripts/release/tests/test_testimonial_provenance.py`: the receipt, the build evidence, the IDL
  and this app agree.

## Build

From a checkout: `nix build .#lgx-portable` here and in `ui/` (what the catalog action runs), or
`build.sh --package <dir>` / `ui/build.sh --package <dir>`, which run the same build and verify
the `.lgx`. `scripts/release/build-packages.sh <dir> --with-testimonial` builds this pair with the
Field release pair and checks every package, including its license notices. Offline tests do not
replace acceptance of the installed pair in Basecamp.

Licensing: `MIT OR Apache-2.0`; see [THIRD_PARTY_NOTICES.md](../../../../THIRD_PARTY_NOTICES.md).

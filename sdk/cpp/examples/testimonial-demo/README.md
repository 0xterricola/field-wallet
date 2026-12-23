# Testimonial (reference mini-app, sandbox only)

A separate Basecamp module that proposes a Testimonial through Field Wallet's
provider SDK. It is not part of Field's release package. It is an ordinary
consumer of Field's app-neutral program-call API: Field has no Testimonial
endpoint.
Publication remains disabled on stock Core 0.8.1: its generic transaction
adapter does not preserve explicit actor authorization. Do not install this
example as a working publication route.

Flow:

1. `connect()` asks Field for `account.identity.read` and
   `public_program.propose`. Approve the connection in Field.
2. `refresh_connection()` until the stage is `connected`; this loads the
   public accounts Field authorized for this app.
3. `select_account(id)` picks one of them.
4. `propose(text, username)` checks the input, encodes the Testimonial v1
   instruction in the app (`src/testimonial_encoding.hpp`) and calls
   `provider_propose_program_call` with the testnet zone, the Testimonial
   program ID and those bytes. Stage: `awaiting_approval`.
5. Field presents the app origin, registry status and exact raw instruction.
   No application-specific decoding is embedded in Field; the existing program
   uses a historical custom wire format. The registry-compatible replacement is
   [Testimonial v2](../../../../programs/testimonial-v2/README.md), built locally
   but not yet deployed or bound to this app. Publish remains disabled on stock
   Core 0.8.1; this route does not estimate or approve a fee. The disposable
   proof used the exact upstream
   authorization correction `c4a403de` on pinned LEZ `3478211`; that local
   override is not a release dependency pin.
6. `refresh_status()` reports the pending or rejected review in this branch.
   After an app restart, reconnect to the same account to recover the pending
   request ID (`provider_get_my_pending_program_call`). A temporary `operation_in_progress` refusal keeps the same
   request for a later read; it never resends. Future submitted and included
   states require a separately accepted publication route and effect proof.

Files:

- `src/testimonial_flow.hpp`: the flow, unit tested in
  `sdk/cpp/tests/test_testimonial_flow.cpp`.
- `src/testimonial_encoding.hpp`: the app's own instruction encoder, checked
  against Field's review adapter in `sdk/cpp/tests/test_testimonial_encoding.cpp`.
- `src/testimonial.h/.cpp`: the Logos module wrapper (JSON results).
  The isolated fixture built this module and exercised its SDK proposal path
  with generated Logos bindings. This branch provides Field's read-only path;
  Basecamp acceptance remains outstanding.
- `metadata.json`, `CMakeLists.txt`, `flake.nix`, `flake.lock`, `build.sh`:
  the module packaging; the lock is field_wallet_ui's with local paths.

View (`ui/`, a separate `ui_qml` module, `testimonial_ui`):

- `ui/src/qml/TestimonialView.qml`: connect, check connection, account
  picker (only accounts Field authorized), text (512-byte limit), optional
  username (64-byte limit), Propose, Refresh status. No fee, cap, approval or
  signing controls: Field Wallet owns review and approval.
- `ui/src/TestimonialBackend.*` + `.rep`: one module call per button,
  one call at a time, never retried. A lost proposal reply locks Propose
  until a read-only Refresh shows what the module holds.
- Tests: `ui/tests/qml/tst_testimonial.qml` (qmltestrunner) and
  `ui/tests/backend` (CTest, stubbed module).

Still needs fixed Core and Basecamp acceptance:

- Build both modules from a checkout: `nix build .#lgx-portable` in this
  directory and in `ui/` (what the catalog action runs), or `build.sh --package
  <dir>` / `ui/build.sh --package <dir>`, which run the same build and verify
  the `.lgx`. Inputs resolve inside the committed source:
  - Field Core from `modules/field_wallet`;
  - the SDK headers from `sdk/cpp/include`;
  - the Testimonial core module as the UI's sibling.

  The committed `flake.lock` files carry the reviewed pins of
  `modules/field_wallet_ui/flake.lock`
  (`scripts/release/tests/test_testimonial_flake_locks.py` keeps them equal). See
  `docs/TESTIMONIAL_APP_ORIGIN_INTEGRATION.md` for the acceptance boundary.
- Ship a fixed official Core package before implementing or enabling Publish.
  Then validate both modules with Field in a disposable Basecamp profile.
- Offline UI tests and generated-binding compilation do not replace visual
  or runtime acceptance in Basecamp.

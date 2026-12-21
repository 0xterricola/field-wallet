# Testimonial demo (reference mini-app, sandbox only)

A separate Basecamp module that proposes a Testimonial through Field Wallet's
provider SDK. It is not part of Field's release package. This integration
branch contains connection and read-only Testimonial request endpoints.
Publication remains disabled on stock Core 0.8.1: its generic transaction
adapter does not preserve explicit actor authorization. Do not install this
example as a working publication route.

Flow:

1. `connect()` asks Field for `account.identity.read` and
   `public_program.propose`. Approve the connection in Field.
2. `refresh_connection()` until the stage is `connected`; this loads the
   public accounts Field authorized for this app.
3. `select_account(id)` picks one of them.
4. `propose(text, username)` calls `provider_propose_testimonial`. Field
   composes the Testimonial v1 instruction itself (the app never supplies
   bytes) and queues it. Stage: `awaiting_approval`.
5. Field presents the app origin, source-verification result, exact post and
   selected account for read-only review. Publish remains disabled on stock
   Core 0.8.1; this route does not estimate or approve a fee. The disposable
   proof used the exact upstream
   authorization correction `c4a403de` on pinned LEZ `3478211`; that local
   override is not a release dependency pin.
6. `refresh_status()` reports the pending or rejected review in this branch.
   After an app restart, reconnect to the same account to recover the pending
   request ID. A temporary `operation_in_progress` refusal keeps the same
   request for a later read; it never resends. Future submitted and included
   states require a separately accepted publication route and effect proof.

Files:

- `src/testimonial_demo_flow.hpp`: the flow, unit tested in
  `sdk/cpp/tests/test_testimonial_demo_flow.cpp`.
- `src/testimonial_demo.h/.cpp`: the Logos module wrapper (JSON results).
  The isolated fixture built this module and exercised its SDK proposal path
  with generated Logos bindings. This branch provides Field's read-only path;
  Basecamp acceptance remains outstanding.
- `metadata.json`, `CMakeLists.txt`, `flake.nix`, `build.sh`: copied from the
  SDK probe packaging; same pins (the flake lock comes from field_wallet_ui).

View (`ui/`, a separate `ui_qml` module, `testimonial_demo_ui`):

- `ui/src/qml/TestimonialDemoView.qml`: connect, check connection, account
  picker (only accounts Field authorized), text (512-byte limit), optional
  username (64-byte limit), Propose, Refresh status. No fee, cap, approval or
  signing controls: Field Wallet owns review and approval.
- `ui/src/TestimonialDemoBackend.*` + `.rep`: one module call per button,
  one call at a time, never retried. A lost proposal reply locks Propose
  until a read-only Refresh shows what the module holds.
- Tests: `ui/tests/qml/tst_testimonial_demo.qml` (qmltestrunner) and
  `ui/tests/backend` (CTest, stubbed module).

Still needs fixed Core and Basecamp acceptance:

- Build both modules: `build.sh --package <dir>` for `testimonial_demo` and
  `ui/build.sh --package <dir>` for `testimonial_demo_ui`. The UI script pins
  GitHub inputs to `modules/field_wallet_ui/flake.lock` and passes local
  inputs as repository paths; no lockfile is written. See
  `docs/TESTIMONIAL_APP_ORIGIN_INTEGRATION.md` for the acceptance boundary.
- Ship a fixed official Core package before implementing or enabling Publish.
  Then validate both modules with Field in a disposable Basecamp profile.
- Offline UI tests and generated-binding compilation do not replace visual
  or runtime acceptance in Basecamp.

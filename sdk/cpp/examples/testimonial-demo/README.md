# Testimonial demo (reference mini-app, sandbox only)

A separate Basecamp module that proposes a Testimonial through Field Wallet's
provider SDK. It is not part of Field and is not a release package. The
published main branch does not yet contain Field's connection and Testimonial
request endpoints. Publication also remains disabled with the stock Core
0.8.1 package: its generic transaction adapter does not preserve explicit
actor authorization. Do not install this example as a working publication
route until those prerequisites are integrated and validated.

Flow:

1. `connect()` asks Field for `account.identity.read` and
   `public_program.propose`. Approve the connection in Field.
2. `refresh_connection()` until the stage is `connected`; this loads the
   public accounts Field authorized for this app.
3. `select_account(id)` picks one of them.
4. `propose(text, username)` calls `provider_propose_testimonial`. Field
   composes the Testimonial v1 instruction itself (the app never supplies
   bytes) and queues it. Stage: `awaiting_approval`.
5. Once the dependent Field request implementation is integrated, Field
   presents the app origin, verified source, exact post, selected account and
   user-selected maximum fee for review. The Publish control remains disabled
   on stock Core 0.8.1. The disposable proof used the exact upstream
   authorization correction `c4a403de` on pinned LEZ `3478211`; that local
   override is not a release dependency pin.
6. `refresh_status()` reports `publishing`, `submitted`, `included`,
   `rejected` or `unknown` when Field supports the route. A temporary
   `operation_in_progress` refusal keeps the same request for a later read;
   it never resends. Inclusion alone is not proof of the on-chain effect.

Files:

- `src/testimonial_demo_flow.hpp`: the flow, unit tested in
  `sdk/cpp/tests/test_testimonial_demo_flow.cpp`.
- `src/testimonial_demo.h/.cpp`: the Logos module wrapper (JSON results).
  The isolated fixture built this module and exercised its SDK proposal path
  with generated Logos bindings. This main-based branch still needs its
  Field-side prerequisites.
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

Still needs integration and Basecamp acceptance:

- Build both modules: `build.sh --package <dir>` for `testimonial_demo` and
  `ui/build.sh --package <dir>` for `testimonial_demo_ui` (or
  `scripts/release/build-packages.sh <dir> --with-demo`). The UI script pins
  the GitHub inputs to `modules/field_wallet_ui/flake.lock` and passes the
  local inputs as repo paths; no lockfile is written. Walkthrough:
  `docs/SDK_TESTIMONIAL_WALKTHROUGH.md`.
- Integrate the Field connection, proposal, source-verification and Requests
  review APIs; ship a fixed official Core package before enabling Publish.
  Then validate both modules with Field in a disposable Basecamp profile.
- This branch's native QML suite passed on macOS Qt 6.11.2 with the Basic
  style. It has not been visually accepted in Basecamp.

Attribution: Terricola (0xterricola).

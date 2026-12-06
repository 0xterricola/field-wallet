# field_b1_probe (TEST ONLY)

A validation module for the B6 native regression (`scripts/basecamp/bc5.sh`,
launch A4). It plays "another app" in the same Basecamp runtime as Field:

1. checks it may act (`src/probe_gate.h`): `FIELD_B1_PROBE=1`, its instance
   folder inside a marked `sandbox.sh` sandbox profile, and
   `FIELD_B1_PROBE_FIXTURE` a marked disposable copy inside that sandbox but
   outside its profile; otherwise it does nothing;
2. confirms LEZ Core holds no wallet, then opens the fixture copy in LEZ Core
   and keeps it open (never saves);
3. calls Field's `wallet_display_metadata_location`, `wallet_create_named` and
   `wallet_status` as a module caller, expecting `approval_not_authorized`;
4. writes outcome codes only (no paths, IDs or secrets) to
   `b1-probe-result.json` in its instance folder.

Build: `scripts/basecamp/build-b1-probe.sh` (portable LGX in
`.basecamp-out/test-only/`). Never release, sign, catalog or depend on it.
`lidl/field_wallet.lidl` is a copy of Field's published contract;
`flake.lock` is a copy of `modules/field_wallet/flake.lock`.

Gate test: `c++ -std=c++17 -I src tests/test_probe_gate.cpp -o /tmp/t && /tmp/t`

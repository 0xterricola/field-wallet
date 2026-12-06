# field_b1_probe (TEST ONLY)

A validation module for the B6 native regression (`scripts/basecamp/bc5.sh`,
launch A4). It plays "another app" in the same Basecamp runtime as Field:

1. checks it may act (`src/probe_gate.h`): `FIELD_B1_PROBE=1`, its instance
   folder inside a marked `sandbox.sh` sandbox profile, and
   `FIELD_B1_PROBE_FIXTURE` a marked disposable copy inside that sandbox but
   outside its profile; otherwise it does nothing;
2. confirms LEZ Core holds no wallet, re-checks the fixture (same canonical
   path, still a plain marked copy inside the marked sandbox) immediately
   before opening, then opens it in LEZ Core and keeps it open (never saves);
3. calls Field's `wallet_display_metadata_location`, `wallet_create_named` and
   `wallet_status` as a module caller, expecting `approval_not_authorized`;
4. writes outcome codes only (no paths, IDs or secrets) to
   `b1-probe-result.json` in its instance folder.

The worker receives the canonical fixture path the gate accepted, never the raw
`FIELD_B1_PROBE_FIXTURE` value.

**Remaining path race.** LEZ Core opens `config.json` and `storage.json` by
path, in its own process; the probe cannot hand it an open file. Between the
re-check and that open, a process able to write inside the sandbox could
replace the folder or the files (for example with symlinks to another wallet).
The exposure is small: the sandbox is a mode-700 folder created by
`sandbox.sh` in the user's own home, the window is one local call long, and
anything able to write there already runs as the user and could read the
same files directly. The probe never saves, so a swapped wallet would be
opened, not changed. Not closable without a descriptor-based open in LEZ Core.

Build: `scripts/basecamp/build-b1-probe.sh` (portable LGX in
`.basecamp-out/test-only/`). Never release, sign, catalog or depend on it.
`lidl/field_wallet.lidl` is a copy of Field's published contract;
`flake.lock` is a copy of `modules/field_wallet/flake.lock`.

Gate test: `c++ -std=c++17 -I src tests/test_probe_gate.cpp -o /tmp/t && /tmp/t`

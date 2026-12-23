# Native Routes probe (acceptance only)

A minimal installable Basecamp app that drives the
[Native Routes flow](../native-routes/README.md) through the real SDK, so the
app side of every native route can be checked in a disposable Basecamp
sandbox:

- public connection, then the separate private-account request;
- one proposal per press on any route;
- status that never claims the recipient received a foreign private payment.

It is never catalogued, and is for disposable sandboxes only.

- `native_routes_probe`: core module over `native_routes_flow.hpp`
- `native_routes_probe_ui`: a small QML view (one button = one module call)

Build both with the release packages, into the same folder:

```bash
scripts/release/build-packages.sh OUT_DIR --with-testimonial --with-cli --with-probe
```

## Use (disposable sandbox with a devnet fixture wallet)

1. In Field, open the disposable wallet and note its verified zone ID.
2. In the probe, enter the zone and choose **Connect**, then approve it in Field's **Connected
   apps** for one public account. Choose **Refresh**.
3. Choose **Request private access**, approve it in Field for a private account (repeat for a
   second one), then choose **Refresh**.
4. For each route, fill the sender, the recipient (or the two receive keys) and the amount,
   then choose **Propose**. In Field: **Requests** → **Review in Send** → review the fee →
   confirm. Then choose **Check status** in the probe.
5. If a reply is unclear, the probe locks and never resends. Check Field's Requests.

Tests:
- `sdk/cpp/tests/test_native_routes_probe.cpp`: the core module against a recording Field;
- `ui/tests/backend`: the backend.

Both are mock evidence. The sandbox run is the real one.

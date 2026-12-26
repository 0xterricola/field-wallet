# Evaluator demo (clean checkout, disposable chain only)

A reproducible walkthrough of what this revision can show without a public
network, signing or real funds. Every step names its evidence level:
**mock** (recorded stand-in), **offline**, or **real execution on a
disposable loopback chain** (RISC0_DEV_MODE, proofs skipped). Nothing here is
public-testnet proof.

## 0. Clean checkout

```bash
git clone https://github.com/0xterricola/field-wallet.git field-demo
cd field-demo && git checkout <merged revision>
git status --porcelain   # must print nothing
```

Requirements: Nix with flakes, Python 3, a Rust toolchain only through LEZ's
own `nix develop` shell, about 40 GB free disk, network access to the Nix
caches and GitHub.

## 1. Offline checks (minutes)

```bash
PYTHONDONTWRITEBYTECODE=1 python3 -m unittest discover -s scripts/e2e/tests
PYTHONDONTWRITEBYTECODE=1 python3 -m unittest discover -s scripts/demo/tests
cmake -S sdk/cpp -B /tmp/field-sdk -DBUILD_TESTING=ON && cmake --build /tmp/field-sdk && ctest --test-dir /tmp/field-sdk
```

The e2e unit tests use simulated stand-ins and say so in their names and
output. The SDK suites (including `native_routes_flow`) run the real SDK
client and transport against a recording Field: **mock**.

## 2. Every native route through Field (real execution, disposable chain)

Linux x86_64 (also run automatically by
`.github/workflows/field-linux-all-routes-e2e.yml`):

```bash
bash ci/linux-all-routes-e2e.sh /tmp/field-build /tmp/field-out
```

macOS: the single acceptance command in the release checklist
(`ACCEPTANCE.md` of the integration bundle) runs the same harness with
sanitized output.

The receipt (`all-routes.json`) lists R1–R7: public → public, public → own
private, own private → own private, own private → own public, own private →
admitted foreign public, public → foreign private and own private → foreign
private, each reviewed and approved exactly once by Field, with the
recipient's credit measured independently by the official LEZ wallet CLI. For
R6/R7 it shows no credit before the recipient's receive and exactly the amount
after. A second approval is refused. Exit 0 only when every route passed.

## 3. The app proposal flow (mock)

`sdk/cpp/examples/native-routes` is a Basecamp-module reference app:
public connection, the separate private-account request, one proposal per
route and status polling. Its test proves each route reaches its Field
endpoint once with the app's exact terms, that private routes are refused
before private approval, and that an unclear reply is never resent. The
adoption side (Review in Send, recheck before submission) is covered by
`modules/field_wallet/tests/test_app_native_routes.cpp` and the QML suite.

## 4. The GUI in Basecamp (manual)

Follow `docs/FIELD_DEVNET_LIFECYCLE.md` (sandbox Basecamp, disposable
fixture) and `docs/GETTING_STARTED.md` Quest 4 for the Send dialog: choose
Public/Private and My account/Another wallet; the route name appears in the
title, review and confirm button. Not recorded in this repository: no
screenshots or videos are claimed.

## What this demo cannot show

- Token initialization and four typed public/owned-private sends are implemented; this demo does not establish ordinary-package official-testnet acceptance.
- Ordinary-package manual acceptance of Testimonial publication and the
  signed compact review UI: live publication passed in guarded acceptance,
  but that is historical evidence, not this clean-checkout demo and not a
  user workflow. The standalone Core 0.8.1 generic interface remains blocked
  by the actor-authorization defect (`c4a403de`); Field uses its adapter.
- Private Receive live acceptance: recorded separately from ordinary
  packages on the official testnet (2026-12-25); this disposable demo does
  not reproduce it.
- A first credit to an unadmitted external public account (initial-key send).
- Final manual acceptance of verified execution receipts, Gas used display
  and the signed compact UI in ordinary packages (adapter supports verified
  receipts and actual receipt gas when available; this demo does not record
  that manual evidence). Full remote history and resumable restore remain
  unavailable.
- Catalog publication, licensing clearance and LP-0021 adoption evidence:
  open gates, not demonstrated here.

# Evaluator demo (clean checkout and separate ordinary-package acceptance)

The automated walkthrough below uses a disposable chain, no public network or real funds. The separate ordinary-package testnet checklist in section 4 establishes user acceptance only when actually performed. Every step names its evidence level:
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

Follow [Getting started](GETTING_STARTED.md) using normal Basecamp. A
sandbox profile may isolate data, but do not install DEV MODE, fixture,
debug-inspector, or acceptance-only packages. For an unpublished candidate,
build the ordinary four modules from the same reviewed source in a clean
checkout on macOS arm64:

```bash
bash scripts/release/build-packages.sh /tmp/field-demo-packages --with-testimonial --with-cli
cd /tmp/field-demo-packages
shasum -a 256 -c SHA256SUMS
```

The local packaging script's verified development path is macOS arm64;
it is not the Linux merged-LGX release route. After publication, use the
catalog URL in Getting started on both macOS and Linux, verify the configured
release signer and load all four ordinary modules. Do not use hand-built
or development artifacts as evidence of catalog installation.

A user with their own funded official testnet wallet can then exercise:

1. Create/reopen a software wallet, confirm backup and verify zone, select
   public and private accounts, and check private freshness. For restore
   acceptance use a separate disposable testnet wallet, never an existing
   valuable seed.
2. Send and Receive using ordinary controls, exact payer, amount and maximum
   or private reserve. Compare verified receipts and balances; check status
   of an uncertain operation instead of resending.
3. Inspect a known token, track an initialized holding, initialize a missing
   holding only after explicit review, send to public and private holdings.
   For the two external-private token journeys use the recipient's compatible
   token-specific request, then separately review and claim the exact Inbox
   credit. Verify sender debit, native fee/refund and recipient credit.
4. Open Testimonial, connect, approve the requested account access in Field,
   choose the authorized account, propose text, verify the program and
   exact approval terms, approve once, verify Applied/Published and gas in
   Activity, refresh status; disconnect and confirm the old grant is no longer
   usable. Keep the submission identifier embedded by the app.

For release acceptance, record the exact source revision/tree and package
hashes, platform/Basecamp, outcome and sanitized receipt/balance evidence.
Do not publish seed, wallet files or receive requests. Do not manufacture
adoption testimonials during synthetic testing.

## Evidence and limits

- The [canonical matrix](RELEASE_CAPABILITIES.md#fungible-token-acceptance-official-testnet-ordinary-basecamp) records ordinary testnet acceptance for six of seven fungible transfer journeys and supporting initialization/reception setup. Public-to-foreign-private and exact selected Inbox claim passed live; private-to-foreign-private and claim remain pending. The automated demo alone establishes none of those live outcomes.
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
- Catalog publication, Linux/macOS real adoption, licensing clearance and LP-0021 adoption evidence: open gates, not demonstrated here. The official submission additionally requires a narrated walkthrough and the clean-environment demo to succeed; see [LP-0021 alignment](LP-0021_ALIGNMENT.md).

# Evaluating Field Wallet 0.2.0

Start with the published apps for ordinary use. The separate clean-checkout demo exercises native routes on a disposable sequencer. A complete unchanged replay covering the GUI, tokens and Testimonial has yet to be demonstrated.

## 1. Published packages in stock Basecamp

On a clean macOS arm64 or Linux amd64 profile, follow [Getting started](GETTING_STARTED.md). Add [Terricola](https://terricola.wei.limo/logos-catalog.json) once in the package manager. Check fingerprint **4E01 A993 CC37 B601**, [release versions and hashes](LP-0021_ALIGNMENT.md#publishing) and the installed Field and Testimonial core/UI pairs. Stop on mismatch. Open both apps normally. Record the host version, OS, resolved packages and launch result. Never substitute a local build, fixture, special policy or debug session.

Use the [official testnet 0.4 zone](https://testnet.lez.logos.co) and dedicated test funds. Only perform transfers with explicit user consent. Testimonial publishes a public record. Stop at review unless the user wants to publish genuine text.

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

Check rejection and revocation before any optional publication. Reopen the wallet and compare accounts and balances after reconnecting. Record a missing gas value as unavailable, never zero. Review [earlier live results](RELEASE_CAPABILITIES.md) separately.

## 2. Clean source checkout

```bash
git clone https://github.com/0xterricola/field-wallet.git field-demo
cd field-demo && git checkout 9d05c3139cb1731c495afa55bf9bd60a797c811a
git status --porcelain   # must print nothing
```

Use Linux x86_64 with Git, GNU tools, CMake 3.16+, nlohmann_json 3.11+, a C++ toolchain, Nix with flakes, Python 3, a Rust toolchain only through LEZ's
own `nix develop` shell, about 40 GB free disk, network access to the Nix
caches and GitHub.

## 3. Offline checks

Allow local loopback sockets. The [Linux preflight tests](../scripts/demo/tests/test_linux_e2e_r0vm.py#L45-L48) require sha256sum in /usr/bin or /bin. A Homebrew PATH override on macOS will not reach those subprocesses.

```bash
PYTHONDONTWRITEBYTECODE=1 python3 -m unittest discover -s scripts/e2e/tests
PYTHONDONTWRITEBYTECODE=1 python3 -m unittest discover -s scripts/demo/tests
cmake -S sdk/cpp -B /tmp/field-sdk -DBUILD_TESTING=ON && cmake --build /tmp/field-sdk && ctest --test-dir /tmp/field-sdk
```

The e2e unit tests use simulated stand-ins and say so in their names and
output. The SDK suites (including `native_routes_flow`) run the real SDK
client and transport against a recording Field: **mock**.

## 4. Every native route through Field (real execution, disposable chain)

Linux x86_64 with RISC0_DEV_MODE enabled by the harness. Proofs are skipped. See the [successful CI run](https://github.com/0xterricola/field-wallet/actions/runs/52636684998) from
`.github/workflows/field-linux-all-routes-e2e.yml`.

```bash
work=$(mktemp -d)
bash ci/linux-all-routes-e2e.sh "$work/build" "$work/out"
```

The receipt (`$work/out/all-routes.json`) lists R1–R7: public → public, public → own
private, own private → own private, own private → own public, own private →
admitted foreign public, public → foreign private and own private → foreign
private, each reviewed and approved exactly once by Field, with the
recipient's credit measured independently by the official LEZ wallet CLI. For
R6/R7 it shows no credit before the recipient's receive and exactly the amount
after. A second approval is refused. Exit 0 only when every route passed.

## 5. The app proposal flow (mock)

`sdk/cpp/examples/native-routes` is a Basecamp-module reference app:
public connection, the separate private-account request, one proposal per
route and status polling. Its test proves each route reaches its Field
endpoint once with the app's exact terms, that private routes are refused
before private approval, and that an unclear reply is never resent. The
adoption side (Review in Send, recheck before submission) is covered by
`modules/field_wallet/tests/test_app_native_routes.cpp` and the QML suite.

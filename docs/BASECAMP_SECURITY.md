# Field Wallet in Basecamp: security boundaries

The Field-owned LEZ adapter is a temporary compatibility layer over the
unchanged official LEZ 0.4.1 C ABI pinned by Core 0.8.1. It removes the
shared LEZ Core session architecture for Field. The [adapter design](FIELD_LEZ_ADAPTER_DESIGN.md)
records release gates and the validated scope. **Experimental public testnet
only; never use real funds.** This branch's acceptance packages are not
release or catalog packages.

## Wallet isolation and approval

- Field holds its own private, in-process wallet handle. A separate
  `lez_core` module has no reference to that handle. The Field plugin declares
  no dependency on `lez_core` and does not register the FFI as a callable host
  service.
- Each Field instance has an exclusive metadata lock; the adapter holds a
  process-wide claim and exclusive per-vault lock through destruction of its
  wallet handle. In public-testnet builds, opening/creating a vault is confined
  to the Field instance's canonical owner-only root, with a default pair or
  named pair under `wallets/<name>/`. A legacy Core wallet must be relocated
  offline, never opened in place. See [migration](FIELD_WALLET_MIGRATION.md).
- Apps expose proposals through Field's provider SDK. Approval is restricted
  to the host-authenticated `field_wallet_ui` module identity; operator,
  unknown, derived and other module identities cannot invoke approval or
  wallet lifecycle. An app gets only explicitly granted account/zone/capability
  access. It cannot set the fee, sign, or submit directly. Generic calls bind
  the exact reviewed program and instruction, immutable image, quote, wallet
  scope, signer and approval to one durable transaction attempt.

These checks protect against normal module API misuse and cooperative
competing Field sessions. They do **not** protect against malicious native
code already executing as the user's operating-system account. Such code can
read/write same-user files, ignore locks, or attack the host or UI. Copying a
wallet or recovering the same seed into a second active wallet also bypasses
local file ownership. Only install trusted modules; keep one active vault
and do not open another copy while Field is running. The lock does not claim
exclusive ownership against arbitrary noncooperating software.

## Signed packages and runtime identity

Logos SDK `logos::currentCaller()` is ambient, per-dispatch host information,
not a parameter that an app can supply to an approval call. At the pinned SDK
it identifies caller kind, module name and optional instance; it does not
provide the running package's manifest root, publisher binding or effective
host policy. Field trusts its installed authentic UI name; a malicious
replacement installed under `field_wallet_ui` is outside this boundary. Use
signed Field packages from the intended publisher and heed replacement
warnings. Installed package file verification alone does not attest which
instance is currently executing. Publisher verification unavailable must not
be shown as verified.

## Host policy and historical guarded acceptance

Basecamp 0.4.2 supports a launch-specific restrictions object via
`--access-policy FILE_OR_JSON` (or `LOGOS_ACCESS_POLICY` when the command-line
flag is absent). An enforce policy is not enabled by an ordinary launch. A
plain `--access-policy enforce` constrains declared dependency edges, but a
malicious package may declare a dependency. An exact allowlist such as
[`field-adapter-app-only.json`](../scripts/basecamp/policies/field-adapter-app-only.json)
limits Field/Testimonial calls to their intended module names and closes the
legacy Core path. The exact test policy is intentionally restrictive; it is
not a general third-party app permission system. The policy does not restrict
operator identity or authenticate native files on disk. Field additionally
checks its own caller identities; the direct adapter is not a shared module
reachable by `logosctl` or the JSON-RPC Bridge. Never expose Field or Core via
an operator bridge or load developer inspectors in a wallet environment.

Historical guarded acceptance runs required no competing Core, no loaded
debugger/inspector, no TCP listener/operator client, verified testnet
binding, disposable wallet root, an explicit activation marker with a
freshness deadline and an external continuous monitor. That workflow is
obsolete as a user or release procedure: ordinary packages must install and
run in stock Basecamp without any activation monitor, operator service,
environment opt-in or special launch flag. Guarded results are retained only
as evidence of what was exercised then; they do not establish default
Basecamp policy or substitute for final ordinary-package manual acceptance,
which is pending.

In an ordinary experimental release, the separate Field vault and host
caller checks are the intended boundaries. The ordinary release remains
blocked until its actual artifact/runtime matrix (including real proofs,
negative module/operator attempts and no second writer) passes. A host-
attested running publisher/instance and mandatory persistent policy would
require upstream Basecamp/runtime support. Do not claim those are available.

The historic shared-LEZ-Core design and its separate security findings are in
[BASECAMP_ECOSYSTEM.md](BASECAMP_ECOSYSTEM.md); the shared-handle weaknesses in
that document concern the older architecture, not access to Field's private
adapter handle. The installed Basecamp host itself must remain trustworthy.

## Wallet names from earlier versions

Offline migration rebinds path-scoped display names and last selected account
metadata from the legacy vault to the exact new Field storage path. Old names
remain labels, not new accounts. See the [migration guide](FIELD_WALLET_MIGRATION.md).

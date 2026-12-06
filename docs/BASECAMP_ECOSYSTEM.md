# Field Wallet in the Basecamp wallet ecosystem (P1.1b findings)

Research date 2026-12-04. Research only: nothing here changes Field's code or
guards. Findings later resolved are kept as written and marked **Historical**;
the current state is in "Release blockers" and "B6 consolidated native
regression" below. It records how Field coexists with the other Logos wallet components
at their Testnet v0.4 revisions, and what must hold before catalog
publication.

Evidence labels:

- **[D]** documented guarantee (the component's own spec or README)
- **[S]** source-confirmed at the revision listed below
- **[H]** hypothesis drawn from source, not yet observed
- **[N]** needs a native test (see the test plan below)

## Revisions examined

| Component | Package name | Revision | Source of the pin |
|---|---|---|---|
| Basecamp | app | 0.4.0 (`4ae39f3`) | installed build, tag |
| liblogos (runtime) | — | `af19e51` | Basecamp 0.4.0 checkout |
| Capability Module | `capability_module` 1.0.0 | `1a1b8b5` | liblogos `flake.lock` |
| LEZ Core | `lez_core` 0.8.0 | `bffb708` (FFI: LEZ v0.4.1) | logos-modules-release, Field pin |
| Official LEZ Wallet | `lez_wallet_ui` (metadata 1.4.0) | `c25746c` | logos-modules-release |
| Accounts | `accounts_ui` 0.4.1 | `4d51051` | logos-modules-release |
| Keystore | `keystore_module` 0.2.1 | `de0b8a1` | logos-modules-release (`logos-evm-keystore-module`) |
| Signer Manager | `signer_manager_module` 0.2.1 | `152c96d` | logos-modules-release |
| Intents | Basecamp built-in broker | 0.4.0 | `docs/app-to-app-intents.md` |
| JSON-RPC Bridge | `json_rpc_bridge` | `e939905` | local checkout |
| Field Wallet | `field_wallet`, `field_wallet_ui` | `basecamp/p1-integration` | this repository |
| LP-0021 | — | `52552a5` (2026-12-03) | logos-co/lambda-prize |

The catalog pin for the official LEZ Wallet is the merge of its 1.3.1 release
PR, while its `metadata.json` says 1.4.0. The installed version must be read
from the manifest during the native tests. `intents_module` (intents raised
by backends, §9 of the intents document) was not inspected.

## Wallet ownership

**One `lez_core` per Basecamp runtime owns the wallet.** liblogos runs one
process per module name, and `lez_core` keeps one `walletHandle`. Every app
that declares `lez_core` calls that same process and handle: Field
(`field_wallet`), the official LEZ Wallet (`lez_wallet_ui`), Accounts
(`accounts_ui`), and other catalog modules that depend on it. [S] Keys are
held in memory by the LEZ FFI inside that process, and on disk in the
password-encrypted `storage.json`. [S]

**Where wallets are stored.** Both Field and the official app take their
default wallet from `lez_core.wallet_dir()`, which is
`<lez_core instance persistence>/wallet`, and both use `config.json` and
`storage.json` in it. [S] Under Basecamp the instance persistence directory
sits in the profile's module data, so it follows `--user-dir`. [S; exact path
N] Field keeps its named wallets under `wallet/wallets/<name>/`. [S] The
official app remembers the last paths it opened in `QSettings("Logos",
"ExecutionZoneWalletUI")`. [S]

**Basecamp and Logos accounts.** `accounts_ui` holds Logos account keys in its
own vault (`module_data/accounts_ui/vault`) and writes AccountLogs to the
account registry on LEZ. [D] Its only link to LEZ wallets is fees: it picks a
payer from whatever wallet `lez_core` has open (see finding E1). [S] Logos
account identities and LEZ wallet identities are otherwise unrelated.

**Keystore and Signer Manager are EVM components.** `keystore_module` holds
scrypt vaults with BIP39/BIP32 derivation and secp256k1 signing (alloy).
`signer_manager_module` routes signature requests to a keystore or a hardware
signer through an approver app. Neither contains LEZ code. [S] LEZ keys never
pass through them today.

### Answers to the ownership questions

| Question | Answer | Evidence |
|---|---|---|
| Where are existing LEZ wallets stored? | `lez_core.wallet_dir()` (`config.json`, `storage.json`) inside the profile; elsewhere if the user opened files by path | S |
| Do Basecamp accounts relate to LEZ wallet identities? | No, except that Accounts pays registry fees from the open LEZ wallet | S, D |
| Who owns keys, handle and lifecycle? | `lez_core`, one process and one handle per runtime. Field and the official app are clients | S |
| Does Field discover existing wallets automatically? | Yes, within the same profile: the official app's default wallet is Field's default wallet | S; N |
| Can Field open wallets created by the official app by file location? | Yes in principle: `wallet_open(config, storage, password)` accepts any paths, and both apps create wallets through the same `lez_core` calls. v0.3 wallets stay refused | S; N |
| Are storage and config formats compatible? | Same files, same writer (`lez_core`). Account names are not shared (E5; since B3 they are kept per profile, still not shared with other apps) | S; N |
| Can existing users use Field without re-entering a phrase or duplicating storage? | Yes in the same profile, with the wallet password. Standalone Field has its own `lez_core` directory, so the user opens the files by path | S; N |
| What happens when another app already has a wallet open? | `lez_core` refuses `open` (`InternalError`) and `create_new` (empty). Field does not see that handle (E2). **Historical:** since B1 Field detects it and reports `wallet_open_elsewhere` (verified natively, B6) | S; N for Field's UX |
| Do apps share the same `lez_core` instance, handle and config? | Yes: one process, one handle, one `wallet_dir` | S |

## Compatibility matrix

| Component | Relationship to Field | Shares wallet files | Shares open handle | Authorization model | Evidence |
|---|---|---|---|---|---|
| LEZ Core 0.8.0 | Field's backend dependency | owner | owner | none per caller: any caller that reaches it may use the open wallet | S |
| Official LEZ Wallet | peer client of `lez_core` | yes, same default wallet | yes | its UI gates on its own open state; detects a foreign open handle by `InternalError` plus a non-empty sequencer address | S |
| Accounts | peer client of `lez_core` | no | yes, reads and signs with it | none: picks a payer and sends a generic public transaction | S |
| Keystore | none (EVM) | no | no | role sets (approvers, custodians, managers) by module name | S, D |
| Signer Manager | none (EVM) | no | no | requesters (any named module) and an approver app | D |
| Capability Module | runtime authority | — | — | per-call tokens. Off by default in Basecamp; under `enforce`, any module that declares a target may call it | D, S |
| Intents broker | possible connect and approval routing | — | — | user chooser, results routed to the caller alone, names unsigned | D |
| JSON-RPC Bridge | must not expose `field_wallet` or `lez_core` | — | — | every call authenticates as the bridge | D |
| Field (standalone) | same code, own `lez_core` | not by default | no | Field's own provider authorization | S |

## Security findings

**E1 — The shared handle is ambient authority (critical) [S]**

While any app has a wallet open, every module that can reach `lez_core` can,
with no password and no approval:

- list accounts and balances;
- read keys with `get_private_account_keys` and
  `get_public_account_initial_key`;
- sign and submit with `transfer_public` and
  `send_generic_public_transaction`.

`lez_core` performs no caller check. Field's provider approvals and
`kTransactionSubmissionEnabled = false` govern only requests that go through
`field_wallet`.

Concrete case: `accounts_ui` scans the open wallet for the first public account
holding at least 80,000,000 units and sends a registry transaction from it.
Under Basecamp's default (no access policy), any module may call `lez_core`.
Under `--access-policy enforce`, any module that declares `lez_core` as a
dependency may, and any package can declare it.

Consequence: inside a general Basecamp profile, Field cannot claim that its
approval flow is the only path to the wallet it has open.

Partial mitigation: a hand-written `--access-policy` that restricts
`lez_core`'s `allowedCallers` [D]. It would break other `lez_core` dependents
[N]. A real fix is upstream: caller restrictions on `lez_core`'s key and
signing methods, or signing behind a single approver.

**E2 — Field's lifecycle state is local (high) [S]**

> **Historical (superseded by B1).** Resolved at `22f9a57`: Field treats a
> wallet open in `lez_core` that it did not open as `wallet_open_elsewhere`
> before create, restore, open or switch, and `wallet_status` reports it.
> Verified natively in B6 (launch A4). The text below records the state at
> the research date.

`wallet_status` reflects Field's own `wallet_open_` flag. A wallet opened in
`lez_core` by another app is invisible to it. The lock from `30ae461` and
`confirmNoWalletOpen` therefore do not cover that case. Field's own open and
create then fail inside `lez_core` with errors rather than the restart notice.
[N for the exact messages] The core guards still prevent overwriting, because
`lez_core` itself refuses.

Source review (2026-12-04): `create_named` stops when `create_new` returns
nothing, and the restore procedure stops at `createVault` before
`restore_storage`, so Field cannot write a recovery phrase into a handle
another app opened. A refused import may still leave a marked, unfinished
folder under `wallets/<name>` [H; session 3 records it].

**E3 — The default wallet is shared with the official app (high) [S]**

The official app's wallet is Field's "default" wallet. Field writes sidecars
beside its `storage.json`:

- `.field-wallet-in-use.lock`
- `.field-recovery-backup-pending`
- `.field-restore-pending`
- `.field-sync-incomplete`

A Field restore that quarantines or marks the default wallet changes what the
official app sees on disk. Whether the official app ignores these files is
[H], to be confirmed [N].

**E11 — The official app's remembered wallet crosses profiles (high) [S]**

At startup `lez_wallet_ui` reopens `configPath` / `storagePath` from
`QSettings("Logos", "ExecutionZoneWalletUI")` whenever those files exist. On
macOS that is per user, not per Basecamp profile, so a second profile (or a
disposable one) offers the wallet last used in another profile. Neither the
official app nor Basecamp offers a supported override for these preferences,
so native tests run in a separate macOS account (see the native procedure).
Same class as E5.

**E4 — Locking is advisory and Field-only (medium) [S]**

Field's wallet lock and per-profile instance lock bind only Field. Within one
Basecamp runtime, every write goes through the single `lez_core` process, so
two apps cannot write `storage.json` at the same time. [S] Two writers become
possible when different `lez_core` processes point at the same files: standalone
Field together with Basecamp, or two Basecamp instances on one profile. [N]

**E5 — Metadata isolation in normal use (medium) [S]**

> **Historical (superseded by B3).** Field's wallet and account names are now
> kept in the profile's Field instance folder
> (`module_data/field_wallet/<instance>/display-metadata.ini`), not in the
> per-user `co.logos.ui-host` settings; verified natively in B6. Still true:
> names are not shared with the official app, and `FIELD_WALLET_SETTINGS_FILE`
> overrides the location (see [BASECAMP_SECURITY.md](BASECAMP_SECURITY.md)).
> The text below records the state at the research date.

Field's account and wallet names live in Qt settings (`co.logos.ui-host`,
`walletDisplay/*`), keyed by storage path. The official app uses LEZ labels
inside `storage.json`. Names therefore do not carry across apps.

On macOS both apps' settings are per user, not per profile. Wallet paths and
account names persist outside the Basecamp profile and after a wallet is
deleted. `FIELD_WALLET_SETTINGS_FILE` isolates this only in the disposable
sandbox, so normal Basecamp use is not isolated.

**E6 — Caller identity is a routing fact, not a publisher identity (medium) [D, S]**

Field's wallet and approval methods accept only the `field_wallet_ui` caller,
taken from the SDK's `currentCaller()`. That identity is bound by the runtime
to the installed package name. [D] Package names are unsigned, and the official
catalog carries no signatures. The liblogos specification lists claiming a
privileged name as a residual risk until signature enforcement exists. [D]

**E7 — The JSON-RPC Bridge collapses identity (medium) [D]**

Every bridged call runs as `json_rpc_bridge`, with no delegated identity, and
enforcement is off by default:

- Exposing `field_wallet` turns every local client into one dApp.
- Exposing `lez_core` hands every local client the E1 surface.

Neither may ever be exposed.

**E8 — Intents can route, not authenticate (info) [D]**

The Basecamp broker is user-mediated:

- Providers are `ui_qml` apps, and the user picks one in a chooser.
- Results go to the caller alone.
- Payloads are checked against the provider's declared `params`.

Names and display labels are claims (unsigned). The broker suits
wallet discovery, connect and approval hand-off (a `wallet.*` intent with
Field as provider), as long as Field still authorizes every request itself.
Using intents for LP-0021 flows is a design decision for P1.2, not a security
control.

**E9 — Keystore and Signer Manager (info) [S]**

These are EVM-only today. Field should not depend on them in P1. The Signer
Manager's split of requester, approver app and signer, with roles configured
by the runtime, is the model a future shared LEZ approver could follow, and is
worth raising upstream alongside E1.

**E10 — Accounts call shape (info) [S; N]**

`accounts_ui` calls `send_generic_public_transaction` with six arguments,
while the `bffb708` header takes eight. The generated wrapper may supply
defaults, or Accounts may be built against another `lez_core`. To be confirmed
natively. It does not affect Field.

## Authorization blocker (E1): what Basecamp 0.4.0 can enforce

### Mechanism

- **Every business call is authorized at the callee [S].** In logos-protocol
  `8bbc027`, `ModuleProxy::callRemoteMethod` rejects a call whose token it
  does not recognize, before dispatch. Only the three introspection calls
  (`getPluginMethods`, `getPluginEvents`, `getPluginInterface`) are ungated.
- **Tokens are minted per caller and target by `capability_module` [D].**
  Under an `enforce` policy it refuses to mint for a caller outside the
  target's `allowedCallers`. Only core, over `capability_module`'s own token,
  can register or relax restrictions; a peer module cannot.
- **Caller identity comes from that authorization [S, D].** The callee
  receives it as `currentCaller()`, which Field already uses. Identity is
  bound to the installed package name: discovery and `logos_host` refuse a
  plugin whose embedded name differs.
- **Basecamp's switch [S].** `--access-policy` accepts nothing (default: no
  policy), `enforce` (a module may call only its declared dependencies), or
  inline or file JSON. An explicit `restrictions` entry replaces the derived
  set for that target. Basecamp itself adds restrictions only for its package
  modules.

### What it can do

The policy `{"lez_core": {"allowedCallers": ["field_wallet"]}}`
(`scripts/basecamp/policies/lez-core-field-only.json`) lets only
`field_wallet` obtain a token for `lez_core`. The official LEZ Wallet,
Accounts, the bridge and any other package are refused, both when the token
is minted and at dispatch. That is authenticated, exclusive access at module
granularity. [S; native confirmation in session 6]

### Limits

1. **Module granularity only.** There are no per-method rules, so reads
   cannot be allowed while keys and signing are denied. Exclusive access
   means every other `lez_core` app stops working: Field becomes the only LEZ
   app in that runtime.
2. **Operator-only.** It is off by default and set per launch. It has no UI,
   is not persisted, and a Finder launch passes none. Field cannot set or
   request it, by design. Default users stay exposed.
3. **Refused callers may misreport.** Older consumers turn the refusal into
   an empty or default value rather than an error, so a refused app may
   report "no wallet" rather than "not authorized". [D; N]
4. **Identity is an unsigned package name.** A package substituted under the
   name `field_wallet` inherits the access. This remains a residual risk
   until packages are signed.
5. **`enforce` applies derived restrictions everywhere.** Modules that
   declare no dependencies (the bridge) are denied. Collateral breakage must
   be observed. [D; N]
6. **Field stays the deputy.** Whatever may call `field_wallet` remains
   governed by Field's own provider authorization, which already exists.

### Conclusion

- **Configuration closes E1 only in a hardened single-wallet mode.** It
  works for an operator who runs Field as the only LEZ app and launches
  Basecamp with the policy. That mode is worth documenting and testing, but
  it does not fix E1 for default users and it is not a coexistence model.
- **Coexistence with authorization needs an upstream change.** The smallest
  effective change is in `lez_core`, using the caller identity the SDK
  already provides:
  - record the caller that opened or created the wallet;
  - refuse key export, signing and sending, save, restore and reset to any
    other caller;
  - optionally allow read-only queries to others.

  No runtime change is needed. Per-method restrictions in the capability
  layer are the larger alternative. A Basecamp default policy alone does not
  solve granularity.
- **Other apps would then request signing from the session owner.** With
  session ownership, Accounts and similar apps ask the owning wallet to sign
  (LP-0021 provider or intents) instead of using the handle directly.

Recommendation: file the upstream request (below). Until then, document E1
together with the hardened policy mode, and do not claim exclusive access in
default Basecamp.

### Package identity and substitution [S, D]

- **The runtime binds identity to the installed package name.** The plugin's
  own `name()` must match, and `logos_host` refuses a mismatch, so a binary
  cannot run under a name it does not implement.
- **Basecamp's install trust (`InstallTrust`) guards some names.** Basecamp's
  own apps and the names it calls modules under (`core`, `core_service`,
  `main_ui`, `logos_link`) never install. Bundled and package-manager names
  install only from Logos. A replacement signed by another publisher is
  flagged (`replacesSignedBy`), and so is one replacing an unverifiable copy
  (`replacesUnverified`). Approved plans pin each package by signer or by the
  catalog's sha256.
- **`field_wallet`, `field_wallet_ui`, `lez_wallet_ui` and `lez_core` are
  ordinary names.** The official catalog carries no signatures, so the
  substitution guard reduces to a warning in a dialog the user can approve.
  Any local `.lgx` the user installs through Package Manager may claim them.
- **Consequence for policies.** `allowedCallers` names a package, not a
  publisher. Whoever installs a package under an allowed name inherits the
  access: under hardened mode, that is a replacement named `field_wallet`. The
  liblogos specification lists this as open until signature enforcement, and
  same-user filesystem writes are outside the module model altogether.
- **Required before relying on policies in production:**
  - Field's catalog signs its packages, and users pin its signer.
  - Upstream, allowed callers are bound to a publisher key or package digest
    rather than a bare name.

### Is session ownership enough?

`lez_core` session ownership means: record the caller that opened or created
the wallet, and refuse wallet-bound methods to every other caller. It closes
E1's direct bypass of signing, key export, save and restore on an open
wallet. Its sufficiency depends on what non-owners keep:

- **If non-owners keep nothing** (owner-only while a wallet is open), it is
  sufficient for E1. Other apps then reach the wallet only through the owning
  wallet's provider API or intents, which is the LP-0021 model.
- **If non-owners keep any read access, ownership alone is not enough.**
  Reads are not harmless:
  - private-account state and balances are the privacy LEZ exists to give;
  - the set of public accounts one person holds links them together;
  - key-management calls (create account, restore, reset, save) change the
    vault itself.
- **Separate capabilities would then be required**, enforced in `lez_core`
  against `currentCaller()`:

  | Capability | Who may hold it |
  |---|---|
  | public read | grantable |
  | private read | owner only |
  | key management | owner only |
  | signing and submission | owner only; others obtain signatures through the owner's approval flow |

- **What ownership does not cover:**
  - **Lifecycle:** what happens when the owner unloads or crashes. The handle
    must be destroyed or locked, never inherited.
  - **Identity strength:** ownership is only as strong as the package name
    (see above).
  - **Same-user file access:** another process can still read the encrypted
    `storage.json`; the password remains the barrier.

Upstream request, in two tiers:
1. Owner-only access to every wallet-bound method while a wallet is open,
   plus a status call that names the owner (this also solves E2).
2. A capability split for read, key management and signing, if Logos wants
   non-wallet apps to read without a wallet's mediation.

## Onboarding architecture

**Option 1 — Field manages its own wallets independently.** This is Field's
model in the standalone app. Inside Basecamp it is not independent: it shares
`lez_core`, its handle and its default directory with every other LEZ app.
Real independence would need Field's own LEZ runtime, either embedding the FFI
or using a privately named core module. That doubles the LEZ instances, makes
two writers on the same files possible (E4), and departs from the module model
LP-0021 asks for.

**Option 2 — Field consumes wallets managed by existing Logos modules.** No
module offers LEZ wallets as a managed service with sessions, ownership or
approval. `lez_core` is a raw handle, and the official app exposes no API or
intent that hands a session to another app. Today this option reduces to
"open the same files", which Field already does.

**Option 3 — Both, with explicit ownership boundaries (recommended).**

- `lez_core` is acknowledged as the single owner of the open wallet for the
  runtime.
- Field is a client with honest boundaries.
- Named wallets under `wallets/` are Field-managed.
- The default wallet is labelled as shared with other LEZ apps.
- Create and Import stay available. They become conditional on `lez_core`
  having no open wallet *from any app*, not only Field's.
- Standalone behaviour is unchanged.

**Create and Import in Basecamp:** keep them, conditional on the global
`lez_core` state, and explain that the wallet is shared with other LEZ apps.
Do not delegate to the official app (it has no API for that), and do not
remove the actions before the design is agreed.

### Implementation requirements (for review, not implemented)

1. Detect a foreign open handle before create, import, open or switch. Today
   only a heuristic exists (the official app's: an `InternalError` from
   `open` plus a non-empty `get_sequencer_addr()`). Upstream should add a
   `lez_core` status that reports whether a handle is open, its paths, and the
   module that opened it.
2. Fail closed. When the state cannot be confirmed, refuse, as
   `confirmNoWalletOpen` does now.
3. Label the default wallet as shared. Confirm natively that Field's sidecars
   are harmless to the official app, or move them out of its folder.
4. Under Basecamp, move display metadata (names, selection) into Field's
   instance persistence directory, so it follows the profile (E5).
5. Document E1 in Field's user and provider documentation, with the
   access-policy mitigation, and file the upstream request for caller
   restrictions on `lez_core`'s key and signing methods.
6. Upstream `close()` (see the deferred closure in
   [BASECAMP_INTEGRATION.md](BASECAMP_INTEGRATION.md)).

### LP-0021 note

LP-0021 at `52552a5` (2026-12-02/03) dropped the faucet mini-app. Funding is
now left to the submission (EmPoWer and bridging, RFP-003 swaps and RFP-022
bridges are named only as examples). Adoption must come from independent
participants. The module-catalog requirement for core and UI packages is
unchanged, so P1.3 remains required. `LP-0021_ALIGNMENT.md` should be
refreshed separately.

## Native interoperability validation (2026-12-05)

The JSON-RPC Bridge has been removed from the validation architecture.
Field uses native Logos SDK communication, following Observer's approach.

### Automated validation

`lez-interop.sh` uses the portable logosctl build at revision
75ecb73, with LEZ Core 0.8.0 verified against its pinned manifest root hash.

| Phase | Validation | Native result |
|---|---|---|
| A | Official-style disposable wallet creation and persistence | PASS |
| A | Existing wallet session detection | PASS |
| A | Second wallet creation refused without writing storage | PASS |
| A | Operator CLI denied protected Field wallet methods | PASS |
| B | Wrong password rejected | PASS |
| B | Restart and exact account identity preservation | PASS |
| C | Authorized native Field to LEZ Core call | PASS |
| D | Explicitly denied native Field to LEZ Core call | PASS |

### Guided Basecamp validation

The canonical runner is `scripts/basecamp/bc5.sh`.

| Check | Native result |
|---|---|
| Official-style LEZ wallet opens in Field without its recovery phrase | PASS |
| Selected account identity preserved | PASS |
| Default wallet creation under enforced policy | PASS |
| Recovery backup confirmation | PASS |
| Unauthorized Field startup blocked | PASS |
| Explicit runtime policy denial recorded | PASS |
| Wallet files unchanged during denied session | PASS |
| Field-created wallet reopened through LEZ Core alone | PASS |
| Exact selected public account ID preserved | PASS |
| Original files unchanged during independent read-back | PASS |

The successful positive control explicitly permits both
field_wallet_ui to field_wallet and field_wallet to lez_core.

The negative control permits the UI to contact Field, but denies
Field access to LEZ Core. Field refuses startup with
dependency_not_ready before an unlock operation can occur.

### Evidence and limitations

Operator-produced native evidence, December 5, 2026:

- Headless regression: lez-interop-20261205-135547.
- Basecamp sandbox: field-wallet-basecamp-p1-20261205-135607.
- Independent read-back: lez-interop-20261205-141406.

The guided checks passed individually after correcting the policies
and adapting the procedure to the first-wallet creation flow. The
consolidated runner then passed end to end at `d92b3ac` (run
20261205-200339; see "B6 consolidated native regression" below).

No transaction submission was tested. Personal wallet files remained
unchanged. Compatibility was tested using an official-style fixture,
not a simultaneous official Wallet UI session.

Native inbound module authorization and cross-module shared-session access
were verified by the B6 run (launch A4, below). Field's caller check was
exercised there under a policy that lets the probe reach Field and LEZ Core, so
the refusal came from Field itself, not from the policy. A session with no
policy file at all was not exercised with a second module caller; operator CLI
rejection does not stand in for it.

### UI defects identified

- First-wallet creation does not offer a custom wallet name.
- Account dropdown contains an unreadable white menu item.
- Dependency denial is presented as a generic startup failure.

## Release blockers (Field) and deferred upstream work

### Release blockers for P1.3 (catalog)

| # | Blocker | Work | Evidence needed |
|---|---|---|---|
| B1 | **E2: wallet opened elsewhere.** *Resolved; verified natively (B6).* At the research date Field reported a wallet another app opened in `lez_core` as openable. Its create, import and open then fail with errors | Field core: before create, restore, open or switch, treat a non-empty `get_sequencer_addr()` (or `open`'s already-open code) when Field holds no wallet as `wallet_open_elsewhere`; `wallet_status` reports it; the UI lock and restart notice cover it. Guards stay unchanged | Unit and QML tests; phase A signal; one regression session |
| B2 | **E3: shared default wallet.** Field's default wallet is the official app's default wallet | Label it as shared with other LEZ apps in the wallet list. Field's `.field-*` markers are ignored by the official app (source: it reads only `config.json` and `storage.json`) | QML test; T1 from bc5 |
| B3 | **E5: display metadata outside the profile.** *Resolved; verified natively (B6).* At the research date wallet and account names keyed by storage path go to per-user preferences in normal use | Keep them in Field's instance persistence folder (which follows the profile, `--user-dir` included); keep `FIELD_WALLET_SETTINGS_FILE` for tests | Backend test; `sandbox.sh` preference check without the override |
| B4 | **E1 disclosure.** Field must not claim to be the only path to an open wallet in default Basecamp | User and provider docs: shared `lez_core` session, the hardened policy (with its trade-off), never expose `field_wallet` or `lez_core` through the bridge | Docs review |
| B5 | **Package authenticity.** Basecamp pins approved installs by signer, or by the catalog's sha256 when unsigned, and warns on a publisher change. Field's packages are unsigned | Sign them. Observer's release workflow already does this (`lgx sign` with a protected release DID, then a check of the signature's DID); reuse it, and publish the DID for pinning | Signed catalog dry run in a disposable profile |
| B6 | **Consolidated native regression** | `bc5.sh` covers B1 (with a test-only caller module), module-caller and operator rejection, B2 and B3 (below). **Passed natively 2026-12-05** | Native regression report |

### B6 consolidated native regression (passed 2026-12-05)

**Result: PASS**, macOS, Basecamp 0.4.0, LEZ Core 0.8.0 (root hash pin
`52c320d772df`), Field at `d92b3ac` from the existing portable packages, the
test-only probe reused unchanged (sources sha256 `3c9d8d37e5d6…`).

- Run: 20261205-200339. Report: `.basecamp-out/bc5.txt`, archived with the
  per-launch reports in `.basecamp-out/bc5-runs/20261205-200339-pass/`.
- Sandboxes: A `~/.field-wallet-basecamp-p1-20261205-200339`, B
  `~/.field-wallet-basecamp-p1-20261205-203105`; disposable copy
  `.basecamp-out/b6-20261205-200339/shared-copy`.
- All seven steps returned 0 (A1–A5, read-back, B); every sandbox checkpoint
  passed, including the shared-preference check in all six launches.
- Earlier attempts are kept in `.basecamp-out/bc5-runs/`
  (20261205-193737-A1-failed, 20261205-194944, 20261205-200002).
- **This evidence predates the probe correction** made after review
  (Daybreak finding 3): the worker now opens the canonical fixture path the
  gate accepted and re-checks it immediately before opening. The passing run
  used the earlier probe build (sources sha256 `3c9d8d37e5d6…`), whose worker
  re-read the fixture path from the environment. Field, the runner's
  assertions and the gate's conditions are unchanged; B6 has not been
  repeated with the corrected probe, which `build-b1-probe.sh` will rebuild
  on the next run because its sources changed.

| Area | Verified natively |
|---|---|
| Operator CLI authorization | Field refused `wallet_status`, `wallet_display_metadata_location` (no path disclosed) and `wallet_create_named` (nothing written) to `logosctl` |
| **Native module-caller authorization** | A second native module in the same Basecamp runtime (`field_b1_probe`) was refused `wallet_display_metadata_location` (no path disclosed), `wallet_create_named` and `wallet_status` with `approval_not_authorized`; Field logged exactly one `create_named` refusal |
| **B1** wallet opened elsewhere | With the probe holding a disposable fixture copy open in the shared LEZ Core (fresh session before), Field reported `status=fail:wallet_open_elsewhere`; no create, open, switch, restore or recovery-backup reached the core; fixture hashes unchanged, no Field markers in it, no wallet created, default wallet unchanged |
| **B2** shared default wallet | The default wallet's row showed "shared with other LEZ apps"; its custom label survived restart; the named wallet `b6-named` was created in a fresh LEZ session and listed without the suffix; the default wallet's files were unchanged |
| **B3** profile-local metadata | Without `FIELD_WALLET_SETTINGS_FILE`, metadata was created only at `profile/module_data/field_wallet/<instance>/display-metadata.ini`; the wallet label and account name persisted through every later launch of profile A, including the denied-startup launch; the account name stored in A for the disposable copy's path was absent in B, which opened the same path; shared Logos preferences unchanged except the allowlisted file-dialog and spell-checker panel keys |
| Compatibility and policy | Official-style copy opened in Field with the same account; Field-only policy allowed creation; the denying policy blocked startup with the explicit denial logged; the default wallet read back through LEZ Core alone |

**Outstanding observation (balance validation, not a B6 assertion).** In launch
A5, after `b6-named` was created, Field logged one `op=get_balance ok=false
code=lez_error`. The other launches that read a balance logged `get_balance
ok=true` (A1, A2, B). The run did not determine the cause and the cause was
not investigated. Plausible explanations include a balance read on a newly
created, unsynchronized wallet, or the sequencer being unreachable; both are
unconfirmed. Carry this into balance validation: reproduce on a fresh named
wallet in a disposable profile and record the LEZ error code before any
balance or transaction work depends on it.

### B6 runner design

`scripts/basecamp/bc5.sh`, from the worktree with Basecamp quit. It reuses the
portable packages in `.basecamp-out/` (Field is not rebuilt), `lez-interop.sh`,
`sandbox.sh` and `checks.py`, builds only the test-only probe (below) when its
sources change, never launches the official Wallet UI and never sets
`FIELD_WALLET_SETTINGS_FILE`.

| Step | What it proves | Evidence (fails closed) |
|---|---|---|
| `lez-interop.sh` | LEZ Core compatibility, policy controls; **operator CLI** refused for `wallet_status`, `wallet_display_metadata_location` (no path disclosed) and `wallet_create_named` (nothing written) | `approval_not_authorized` in each answer |
| A1 (no policy) | Install, including the probe (inert); a disposable copy of an official-style wallet opens in Field and its account is named "B6 Copy Account" (imported folders are not in the saved-wallet picker, so the wallet itself cannot be renamed) | `open=ok`, account ID typed back, exactly one `module_data/field_wallet/*/display-metadata.ini` holding that account name, no probe result |
| A2 (Field-only policy) | Default wallet created in a session that opened nothing; row shows "shared with other LEZ apps"; labelled "B6 Shared Label" | `create=ok`, no `open`/`switch`; label stored; operator confirmation |
| A3 (Field denied) | Unauthorized startup blocked | Policy denial in log; wallet files and display metadata unchanged |
| Read-back | Field wallet through LEZ Core alone | Account ID and hashes |
| A4 (probe policy, probe enabled) | **B1**: another native module holds a disposable fixture copy open in the same LEZ Core; **module-caller rejection** | Probe result: fresh session before, fixture opened, Field refused `wallet_display_metadata_location` (no path), `wallet_create_named` and `wallet_status` with `approval_not_authorized`. Log: `status=fail:wallet_open_elsewhere`, the probe's single `create_named` refusal, no `create`/`open`/`switch`/`restore_named`/`recovery_backup`. Fixture hashes unchanged, no Field markers in it, no new wallet, default wallet unchanged |
| A5 (Field-only policy) | Labels survive restart; named wallet `b6-named` created in a **fresh LEZ session** and listed without the shared suffix | `create_named=ok` (Field's external-wallet check passes only when LEZ Core holds no wallet), no `open`/`switch`, probe result untouched, exactly one new wallet, **default wallet hashes unchanged (fails otherwise)** |
| B1 (new sandbox) | A's disposable copy opened at the same path from profile B does not carry A's account name | A's account name absent for that path in B, all of B's metadata under its own `module_data/field_wallet`, A's metadata, the copy and A's wallet unchanged |
| Every launch | Shared macOS preferences unchanged | `prefs-diff` (allowlisted: the file-dialog key and AppKit's two spell-checker panel frames, `NSWindow Frame NSSpellCheckerSpellingPanel` and `NSWindow Frame NSSpellCheckerSubstitutionsPanel2`) |

**How the isolation check tells profile-local from global storage.** Field keys
account names by sha256 of the wallet's storage path and of the account ID. A
store shared by every profile of the macOS user (the host's per-user
preferences, `co.logos.ui-host`) would therefore show A's name in any profile
that opens the same path. Profile B opens exactly the path whose account A
named: a disposable copy outside both profiles, never A's own wallet files. The
name must be present in A's `module_data/field_wallet/*/display-metadata.ini`,
absent from B's, and the Logos preference domains must be unchanged in every
launch, including the ones that wrote names. Together these rule out the path-keyed global store; a
different path in B would not, because its key would differ either way.

**The test-only probe.** `scripts/basecamp/field_b1_probe/` is a minimal core
module built with the same pinned module builder, SDK and LEZ Core contract as
Field (a copy of Field's `flake.lock`). It reads Field's interface from a copy
of Field's published LIDL contract, so Field is not rebuilt. It does nothing
unless all of these hold (`src/probe_gate.h`, unit-tested): `FIELD_B1_PROBE=1`
(set by `sandbox.sh` only with `SANDBOX_B1_PROBE_FIXTURE`); its own instance
folder is inside a sandbox carrying `sandbox.sh`'s marker; and the fixture is a
plain folder inside that sandbox, outside its profile, holding the
`.field-b1-disposable` marker. The worker uses only the canonical fixture path
the gate accepted and re-checks it immediately before opening. A short race
remains between that re-check and LEZ Core opening the files by path in its
own process; it is limited to processes that can already write inside the
user's mode-700 sandbox (field_b1_probe/README.md). Then it opens the fixture
copy in LEZ Core (never saves), calls Field as a module caller and records outcome codes only
in `b1-probe-result.json` in its instance folder. Its package goes to
`.basecamp-out/test-only/`; `package.sh`, the release workflow and catalogs
never name it, and Field does not depend on it (`tests/test_probe_isolation.py`).

The probe needs its own launch: LEZ Core holds one wallet handle per process
and has no close, so while the probe holds the fixture no other step could open
or create a wallet.

Status (2026-12-05):

- **B1 is implemented** (`22f9a57`) **and verified natively** (B6, launch A4):
  the core refuses externally opened LEZ wallet sessions, and Field reported
  `wallet_open_elsewhere` while another native module held a wallet open in
  the same Basecamp LEZ Core.
- **B2 is implemented, packaged and verified natively** (B6, launches A2 and
  A5).
  - `wallet_list_saved` marks each wallet `kind: shared_default` or `named`
    (`wallet_display.h`). Paths, ids, storage and markers are unchanged.
  - The UI sets `shared` on each wallet, from the marker, or from the
    `default` id with an older core.
  - Each row shows "shared with other LEZ apps" for the shared wallet. A
    user's own label is kept; only the internal `default` label is replaced
    by "LEZ Wallet".
- **B3 is implemented, packaged and verified natively** (B6, launches A1–A5
  and B).
  - **Where it comes from:** the new core entry point
    `wallet_display_metadata_location` returns
    `<instance persistence>/display-metadata.ini`. The runtime derives that
    folder from the active profile. Only `field_wallet_ui` gets it, and only
    while the core holds the profile's instance lock. `ui-host` has no
    profile identity, and neither its Qt `LogosAPI` nor its environment
    offers a profile path, so the location must come from the core.
  - **How the UI uses it:** `FIELD_WALLET_SETTINGS_FILE` still overrides the
    location. With no location, nothing is stored: there is no fallback to
    the host's shared settings and no import of them. Names fall back to
    their defaults, and renames report that they cannot be saved; an
    unwritable file is reported too.
  - **Legacy settings:** earlier names in the host's shared settings are
    left untouched.
- **B4 is written, pending review.**
  [BASECAMP_SECURITY.md](BASECAMP_SECURITY.md) is linked from the README, the
  provider document and the integration document's trust boundaries. It
  covers:
  - the shared LEZ Core session, and the default absence of exclusive access;
  - the direct-call bypass of Field's approvals;
  - B1's limits (detection, not atomic ownership);
  - the hardened policy, with launch steps checked against Basecamp 0.4.0's
    source, and its trade-offs;
  - operator versus module access;
  - signing versus runtime identity;
  - the JSON-RPC Bridge rule and disabled submission;
  - legacy display names that are not migrated.
- **B5: signing infrastructure is prepared; no package is signed.**
  - **What exists:** `.github/workflows/field-release-candidates.yml`,
    `scripts/release/verify-signed-lgx.sh` and
    [RELEASE_SIGNING.md](RELEASE_SIGNING.md). They follow Observer's
    protected-DID approach under Field's own identity ("Field Wallet
    Release"), with pinned actions and a pinned `lgx`, and fail closed on
    missing or mismatched credentials. Catalog hashes come from the signed
    files.
  - **Checked locally** with a throwaway key; see the signing document.
  - **Still needed:** the release key, the `field-release` environment with
    `FIELD_RELEASE_JWK` and `FIELD_RELEASE_DID`, a CI run, and a signed
    package verified and installed in a disposable Basecamp profile.

### Deferred upstream (not Field's to fix; track and disclose)

- **LEZ Core session ownership:** owner-only wallet-bound methods while a
  wallet is open, plus a status call naming the owner. A read, key-management
  and signing capability split if non-owners need reads. A safe `close()` (see
  the integration document).
- **Runtime and Basecamp policy:**
  - per-method restrictions;
  - allowed callers bound to a publisher key or package digest rather than a
    name;
  - a persistent policy setting in Basecamp;
  - catalog signing.
- **JSON-RPC Bridge:** delegated client identity.
- **Official LEZ Wallet:** remembered wallet paths per profile, not per user
  (E11).

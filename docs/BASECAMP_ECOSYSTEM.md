# Field Wallet in the Basecamp wallet ecosystem (P1.1b findings)

Research date 2026-12-04. Research only: nothing here changes Field's code or
guards. It records how Field coexists with the other Logos wallet components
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
| Are storage and config formats compatible? | Same files, same writer (`lez_core`). Account names are not shared (E5) | S; N |
| Can existing users use Field without re-entering a phrase or duplicating storage? | Yes in the same profile, with the wallet password. Standalone Field has its own `lez_core` directory, so the user opens the files by path | S; N |
| What happens when another app already has a wallet open? | `lez_core` refuses `open` (`InternalError`) and `create_new` (empty). Field does not see that handle (E2) | S; N for Field's UX |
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
disposable one) offers the wallet last used in another profile. `sandbox.sh`
parks these keys for each session and restores them afterwards. Same class as
E5.

**E4 — Locking is advisory and Field-only (medium) [S]**

Field's wallet lock and per-profile instance lock bind only Field. Within one
Basecamp runtime, every write goes through the single `lez_core` process, so
two apps cannot write `storage.json` at the same time. [S] Two writers become
possible when different `lez_core` processes point at the same files: standalone
Field together with Basecamp, or two Basecamp instances on one profile. [N]

**E5 — Metadata isolation in normal use (medium) [S]**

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

Recommendation: file the upstream request for `lez_core` session ownership.
Until then, document E1 together with the hardened policy mode, and do not
claim exclusive access in default Basecamp.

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

## Native interoperability test plan

All runs use `scripts/basecamp/sandbox.sh` (fresh `--user-dir`, its own
`HOME` and LEZ home, settings redirected), disposable wallets with throwaway
passwords, no funds, and submission disabled. The official LEZ Wallet and
Accounts are installed into the sandbox profile only, from LGX files fetched
for the purpose; nothing is installed into the real profile. Each run uses
`SANDBOX_STEPS`, `EXPECT_OPS` and `FORBID_OPS`.

Snapshot `defaults export` for `Logos.ExecutionZoneWalletUI` before and after
each run, and add it to the prefs-diff allowlist only where it is expected.

| # | Scenario | Steps | Pass condition |
|---|---|---|---|
| T1 | Official wallet, then Field | Create a wallet in LEZ Wallet, quit, restart, open Field | Field lists the default wallet as configured; unlocking with the same password shows the same public account IDs; no phrase asked |
| T2 | Field wallet, then official app | Create a named wallet in Field, restart, open it in LEZ Wallet through "I already have a wallet" using `wallets/<name>/` | Same account IDs; LEZ Wallet saves without error; Field reopens it afterwards |
| T3 | Wallet already open at Field start | Open a wallet in LEZ Wallet, then open Field | Field does not show the wallet as openable without warning; create, import and open refuse without changing files. Record the exact messages (input for requirement 1) |
| T4 | Both apps running | Field opens wallet A; then open LEZ Wallet | LEZ Wallet reports another wallet open; no storage change; Field remains usable |
| T5 | File compatibility | Byte hash of `storage.json` and `config.json` before and after each app opens and saves; list the sidecars | Only expected changes; LEZ Wallet behaves the same with Field's sidecars present |
| T6 | Unauthorized cross-module use (E1) | Field opens an unfunded disposable wallet; open Accounts and attempt a registry write | Expected today: Accounts reads Field's wallet without approval and stops with "no public account … holds" (no funds, no broadcast). Evidence for E1; the fix is upstream |
| T7 | Storage and session isolation | After T1–T6: real profile, LEZ home and prefs unchanged; Field's metadata only in the sandbox settings file | `sandbox.sh` PASS |
| T8 | Restart behaviour | Restart Basecamp between steps; unload and reload LEZ Wallet only (Field loaded) | No wallet left open after restart; pending recovery and restore markers keep their meaning; unloading LEZ Wallet does not unload `lez_core` |

T6 must not use a funded wallet. If Accounts finds a payer, the run is stopped.

### Guided sessions (`.v04-validation/bc4.sh 1` … `6`)

One disposable sandbox, six short Basecamp sessions. Session 1 creates it;
the others resume it. Field packages are reused from `.basecamp-out` (built at
`46d30b7`), so there is no rebuild. Each session records Field operations,
wallet files and markers (diffed against the previous session), module
versions, preference changes, and counts of refusal lines in the log.

| Session | Covers | Field operations checked |
|---|---|---|
| 1 | Install the official LEZ Wallet, Accounts and Field; LEZ Wallet creates W0; Field only lists | no open, create or restore |
| 2 | T1 (Field unlocks W0, no phrase), T4 (LEZ Wallet while Field holds W0), T6 (Accounts on Field's open, unfunded wallet) | `open=ok` |
| 3 | T3: LEZ Wallet holds W0 first; Field unlock, create and import must all refuse | `open=fail` |
| 4 | T2a: Field creates named wallet W1 | `create_named=ok`, `recovery_backup=ok` |
| 5 | T2b and T5: LEZ Wallet opens W1 by path with Field's markers present; T8: unload LEZ Wallet only | no create or restore |
| 6 | Hardened mode: `lez_core` restricted to `field_wallet`; Field works, LEZ Wallet and Accounts refused | `open=ok` |

T7 (isolation) is checked by `sandbox.sh` in every session.

## Blockers before catalog publication

1. E1 understood by users: documented, the access-policy mitigation verified
   (T6 with the policy), and the upstream request filed.
2. E2: Field detects a foreign open handle and refuses with a clear message
   (requirement 1).
3. E3: shared default wallet labelled; T5 passes.
4. E5: display metadata follows the profile under Basecamp.
5. T1–T8 pass with evidence preserved.
6. Native lifecycle regression (bc3) passes.

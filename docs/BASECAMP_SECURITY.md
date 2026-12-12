# Field Wallet in Basecamp: security boundaries

This page explains what Field Wallet does and does not control when it runs
inside Logos Basecamp, for users and for developers of modules that talk to
Field. It reflects Basecamp 0.4.0 with LEZ Core 0.8.0. The detailed findings
and evidence are in [BASECAMP_ECOSYSTEM.md](BASECAMP_ECOSYSTEM.md).

## The short version

- **The wallet session is shared.** In Basecamp, the wallet you unlock in
  Field is opened inside LEZ Core (`lez_core`), and every app on the same
  Basecamp profile reaches that one open session.
- **Field's approvals cover requests made through Field.** By default,
  Basecamp does not stop another installed module from calling LEZ Core
  directly, and such calls skip Field's approval screens entirely.
- **Hardened mode closes that path, at a cost.** You can start Basecamp with
  a policy that lets only Field call LEZ Core. Other LEZ apps stop working in
  that mode.
- **Submission is off.** Field cannot send transactions in this release.

## The shared LEZ Core session

LEZ Core runs once per Basecamp profile and keeps one open wallet at a time.
Field, the official LEZ Wallet app and any other module that depends on
`lez_core` all use that same process and that same open wallet.

LEZ Core 0.8.0 does not check which module is calling. While a wallet is
open, any module that can reach LEZ Core can:
- list the wallet's accounts and balances;
- read its keys;
- sign and submit transactions from it.

Field's own protections apply only to requests that go through Field:
- provider permissions and approval screens;
- the transaction journal;
- the disabled submission switch.

**Default Basecamp does not enforce exclusive access.** It starts with no
inter-module access policy, so any loaded module may call any other. Even
with enforcement switched on in its general form (`--access-policy enforce`),
any module that lists `lez_core` as a dependency may call it, and any package
can list it.

### What Field adds, and what it cannot add

- **Wallets opened elsewhere are refused.** If another app already opened a
  wallet in LEZ Core, Field detects it before creating, importing, opening or
  switching, and refuses with a message instead of failing part-way.
- **That check is not ownership.** It runs just before each action, so it is
  not atomic: another app could open a wallet in between. LEZ Core's own
  single-wallet rule then refuses Field's action, so Field never writes into
  the other app's open wallet. It cannot guarantee that nothing changed on
  disk, though: Field's preparatory steps may already have run.
  - **A create** has written the new wallet's configuration and recovery
    marker. Field removes them when LEZ Core refuses; if that removal fails,
    they remain in the new wallet's folder.
  - **An import** leaves its folder under `wallets/` marked as an unfinished
    restore. That is by design: Field never deletes restore data, lists the
    folder as unfinished and never opens it.

  The check also does not stop other modules from using a wallet Field
  opened.
- **True ownership needs LEZ Core.** It would mean LEZ Core accepting key,
  signing and session calls only from the app that opened the wallet. That is
  an upstream change, recorded as deferred work.

## Hardened mode: only Field may call LEZ Core

Basecamp can install an access policy for one launch. Field's repository
includes the policy validated in Basecamp:
[`scripts/basecamp/policies/lez-core-field-only.json`](../scripts/basecamp/policies/lez-core-field-only.json).
It lets only `field_wallet` call `lez_core`, and only Field's interface
(`field_wallet_ui`) call `field_wallet`. The second rule is required: without
it, enforce mode does not let Field's interface reach Field's core.

```json
{
  "version": 1,
  "mode": "enforce",
  "restrictions": {
    "lez_core": {
      "allowedCallers": [
        "field_wallet"
      ]
    },
    "field_wallet": {
      "allowedCallers": [
        "field_wallet_ui"
      ]
    }
  }
}
```

### Starting Basecamp with it (macOS)

1. **Quit Basecamp completely** (Basecamp > Quit, or ⌘Q). If Basecamp is
   already running for your profile, a new launch only brings the running
   window forward and the policy is not applied.
2. **Start Basecamp from Terminal with the policy:**

   ```sh
   /Applications/LogosBasecamp.app/Contents/MacOS/LogosBasecamp \
     --access-policy /path/to/field-wallet/scripts/basecamp/policies/lez-core-field-only.json
   ```

   `--access-policy` also accepts the JSON itself, if you do not have the
   file:

   ```sh
   /Applications/LogosBasecamp.app/Contents/MacOS/LogosBasecamp --access-policy \
     '{"version":1,"mode":"enforce","restrictions":{"lez_core":{"allowedCallers":["field_wallet"]},"field_wallet":{"allowedCallers":["field_wallet_ui"]}}}'
   ```

   The environment variable `LOGOS_ACCESS_POLICY` takes the same values when
   no `--access-policy` option is given.
3. **Check that it took effect.** Terminal shows a line starting with
   `Installing inter-module access policy:`. If the file cannot be read or
   is not valid JSON, Basecamp refuses to start rather than starting
   unprotected.

The policy lasts for that launch only. Starting Basecamp normally (Dock,
Finder, Spotlight) starts it without a policy again.

The option, its accepted forms, the refusal on a bad policy and the
single-instance behaviour are taken from Basecamp 0.4.0's source. Field's
sandbox validation launches Basecamp exactly this way.

### What hardened mode costs

- **Other LEZ apps stop working.** The official LEZ Wallet, Accounts, RLN
  membership and anything else that uses LEZ Core are refused it. A refused
  app may show empty results rather than an error.
- **Every other module is held to its declared dependencies.** This is
  `enforce` mode. Basecamp notes that some apps rely on calls they do not
  declare and may stop working too. Basecamp adds its own rules for its
  package manager.
- **It protects the LEZ Core path only.** It does not change what Field
  itself allows, and it is only as strong as package identity (below).

**Provider compatibility:** The strict Field-only policy also restricts `field_wallet` to `field_wallet_ui`. Third-party modules cannot use Field's provider API under this policy.

## Operators and modules are different paths

Module access is one Logos module calling another inside a runtime, with
tokens the runtime issues. Access policies such as the one above govern this
path, by module name.

Operator access is a person or tool driving a runtime from outside, for
example a `logosctl` session with its operator token. Operators are not
modules: they are not listed in `allowedCallers`, and the runtime's own
service path is not restricted by module policies.
- **Field refuses operators.** Its wallet and approval methods accept only its
  own interface module (`field_wallet_ui`).
- **LEZ Core does not.** It checks no caller at all, so anyone holding
  operator access to a runtime can use its open wallet directly. Treat
  operator tokens like passwords.

## Signed packages and runtime identity

When Field's packages are signed, the signature shows who published the file
you install, and Basecamp warns when an update is signed by someone else.

A signature does not decide which module may call which at runtime. The
runtime identifies a module by its installed package name, and access
policies name packages, not publishers. A different package installed under
the name `field_wallet` would receive whatever that name is allowed. Install
Field only from its own catalog or release page, and pay attention to
Basecamp's warning if a replacement is signed by a different publisher.

## Never expose Field or LEZ Core through the JSON-RPC Bridge

The JSON-RPC Bridge forwards HTTP and WebSocket requests to the modules it is
configured to expose, and every request arrives as the bridge itself.
- **Exposing `field_wallet`** turns every local client into one app that
  shares Field's permissions.
- **Exposing `lez_core`** hands every local client the open wallet session
  described above.

Do not add either to the bridge's `expose.modules`. Field does not use the
bridge.

## Experimental public testnet submission

Ordinary packages enable wallet-owned, software-signed public native
transfers on the reviewed LEZ testnet. Normal Basecamp launches require
no activation environment, disposable root or external monitor.

Field retains caller authorization, transaction review, fee limits,
wallet scope, exclusive execution, durable journaling, quarantine and
equivalent-transfer protection. Other execution routes remain disabled.

This is not module-isolated wallet security. Modules with LEZ Core access
and holders of operator capabilities must be trusted. They can access
wallet keys and bypass Field's approvals and execution safeguards.
Use disposable testnet funds only.

The release gate requires the previously verified testnet binding,
matching current wallet configuration and matching loaded sequencer
address. These are consistency checks, not independent live chain
authentication. The pinned LEZ Core does not expose a live zone getter;
a network reset at the same endpoint is not independently detected.

Preview-only builds remain available with
`-DFIELD_WALLET_TESTNET_RELEASE=OFF`.

### Testnet-only activation build

A separate, explicitly enabled build configuration exists for isolated
testnet validation only:
`-DFIELD_WALLET_TESTNET_SUBMISSION=ON` on the `field_wallet` CMake build
(default `OFF`). It opens the master switch, and nothing else. On every
execution, that build still refuses unless all of the following hold
(`modules/field_wallet/src/testnet_activation.h`), and `wallet_status` reports
the first unmet one as the blocker:

| Condition | Refusal |
|---|---|
| `FIELD_WALLET_TESTNET_SUBMISSION_ZONE` is set, for this run, to the reviewed `lez-testnet` zone id (`52a0e23142834d7fd34215a14622015982d3c0b2e5c0252a74addf9bb6671bcb`); any other value, including `1` or a different case, refuses | `testnet_submission_not_requested` |
| `FIELD_WALLET_V04_DISPOSABLE_ROOT` names a valid disposable root with its marker file | `testnet_disposable_root_required` |
| A wallet is open | `testnet_wallet_not_open` |
| Its config and storage both resolve inside that root (symlinks followed) | `testnet_wallet_outside_disposable_root` |
| It is bound to the reviewed `lez-testnet` zone pin | `testnet_zone_unverified` |

The gate only adds conditions: the eligibility policy, the approved fee
policy, the journal and durable barrier, and equivalent-transfer protection
all still apply. `wallet_status` reports `execution.testnetBuild` so an
operator can see which build is loaded.

**Packages.** The core module flake has two explicitly named testnet
outputs, `testnet-submission-lib` and `testnet-submission-lgx-portable`.
These outputs enable isolated activation and explicitly disable ordinary
release mode. Ordinary outputs use the guarded testnet release gate instead.
Never release, sign, catalog or share the isolated activation packages.

`nix build .#unit-tests` exercises three configurations: preview-only,
isolated activation and ordinary testnet release. The isolated build
continues to require its activation environment and live monitor.

**Activation session.** Only through `scripts/basecamp/sandbox.sh` with
`SANDBOX_TESTNET_SUBMISSION=1`, never against the default Basecamp profile.
The script selects an isolated profile (`--user-dir` and `LOGOS_USER_DIR`
inside the sandbox, confirmed from Basecamp's log before anything is
installed), points `HOME` and `LEE_WALLET_HOME_DIR` into the sandbox,
marks LEZ Core's own wallet directory in that profile
(`profile/module_data/lez_core/<instance>/wallet`, where Field creates its
default and named wallets) as the disposable wallet root, and sets
the activation variables for Basecamp only. Activation initializes the
disposable marker and monitor file using confined, owner-only atomic
replacement and refuses preexisting symlinks or hardlinks. Subsequent
monitor-file access verifies the initialized file identity, ownership
and permissions without following links. Authorization issuance and
renewal verify monitor identity immediately before and after writing the
checkpoint. A detected replacement causes immediate revocation rather
than a successful renewal; failed revocation terminates the session.
Final reporting also refuses substituted monitor files.

These checks are not an atomic security boundary against arbitrary
concurrent writers operating with the same user privileges. A checkpoint
may briefly be observable before post-write verification and revocation,
and a replacement after verification may remain undetected until a
subsequent check. Runtime isolation therefore assumes exclusive control
of the disposable sandbox by the intended session.

The script refuses to start unless the access policy is exactly `policies/lez-core-field-only.json` and no operator
client (`logosctl`) is running. In every other sandbox session these
variables, and any `LOGOS_ACCESS_POLICY` from the caller, are removed from
Basecamp's environment.

**Live isolation checkpoint.** Submission stays unavailable until a
checkpoint of the running session passes, and only while it keeps passing
(condition 5 of `testnet_activation.h`, refusal codes below):

- Each launch gets a fresh random session nonce
  (`FIELD_WALLET_TESTNET_SESSION`), and the script deletes any earlier
  authorization before Basecamp starts. A checkpoint written for another
  session is never accepted.
- About every 5 seconds the script checks, on that check's evidence only:
  - the policy installation line is in the log and no access-policy denial
    has been logged;
  - the profile holds only Field and LEZ Core: no other module depends on
    `lez_core` or `field_wallet`, and the JSON-RPC Bridge is absent;
  - every process in Basecamp's tree is visible to `lsof`;
  - no TCP listener exists in that tree, and port 3768 is refused on
    loopback and every interface;
  - no `logosctl` process runs;
  - no process outside Basecamp and the monitor holds files in the profile
    or the disposable root.
  - process, operator, interface and manifest enumeration must complete
    successfully; incomplete enumeration cannot authorize submission;
  - both listener and file-holder inspections must complete without
    diagnostics; inspection errors revoke authorization rather than
    being interpreted as empty results.
- When all pass, it writes the owner-only
  `<disposable>/.field-wallet-testnet-authorization` (state `authorized`,
  the nonce, a heartbeat and its own process id) and renews it every check.
  Before the first pass, only startup visibility and the policy line may
  delay it. Any other failure, and any failure at all after authorization,
  revokes it for the rest of the session. It is also revoked when Basecamp
  ends and when the script exits for any reason.
- Field's core re-reads it at the start of every execution, immediately
  before the durable Executing barrier and immediately before submission
  (after the final dry run, which sent nothing, so a refusal there returns
  the request to Pending). It refuses unless the file is a regular,
  owner-only file naming this session's nonce in state `authorized`, with a
  heartbeat at most 15 seconds old, written by a monitor process that is
  still running.

| Condition | Refusal |
|---|---|
| No valid session nonce in Field's environment | `testnet_session_unbound` |
| No checkpoint yet, an unreadable or malformed one, one that is not owner-only, or another session's | `testnet_isolation_unverified` |
| Revoked | `testnet_isolation_revoked` |
| Heartbeat older than 15 s, or ahead of the clock | `testnet_isolation_stale` |
| Monitor process not running | `testnet_isolation_monitor_lost` |

**Operator access.** Never issue an operator token for the activation
profile, and do not run `logosctl` or any other operator client while the
session runs. The policy does not govern operator access ("Operators and
modules are different paths"). The monitor revokes on a running `logosctl`
and on any outside process holding the profile's files, but it cannot detect
a token that was issued or copied elsewhere.

**Exact steps** (the operator, on macOS; disposable testnet wallets only):

1. Validate the change and build the testnet package:

   ```sh
   cd ~/Developer/field-wallet/modules/field_wallet
   nix build '.#unit-tests' -L --accept-flake-config -o result-tests
   ls result-tests/bin    # field_wallet_tests and field_wallet_testnet_build_tests
   nix build '.#testnet-submission-lgx-portable' -L --accept-flake-config \
     -o ../../.basecamp-out/testnet-only/result-field_wallet
   cd ../field_wallet_ui && bash tests/run-native-tests.sh
   nix build '.#lgx-portable' -L --accept-flake-config \
     -o ../../.basecamp-out/testnet-only/result-field_wallet_ui
   cd ../.. && for t in scripts/basecamp/tests/test_*.py; do python3 "$t" || break; done
   ```

2. **Installation session** (submission disabled). Quit Basecamp and stop
   any `logosctl` session. Install in an ordinary sandbox session, without
   `SANDBOX_TESTNET_SUBMISSION` and without the Field-only policy: under that
   policy Basecamp refuses its own install approval
   (`package_manager_ui_backend` -> `intents_module`), and the activation
   variables are absent, so the testnet build refuses with
   `testnet_submission_not_requested`. Under Settings > Package Repositories,
   select GitHub only as the download source: Basecamp's bundled
   `storage_module` then never starts its Logos Storage node, which otherwise
   listens on all interfaces. Basecamp 0.4.0 saves this choice to
   `<profile>/module_data/package_downloader/<instance>/repositories.json`
   (`"downloadSource": "http"`) only when the selection changes; the default
   is never written, and the activation session refuses to start until the
   file says `http`. Leave the selection alone afterwards: switching it to
   any other source starts the storage node, and its listener at once. To reuse an existing sandbox that has no Field yet, pass
   `--resume <dir>` instead of a new directory.

   ```sh
   cd ~/Developer/field-wallet
   SANDBOX_DISPLAY_SETTINGS=runtime \
   SANDBOX_STEPS="Under Settings > Package Repositories, select GitHub only as the download source.
   Install from local files, core first:
     $(find -L .basecamp-out/testnet-only/result-field_wallet -name '*.lgx' | head -1)
     $(find -L .basecamp-out/testnet-only/result-field_wallet_ui -name '*.lgx' | head -1)
   Open Field Wallet once, then quit Basecamp." \
   bash scripts/basecamp/sandbox.sh "$HOME/.field-wallet-testnet-activation-$(date +%Y%m%d-%H%M%S)"
   ```

3. **Activation session.** Resume the same sandbox with the activation
   variables and the unmodified Field-only policy. The script refuses to
   start unless Field is already installed in the profile and the download
   source is GitHub only; it installs nothing. Create a fresh wallet inside
   the activation profile (Create a separate wallet; Field places it under
   the disposable root on its own), bind it to the `lez-testnet` zone, and confirm in the
   Send dialog that the confirm control is offered (no blocker notice). Fund
   it only with testnet funds you can afford to lose. Do not open Package
   Manager, change the download source or install anything in this session:
   an access-policy denial or the storage node's listener revokes
   authorization.

   ```sh
   SANDBOX_TESTNET_SUBMISSION=1 \
   SANDBOX_ACCESS_POLICY="$PWD/scripts/basecamp/policies/lez-core-field-only.json" \
   SANDBOX_DISPLAY_SETTINGS=runtime \
   SANDBOX_STEPS="Open Field Wallet. Create a separate wallet and bind it to lez-testnet." \
   bash scripts/basecamp/sandbox.sh --resume <dir>
   ```

4. Send only while the Send dialog offers the confirm control: it appears
   after the session's live isolation checkpoint passes (shortly after
   Basecamp starts) and disappears with a `testnet_isolation_*` notice if it
   is revoked. `<dir>/testnet-monitor.txt` records when it was authorized
   and why it was revoked. A revoked session cannot be restored; quit
   Basecamp and start a new session.
5. Every session must end with `SANDBOX CHECKPOINT: PASS`. Read the
   `testnet:` lines in `<dir>/report.txt`: the checkpoint passed, was revoked
   only when the session ended, the policy was installed, and there was no
   denial, competing module, listener or operator client. Any FAIL ends the
   activation; do not send again.
6. Quit Basecamp to end the session; the authorization is revoked with it.
   Starting Basecamp any other way runs without the variables, and the
   testnet build then refuses with `testnet_submission_not_requested`.

### Execution safeguards, and what they cannot cover

For when submission is eventually enabled, Field's execution path already:

- executes only wallet-originated, software-signed public-to-public transfers
  (the execution eligibility policy);
- runs one execution at a time across all requests, including its final fee
  re-check, and never alongside a fee review, a wallet switch, open, create
  or restore, or a zone change; a second attempt is refused at once rather
  than queued;
- records the request durably as executing before the first call that could
  broadcast it, so a crash or an unrecordable result is recovered as
  "outcome unknown" after a restart and is never sent again;
- returns a request to pending only when the final dry run proves nothing was
  sent, and treats every unverified failure as "outcome unknown".
- refuses to prepare, preview or execute a transfer equivalent to one that is
  executing, was submitted, or has an unknown outcome
  (`equivalent_transfer_unresolved`). Equivalent means the same wallet
  (storage path), sender, recipient, asset, route and exact amount, from
  existing journal fields (`transfer_identity.h`); the verified zone is not
  stored per request, but Field binds a wallet to one zone and compares only
  within a wallet, so the check fails closed. The check runs atomically with
  request creation and with the durable Executing step, covers quarantined
  requests and quarantine records missing from the journal, and survives
  restarts because it reads the persisted journal. There is no override: a
  repeat payment is allowed again only when the earlier request is pending,
  rejected or failed before execution, or a status poll has recorded it as
  included. A request with an unknown outcome and no transaction hash cannot
  be polled, so its equivalent transfer stays blocked in that wallet.

These safeguards are local to Field. They serialize Field's own calls in one
Field process; they do not lock LEZ Core. Any other module that the access
policy allows to call `lez_core` can sign and submit from the same open
wallet at the same time, and Field can neither see nor prevent it. Only the
hardened policy above, which lets nothing but Field call LEZ Core, removes
that path.

### Public transfer fees

Field's execution path enforces these fee rules for public transfers
(`modules/field_wallet/src/public_fee_safety.h`):

- the final dry run uses exactly the pinned fee parameters the submission
  uses (gas limit, maximum fee, tip);
- only a public fee with a zero tip is accepted, and its payer must be the
  sender, compared in LEZ Core's canonical Base58 form;
- the review is fresh: its fee-state height may be at most a set number of
  blocks behind the final dry run's height; a missing or invalid height on
  either side refuses;
- the final dry run must declare the reviewed fee unchanged, and the reserve
  it reports must fit under the reviewed maximum, with the fee at head no
  higher than the reserve;
- the sender's public balance must cover the amount plus the maximum fee,
  computed in 128-bit integers with overflow refused;
- the maximum fee must not exceed an absolute ceiling.

#### Approved fee policy

The review age limit and the absolute ceiling are Field policy values, not
upstream protocol limits. The approved values are experimental limits for
testnet use (`productionFeeSafetyPolicy()` in `public_fee_safety.h`):

| Value | Approved | Boundary |
|---|---|---|
| Maximum review age (`max_review_age_blocks`) | 2 blocks | accepted when the review's fee-state height is 0, 1 or 2 blocks behind the final dry run's verified height; 3 or more behind, or a final height below the review's, refuses with `fee_review_stale` |
| Absolute maximum fee (`absolute_max_fee`) | 20000 base units | a reviewed `max_fee` of 20000 is accepted; 20001 or more refuses with `fee_exceeds_ceiling`, checked on the stored review before the final dry run |

Rationale:

- **Two blocks** keeps the fee the user confirmed close to the fee state the
  submission actually meets, while allowing for the blocks that normally
  pass between reviewing a fee and confirming it. An older review must be
  reviewed again; it is never silently refreshed.
- **20000 base units** caps the most any single transfer can be charged in
  fees, whatever a review or the network proposes, so a faulty or
  manipulated fee estimate cannot drain an account. It is a fixed backstop,
  not an estimate of typical fees, and it is applied on top of the
  per-transfer checks above (exact pinned fee, reserve under the reviewed
  maximum, balance covering amount plus maximum fee).

Both values are for experimental testnet use and are expected to be
revisited before any wider release. An unset or malformed value still blocks
execution (`fee_policy_unapproved`). The approved policy does not open
execution on its own: the master submission switch
(`kTransactionSubmissionEnabled`) stays closed, and `wallet_status` reports
it as the remaining blocker (`submission_disabled`).

Upstream contract this relies on, at LEZ Core
`bffb7082b15a942055e7f0e0f4f847baa3d37396` and LEZ
`347821138182b9daf09b5a8472ef003d959f51b2`:

| Property | Source |
|---|---|
| A public `max_fee` includes the tip | LEZ `lez/wallet/src/fees.rs` (`FeeParams::max_fee`; `DryRunReport::Public::fee_at_head` "Includes the tip"); `lez/programs/fee/core/src/assess.rs` `fee_for` (`… + tip`) |
| Admission reserves the fee before the transfer runs | LEZ `lez/sequencer/core/src/fees.rs` (payer balance screened against `fee_reserve`, `PayerCannotFund`); `lez/wallet/src/lib.rs` `send_public` ("Settlement holds the reserve from the `payer` before the action runs") |
| The unspent reserve is refunded to the payer | LEZ `lez/programs/fee/core/src/lib.rs` (`Refund { amount, payer }`: "the unspent part of the reserve … to `payer`"); `lee/state_machine/src/validated_state_diff/mod.rs` (fee-settlement reserve or refund) |
| A dry run returns before broadcasting | LEZ `lez/wallet/src/lib.rs` `send_public`: the dry-run branch returns `ExecutionFailureKind::DryRun` before `sequencer_client.send_transaction` |
| Pinning gas limit and maximum fee skips simulation on submission | LEZ `lez/wallet/src/lib.rs` `send_public` ("pinning both fields skips the simulation and its revert check"); a dry run is always measured |
| The public payer is implicit | LEZ `lez/wallet/src/lib.rs` `send_public` (no payer: `fee_payer_account_id`, the first funded signer, else the first signer, `lez/wallet/src/account_manager.rs`); LEZ Core `src/lez_core_module.cpp` `transfer_public` passes no payer, and Field pins none for public sends |
| Fee JSON: payer as Base58, fee-state height as a decimal string | LEZ Core `src/lez_core_ffi_marshalling.cpp` (`bytes32ToBase58`, `feeStateToJson`) |

For a public transfer the sender is the only signer, so the implicit payer is
the sender; Field still checks the declared payer against it.

**The fee preview.** The first fee review of a public transfer is a dry run
with an explicit zero tip (`{"tip":"0"}`), not the wallet's default fee
settings; gas limit and maximum fee are measured by the dry run and pinned
from the review at execution. Before the dry run the request is journaled as
executing, the same durable barrier the submission uses: if the dry run is
interrupted, returns a transaction hash, fails in a way Field cannot verify
as local, or replies with anything malformed, the request is recorded as
"outcome unknown" with the full reply (including any hash), or quarantined,
and is never executed. Only a verified dry run returns it to pending, and its
review is stored only if it is a public, zero-tip fee paid by the sender with
a valid fee-state height and a consistent reserve. Previews do not depend on
the fee policy values, so they work while submission is still disabled.

**The balance check is sequencer-backed and not atomic.** Field reads the
sender's public balance through LEZ Core's `get_balance`, which calls
`wallet_ffi_get_balance` (LEZ `lez/core_ffi/src/wallet/account.rs`); for a
public account that is `WalletCore::get_account_balance`
(`lez/wallet/src/lib.rs`), which asks the sequencer through its RPC client
(`SequencerClient::get_account_balance` → `RpcClient::get_account_balance`),
with no local cache. The value is current when read, but nothing holds it:
another transaction from the same account, sent by any module or another
wallet, can spend it before the submission is admitted. The check is a
pre-flight refusal, not a reservation. What protects the payer at admission
is the sequencer's own screening of the fee reserve (`PayerCannotFund`,
`lez/sequencer/core/src/fees.rs`).

### Confirming a transfer in Field Wallet

The Send dialog confirms only wallet-owned transfers, through the core's
`wallet_execute_transaction`; it never calls the provider approval endpoint,
and app (provider) requests, Keycard signing and private transfers are never
offered for execution. Before the confirm control can be used it shows the
recipient, the amount, the network (the verified zone the wallet is bound
to), the estimated fee, the maximum fee and the total maximum debit (amount
plus maximum fee), all from the prepared request and its persisted fee
review. The control stays disabled unless `wallet_status` reports both
execution gates open — the submission switch and an approved fee policy —
and it explains which gate is closed. The fee policy is approved (see
"Approved fee policy"), but the submission switch is closed in this build, so
the dialog remains a preview; the core re-checks every gate on execution
regardless of what the UI shows.

Each confirmation carries its own attempt id, and only the outcome for that
attempt is shown. A confirmation is refused while another is in flight, and a
request that reached execution with any result other than a proven
"not sent" refusal is never offered again in that session. A lost or
malformed response is shown as "outcome unknown", never as a refusal.
"Submitted" means the sequencer accepted it, not that it executed; inclusion
is reported as such, not as success. An unknown outcome, from execution or
from a fee preview, offers no retry and no cancellation. A fee preview whose
response is lost, malformed or names another request is treated the same
way: its confirmation state is withdrawn and the request is blocked for
review, confirmation and cancellation while Field reads the core's journal.
Review controls return only if the journal shows the same eligible request
Pending, which the core records only when the dry run provably sent nothing. After a restart,
pending requests are listed for the account and can be resumed: the request
is re-read and verified from the core, and it needs a fresh fee review before
it can be confirmed; requests that were executing are shown in Activity with
an unknown outcome.

## Wallet names from earlier versions

Wallet names, account names and the last selected account are now stored per
Basecamp profile, in Field's data folder for that profile (`module_data`).
Earlier versions kept them in the shared settings of Basecamp's interface
process. Those old entries are neither moved nor deleted: each profile starts
with default names ("LEZ Wallet", "Public account 1" and so on) until you
rename them. Wallets, accounts and keys are not affected.

If you want to remove the old entries, they are under the `walletDisplay` key
of the `co.logos.ui-host` preferences domain. This is optional, and other
apps keep their own settings in the same domain, so remove only that key:

```sh
defaults read co.logos.ui-host walletDisplay     # look first: names only, no keys
defaults delete co.logos.ui-host walletDisplay   # optional
```

### Exception: the `FIELD_WALLET_SETTINGS_FILE` override

The per-profile location above holds unless the environment that starts
Basecamp sets `FIELD_WALLET_SETTINGS_FILE`. When it is set (to any non-empty
value), Field's interface stores wallet names, account names and the selected
account in that file instead (INI format), for every profile started from that
environment. Field does not check where the file is, does not ask the core for
the profile's location, and does not keep profiles apart: two profiles started
with the same value share one file. A relative value is resolved against the
interface process's working directory.

The override exists for tests and the validation sandbox, which point it into
a disposable folder. Leave it unset in normal use. It never reaches wallets,
keys, recovery phrases or LEZ Core, and never changes what Field may do: only
where display names are kept. Anyone who can set Basecamp's environment can
already run code as you, so it is not a privilege boundary, but a stray value
(for example a shell profile export) silently moves names out of the profile
and between profiles. To check, run `launchctl getenv FIELD_WALLET_SETTINGS_FILE`
and look at the environment of the shell that starts Basecamp.

## For developers of modules that use Field

- **Request what you need through Field's provider interface**
  ([PROVIDER.md](PROVIDER.md)), and expect an approval step.
- **Do not call `lez_core` directly for a wallet Field opened.** Nothing in
  default Basecamp stops you, but you would bypass the user's approval, and
  hardened mode refuses you.
- **Do not rely on the JSON-RPC Bridge to reach Field.**

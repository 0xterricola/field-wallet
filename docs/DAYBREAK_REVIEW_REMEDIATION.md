# Daybreak security review: remediation record

Reviewed revision: `922e1e8` (NO-GO for the preview). Final verdict: **GO**
at `ce83c3e7caf66b39a285eab5fc794e2afbd3f73d` (see "Final verdict: GO" at the
end).
Remediation branch: `chore/testnet-v04-migration`. PR #2 stays unmerged
until explicitly authorized.
Transaction submission stays disabled (`kTransactionSubmissionEnabled = false`).
No transaction was broadcast and no real wallet secret was accessed.

Each finding was checked against the implementation before it was fixed.
"Native" evidence means the macOS native suites: core unit tests, the UI
backend tests, QML, `ui-dev`, `.#release` and `.#release-launcher-test`.
Each mixed commit was also checked as its own index snapshot (module
type-check plus core tests) before it was committed.

## Phase A: preview release blockers

### A1. Named-wallet recovery confirmation: confirmed, fixed in `f985e97`

Verified defects:
- `wallet_confirm_recovery_backup()` fell back to the default wallet's
  paths when no wallet was open. After a restart, a named wallet's marker
  could never be cleared, and the cold-start "I already saved it" action
  cleared the default wallet's marker instead.
- `wallet_status` reported pending backup only for the default wallet.
- `wallet_switch` skipped the marker check that `wallet_open` applies.

Remediation:
- `wallet_confirm_recovery_backup(storage_path)` always names its wallet:
  - empty means the live wallet, valid only while it is open;
  - otherwise the path must be exactly one of the managed wallets;
  - it is never redirected to the default wallet.
- Switch refuses `recovery_backup_pending`, as open does.
- `wallet_list_saved` reports `recoveryPending` for every wallet.
- Opening a pending named wallet shows a dialog for that wallet. The dialog
  says the phrase cannot be shown again and not to keep funds there if it
  was not written down. Confirming then unlocks.
- The marker is written and removed with anchored writes (A2). A symlink or
  directory at the marker path counts as pending and is never removed.

Tests:
- core: `recovery_marker_is_scoped_to_its_own_wallet`,
  `recovery_confirmation_after_restart_targets_the_chosen_wallet`,
  `recovery_confirmation_follows_the_live_wallet_after_switching`,
  `recovery_confirmation_refuses_unmanaged_paths_and_odd_markers`;
- backend: `recoveryBackupConfirmationNamesItsWallet`;
- QML: `test_pendingBackupIsConfirmedForThatWalletBeforeUnlock` (in
  `2bfe5bb`).

Limit: after a restart the acknowledgement cannot be verified, because the
phrase is gone. The flow scopes it to the chosen wallet and says what to do
if the phrase was not saved.

### A2. Filesystem confinement: confirmed, fixed in `f985e97`

Verified defects:
- `writeFileDurably` wrote `<target>.tmp` with `O_CREAT|O_TRUNC`, without
  `O_EXCL` or `O_NOFOLLOW`.
- It created and followed parent directories by path. A planted symlink at
  the predictable temporary name, or a directory swapped for a symlink
  after the path check, could redirect writes outside the wallet folder.

Remediation (`durable_file.h`):
- The anchor (a canonical directory) is opened with `O_NOFOLLOW`.
- Every component below the anchor is opened with
  `openat(O_NOFOLLOW|O_DIRECTORY)`, and created with `mkdirat(0700)` where
  allowed.
- The temporary file gets a 128-bit random name and is created with
  `O_CREAT|O_EXCL|O_NOFOLLOW` and mode 0600.
- The file is flushed (`F_FULLFSYNC` or `fsync`), then `renameat` runs
  within the same directory descriptor, then the directory is flushed.
- Removal unlinks only regular files, via `fstatat(AT_SYMLINK_NOFOLLOW)`
  and `unlinkat`.
- Wallet config, recovery marker and zone binding are anchored to the
  testnet data folder, or else the wallet directory. A configured but
  invalid root yields no anchor.
- Module-private files (journal, quarantine, permissions) are anchored to
  their own canonical directory.

Tests:
- `anchored_write_creates_directories_and_leaves_no_temporary`;
- `symlinked_directory_below_anchor_is_never_followed`;
- `symlink_at_target_name_is_replaced_not_followed`;
- `targets_outside_the_anchor_and_symlinked_anchors_are_refused`;
- `anchored_removal_only_removes_regular_files_inside`;
- the old predictable `.tmp` symlink is not followed
  (`durable_write_failure_keeps_previous_contents`).

Each places a sentinel file outside the root and asserts it is untouched.

Limits:
- lez_core opens the wallet's storage itself. A same-user process swapping
  the wallet directory between Field's checks and lez_core's own open is
  outside Field's control, because Field cannot pass lez_core a directory
  descriptor. Field pre-creates the wallet directory without following
  symlinks.
- The anchor's own ancestors are resolved once, by `canonical`.

### A3. Release launcher isolation: confirmed, fixed in `89639fe`

Verified defect: the launcher forwarded every argument and the whole
environment. The standalone app accepts `--user-dir`, `--modules-dir`,
`--plugin`, `--load` and Qt flags such as `-plugin` and `-qmljsdebugger`,
and reads `DEV_QML_PATH` and `LOGOS_USER_DIR`. So arguments or variables
like `DYLD_*`, `QT_PLUGIN_PATH` or QML import paths could redirect data or
load other code.

Remediation:
- The launcher refuses any argument.
- It refuses relative data folders and the standard Logos user directory.
- It starts the app with `env -i` plus an allowlist: locale, display,
  `TMPDIR`, `FIELD_WALLET_DIAGNOSTICS` and `QT_FORCE_STDERR_LOGGING`.
- It forces `HOME`, `LOGOS_USER_DIR`, the disposable root,
  `LEE_WALLET_HOME_DIR` and `LOGOS_QML_HOT_RELOAD=0`.

Tests: `nix build .#release-launcher-test` runs the packaged launcher
against a stub app. It checks that each argument above, a relative folder
and the Logos user directory are refused; that `DYLD_*`, `LD_*`,
`QT_PLUGIN_PATH`, `QML*_IMPORT_PATH`, `DEV_QML_PATH`, `LOGOS_*` and root
overrides never reach the app; and that exactly the expected arguments
arrive. Native: PASS.

Limit: on macOS, `DYLD_INSERT_LIBRARIES` acts on the launcher's own shell
before it can be cleared. Setting it requires already running code as the
user.

### A4. Provider permission persistence: confirmed, fixed in `df83363`

Verified defect: permission saves used a predictable `.tmp` file and never
flushed the file or its directory. A revocation reported as successful
could reappear after a crash, and a failed revocation left the grant
usable.

Remediation:
- Saves use the anchored durable writer, so a successful revocation has
  reached stable storage.
- A revocation that cannot be saved closes the provider state for the rest
  of the process: every provider call reports `provider_not_ready`, and
  `approval_revoke` reports `permission_revocation_not_saved`.

Tests: `provider_revocation_is_durable_across_restart` (crash leftovers
ignored) and `provider_revocation_that_cannot_be_saved_fails_closed`.

Limit: after an unsaved revocation and a restart, the on-disk grant is
active again. The user is told to revoke again. Provider features are not
validated live, and their execution is disabled.

### A5. Cross-process isolation (investigated during Phase A): fixed in `0263e6c`

Finding: two processes sharing a data folder each keep the journal,
quarantine and permissions in memory and save them whole. One can
overwrite the other, losing an Executing record and with it the
duplicate-execution guarantee.

Remediation:
- The module holds an exclusive `flock` on its persistence folder for its
  lifetime. A second instance reports `another_instance_running`.
- Open and switch lock the wallet folder (`wallet_in_use`).
- Lock files are never opened through a symlink. Locks are released if the
  process dies.

Tests: `second_holder_of_a_data_folder_is_refused_until_release`,
`lock_is_released_when_its_holder_goes_away` and
`lock_file_is_never_opened_through_a_symlink`.

Limit: programs that use lez_core directly do not honour these advisory
locks (tracked in Phase C).

## Phase B: preview improvements

| Item | Status | Commit | Evidence |
| --- | --- | --- | --- |
| Clear create-password fields at dispatch | Fixed | `2bfe5bb` | QML `test_createPasswordIsClearedAtDispatch` |
| Account identifiers in Qt settings | Disclosed | docs | Tester guide and release notes say what is stored (display names, last selected account IDs, account type) and how to remove it. No secrets are stored there. |
| Provider approval controls while submission is disabled | Fixed (inert) | `2bfe5bb` | QML `test_approvalExecuteIsInertWhileSubmissionDisabled` |
| Inclusion label | Fixed | `2bfe5bb` | "Reported included by sequencer · outcome not verified"; QML label test |
| Pinned tester instructions | Fixed | docs | The tester guide checks out tag `field-wallet-testnet-preview-2` and verifies the published commit hash |

## Phase C: future submission blockers (tracked, not addressed)

Tracked in `docs/RELEASE_READINESS_V04_SOFTWARE.md` section H and in the
migration record:
- private fee reserve caps enforced upstream;
- explicit authorization of fee-paying accounts;
- remote "Incorrect fee" responses treated as indeterminate (today code 21
  counts as not sent);
- cross-process journal serialization and directory locking beyond
  cooperating Field processes;
- atomic quarantine and execution checks under one lock;
- halting execution while unmatched quarantine records exist;
- inclusion reconciliation, reorganization handling and execution receipts.

None is "fixed" by checks after submission. Submission stays disabled
until they are resolved.

## Validation for re-review

- Native (macOS, the working tree that was then committed): core 232/232,
  UI backend suite, QML 21/21, `ui-dev`, `.#release`,
  `.#release-launcher-test` PASS.
- Index-snapshot checks per commit: core 227 (`f985e97`), 229 (`df83363`)
  and 232 (`0263e6c`), with a clean module type-check each time.
- Release for re-review: tag `field-wallet-testnet-preview-2`, an annotated
  tag object `06664d6` pointing at commit
  `3dc8c8fcbc36c347d8e431fa7a6424b135165d20`.
- Clean-checkout validation of that tag from GitHub
  (`scripts/validate-clean-checkout.sh`, `VALIDATE_TESTS=1`, 2026-12-03T00:36Z):
  release built from scratch, core 232/232, startup passed every check
  (modules loaded, session inside the throwaway folder, no hot-reload,
  lifecycle `disposable_validation` under the launcher, existing Logos data
  untouched). Release store path on Apple Silicon:
  `/nix/store/3cz3i07h880vz44j6ihrab4crglslmbz-field-wallet-testnet`.
- Manual checks of the new flows (pending-backup dialog after a restart,
  second instance refused) follow `docs/history/SECOND_MACHINE_VALIDATION.md`. Their
  results are recorded when reported.

## Re-review of preview-2 (interrupted): preliminary findings

Daybreak's independent re-review of `field-wallet-testnet-preview-2`
(`3dc8c8f`) stopped at its usage limit after reporting three preliminary
findings. Each was reproduced before it was fixed. The review is not
complete: Daybreak still has to finish its assessment. The `preview-2`
tag is kept unchanged as historical evidence.

### R1. Lock enforcement: reproduced, fixed in `198062b`

Reproduced: when the persistence lock failed, `onContextReady` returned
before initializing the transaction and provider states. Provider and
journal entry points failed closed, but 16 wallet entry points never
checked. A second process could still create, restore, open, switch, list,
create accounts, bind zones and poll through lez_core:
`wallet_list_saved`, `wallet_create`, `wallet_create_named`,
`wallet_restore_named`, `wallet_confirm_recovery_backup`, `wallet_open`,
`wallet_switch`, `wallet_list_accounts`, `wallet_get_balance`,
`wallet_create_public_account`, `wallet_create_private_account`,
`wallet_zone_binding_preview`, `wallet_bind_zone`, `wallet_poll_transaction`,
and the execute wrappers before their inner checks.

Remediation: every public `wallet_*`, `provider_*` and `approval_*` entry
point (39) now begins with `refuseIfNotOperational`. It refuses unless the
process holds the persistence lock and completed initialization, returning
`another_instance_running` or `module_not_initialized`. The lock is taken
before any state is initialized.

Tests:
- `every_entry_point_refuses_when_the_process_may_not_operate` scans the
  embedded module source for the guard in every entry point. A mutation
  check (guard removed from `wallet_open`) makes it fail.
- `operational_guard_requires_the_lock_and_completed_initialization`.
- The clean-checkout validator starts a second packaged instance on the
  same data folder and requires `another_instance_running` and no
  successful wallet operation.

Limit: locks remain advisory against programs that use lez_core directly.

### R2. Confinement in failure cleanup: reproduced, fixed in `7ac62d3`

Reproduced:
- Failure cleanup in create, create-named and restore removed config,
  storage, recovery marker and the wallet folder with path-based
  `std::filesystem::remove`. A wallet folder swapped for a symlink would
  make cleanup delete files outside the root.
- `writeWalletConfig` also ran `create_directories` on the config's parent
  by path before the anchored write.

Remediation:
- Cleanup uses `removeWalletFileAnchored` and
  `removeWalletDirectoryAnchored`. The new `removeEmptyDirectoryUnder` uses
  `fstatat(AT_SYMLINK_NOFOLLOW)` and `unlinkat(AT_REMOVEDIR)`.
- The path-based folder creation was removed: the anchored write creates
  missing folders with `mkdirat`.

Tests:
- `anchored_directory_cleanup_never_follows_symlinks`: cleanup through a
  swapped symlinked folder leaves the outside folder and sentinel untouched.
- `module_never_removes_or_creates_wallet_paths_by_name`: the module source
  contains no `std::filesystem::remove`, `remove_all`, `rename` or
  `ofstream`, and only the two `create_directories` calls that create
  anchors (the default wallet base folder and the module's persistence
  folder).

Limit: `writeFileDurably`, used for module-private files (journal,
quarantine, permissions), still creates its own persistence folder by path
before anchoring to it.

### R3. Packaged QML integrity: reproduced, fixed in `5ef8dbc`

Reproduced in the pinned code (`logos-module-builder` `4b79982`,
`mkStandaloneApp`):
- The release executed the `ui-dev` wrapper. Its prelude exports
  `DEV_QML_PATH` when `$PWD/src/qml/FieldWalletView.qml` or
  `$PWD/qml/FieldWalletView.qml` exists, regardless of the caller's
  environment.
- The launcher had changed into the writable testnet data folder.
- The host's `mainwindow.cpp` loads the `DEV_QML_PATH` view whenever it is
  set. `LOGOS_QML_HOT_RELOAD=0` only disables watching.

So a file placed at `<data>/qml/FieldWalletView.qml` replaced the wallet UI.
Packaged-app reproduction: `scripts/validate-clean-checkout.sh` (with the
new decoy checks) against the unchanged `field-wallet-testnet-preview-2`
tag (commit `3dc8c8f`, release
`/nix/store/3cz3i07h880vz44j6ihrab4crglslmbz-field-wallet-testnet`) failed
on 2026-12-03 at 02:40 UTC. The app log shows the wrapper hot-reloading
from `<data>/src/qml`, `DEV_QML_PATH override active:
<data>/src/qml/FieldWalletView.qml`, and the decoy marker
`FIELD-WALLET-DECOY-QML-LOADED`. Because the decoy replaced the wallet view,
`field_wallet` was never called: the status, lifecycle and second-instance
checks also failed, and no `wallet_status` line was logged.

Remediation: the release executes the non-developer launcher (the
`apps.default` program, built without `asPackage`, which has no
`DEV_QML_PATH` detection). It starts it from an empty, read-only store
directory, with `env -i`, so `DEV_QML_PATH` is never set.

Tests:
- `.#release-launcher-test`: the working directory is under `/nix/store`,
  and no `DEV_QML_PATH` reaches the app, even with decoy views planted in
  the data folder.
- Packaged-app integration (`scripts/validate-clean-checkout.sh`): before
  launch, decoy views that log a marker are planted in `<data>/qml`,
  `<data>/src/qml` and `<data>/session/qml`. The marker must never appear,
  there must be no override or hot-reload log line, and the UI plugin must
  load from `/nix/store`.

### Validation of the re-review fixes

Native validation on macOS (aarch64-darwin) of the tree at `5ef8dbc`
(`rerun19`, 2026-12-03):
- Core tests 236/236: four new, two for R1 and two for R2. UI backend and
  QML suites 21/21.
- `ui-dev` build, `.#release` build and `.#release-launcher-test` pass.

Each commit also builds and passes alone: `198062b` 234/234 (the R2 tests
are not present yet), `7ac62d3` 236/236.

Packaged-app reproduction: against preview-2 the clean-checkout validator
fails as recorded in R3. The earlier preview-2 validation above passed
"no hot-reload" only because no QML was present in the data folder, and
that check did not plant any. Clean-checkout validation from GitHub of branch
`chore/testnet-v04-migration` at `b7d873e`
(`scripts/validate-clean-checkout.sh`, `VALIDATE_TESTS=1`,
2026-12-03T02:51Z) passed. The release was built from scratch at
`/nix/store/anf0aj453l10car6dv6a085xmff05j75-field-wallet-testnet` and
core tests passed 236/236, including the four new ones. Every startup check
passed with decoy views planted: status answered, modules loaded, session
inside the throwaway folder, no hot-reload or override, decoy never
loaded, UI plugin from the store, lifecycle `disposable_validation`,
second instance refused with `another_instance_running` and completed no
wallet operation, and existing Logos data untouched.

Status: these fixes address only the preliminary findings. Daybreak's
re-review is not complete. Transaction submission stays disabled
(`kTransactionSubmissionEnabled = false`), PR #2 stays unmerged, and the
`field-wallet-testnet-preview-2` tag is unchanged.

## Runtime validation of 8bd360a and fixes (2026-12-03)

Daybreak's re-review was paused by usage limits, so the outstanding runtime
validation was run against `8bd360a`, the review baseline, using the packaged
release on macOS arm64 (`/nix/store/anf0aj453l10car6dv6a085xmff05j75-field-wallet-testnet`,
the same path as the GitHub clean checkout). Each defect was reported before
anything was changed. The fixes are separate commits on top of `8bd360a`; the
review is still not complete.

### Passed on 8bd360a without changes

- **Recovery confirmation.** Default wallet plus named wallets `alpha` and
  `bravo`, each created and then closed before the phrase was confirmed:
  - each marker sat in its own wallet folder;
  - confirming one wallet (the startup screen for the default wallet, the
    named prompt for `alpha`) removed only that wallet's marker;
  - Cancel made no backup call;
  - wrong passwords were refused (`wallet_open_failed`), correct ones opened;
  - with a wallet open, choosing another showed "Restart Field Wallet, then
    open …" without any module call;
  - `bravo`'s marker survived every operation on the other wallets.
- **Cross-process isolation.** With instance 1 holding a wallet open, a second
  packaged instance on the same data folder made 7 calls
  (`wallet_list_saved`, `wallet_status`, `approval_list_transaction_requests`,
  retries). All were refused with `another_instance_running`; it completed no
  operation. Instance 1's 11 data files were byte-identical (SHA-256) before
  and after, and instance 1 kept working.
  Limit: the second instance's UI stops at "Field could not start", so the
  remaining entry points are covered by the 39-entry-point guard and its
  source test rather than by UI clicks.
- **Packaged release overrides.** Every argument tried was rejected with exit
  64 and no data folder created (`--user-dir`, `--modules-dir`, `--plugin`,
  `-l`, `-qmljsdebugger`, `--title`), as was a relative folder. A real start
  with `DEV_QML_PATH` pointing at a decoy, hot reload on, `LOGOS_USER_DIR`,
  `LEE_WALLET_HOME_DIR`, the disposable root, QML import paths,
  `QT_PLUGIN_PATH` and `DYLD_*` redirected ignored all of them: no override
  or hot-reload line, decoy never loaded, plugin from `/nix/store`, session
  and lifecycle inside the data folder, no redirected folder created.
- **Unfunded send flow.** Fee review returned `fee_review_insufficient_funds`;
  "Submission not enabled" stayed disabled; Activity showed "Prepared · not
  submitted" before and after a restart; no execute call was made.

### F1. Launcher changed a Logos folder before refusing it: fixed in `c8e5194`

Found: with `FIELD_WALLET_TESTNET_HOME` set to a Logos user directory, the
launcher ran `mkdir -p session home lee-home` and `chmod 700` on it before
the check refused it (a symlink resolving there behaved the same).

Remediation: the path is resolved first (`realpath -m`), and before any
`mkdir`, `chmod` or write the launcher refuses: `/`, `$HOME`, Application
Support, the XDG data folder, the Logos user directories and anything below
them (aliases included), a symlinked `session`/`home`/`lee-home` or marker,
a non-directory, an invalid marker, and a populated folder without a marker.
The marker is written with noclobber.

Tests: `.#release-launcher-test` snapshots contents and permissions and
requires every rejected launch to leave them unchanged (Logos folder, symlink
alias, custom XDG folder, symlinked child, symlinked marker, `HOME`,
Application Support, populated unmarked folder, invalid marker).
Real paths on macOS: the actual `~/Library/Application Support/Logos`
(771 entries) was refused in 8 forms, including a symlink alias, an alias
subpath and `…/nonexistent/../Logos`; names, owners, permissions, mtimes and
sizes of it and of Application Support were byte-identical afterwards.

Follow-up `87c3158`: the clean-checkout validator planted its decoy QML in a
fresh folder, which the launcher now correctly refuses; it writes the marker
first, matching the threat (QML dropped into an existing testnet folder).

### F2. New accounts were lost on restart: fixed in `392ac56`

Found: `create_public_account` returned ok and the inventory showed the new
account and its receiving address, but after a restart it was gone:
`wallet_create_public_account` and `wallet_create_private_account` never
called `lez_core.save()`.

Remediation (implemented in an interrupted session, reviewed and validated
here): creation runs create, save and an anchored sync of the storage file
and folder, and returns the ID only after all three succeed. Any failure or
exception latches the process (`account_persistence_unverified`, restart
required) so no inventory or address can be read; concurrent calls get
`account_persistence_busy`. The UI clears its inventory and asks for a
restart.

Native evidence: one public, one private and one more public account created
in sequence; `storage.json` was rewritten 16 ms before the third ID was
returned; after a restart the same 5 IDs, kinds, labels and selection. With
the wallet folder made read-only, creation returned
`account_persistence_unverified` with no ID, every later call was refused,
and after restoring permissions and restarting the inventory was unchanged
(byte-identical `storage.json`, no temporary file left).

### F3. Seed restore could not finish and left an orphaned wallet: fixed in `e11c586`

Found: restoring from a recovery phrase failed on testnet. Upstream
`restore_storage` (`wallet_ffi_restore_data` → `restore_keys`) generates the
key trees, syncs the whole chain from genesis, removes uninitialized
accounts and writes storage in one blocking call; at block 3,695 that took
about three minutes, and Field allowed two. Field reported
`wallet_restore_failed`, but LEZ kept running and wrote `storage.json` after
Field's cleanup, leaving an untracked encrypted wallet. The vault is first
created with `create_new`, whose storage holds a random seed nobody has seen,
so an unfinished restore must never become usable.

Remediation:
- `restore_storage` gets 20 minutes, the post-restore sync 10, the UI call
  40; the overlay says the chain is being scanned.
- While a restore runs, every other entry point returns
  `restore_in_progress`; an unproven outcome latches the process
  (`wallet_restore_unfinished`, restart required).
- A `.field-restore-pending` marker is written before LEZ is called and
  removed only after restore, save and an anchored storage sync. Marked
  wallets are never listed, opened or switched to; nothing is removed while
  LEZ may still write.
- At the first wallet listing, create or restore after a restart, marked
  folders are removed (regular files only, no symlinks, only markers Field
  wrote, the folder once empty).

Tests: 7 new (gate states, marker fail-closed, sweep scope, symlinks and
foreign markers, odd folders left blocked, source ordering of marker → LEZ →
save → unmark and no removal after LEZ). Native: a restore interrupted after
30 s left the marked folder; the next start removed it and left `alpha`,
`bravo` and `bravo`'s backup marker intact. A full restore completed in 75 s
(3,737 blocks) and opened the funded account.

Limits:
- The bounds are Field's; a chain that grows far enough could exceed them
  again. Upstream has no restore progress, start block or cancel
  (`docs/UPSTREAM_REQUESTS.md`).
- A folder left by a pre-`e11c586` failed restore has no marker and is not
  removed automatically (it blocks reuse of that name).

### Seed restore is not an inventory restore

`restore_keys` discovers keys in a bounded tree (`depth` 5) and removes
accounts that are uninitialized on chain, except keys named by a pending
message. A restored wallet therefore holds the discovered, initialized
accounts, not necessarily every account of the original encrypted wallet.
Observed: the funded wallet restored with 2 accounts (public `5c79098f…`,
private `f55e3b7d…`). Accounts created but never used, or beyond the
discovery depth, are not recovered by the phrase alone. Testers are told to
keep the data folder, not just the phrase.

### Funded fee review and dry run (no broadcast)

The testnet deposit to `7DyZ9S6f…` arrived (sequencer `getAccountBalance`:
5,000,000). In the restored wallet, a public transfer of 1,000 from
`5c79098f…` to an own new account was prepared and reviewed:
- maximum fee 8,073; amount plus maximum fee 9,073; fee at current state
  4,968; tip 0;
- paid by the sending account (`7DyZ9S6f…`); "The fee charged cannot exceed
  the maximum";
- `review_transfer ok=true`; "Submission not enabled" disabled; no execute
  or submit call in the log;
- Activity "Prepared · not submitted · fee reviewed", unchanged after a
  restart, with the balance and all 3 accounts.

### Observations (recorded, not changed)

- While the default wallet is backup-pending, its startup screen blocks
  access to other wallets until it is confirmed.
- The default wallet gets no name at creation; named wallets ask first.
  A second public account can receive the same default label.
- A wrong password shows the raw code `wallet_open_failed`.
- LEZ writes `storage.nullifiers` with mode 644 in some cases (inside a 700
  folder).

### Validation at e11c586

- Native regression on macOS arm64 (`rerun21`): core 254/254, UI backend,
  amount and QML (21/21) suites, `ui-dev`, `.#release` and
  `.#release-launcher-test`.
- Each code commit checked: `392ac56` core 247/247 alone; `c8e5194` and
  `87c3158` clean checkouts from GitHub (release
  `/nix/store/zddrvr36vqgja31sqfla82v0ksyblacf-field-wallet-testnet`).
- Clean checkout of `e11c586` from GitHub (`VALIDATE_TESTS=1`,
  2026-12-03T21:33Z): release built from scratch at
  `/nix/store/5a615vafr78y4yjkj9lzqzg96z7k6792-field-wallet-testnet`,
  identical to the local build used for every manual test above; core
  254/254; every startup check passed with decoy QML planted, including the
  second instance being refused and completing no wallet operation.

Status: `8bd360a` remains Daybreak's re-review baseline; `e11c586` adds the
fixes above. Transaction submission stays disabled, PR #2 unmerged, preview
tags unchanged.

## Handoff for independent re-review: `eea9b89` (2026-12-03)

This section supersedes the automatic-cleanup claim in F3 and the status
sentence above. The original finding descriptions below come from the A, R
and F records in this document, and the two findings in Daybreak's review of
`a594b92`. The earlier text remains to preserve the review history.
Statuses describe the implementation at `eea9b891dd03762daacd5b780ac78ebad6555747`;
they are not a new independent release verdict. PR #2 remains unmerged,
submission remains disabled, and the existing preview tags are unchanged.

### Complete finding matrix

| ID | Original reported finding | Status at `eea9b89` | Remediation and evidence to check |
| --- | --- | --- | --- |
| A1 | Named-wallet backup confirmation fell back to the default wallet after restart; status and switch did not consistently enforce the named wallet's pending marker. | Resolved | `f985e97`, `2bfe5bb`; per-wallet marker, list, open and switch checks; manual recovery-confirmation observations recorded above. |
| A2 | Predictable temporary files and path-based parent creation could follow a planted symlink outside the wallet folder. | Resolved within Field's metadata operations | `f985e97`; `durable_file.h` uses descriptor-relative, no-follow traversal, exclusive random temporary files and directory flush. Upstream `lez_core` still opens wallet storage by path. |
| A3 | The release forwarded arguments and environment overrides capable of redirecting data or loading code. | Resolved for the packaged launcher | `89639fe`; `release.nix` rejects arguments and sanitizes the child environment. Pre-launch `DYLD_*` injection into the launcher's own shell remains a documented same-user limit. |
| A4 | Permission revocation could be reported successful without durable storage; a failed save left the grant usable in the process. | Resolved in process; restart limit documented | `df83363`; durable save and provider fail-closed state. A failed, unsaved revocation may reappear after restart; users must retry it. |
| A5 | Two Field processes sharing a data folder could overwrite each other's journal, quarantine and permission records. | Resolved for cooperating Field processes | `0263e6c`; persistence and wallet-folder `flock` locks. Direct `lez_core` users do not honor them. |
| Phase B: password fields | Create-password fields remained populated after dispatch. | Resolved | `2bfe5bb`; QML dispatch clearing test recorded above. |
| Phase B: settings | Qt settings retained account identifiers and display metadata without a disclosure. | Disclosed | Tester guide and release notes list the stored metadata and removal steps. |
| Phase B: provider controls | Provider approval controls appeared actionable while submission was disabled. | Resolved | `2bfe5bb`; approval execution control is inert. |
| Phase B: inclusion label | UI could label sequencer inclusion as transaction success. | Resolved for the preview label | `2bfe5bb`; the label says outcome is unverified. Receipts and reorganization handling remain future submission work. |
| Phase B: tester instructions | Tester installation instructions did not pin the reviewed release. | Resolved for preview-2 instructions | Tester guide pins `field-wallet-testnet-preview-2`; a new candidate must identify its own exact commit. |
| R1 | A process denied the persistence lock could still enter 16 wallet APIs and reach `lez_core`. | Resolved for Field entry points | `198062b`; `refuseIfNotOperational` guards wallet, provider and approval entry points; the packaged second-instance check is repeated in the clean-checkout log below. |
| R2 | Failure cleanup and config-parent creation used path-based filesystem operations that could act through a swapped symlink. | Resolved for the reported escape | `7ac62d3`; anchored removal and directory creation. The separate marker-based *in-folder* data-loss issue is D1 below. |
| R3 | The packaged release used the developer wrapper, allowing writable data-folder QML to replace the wallet UI. | Resolved in the packaged release | `5ef8dbc`; non-developer app launcher and immutable working directory; clean-checkout validator plants decoy QML and rejects an override. |
| F1 | The launcher created children and changed permissions in a Logos directory before refusing it. | Resolved | `c8e5194`; protected destinations and aliases are refused before `mkdir` or `chmod`; launcher tests snapshot rejected folders. |
| F2 | New public/private account IDs were returned before their in-memory LEZ key tree was saved, so accounts disappeared on restart. | Resolved for the reported failure | `392ac56`; create, save and anchored storage/directory sync precede ID exposure; a failed or uncertain save blocks account inventory for the session. |
| F3 | Seed restore timed out while upstream continued writing, leaving an untracked wallet with an unseen random seed. | Resolved in implementation; independent re-review requested | `e11c586` lengthened the restore bound and gated late work. `93a1e48` replaces its destructive restart sweep with preserved quarantine; see below. |
| D1 | A regular restore marker authorized automatic deletion of every regular file in a wallet folder. A crash after save but before unmarking, or a planted marker in a valid wallet, could delete valid storage. | Resolved in implementation; independent re-review requested | `93a1e48`; no automatic deletion. Crash-boundary, planted-marker and symlink tests in `test_restore_guard.cpp`. |
| D2 | A failed post-restore chain sync returned `ok=true`, `syncComplete=false` while the UI opened the wallet and could present stale balances for transaction preparation. | Resolved in implementation; independent re-review requested | `eea9b89`; persistent incomplete-sync marker, positive-tip/read-back proof, preparation and execution guards, UI warning and retry on open/switch. |
| Phase C: private reserve | Private fee reserve caps are not enforced upstream. | Open; future submission blocker | Upstream must enforce the reviewed cap before signing. |
| Phase C: payer | Fee-paying accounts lack explicit user authorization. | Open; future submission blocker | Require the user to confirm the actual payer. |
| Phase C: remote refusal | Remote "Incorrect fee" responses are treated as definitely not sent. | Open; future submission blocker | Treat an unproven refusal as indeterminate. |
| Phase C: other processes | Field's advisory locks do not serialize direct `lez_core` users. | Open; future submission blocker | Establish a shared serialization boundary. |
| Phase C: quarantine race | Quarantine and execution checks do not share one atomic lock. | Open; future submission blocker | Make the check and execution transition atomic. |
| Phase C: unmatched records | Other requests can execute while unmatched quarantine records remain. | Open; future submission blocker | Halt execution until records are reconciled. |
| Phase C: receipts | Inclusion does not establish execution success and reorganizations are not reconciled. | Open; future submission blocker | Verify receipts and reconcile inclusion/reorganizations. |

Phase C remains open for **future transaction submission**: upstream private
reserve enforcement, explicit fee-payer authorization, indeterminate remote
"Incorrect fee" responses, non-Field process serialization, atomic
quarantine/execution checks, halting on unmatched quarantine, and inclusion,
reorganization and execution-receipt reconciliation. See section C above and
`docs/RELEASE_READINESS_V04_SOFTWARE.md` section H. None is counted as a
preview fix while `kTransactionSubmissionEnabled = false`.

### D1: nondestructive interrupted-restore recovery (`93a1e48`)

The prior sweep in `e11c586` classified any regular `.field-restore-pending`
file as an unfinished restore, then deleted regular files in its folder on
the next wallet operation. Daybreak's `a594b92` review identified the crash
window after a valid save and a planted-marker case. In `93a1e48`,
`field_wallet_module.cpp` no longer calls a sweep. `restore_guard.h`
(`runRestoreProcedure`, `inspectRestore`, `finishCompletedRestore`,
`discardInterruptedRestore`) records `prepared`, `lez`, `persisted` and
`synced` phases with durable marker replacements. A marked folder is listed
as quarantined and is never silently opened or reused. For a quarantined
restore, only an explicit `finish` of a proven saved restore clears its
marker. Explicit `discard`
is limited to a pre-LEZ `prepared` folder containing no storage and only
Field's config and marker. Uncertain, malformed or symlinked cases remain
preserved for manual recovery. The new tests interrupt each restore boundary
and check that encrypted storage remains byte-identical after restart.

The phrase-only recovery limit remains: LEZ discovers initialized accounts
within a bounded tree; it does not promise the full encrypted inventory.
Preserving uncertain storage is therefore necessary even for testnet wallets.

### D2: incomplete chain sync (`eea9b89`)

The `a594b92` review observed that a failed post-restore sync could return
`ok=true` and leave the UI open with balances whose freshness was unknown.
`syncWalletToChainTip` now requires a positive current height, a successful
`sync_to_block`, and `get_last_synced_block` at or beyond that height;
upstream's height zero and successful `sync_to_block(0)` no-op cannot prove
sync. A saved restore with an unproven sync keeps `.field-sync-incomplete`.
`sync_incomplete_` blocks wallet preparation/review, all provider proposal
routes, and wallet/approval execution. Status, account and balance results
carry `syncComplete`. Open/switch retry sync and clear the marker only after
a proven sync, save and anchored storage sync. The UI shows an incomplete
sync warning and disables Send. Core tests cover the zero-height case and
the guarded entry points; backend and QML tests cover the warning.

### Evidence provenance and validation

- **Claude-reported runtime observations, not independently reproduced by
  this documentation update:** the manual backup-recovery and cross-process
  checks, F1 launcher reproduction, F2 account restart/save-failure checks,
  F3 interrupted and completed restores, and funded/unfunded fee review
  above. `eea9b89`'s commit message also reports an offline/online retry
  test. These reports are useful leads for Daybreak, not substitutes for
  its own runtime checks.
- **Independent operator validation reported for the standalone `93a1e48`
  commit:** native core 260/260, QML 22/22, release build PASS. This result
  was supplied separately from the Claude runtime reports; no standalone
  log was supplied with this documentation task.
- **Independent operator clean-checkout validation of exact `eea9b89`:**
  `/tmp/field-wallet-clean-eea9b89.log` records commit
  `eea9b891dd03762daacd5b780ac78ebad6555747`, a clean GitHub checkout,
  release build at
  `/nix/store/0kx9i60dm8xijywanwljjx9s65v74lvq-field-wallet-testnet`,
  core-test PASS, and every startup isolation check PASS: modules loaded,
  decoy QML not loaded, plugin from the immutable store, disposable session,
  second instance refused without a successful wallet operation, and
  existing Logos data untouched. The log ends `RESULT: PASS` and
  `VALIDATION_EXIT=0`. It does not provide a core test count or validate
  funded fee behavior or the restore-recovery UI at runtime.
- **Source checked for this handoff:** clean `eea9b89` worktree, both
  remediation commits, `restore_guard.h`, module/backend/UI call sites,
  `submission_gate.h`, and the clean-checkout log summary. No wallet-secret
  contents or `.v04-validation/` evidence were opened.

Daybreak should review the exact documentation commit that follows this
record, using `eea9b89` as the fixed implementation revision and `a594b92`
as the previous review baseline. Focus on marker transitions and explicit
recovery permissions, save/sync crash windows, unproven-sync transaction
guards, all earlier A/R/F findings, and continued submission disablement.

## Limited re-review of eea9b89: D3 and D4 (2026-12-03)

The limited independent review found the automatic wallet-deletion defect
resolved and incomplete-sync protection substantially implemented, and raised
two medium findings. Both were reproduced or traced in source before changes.

| Finding | Status | Commit |
|---|---|---|
| D3 Restore marker provenance | Confirmed, fixed | `3aa5e32` |
| D4 Sync state publication ordering | Reachable, fixed | `288076d` |

### D3. Restore marker provenance: confirmed, fixed in `3aa5e32`

Reproduced: `finishCompletedRestore` accepted a marker claiming phase
`persisted` or `synced`, beside any nonempty regular `storage.json`, as proof of
completion. The existing planted-marker test showed finish succeeding on a
planted `persisted` marker; on an incomplete vault (create_new's random,
unseen seed) the same path would make that vault usable.

Threat model: the marker is an unauthenticated file in the data folder. A
stale, copied or forged marker cannot prove that the storage beside it is the
intended recovery. Binding a hash or attempt id to it would not help against
anyone who can write the folder, since they can write both (or plant an
ordinary wallet outright). Completion therefore cannot be established safely
from on-disk evidence.

Remediation: the finish action is removed. A restore that saved but was not
confirmed stays quarantined and preserved like any unproven restore; the dialog
says its marker cannot prove the vault holds the recovery phrase's keys and
asks the user to restore again under a new name, showing the folder for manual
handling. `wallet_resolve_restore` accepts only `discard`, which never touches
encrypted storage. No automatic cleanup was introduced.

Tests: forged `persisted` and `synced` markers on an incomplete vault; a
completed restore's marker copied onto it; storage replaced after the marker;
legitimately completed restores interrupted at save, persisted, chain sync and
before unmark, with repeated recovery attempts; unrelated wallets preserved;
source checks that no finish path remains.

Limitation: a restore that completed but crashed before its marker was removed
must be restored again (about 75 s at block ~3,700); its files stay preserved.

### D4. Sync state publication ordering: reachable, fixed in `288076d`

Traced: Logos dispatches inbound calls in a nested event loop while an outbound
call waits (`account_persistence.h`, observed in the account-persistence work).
`wallet_open` and `wallet_switch` set `wallet_open_` and then ran the chain sync
retry, which waits on LEZ for up to minutes, assigning `sync_incomplete_` only
afterwards; a nested preparation call in that window saw an open wallet with
`sync_incomplete_` still false. The restore released its gate before assigning
the sync state (no outbound call in between, so not reachable there, fixed for
ordering).

Remediation: open and switch set `sync_incomplete_` from the marker before
publishing `wallet_open_` and clear it only after a proven retry; the restore
marks the session incomplete when it takes its gate and publishes the final
state before releasing it. The ten preparation and execution guards and the
proven-sync rule (positive tip, last synced block reached) are unchanged. No
new locks: plain assignments on the module thread.

Tests: source-order checks (state before `wallet_open_`, before the retry,
cleared only by a proven retry; restore marks before the procedure and
publishes before release), plus the existing offline, zero-height and
ten-guard tests. Limitation: the interleaving itself is not driven in a test
harness; the module cannot be instantiated without the Logos runtime.

### Validation

- Core suite: `3aa5e32` 262/262, `288076d` 263/263 (workspace builds).
- Clean checkout of `288076d` from GitHub (`VALIDATE_TESTS=1`,
  2026-12-04T01:23Z): release
  `/nix/store/61imffhvn9zry9gcrsw71pk7r817frz9-field-wallet-testnet`, core
  263/263, every startup check passed.
- Native rerun of every suite and build on `288076d` (rerun22): core 263/263,
  backend and amount suites, QML 23/23, standalone ui-dev build, release build
  and launcher isolation test all passed.
- Standalone check of `3aa5e32` (`.v04-validation/check-commit.sh`): core
  262/262, UI suites (QML 23/23), release
  `/nix/store/hkf40ydzj46zbmcm1z5ah2lqz29xss27-field-wallet-testnet`.

Transaction submission stays disabled, PR #2 unmerged, preview tags unchanged.

## Daybreak CONDITIONAL GO on f1d1aaf: final findings (2026-12-03)

Daybreak reviewed `f1d1aaf` (code `288076d`) and issued a CONDITIONAL GO.
D3 is resolved for encrypted wallet safety, and D4's core synchronization
guards are effective. Two findings remained; both are addressed and nothing
else was changed.

| Finding | Status | Commit |
|---|---|---|
| Destructive restore recovery (Discard) | Confirmed, action removed | `80e4c40` |
| Same-wallet sync responses omit `syncComplete` | Confirmed, fixed | `04b64b2` |

### Discard could not establish provenance: removed in `80e4c40`

Confirmed: Discard removed `config.json`, the marker and the folder whenever
the folder held only those two regular files and the marker read `prepared`.
A `prepared` marker copied into an unrelated config-only folder makes it
indistinguishable from Field's own interrupted restore, so Discard could
delete a config Field never wrote. The marker cannot prove provenance, for
the same reason it cannot prove completion (D3).

Remediation: `wallet_resolve_restore`, `discardInterruptedRestore`, the
backend `resolveRestore` slot and the dialog's Discard button are removed.
Nothing replaces them. Every quarantined restore folder, whatever its state,
is preserved without modification. The dialog explains the state, says the
marker cannot prove where the files came from, names the folder for manual
handling and asks the user to restore again under a new name. Quarantined
names stay refused for create, restore, open and switch.

Tests: Field's own interrupted restore, an unrelated config-only folder with
the `prepared` marker copied in (classified identically), the same marker
beside encrypted storage, and an unmarked config-only folder; a snapshot of
the whole sandbox is unchanged across repeated recovery attempts. Crash,
forged-marker, malformed-marker and symlink tests now assert preservation
instead of a refused discard. Source checks: no recovery action exists in the
module, and the list, restore, open, switch and create paths contain no
removal. QML: no Discard or Finish button in any state, every state names the
folder, and nothing opens.

Limitation: a restore interrupted before LEZ was called leaves a config-only
folder that the user removes by hand if they want the name back; Field never
removes it.

### Same-wallet sync responses: fixed in `04b64b2`

Confirmed: the early same-wallet success responses of `wallet_open` and
`wallet_switch` omitted `syncComplete`, and `applySyncState` read an absent
field as complete. A repeated open or same-wallet switch of an incomplete-sync
wallet, including a nested call arriving during the first open's sync retry,
would clear the banner and make Send look enabled. The core guards still
refused preparation. Reviewing the other lifecycle responses found the same
omission in the success responses of `wallet_create` and
`wallet_create_named`.

Remediation: all eight successful responses that report an open wallet
(status, create, create_named, restore_named, and the early and main paths of
open and switch) carry `syncComplete` from `sync_incomplete_`, which open and
switch publish before the wallet becomes visible (D4). The backend counts only
an explicit boolean `true` as complete; an absent, null, string, numeric,
array or object value is unverified. The ten core preparation and execution
guards and the submission master switch are unchanged.

Tests: a source check that every open-wallet response carries the field and
that the early answers read the flag published before `wallet_open_`; it
fails on the previous revision on exactly the four omissions. Backend: three
repeated opens and a same-wallet switch of an incomplete-sync wallet stay
incomplete; missing and malformed fields through open, switch and status are
unverified; a failed sync keeps the warning and the preparation refusal; a
successful sync clears it.

Limitation: as for D4, the nested interleaving is covered by source-order
checks, not driven live; the module cannot run outside the Logos runtime. A
missing field now shows the warning, so a future omission would produce a
false warning rather than hide a real one.

### Validation

- Native rerun of every suite and build on `04b64b2` (rerun23): core 264/264,
  backend and amount suites, QML 23/23, standalone ui-dev build, release build
  and launcher isolation test all passed.
- Standalone check of `80e4c40`: core 263/263, UI suites (QML 23/23), release
  `/nix/store/jnskjibc4zgdbc69dvrvwbrnrzdx2l2c-field-wallet-testnet`.
- Clean checkout of `04b64b2` from GitHub (`VALIDATE_TESTS=1`,
  2026-12-04T02:00Z): release
  `/nix/store/sx2k0f1mdsncgxpr6f2ipd24297qgrv1-field-wallet-testnet`, core
  264/264, every startup check passed (decoy QML never loaded, second instance
  refused, existing Logos data untouched).
- A first native run found a stale QML test reset of the removed
  `resolvedRestore` property; it was folded into the unpushed first commit
  before the runs above.

No destructive recovery action remains. No real wallet secrets, funded wallet
mutations or broadcasts were involved. Transaction submission stays disabled,
PR #2 unmerged, preview tags unchanged.

## Final verification of 108bb7a: stale sync state (2026-12-03)

Daybreak confirmed that all destructive recovery actions are removed and the
same-wallet sync response defect is resolved, and raised one low-severity
correctness finding.

| Finding | Status | Commit |
|---|---|---|
| Stale sync state after a pre-LEZ restore failure | Confirmed, fixed | `3b678c3` |

### Stale sync state after a pre-LEZ restore failure: fixed in `3b678c3`

Confirmed: `wallet_restore_named` sets `sync_incomplete_` when it takes the
restore gate. If writing the prepared marker, the config or the `lez` marker
failed (`RestoreOutcome::NotStarted` or `Interrupted`, LEZ never called), the
gate returned to idle with the flag still set. A restore cannot start while a
wallet is open, so a fresh wallet created next in the same process reported
`syncComplete: false` and was refused fee review and every preparation path
until restart.

Remediation: `settleRestore` (`restore_guard.h`) settles the gate and the flag
in one place. Where LEZ demonstrably never ran, it puts back the value the
flag had before the restore took the gate, then reopens the gate. An
unfinished outcome after LEZ was called, including an exception, keeps the
flag set and latches the gate until restart. A completed restore publishes its
proven or unproven sync as before. Quarantine and restart requirements are
unchanged; the module calls `settleRestore` instead of settling the gate on
each branch.

Tests (real procedure on real files, through a stand-in for the module's
restore sequence that a source check ties to `wallet_restore_named`):
prepared-marker, config and `lez`-marker write failures make no LEZ call,
leave the flag clear, allow a fresh create that reports a complete sync and is
eligible for fee review, and allow a later restore. Failures in `create_new`,
`restore_storage` and save, and an exception inside LEZ, keep the flag set,
refuse fee review, block create and a further restore, and keep the folder
quarantined. Completed restores report an unproven or proven sync as before.
Removing the reset fails all three pre-LEZ cases; the previous module source
fails the source checks.

Limitation: the module cannot run outside the Logos runtime, so the sequence
is exercised through the stand-in rather than the module object.

### Validation

- Native rerun of every suite and build on `3b678c3` (rerun24): core 266/266,
  backend and amount suites, QML 23/23, standalone ui-dev build, release build
  and launcher isolation test all passed.
- Clean checkout of `3b678c3` from GitHub (`VALIDATE_TESTS=1`,
  2026-12-04T05:43Z): release
  `/nix/store/ndwqrr5daazrlrmik64a3pfcp2258ch5-field-wallet-testnet`, core
  266/266, every startup check passed.

Transaction submission stays disabled, PR #2 unmerged, preview tags unchanged.

## Final verdict: GO (2026-12-03)

Daybreak issued an independent **GO** for the experimental LEZ testnet v0.4
software-wallet preview at revision
`ce83c3e7caf66b39a285eab5fc794e2afbd3f73d` (code
`3b678c38f08eeeaa31833287354c2154e21ce7b3`).

Review history, all on `chore/testnet-v04-migration`:

| Round | Revision reviewed | Verdict | Remediation |
|---|---|---|---|
| Initial review | `922e1e8` | NO-GO (Phase A/B findings) | `field-wallet-testnet-preview-2` (`3dc8c8f`) |
| Re-review of preview 2 (interrupted) | `3dc8c8f` | R1 to R3 | `198062b`, `7ac62d3`, `5ef8dbc` |
| Runtime validation (paused review) | `8bd360a` | F1 to F3 | `c8e5194`, `392ac56`, `e11c586` |
| Review of `e11c586` | `a594b92` | NO-GO (D1, D2) | `93a1e48`, `eea9b89` |
| Limited re-review | `12795af` | D3, D4 | `3aa5e32`, `288076d` |
| Re-review | `f1d1aaf` | CONDITIONAL GO | `80e4c40`, `04b64b2` |
| Final verification | `108bb7a` | One low finding | `3b678c3` |
| Final verdict | `ce83c3e` | **GO** | none |

Development is frozen for this preview: no functional changes after
`ce83c3e`. Release steps (zone-pin recheck, second-machine validation, PR #2
merge and the proposed tag `field-wallet-testnet-preview-3`, each only when
explicitly authorized) are in `docs/history/RELEASE_CHECKLIST_PREVIEW_3.md`.

The GO covers the software-wallet preview with transaction submission
disabled. It does not cover enabling submission: the Phase C blockers
(`docs/RELEASE_READINESS_V04_SOFTWARE.md`, section H) and Keycard
integration remain separate development milestones, each requiring its own
review.

Limitations carried into the release: the module's nested-call and restore
sequencing is verified by source-order checks and a stand-in rather than in
the Logos runtime; a restore interrupted after it completed, or before LEZ
was called, must be repeated under a new name, and its folder is removed only
by hand; validation so far is on macOS Apple Silicon only.

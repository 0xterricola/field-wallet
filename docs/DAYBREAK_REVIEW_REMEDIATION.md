# Daybreak security review: remediation record

Reviewed revision: `922e1e8` (NO-GO for the preview).
Remediation branch: `chore/testnet-v04-migration`. PR #2 stays unmerged.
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
  second instance refused) follow `docs/SECOND_MACHINE_VALIDATION.md`. Their
  results are recorded when reported.

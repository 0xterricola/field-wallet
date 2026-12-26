#!/usr/bin/env bash
# Launch Logos Basecamp against a fresh, disposable profile for Field Wallet.
#
#   scripts/basecamp/sandbox.sh [SANDBOX_DIR]
#   scripts/basecamp/sandbox.sh --resume SANDBOX_DIR
#
# --resume reopens a sandbox this script created (for restart and restore
# tests); all checks run again for the new session.
#
# Session definition (environment):
#   SANDBOX_STEPS  instructions printed once the sandbox profile is confirmed
#                  (default: install the packages, or open Field on --resume)
#   EXPECT_OPS     space-separated wallet operations this session must
#                  perform, as op=ok or op=fail[:code] (for example
#                  "create_named=ok open=fail:wallet_open_failed open=ok");
#                  checked against Field's diagnostic outcomes
#   FORBID_OPS     operations that must not reach the core at all
#   SANDBOX_ACCESS_POLICY  optional JSON file passed to Basecamp as
#                  --access-policy (copied into the sandbox as evidence)
#   REPORT_LOG     newline-separated regexes counted in the session log and
#                  reported, never failed (evidence for other modules)
#   SANDBOX_LEZ_CORE_LGX   do not stage LEZ Core; the session installs this
#                  package with Package Manager (a profile without LEZ Core)
#   SANDBOX_LEZ_CORE_DIR   stage LEZ Core from this module folder instead of
#                  the installed one (needed in an account with no Basecamp data)
#   SANDBOX_CLEAN_ACCOUNT=1 with SANDBOX_PRIMARY_USER=<name>: run only in a
#                  separate macOS account that holds no wallet, no saved
#                  official-wallet paths outside the sandbox, and cannot read
#                  the primary user's Library. Preferences written here belong
#                  to that account; nothing is written to the primary user's.
#   SANDBOX_STATUS_CHECK=report  report, not fail, the Field status check
#                  (for a session whose policy denies Field its LEZ Core)
#   SANDBOX_DISPLAY_SETTINGS=runtime  do not set FIELD_WALLET_SETTINGS_FILE:
#                  Field's display metadata goes where the runtime puts it
#                  (the field_wallet instance persistence directory reported
#                  by wallet_display_metadata_location). Default: override,
#                  redirected to <profile>/field_wallet_ui-display.ini.
#   EXPECT_DISPLAY_METADATA=1  require exactly one display-metadata.ini, under
#                  <profile>/module_data/field_wallet/, no copy elsewhere in
#                  the sandbox and no override file (runtime mode only)
#   EXPECT_DISPLAY_LABEL / FORBID_DISPLAY_LABEL  newline-separated
#                  STORAGE_PATH|LABEL entries: the display name stored for
#                  that wallet must (must not) be LABEL. The storage path is
#                  tried as given and resolved.
#   EXPECT_WALLET_FILES_UNCHANGED=1  fail if wallet files or Field markers
#                  differ from the previous session of this sandbox
#   FORBID_SUCCESS_OPS  operations that may be refused but must never succeed
#   SANDBOX_B1_PROBE_FIXTURE=DIR (with SANDBOX_B1_PROBE_PASSWORD)  TEST ONLY:
#                  enable the field_b1_probe module for this session
#                  (FIELD_B1_PROBE=1); DIR must be a disposable wallet copy
#                  inside this sandbox. Otherwise the FIELD_B1_PROBE* variables
#                  are always removed and the probe, if installed, stays inert.
#   SANDBOX_TESTNET_SUBMISSION=1  TESTNET ONLY: an activation session for the
#                  testnet-only submission build (testnet-submission-lgx-portable).
#                  Only with --resume of a sandbox where Field was installed in an
#                  earlier ordinary session (no activation variables, no Field-only
#                  policy) and the Package Manager download source is GitHub only,
#                  so storage_module's network node never starts.
#                  Requires SANDBOX_ACCESS_POLICY to be exactly
#                  policies/lez-core-field-only.json and no operator client
#                  (logosctl) running. Marks LEZ Core's own wallet directory in
#                  the profile (profile/module_data/lez_core/<instance>/wallet,
#                  where Field creates its default and named wallets) as the
#                  disposable wallet root and sets, for Basecamp only,
#                  FIELD_WALLET_V04_DISPOSABLE_ROOT to it and
#                  FIELD_WALLET_TESTNET_SUBMISSION_ZONE to the reviewed lez-testnet
#                  zone. Fails the session on: a missing policy installation line,
#                  any access-policy denial, any installed module other than Field
#                  that depends on lez_core or field_wallet, the JSON-RPC Bridge,
#                  any TCP listener in Basecamp's process tree, or an operator
#                  client seen while Basecamp runs. In every other session both
#                  variables are removed from Basecamp's environment.
#                  Live isolation checkpoint: each launch gets a fresh session
#                  nonce (FIELD_WALLET_TESTNET_SESSION) and any earlier
#                  authorization is deleted. Field's core refuses submission
#                  until this script, while Basecamp runs, writes an owner-only
#                  <disposable>/.field-wallet-testnet-authorization for that
#                  nonce after a check in which the policy is installed, no
#                  denial is logged, the profile holds only Field and LEZ Core,
#                  Basecamp is fully visible to lsof, no TCP listener or
#                  inspector port exists, no logosctl runs and no process
#                  outside Basecamp holds profile or wallet files. It renews it
#                  every check (about 5 s; the core treats it as stale after
#                  15 s) and revokes it for the rest of the session on any
#                  violation, when Basecamp ends and when this script exits.
# Without EXPECT_OPS the session is reported as runtime-only: it proves that
# Field loads and answers, not that any wallet operation ran.
#
# Isolation:
#   - Basecamp's profile is selected explicitly with --user-dir and
#     LOGOS_USER_DIR (Basecamp 0.4.0, app/main.cpp: the path is used as-is
#     for plugins/, modules/, module_data/, logs and the single-instance
#     socket). Support is confirmed from the installed binary's --help, and
#     the effective "Base data directory" is confirmed from its log before
#     anything is installed; on a mismatch Basecamp is stopped.
#   - HOME and LEE_WALLET_HOME_DIR also point into the sandbox, so LEZ wallet
#     files and anything else resolved from HOME stay out of the real home.
#   - Qt preferences on macOS are per user and keyed by the application
#     identity, not the data directory, so they are shared with the real
#     profile. Field's display metadata is redirected into the sandbox with
#     FIELD_WALLET_SETTINGS_FILE, or (SANDBOX_DISPLAY_SETTINGS=runtime) left to
#     the runtime, which places it in the profile's module_data; FIELD_WALLET_
#     SETTINGS_FILE from the caller is never inherited. Logos preference domains are snapshotted and
#     any change other than the allowlisted AppKit file-dialog key
#     co.logos.LogosBasecamp:NSOSPLastRootDirectory and AppKit's spell-checker
#     panel and Go To Folder geometry keys (NSWindow Frame GoToSheet,
#     NSWindow Frame NSSpellCheckerSpellingPanel,
#     NSWindow Frame NSSpellCheckerSubstitutionsPanel2) fails.
#   - SANDBOX_DIR must not exist, must not be or contain a symlink, and must
#     not overlap the real Logos data or HOME.
#   - Only the installed LEZ Core module is copied in (to <profile>/modules);
#     no module_data, wallets or keys.
#
# Debugging checks (fail closed):
#   - static: no logos-qt-mcp inspector markers in the executable or any
#     bundled or staged module, and no QQmlDebuggingEnabler symbol (Qt's
#     standard qmltooling plugins are inert without it and only reported);
#   - runtime, over Basecamp and all child processes: no Qt QML debug plugin
#     or inspector library loaded, no debugger arguments, no listener on 3768
#     and 3768 refused on loopback and every active interface.
# Listeners: every other TCP listener is attributed to its owning process
# and protocol; the processes hosting field_wallet and field_wallet_ui must
# hold none. Exit status is nonzero if any acceptance check fails.
set -uo pipefail
WT="$(cd "$(dirname "$0")/../.." && pwd -P)"
APP="${BASECAMP_APP:-/Applications/LogosBasecamp.app}"
REALDATA="$HOME/Library/Application Support/Logos"
RESUME=0
if [ "${1:-}" = --resume ]; then RESUME=1; SBX="${2:?sandbox directory}"; else
SBX="${1:-$HOME/.field-wallet-basecamp-p1-$(date +%Y%m%d-%H%M%S)}"; fi
FAILED=0
fail() { echo "FAIL  $*" | tee -a "${REP:-/dev/null}"; FAILED=1; }
pass() { echo "PASS  $*" | tee -a "${REP:-/dev/null}"; }
note() { echo "NOTE  $*" | tee -a "${REP:-/dev/null}"; }
die()  { echo "STOP: $*" >&2; exit 2; }

# --- sandbox path checks (before creating anything) ---
case "$SBX" in /*) ;; *) die "SANDBOX_DIR must be absolute" ;; esac
if [ $RESUME = 1 ]; then
  [ -d "$SBX" ] && [ ! -L "$SBX" ] && [ -f "$SBX/.field-basecamp-sandbox" ] || die "not a sandbox created by this script: $SBX"
else
  [ -e "$SBX" ] || [ -L "$SBX" ] && die "sandbox path already exists: $SBX"
fi
parent="$(dirname "$SBX")"
[ -d "$parent" ] && [ ! -L "$parent" ] || die "sandbox parent is not a real directory: $parent"
[ "$(cd "$parent" && pwd -P)" = "$parent" ] || die "sandbox parent path contains a symlink: $parent"
canon() { python3 -c 'import os,sys; print(os.path.realpath(sys.argv[1]))' "$1"; }
S="$(canon "$SBX")"; H="$(canon "$HOME")"; D="$(canon "$REALDATA")"
inside() { case "$1/" in "$2"/*) return 0 ;; *) return 1 ;; esac; }
[ "$S" = "$H" ] && die "sandbox is HOME"
inside "$S" "$D" && die "sandbox is inside the real Logos data"
inside "$D" "$S" && die "sandbox would contain the real Logos data"
inside "$H" "$S" && die "sandbox would contain HOME"

# --- Basecamp binary ---
EXE="$APP/Contents/MacOS/$(/usr/libexec/PlistBuddy -c 'Print :CFBundleExecutable' "$APP/Contents/Info.plist" 2>/dev/null)"
[ -x "$EXE" ] || die "Basecamp executable not found: $EXE"

# --- checked enumeration (begin) ---
capture_enumeration() {
  local mode="$1" output="$2" errors="$3" rc
  shift 3

  if {
    if "$@" >&3 2>&4; then
      rc=0
    else
      rc=$?
    fi
  } 3>"$output" 4>"$errors"; then
    :
  else
    return 1
  fi

  [ -f "$output" ] && [ -f "$errors" ] &&
    [ ! -s "$errors" ] || return 1

  case "$mode:$rc" in
    complete:0) return 0 ;;
    matches:0) [ -s "$output" ] ;;
    matches:1) [ ! -s "$output" ] ;;
    *) return 1 ;;
  esac
}

checked_output() (
  local mode="$1" dir
  shift
  dir="$(mktemp -d "${TMPDIR:-/tmp}/field-enum.XXXXXXXX")" ||
    exit 1
  trap 'rm -f "$dir/out" "$dir/err"; rmdir "$dir"' EXIT

  capture_enumeration "$mode" "$dir/out" "$dir/err" "$@" ||
    exit 1

  cat "$dir/out"
)

# Keep NUL-delimited paths intact, including whitespace.
checked_find_paths() {
  local dir path="" rc=0
  ENUM_PATHS=()

  dir="$(mktemp -d "${TMPDIR:-/tmp}/field-find.XXXXXXXX")" ||
    return 1

  if capture_enumeration complete "$dir/out" "$dir/err" \
      find "$@" -print0; then
    while IFS= read -r -d '' path; do
      if [ -z "$path" ]; then
        rc=1
        break
      fi
      ENUM_PATHS+=("$path")
    done < "$dir/out"
    [ -z "$path" ] || rc=1
  else
    rc=1
  fi

  rm -f "$dir/out" "$dir/err"
  rmdir "$dir" || rc=1

  if [ "$rc" != 0 ]; then
    ENUM_PATHS=()
    return 1
  fi
  return 0
}

# Derive descendants from a single validated process-table snapshot.
tree_from_snapshot() {
  local root="$1"
  awk -v root="$root" '
    NF != 2 || $1 !~ /^[0-9]+$/ || $2 !~ /^[0-9]+$/ {
      bad=1
      next
    }
    {
      if ($1 in parent) bad=1
      parent[$1]=$2
      order[++n]=$1
    }
    END {
      if (bad || root !~ /^[1-9][0-9]*$/ ||
          !(root in parent)) exit 1

      selected[root]=1
      do {
        changed=0
        for (pid in parent) {
          if (!(pid in selected) && parent[pid] in selected) {
            selected[pid]=1
            changed=1
          }
        }
      } while (changed)

      print root
      for (i=1; i<=n; ++i)
        if (order[i] != root && order[i] in selected)
          print order[i]
    }
  '
}

collect_isolation_processes() {
  local snapshot

  snapshot="$(checked_output complete ps -axo pid=,ppid=)" ||
    return 1

  basecamp_tree="$(tree_from_snapshot "$BC" <<< "$snapshot")" ||
    return 1

  monitor_tree="$(tree_from_snapshot "$$" <<< "$snapshot")" ||
    return 1

  pids="$(printf '%s\n' "$basecamp_tree" |
    tr '\n' ',' | sed 's/,$//')" || return 1

  [ -n "$pids" ]
}
# --- checked enumeration (end) ---

existing_basecamp="$(checked_output matches pgrep -f "$EXE")" ||
  die "could not inspect running Basecamp processes"
[ -z "$existing_basecamp" ] || die "quit the running Basecamp first"
for t in lsof pgrep python3 strings shasum; do command -v "$t" >/dev/null || die "required tool unavailable: $t"; done

if [ $RESUME = 0 ]; then
  mkdir -m 700 "$SBX" || die "cannot create $SBX"
  printf 'field-basecamp-sandbox\n' > "$SBX/.field-basecamp-sandbox"
fi
PROFILE="$SBX/profile"; mkdir -p "$PROFILE/modules" "$SBX/home" "$SBX/lee-home"
SESSION="$(date +%Y%m%d-%H%M%S)"
if [ $RESUME = 1 ]; then
  mkdir -p "$SBX/sessions/$SESSION"
  for f in report.txt basecamp.log listeners-seen.txt operators-seen.txt processes-seen.txt pid-libs.txt inspector.txt prefs-diff.txt static-scan.txt wallet-files.txt modules.txt display-metadata.txt; do
    [ -f "$SBX/$f" ] && mv "$SBX/$f" "$SBX/sessions/$SESSION/previous-$f"
  done
  rm -rf "$SBX/prefs-before" "$SBX/prefs-after" 2>/dev/null
fi
REP="$SBX/report.txt"; LOG="$SBX/basecamp.log"; : > "$REP"
[ $RESUME = 1 ] && echo "Resumed session $SESSION (previous results in sessions/$SESSION)" | tee -a "$REP"
echo "Sandbox: $SBX" | tee -a "$REP"
echo "Basecamp: $(/usr/libexec/PlistBuddy -c 'Print :CFBundleShortVersionString' "$APP/Contents/Info.plist" 2>/dev/null) ($EXE)" | tee -a "$REP"

# --user-dir support in the installed binary (--help prints and exits).
HOME="$SBX/home" "$EXE" --help > "$SBX/help.txt" 2>&1 &
hp=$!; for _ in $(seq 1 20); do kill -0 $hp 2>/dev/null || break; sleep 0.5; done; kill $hp 2>/dev/null
grep -q -- '--user-dir' "$SBX/help.txt" && pass "installed Basecamp supports --user-dir" ||
  { fail "installed Basecamp --help does not list --user-dir"; exit 1; }

CHECKS="$WT/scripts/basecamp/checks.py"
[ -f "$CHECKS" ] || die "missing $CHECKS"

# Adapter acceptance never stages the official Core MODULE (the official LEZ
# library resides within Field). Do not silently remove a competing module.
ADAPTER_ACCEPTANCE=${SANDBOX_ADAPTER_ACCEPTANCE:-0}
if [ "$ADAPTER_ACCEPTANCE" = 1 ]; then
  [ ! -e "$PROFILE/modules/lez_core" ] || die "adapter sandbox must not contain a second LEZ Core wallet module"
  note "Adapter acceptance: Field owns the single wallet runtime"
else
# Stage LEZ Core into the selected profile.
src="${SANDBOX_LEZ_CORE_DIR:-$(ls -d "$REALDATA"/*/modules/lez_core 2>/dev/null | head -1)}"
if [ -n "${SANDBOX_LEZ_CORE_LGX:-}" ]; then
  [ -f "$SANDBOX_LEZ_CORE_LGX" ] || die "SANDBOX_LEZ_CORE_LGX not found: $SANDBOX_LEZ_CORE_LGX"
  note "LEZ Core is installed in the session from $SANDBOX_LEZ_CORE_LGX (Package Manager), not staged"
elif [ $RESUME = 1 ] && [ -f "$PROFILE/modules/lez_core/manifest.json" ]; then
  pass "LEZ Core already staged in the sandbox profile"
elif [ -n "$src" ] && [ -f "$src/manifest.json" ]; then
  cp -R "$src" "$PROFILE/modules/lez_core"
  pass "LEZ Core $(python3 -c 'import json,sys; print(json.load(open(sys.argv[1])).get("version"))' "$src/manifest.json") staged in $PROFILE/modules (from $(dirname "$(dirname "$src")"))"
else
  fail "no installed lez_core found under $REALDATA/*/modules"
fi
fi

# Static debugging checks on the executable and every bundled or staged module.
python3 "$CHECKS" scan-markers "$EXE" "$APP/Contents/modules" "$APP/Contents/plugins" \
  "$APP/Contents/Resources/qt/plugins" "$PROFILE/modules" > "$SBX/static-scan.txt"
if [ $? = 0 ]; then
  pass "no logos-qt-mcp inspector markers in the executable or bundled/staged modules"
else
  fail "logos-qt-mcp inspector markers: $(grep '^HIT' "$SBX/static-scan.txt" | tr '\n' ' ')"
fi
note "Qt standard QML debug plugins present (inert unless enabled): $(grep -c '^INFO' "$SBX/static-scan.txt")"
dbgsym=""
for bin in "$EXE" $(find "$APP/Contents/modules" "$APP/Contents/plugins" "$PROFILE/modules" -name '*.dylib' 2>/dev/null); do
  nm "$bin" 2>/dev/null | grep -q 'QQmlDebuggingEnabler' && dbgsym="$dbgsym $bin"
done
[ -z "$dbgsym" ] && pass "no QQmlDebuggingEnabler in the executable or modules" || fail "QQmlDebuggingEnabler referenced by:$dbgsym"

# Qt preferences: back up per-user Logos preference files.
PREFS="$HOME/Library/Preferences"

# Clean-account preflight (read-only): fail closed before Basecamp starts.
if [ "${SANDBOX_CLEAN_ACCOUNT:-0}" = 1 ]; then
  P="${SANDBOX_PRIMARY_USER:-}"; ok=1
  [ -n "$P" ] || die "SANDBOX_CLEAN_ACCOUNT needs SANDBOX_PRIMARY_USER"
  [ "$(id -un)" != "$P" ] && pass "running as $(id -un), not the primary user $P" || { fail "running as the primary user $P"; ok=0; }
  if ls "/Users/$P/Library" >/dev/null 2>&1 || [ -r "/Users/$P/Library/Application Support" ]; then
    fail "the primary user's Library is readable from this account"; ok=0
  else pass "the primary user's Library is not readable from this account"; fi
  n="$(find "$REALDATA" "$HOME/.lee" "$HOME/.logos_storage" \( -name storage.json -o -name config.json \) 2>/dev/null | wc -l | tr -d ' ')"
  [ "$n" = 0 ] && pass "no wallet files in this account outside the sandbox" || { fail "$n wallet files in this account outside the sandbox"; ok=0; }
  for f in "$PREFS"/*ExecutionZoneWalletUI*.plist; do
    [ -f "$f" ] || continue; dom="$(basename "$f" .plist)"
    for k in configPath storagePath; do
      v="$(defaults read "$dom" "$k" 2>/dev/null)"; [ -n "$v" ] || continue
      inside "$(canon "$v")" "$S" && pass "official LEZ Wallet $k points inside the sandbox" ||
        { fail "official LEZ Wallet $k points outside the sandbox"; ok=0; }
    done
  done
  [ $ok = 1 ] || die "clean-account preflight failed; Basecamp not started"
fi
mkdir -p "$SBX/prefs-before"
prefsum() { for f in "$PREFS"/*[Ll]ogos*.plist; do [ -f "$f" ] && echo "$(shasum -a 256 "$f" | cut -d' ' -f1) $(basename "$f")"; done | sort; }
for f in "$PREFS"/*[Ll]ogos*.plist; do
  [ -f "$f" ] || continue; dom="$(basename "$f" .plist)"
  defaults export "$dom" "$SBX/prefs-before/$dom.plist" 2>/dev/null || cp -p "$f" "$SBX/prefs-before/"
done
prefsum > "$SBX/prefs-before.sha256"
note "Logos preference files before launch: $(cut -d' ' -f2 "$SBX/prefs-before.sha256" | tr '\n' ' ')"

STAMP="$SBX/.stamp"; touch "$STAMP"; sleep 1

# --- launch ---
BCARGS=(--user-dir "$PROFILE")
if [ -n "${SANDBOX_ACCESS_POLICY:-}" ]; then
  python3 -c 'import json,sys; json.load(open(sys.argv[1]))' "$SANDBOX_ACCESS_POLICY" 2>/dev/null ||
    die "SANDBOX_ACCESS_POLICY is not readable JSON: $SANDBOX_ACCESS_POLICY"
  cp "$SANDBOX_ACCESS_POLICY" "$SBX/access-policy-$SESSION.json"
  BCARGS+=(--access-policy "$SBX/access-policy-$SESSION.json")
  note "access policy for this session: $(tr -d '\n ' < "$SBX/access-policy-$SESSION.json")"
fi
# Testnet activation session (see the header). Fails closed before launch.
TESTNET_ZONE=52a0e23142834d7fd34215a14622015982d3c0b2e5c0252a74addf9bb6671bcb
FIELD_ONLY_POLICY="$WT/scripts/basecamp/policies/lez-core-field-only.json"
WALLET_MODULE=lez_core
COMPETITOR_CHECK=lez-competitors
if [ "$ADAPTER_ACCEPTANCE" = 1 ]; then
  FIELD_ONLY_POLICY="$WT/scripts/basecamp/policies/field-adapter-app-only.json"
  WALLET_MODULE=field_wallet
  COMPETITOR_CHECK=adapter-competitors
fi
TESTNET_ENV=()
if [ "${SANDBOX_TESTNET_SUBMISSION:-0}" = 1 ]; then
  [ -n "${SANDBOX_ACCESS_POLICY:-}" ] && python3 "$CHECKS" same-policy "$SANDBOX_ACCESS_POLICY" "$FIELD_ONLY_POLICY" ||
    die "SANDBOX_TESTNET_SUBMISSION needs SANDBOX_ACCESS_POLICY=$FIELD_ONLY_POLICY"
  operators_before="$(checked_output matches pgrep -fl logosctl)" ||
    die "operator inspection failed before activation"
  printf '%s' "$operators_before" > "$SBX/operators-before.txt" ||
    die "could not record operator inspection"
  [ -z "$operators_before" ] ||
    die "an operator client (logosctl) is running; stop it first: $operators_before"
  # Installation is a separate, earlier session of this sandbox, run without
  # SANDBOX_TESTNET_SUBMISSION (so submission stays disabled) and without the
  # Field-only policy: under it Basecamp's own install approval
  # (package_manager_ui_backend -> intents_module) is denied. The activation
  # session installs nothing.
  for m in "$PROFILE/modules/field_wallet/manifest.json" "$PROFILE/plugins/field_wallet_ui/manifest.json"; do
    [ -f "$m" ] || die "Field is not installed in this sandbox profile (${m#$PROFILE/}); install it first in a separate session without SANDBOX_TESTNET_SUBMISSION, then resume this sandbox"
  done
  # Basecamp's bundled storage_module runs a Logos Storage node that listens on
  # all interfaces. With the Package Manager download source "GitHub only"
  # (http), package_downloader never starts that node and Basecamp unloads the
  # module; set it in the installation session. Basecamp 0.4.0 persists the
  # choice in <profile>/module_data/package_downloader/<instance>/
  # repositories.json ("downloadSource"), written only when the setting is
  # changed in Settings > Package Repositories; the default ("any") is never
  # written. The live checks still revoke on any listener.
  checked_find_paths "$PROFILE/module_data/package_downloader" \
    -mindepth 2 -maxdepth 2 -name repositories.json ||
    die "package downloader settings enumeration failed"
  python3 "$CHECKS" download-source \
    ${ENUM_PATHS[@]+"${ENUM_PATHS[@]}"} > "$SBX/download-source.txt" ||
    die "the profile's Package Manager download source is not saved as GitHub only ($(tr '\n' ' ' < "$SBX/download-source.txt")): its storage node would open a network listener. In an installation session, select GitHub only under Settings > Package Repositories (Basecamp saves it only when the selection changes), quit, then resume"
  if [ "$ADAPTER_ACCEPTANCE" = 1 ]; then
    for m in "$PROFILE/modules/testimonial/manifest.json" "$PROFILE/plugins/testimonial_ui/manifest.json"; do
      [ -f "$m" ] || die "required Testimonial package missing; install all four packages before activation"
    done
    checked_find_paths "$PROFILE/modules" "$PROFILE/plugins" -mindepth 2 -maxdepth 2 -name manifest.json ||
      die "adapter manifest enumeration failed"
    python3 "$CHECKS" adapter-competitors "${ENUM_PATHS[@]}" ||
      die "competing wallet runtime or invalid module dependencies"
  fi
  # The disposable root is the selected sole wallet runtime's wallet directory in this profile:
  # LEZ Core 0.8.0 keeps wallets in <its instance persistence dir>/wallet
  # (lez_core_module.cpp wallet_dir), and Field creates the default wallet
  # there and named wallets under its wallets/ subfolder. Nothing else in the
  # profile or sandbox is inside the root. The instance folder exists once
  # LEZ Core has loaded in the installation session.
  checked_find_paths "$PROFILE/module_data/$WALLET_MODULE" \
    -mindepth 1 -maxdepth 1 -type d ||
    die "wallet module instance enumeration failed"
  [ -n "${ENUM_PATHS[0]:-}" ] && [ "${#ENUM_PATHS[@]}" = 1 ] ||
    die "expected exactly one wallet module instance folder under ${PROFILE#$SBX/}/module_data/$WALLET_MODULE; run the installation session first"
  LEZ_INSTANCES="${ENUM_PATHS[0]}"
  DROOT="$LEZ_INSTANCES/wallet"
  for d in "$PROFILE/module_data" "$PROFILE/module_data/$WALLET_MODULE" "$LEZ_INSTANCES" "$DROOT"; do
    [ -L "$d" ] && die "disposable root path contains a symlink: $d"
  done
  if [ ! -d "$DROOT" ]; then mkdir -m 700 "$DROOT" || die "cannot create $DROOT"; fi
  [ "$(canon "$DROOT")" = "$DROOT" ] || die "disposable root does not resolve to itself: $DROOT"
  # Initialize .field-wallet-v04-disposable and testnet-monitor.txt
  # without following existing symlinks or truncating linked files.
  MONITOR_ID="$(python3 "$CHECKS" activation-files "$SBX" "$DROOT")" ||
    die "could not safely initialize testnet activation files"
  # Live isolation checkpoint (src/testnet_activation.h): a fresh nonce binds
  # authorization to this Basecamp launch; any earlier checkpoint is removed,
  # and nothing authorizes submission until this session's live checks pass.
  TESTNET_SESSION="$(python3 -c 'import secrets; print(secrets.token_hex(16))')"
  [ ${#TESTNET_SESSION} = 32 ] || die "could not generate a session nonce"
  AUTH="$DROOT/.field-wallet-testnet-authorization"
  rm -f "$AUTH" "$DROOT"/.field-wallet-testnet-authorization.* || die "cannot remove a previous checkpoint"
  [ -e "$AUTH" ] && die "a previous checkpoint could not be removed: $AUTH"
  TESTNET_ENV=(FIELD_WALLET_V04_DISPOSABLE_ROOT="$DROOT" FIELD_WALLET_TESTNET_SUBMISSION_ZONE="$TESTNET_ZONE"
               FIELD_WALLET_TESTNET_SESSION="$TESTNET_SESSION")
  note "TESTNET ONLY: submission environment enabled for this session (disposable root ${DROOT#$SBX/}, zone ${TESTNET_ZONE:0:12}…, session ${TESTNET_SESSION:0:8}…)"
fi
# --- testnet authorization (begin; sourced by tests/test_testnet_session.py) ---
# Authorization state for the testnet monitor: never issued before the first
# live checkpoint passes; revoked for the rest of the session on a violation,
# when Basecamp ends, and when this script exits for any reason.
# If a revocation cannot be written, the monitor ends the Basecamp session and
# exits at once: the authorization names this script's process id, so Field's
# core refuses it as soon as this process is gone (testnet_isolation_monitor_
# lost), without waiting for the heartbeat to expire.
AUTH_ISSUED=0; AUTH_REVOKED=0; AUTH_FIRST=""; AUTH_LAST=""; AUTH_FAILED=0
tree() {
  local snapshot
  snapshot="$(checked_output complete ps -axo pid=,ppid=)" ||
    return 1
  tree_from_snapshot "$1" <<< "$snapshot"
}

# --- monitor file access (begin) ---
monitor_access() {
  python3 "$CHECKS" monitor-file "$SBX" "${MONITOR_ID:-}" "$@"
}

monitor_log() {
  monitor_access append "$*" || {
    echo "FAIL: cannot access verified testnet monitor file" >&2
    return 1
  }
}
# --- monitor file access (end) ---

auth_write() {  # STATE CHECK; returns nonzero if the state was not written
  [ "${SANDBOX_TESTNET_SUBMISSION:-0}" = 1 ] || return 0
  local rc=0
  if [ "$1" = authorized ]; then
    python3 "$CHECKS" authorization-write "$AUTH" "$TESTNET_SESSION" "$1" "$$" "${BC:-0}" "$2" "$SBX" "${MONITOR_ID:-}" || rc=$?
    # The caller immediately revokes on failure. Do not delay revocation
    # by attempting to log through a potentially substituted file.
    return $rc
  fi
  python3 "$CHECKS" authorization-write "$AUTH" "$TESTNET_SESSION" "$1" "$$" "${BC:-0}" "$2" || rc=$?
  [ $rc = 0 ] || monitor_log "$(date +%T) could not write authorization state $1 (status $rc)" || :
  return $rc
}
session_kill_now() {  # end Basecamp and every process it started, at once
  [ -n "${BC:-}" ] || return 0
  local all p
  # Capture the whole tree first (children re-parent once Basecamp dies),
  # then SIGKILL it with no grace period: this path runs only when a
  # revocation could not be written, and nothing may keep running then.
  # Even if enumeration fails, terminate the known Basecamp root.
  # Monitor termination independently invalidates Core authorization.
  all="$(tree "$BC")" || all="$BC"
  for p in $all; do kill -KILL "$p" 2>/dev/null; done
  return 0
}
auth_fail_closed() {  # REASON: a revocation could not be persisted
  AUTH_FAILED=1; AUTH_REVOKED=1
  trap - EXIT INT TERM HUP
  # Kill first, report afterwards: the monitor must not outlive this point by
  # more than the time it takes to log and exit.
  session_kill_now
  monitor_log "$(date +%T) FAIL-CLOSED: revocation not persisted ($1); Basecamp killed, monitor exiting" || :
  echo "FAIL  testnet: revocation could not be written ($1); Basecamp killed and the monitor exits so Field's core refuses at once" >&2
  exit 3
}
auth_revoke() {  # REASON
  [ "${SANDBOX_TESTNET_SUBMISSION:-0}" = 1 ] || return 0
  [ $AUTH_FAILED = 0 ] || return 0
  auth_write revoked "${checks:-0}" || auth_fail_closed "$1"
  if [ $AUTH_REVOKED = 0 ]; then
    AUTH_REVOKED=1
    monitor_log "$(date +%T) REVOKED: $1" || :
  fi
}
if [ "${SANDBOX_TESTNET_SUBMISSION:-0}" = 1 ]; then
  trap 'auth_revoke "monitor exited"' EXIT
  # Signals reach the EXIT handler instead of ending the monitor silently.
  trap 'exit 130' INT
  trap 'exit 143' TERM
  trap 'exit 129' HUP
fi
# --- testnet authorization (end) ---
DISPLAY_MODE="${SANDBOX_DISPLAY_SETTINGS:-override}"
DISPLAY_ENV=(FIELD_WALLET_SETTINGS_FILE="$PROFILE/field_wallet_ui-display.ini")
case "$DISPLAY_MODE" in
  override) note "display metadata: override file $PROFILE/field_wallet_ui-display.ini" ;;
  runtime) DISPLAY_ENV=(); note "display metadata: runtime location (FIELD_WALLET_SETTINGS_FILE unset)" ;;
  *) die "SANDBOX_DISPLAY_SETTINGS must be override or runtime" ;;
esac
DISPLAY_INI_BEFORE="$(find "$PROFILE/module_data/field_wallet" -name display-metadata.ini -type f -exec shasum -a 256 {} + 2>/dev/null | sort)"
PROBE_ENV=()
if [ -n "${SANDBOX_B1_PROBE_FIXTURE:-}" ]; then
  case "$(canon "$SANDBOX_B1_PROBE_FIXTURE")/" in
    "$(canon "$SBX")/"*) ;;
    *) die "SANDBOX_B1_PROBE_FIXTURE must be inside this sandbox" ;;
  esac
  [ -f "$SANDBOX_B1_PROBE_FIXTURE/.field-b1-disposable" ] || die "SANDBOX_B1_PROBE_FIXTURE is not a marked disposable copy"
  [ -n "${SANDBOX_B1_PROBE_PASSWORD:-}" ] || die "SANDBOX_B1_PROBE_PASSWORD is required with SANDBOX_B1_PROBE_FIXTURE"
  PROBE_ENV=(FIELD_B1_PROBE=1 FIELD_B1_PROBE_FIXTURE="$SANDBOX_B1_PROBE_FIXTURE" FIELD_B1_PROBE_PASSWORD="$SANDBOX_B1_PROBE_PASSWORD")
  note "TEST ONLY: field_b1_probe enabled for this session (fixture ${SANDBOX_B1_PROBE_FIXTURE#$SBX/})"
fi
env -u LOGOS_ACCOUNTS_LEZ_PAYER -u FIELD_WALLET_SETTINGS_FILE -u FIELD_B1_PROBE -u FIELD_B1_PROBE_FIXTURE -u FIELD_B1_PROBE_PASSWORD \
    -u FIELD_WALLET_TESTNET_SUBMISSION_ZONE -u FIELD_WALLET_V04_DISPOSABLE_ROOT -u FIELD_WALLET_TESTNET_SESSION -u LOGOS_ACCESS_POLICY \
    HOME="$SBX/home" LOGOS_USER_DIR="$PROFILE" LEE_WALLET_HOME_DIR="$SBX/lee-home" \
    FIELD_WALLET_DIAGNOSTICS=basic ${DISPLAY_ENV[@]+"${DISPLAY_ENV[@]}"} ${PROBE_ENV[@]+"${PROBE_ENV[@]}"} ${TESTNET_ENV[@]+"${TESTNET_ENV[@]}"} \
    "$EXE" "${BCARGS[@]}" > "$LOG" 2>&1 &
BC=$!

base=""
for _ in $(seq 1 60); do
  base="$(sed -n 's/^Base data directory: //p' "$LOG" | head -1)"
  [ -n "$base" ] && break
  kill -0 $BC 2>/dev/null || break; sleep 1
done
if [ -n "$base" ] && [ "$(canon "$base")" = "$(canon "$PROFILE")" ]; then
  pass "effective Basecamp data directory is the sandbox profile ($base)"
  echo
  echo ">>> Basecamp is running on the sandbox profile."
  if [ -n "${SANDBOX_STEPS:-}" ]; then
    printf '%s\n' "$SANDBOX_STEPS" | sed 's/^/    /'
  elif [ $RESUME = 1 ]; then
    echo "    Open Field Wallet, then quit Basecamp."
  else
    echo "    Install from local files, core first:"
    echo "      $WT/.basecamp-out/field_wallet.lgx"
    echo "      $WT/.basecamp-out/field_wallet_ui.lgx"
    echo "    Open Field Wallet, then quit Basecamp."
  fi
else
  fail "effective data directory '${base:-unknown}' is not $PROFILE; stopping Basecamp"
  kill $BC 2>/dev/null; sleep 2; kill -9 $BC 2>/dev/null
fi

# --- fail-closed inspector check while Basecamp runs ---
ifaddrs() { checked_output complete ifconfig | awk '/^[a-z0-9]+:/{u=($0~/UP/&&$0!~/LOOPBACK/)} u&&$1=="inet"{print $2} u&&$1=="inet6"&&$2!~/^fe80/{sub(/%.*/,"",$2);print $2}'; }
probe() { python3 - "$1" 3768 <<'PY'
import socket, sys
h, p = sys.argv[1], int(sys.argv[2]); s = socket.socket(socket.AF_INET6 if ":" in h else socket.AF_INET); s.settimeout(3)
try: s.connect((h, p)); print("open")
except ConnectionRefusedError: print("refused")
except Exception as e: print("error:" + type(e).__name__)
finally: s.close()
PY
}
# --- inspector visibility handling (begin) ---
shutdown_marker_count() {
  awk '$0 == "MainContainer destroyed" { n++ } END { print n+0 }' "$LOG"
}

inspector_visibility_lost() {
  local rc="$1" output="$2" prior pid alive was_running=0
  local marker_count missing=""

  kill -0 "$BC" 2>/dev/null && was_running=1
  # Revoke before waiting for, or classifying, a possible shutdown.
  if [ "${SANDBOX_TESTNET_SUBMISSION:-0}" = 1 ] &&
     [ "$AUTH_ISSUED" = 1 ] && [ "$AUTH_REVOKED" = 0 ]; then
    auth_revoke "visibility check interrupted at check $((checks + 1))"
  fi

  # Preserve the failed probe's process coverage without logging
  # command lines, credentials or unrestricted lsof output.
  for pid in $(printf '%s\n' "$pids" | tr ',' '\n'); do
    case "$pid" in ''|0*|*[!0-9]*) return 1 ;; esac
    printf '%s\n' "$output" | grep -qx "p$pid" ||
      missing="$missing $pid"
  done
  printf '%s visibility interruption: rc=%s expected=%s missing=%s\n' \
    "$(date +%T)" "$rc" "$pids" "${missing:-none}" \
    >> "$SBX/inspector.txt" || return 1

  # A failed authorization write cannot qualify as clean shutdown.
  if [ "${SANDBOX_TESTNET_SUBMISSION:-0}" = 1 ]; then
    [ "${AUTH_FAILED:-1}" = 0 ] || return 1
    if [ "$AUTH_ISSUED" = 1 ]; then
      [ "$AUTH_REVOKED" = 1 ] || return 1
    fi
  fi

  # lsof may have seen only part of a process tree that exited while it ran.
  # Discard that probe only after a previously healthy session has fully ended.
  case "$rc" in 0|1) ;; *) return 1 ;; esac
  [ -f "$SBX/lsof.err" ] && [ ! -s "$SBX/lsof.err" ] || return 1
  [ "$checks" -gt 0 ] && [ "$visible" = 1 ] && [ "$insp_fail" = 0 ] || return 1
  if [ "$was_running" = 1 ]; then
    # An active Basecamp that becomes invisible is a failure, even if it
    # happens to exit shortly afterwards without a shutdown signal.
    marker_count="$(shutdown_marker_count)" || return 1
    [ "${visibility_marker_floor:--1}" -ge 0 ] || return 1
    [ "$marker_count" -gt "$visibility_marker_floor" ] || return 1
  else
    [ "$rc" = 1 ] && [ -z "$output" ] || return 1
  fi

  prior="$(awk '{print $1}' "$SBX/processes-seen.txt")" || return 1
  [ -n "$prior" ] || return 1
  for pid in "$BC" $(printf '%s\n' "$pids" | tr ',' '\n') $prior; do
    case "$pid" in ''|0*|*[!0-9]*) return 1 ;; esac
  done

  # All captured and previously observed processes must leave. Authorization
  # has already been revoked, so this bounded wait cannot permit submission.
  for _ in 1 2 3 4 5 6 7 8 9 10 11 12 13 14 15; do
    alive=0
    for pid in "$BC" $(printf '%s\n' "$pids" | tr ',' '\n') $prior; do
      if kill -0 "$pid" 2>/dev/null; then alive=1; break; fi
    done
    [ "$alive" = 0 ] && break
    sleep 0.2
  done
  [ "$alive" = 0 ] || return 1
  wait "$BC" 2>/dev/null || return 1
  echo "$(date +%T) NOTE: clean shutdown interrupted visibility check; check not counted" >> "$SBX/inspector.txt"
  return 0
}
# --- inspector visibility handling (end) ---


# --- isolation probe capture (begin) ---
capture_isolation_lsof() {
  local output="$1" errors="$2" rc
  shift 2

  # Open both evidence files before running the command.
  # A redirection failure is not an lsof no-match result.
  if {
    if lsof "$@" >&3 2>&4; then
      rc=0
    else
      rc=$?
    fi
  } 3>"$output" 4>"$errors"; then
    :
  else
    return 1
  fi

  [ -f "$output" ] && [ -f "$errors" ] &&
    [ ! -s "$errors" ] || return 1

  case "$rc" in
    0) [ -s "$output" ] ;;
    1) [ ! -s "$output" ] ;;
    *) return 1 ;;
  esac
}

# macOS bundled lsof 4.91 emits descriptor records with -F p
# and can return 1 even when holders were found.
# Use a modern lsof with explicit no-match semantics.
run_modern_holder_lsof() {
  local modern="" candidate
  for candidate in /opt/homebrew/opt/lsof/bin/lsof \
                   /usr/local/opt/lsof/bin/lsof; do
    if [ -x "$candidate" ]; then
      modern="$candidate"
      break
    fi
  done
  [ -n "$modern" ] || return 1
  "$modern" "$@"
}

capture_isolation_holders() {
  local output="$1" errors="$2"
  shift 2

  if [ "$(uname -s)" != Darwin ]; then
    capture_isolation_lsof "$output" "$errors" "$@"
    return $?
  fi

  run_modern_holder_lsof -Q "$@" >"$output" 2>"$errors" ||
    return 1

  [ -f "$output" ] && [ -f "$errors" ] &&
    [ ! -s "$errors" ] || return 1
}

# --- isolation probe capture (end) ---

checks=0; insp_fail=0; visible=0
visibility_marker_floor=-1
# Evidence of this session only (later steps read these files even when no
# listener or operator client was ever seen).
: > "$SBX/listeners-seen.txt"; : > "$SBX/operators-seen.txt"
while kill -0 $BC 2>/dev/null; do
  if ! collect_isolation_processes; then
    insp_fail=1
    auth_revoke "check $((checks + 1)): process enumeration failed"
    break
  fi
  it_visible=0; it_insp=0
  lsof_rc=0
  visibility_output="$("$(command -v lsof)" -nP -w -a -p "$pids" -F p 2>"$SBX/lsof.err")" || lsof_rc=$?
  all_visible=1
  for pid in $basecamp_tree; do
    printf '%s\n' "$visibility_output" | grep -qx "p$pid" ||
      all_visible=0
  done
  if [ "$lsof_rc" = 0 ] && [ "$all_visible" = 1 ] &&
     [ ! -s "$SBX/lsof.err" ]; then
    visible=1; it_visible=1
    visibility_marker_floor="$(shutdown_marker_count)" ||
      visibility_marker_floor=-1
  else
    if inspector_visibility_lost "$lsof_rc" "$visibility_output"; then
      break
    fi
    insp_fail=1; echo "$(date +%T) lsof cannot see Basecamp: $(cat "$SBX/lsof.err")" >> "$SBX/inspector.txt"
  fi
  out="$(lsof -nP -w -a -p "$pids" -iTCP:3768 -sTCP:LISTEN 2>&1)"; rc=$?
  if [ $rc = 0 ] && [ -n "$out" ]; then insp_fail=1; it_insp=1; echo "$(date +%T) LISTEN 3768: $out" >> "$SBX/inspector.txt"
  elif [ $rc != 1 ] || [ -n "$out" ]; then insp_fail=1; it_insp=1; echo "$(date +%T) lsof error rc=$rc: $out" >> "$SBX/inspector.txt"; fi
  if it_addrs="$(ifaddrs)"; then
    for a in 127.0.0.1 ::1 $it_addrs; do
      r="$(probe "$a")"; [ "$r" = refused ] || { insp_fail=1; it_insp=1; echo "$(date +%T) $a:3768 $r" >> "$SBX/inspector.txt"; }
    done
  else
    insp_fail=1; it_insp=1
    echo "$(date +%T) interface enumeration failed" >> "$SBX/inspector.txt"
  fi
  it_listener_probe_ok=0
  it_listener_found=0
  it_listeners=""
  if capture_isolation_lsof \
      "$SBX/listeners-live.txt" "$SBX/listeners-live.err" \
      -nP -a -p "$pids" -iTCP -sTCP:LISTEN; then
    it_listener_probe_ok=1
    if [ -s "$SBX/listeners-live.txt" ]; then
      it_listener_found=1
      it_listeners="$(tail -n +2 "$SBX/listeners-live.txt")" ||
        it_listener_probe_ok=0
    fi
  fi
  [ -n "$it_listeners" ] && printf '%s\n' "$it_listeners" >> "$SBX/listeners-seen.txt"
  ps -o pid=,command= -p "$pids" 2>/dev/null >> "$SBX/processes-seen.txt"
  it_operator_probe_ok=0
  if it_operators="$(checked_output matches pgrep -fl logosctl)"; then
    it_operator_probe_ok=1
  fi
  [ -n "$it_operators" ] && printf '%s\n' "$it_operators" >> "$SBX/operators-seen.txt"
  lsof -nP -w -a -p "$pids" -d txt -F pn 2>/dev/null |
    awk '/^p/{pid=substr($0,2)} /^n/{print pid, substr($0,2)}' >> "$SBX/pid-libs.txt"
  checks=$((checks + 1))
  if [ "${SANDBOX_TESTNET_SUBMISSION:-0}" = 1 ] && [ $AUTH_REVOKED = 0 ]; then
    # Live isolation checkpoint over this check's evidence only.
    hard=""; soft=""
    [ "$it_operator_probe_ok" = 1 ] ||
      hard="$hard; operator inspection failed"
    [ -n "$it_operators" ] &&
      hard="$hard; operator client: $it_operators"
    [ "$it_listener_probe_ok" = 1 ] ||
      hard="$hard; TCP listener inspection failed"
    [ "$it_listener_found" = 0 ] ||
      hard="$hard; TCP listener: $(printf '%s' "$it_listeners" | awk '{print $1, $9}' | tr '\n' ' ')"
    [ $it_insp = 1 ] && hard="$hard; inspector port check failed"
    python3 "$CHECKS" policy-denials "$LOG" > "$SBX/policy-denials-live.txt" ||
      hard="$hard; access-policy denial: $(head -1 "$SBX/policy-denials-live.txt")"
    if checked_find_paths "$PROFILE/modules" "$PROFILE/plugins" \
        -mindepth 2 -maxdepth 2 -name manifest.json &&
        [ -n "${ENUM_PATHS[0]:-}" ]; then
      required_manifests=("$PROFILE/modules/field_wallet/manifest.json" "$PROFILE/plugins/field_wallet_ui/manifest.json")
      if [ "${ADAPTER_ACCEPTANCE:-0}" = 1 ]; then
        required_manifests+=("$PROFILE/modules/testimonial/manifest.json" "$PROFILE/plugins/testimonial_ui/manifest.json")
        [ ! -e "$PROFILE/modules/lez_core" ] || hard="$hard; competing LEZ Core wallet module present"
        ! grep -qE 'Module loaded: lez_core( |$)' "$LOG" || hard="$hard; competing LEZ Core wallet module loaded"
      else
        required_manifests+=("$PROFILE/modules/lez_core/manifest.json")
      fi
      for required in "${required_manifests[@]}"; do
        found=0
        for manifest in "${ENUM_PATHS[@]}"; do
          [ "$manifest" != "$required" ] || found=1
        done
        [ "$found" = 1 ] ||
          hard="$hard; required module manifest missing"
      done
      python3 "$CHECKS" "${COMPETITOR_CHECK:-lez-competitors}" "${ENUM_PATHS[@]}" \
        > "$SBX/lez-competitors-live.txt" ||
        hard="$hard; competitor inspection failed: $(head -1 "$SBX/lez-competitors-live.txt")"
    else
      hard="$hard; manifest enumeration failed"
    fi
    if capture_isolation_holders \
        "$SBX/holders-live.txt" "$SBX/holders-live.err" \
        -nP -F p +D "$PROFILE" +D "$DROOT" &&
        awk '/^p[1-9][0-9]*$/ {next} {bad=1} END {exit bad ? 1 : 0}' \
          "$SBX/holders-live.txt"; then
      python3 "$CHECKS" foreign-holders "$SBX/holders-live.txt" $basecamp_tree $monitor_tree > "$SBX/foreign-live.txt" ||
        hard="$hard; process outside Basecamp holds profile or wallet files: $(tr '\n' ' ' < "$SBX/foreign-live.txt")"
    else
      hard="$hard; file-holder inspection failed"
    fi
    [ $it_visible = 1 ] || soft="$soft; Basecamp not fully visible to lsof"
    grep -q 'Installing inter-module access policy:' "$LOG" || soft="$soft; access policy installation not logged"
    # Before the first authorization, only visibility and startup may delay
    # it; anything else, and anything at all afterwards, revokes for good.
    if [ -n "$hard" ] || { [ -n "$soft" ] && [ $AUTH_ISSUED = 1 ]; }; then
      auth_revoke "check $checks:${hard}${soft}"
    elif [ -z "$soft" ]; then
      # A renewal that cannot be written leaves an older heartbeat in place:
      # treat it as a violation and revoke (fail closed if that fails too).
      if ! kill -0 "$BC" 2>/dev/null; then
        auth_revoke "check $checks: Basecamp ended before authorization renewal"
      elif auth_write authorized "$checks"; then
        if [ $AUTH_ISSUED = 0 ]; then
          AUTH_ISSUED=1; AUTH_FIRST=$checks
          monitor_log "$(date +%T) AUTHORIZED at check $checks" ||
            auth_revoke "check $checks: monitor log unavailable"
        fi
        AUTH_LAST=$checks
      else
        auth_revoke "check $checks: authorization renewal not written"
      fi
    else
      monitor_log "$(date +%T) waiting at check $checks:$soft" ||
        auth_revoke "check $checks: monitor log unavailable"
    fi
  fi
  # Interruptible wait: a signal reaches the EXIT handler (revocation) at
  # once instead of after the sleep.
  sleep 5 >/dev/null 2>&1 & wait $!
done
auth_revoke "Basecamp ended"
wait $BC 2>/dev/null

echo; echo "=== results" | tee -a "$REP"
grep -m1 '^LogosBasecamp version' "$LOG" | sed 's/^/  /' | tee -a "$REP"
if [ $checks -gt 0 ] && [ $visible = 1 ] && [ $insp_fail = 0 ]; then
  pass "inspector port 3768: $checks checks, Basecamp visible to lsof, no listener, refused on loopback and all interfaces"
else
  fail "inspector check (checks=$checks visible=$visible; see $SBX/inspector.txt)"
fi
[ -s "$SBX/listeners-seen.txt" ] && note "other Basecamp TCP listeners (recorded, not failed): $(awk '{print $1, $9}' "$SBX/listeners-seen.txt" | sort -u | tr '\n' ';')"
# Runtime debugging checks over Basecamp and its child processes.
cut -d' ' -f2- "$SBX/pid-libs.txt" 2>/dev/null | sort -u > "$SBX/loaded-libs.txt"
if [ -s "$SBX/loaded-libs.txt" ]; then
  python3 "$CHECKS" loaded-libs "$SBX/loaded-libs.txt" > "$SBX/loaded-debug.txt" &&
    pass "no Qt QML debug plugin or inspector library loaded ($(wc -l < "$SBX/loaded-libs.txt" | tr -d ' ') libraries)" ||
    fail "debug libraries loaded: $(tr '\n' ' ' < "$SBX/loaded-debug.txt")"
  grep -E '/modules/|/plugins/' "$SBX/loaded-libs.txt" | grep -v '/qt/plugins/' > "$SBX/loaded-modules.txt"
  python3 "$CHECKS" scan-markers $(cat "$SBX/loaded-modules.txt") > "$SBX/loaded-scan.txt" &&
    pass "no inspector markers in the $(wc -l < "$SBX/loaded-modules.txt" | tr -d ' ') loaded module libraries" ||
    fail "inspector markers in loaded modules: $(grep '^HIT' "$SBX/loaded-scan.txt" | tr '\n' ' ')"
else
  fail "could not list loaded libraries"
fi
sort -u -o "$SBX/processes-seen.txt" "$SBX/processes-seen.txt" 2>/dev/null
grep -qiE 'qmljsdebugger|QML_DEBUG|--inspect' "$SBX/processes-seen.txt" &&
  fail "debugger arguments in a Basecamp process" || pass "no debugger arguments in $(wc -l < "$SBX/processes-seen.txt" | tr -d ' ') Basecamp processes"
grep -E 'QML Debugger: (Waiting|Connected)|QML debugging is enabled' "$LOG" >/dev/null &&
  fail "Qt QML debugger reported active" || pass "Qt QML debugger not active"

# Listener attribution: the processes hosting Field must hold no listener.
fwpids="$(grep -E '/field_wallet(_ui)?(_plugin|/)' "$SBX/pid-libs.txt" 2>/dev/null | awk '{print $1}' | sort -u | tr '\n' ' ')"
[ -n "$fwpids" ] && pass "processes hosting Field identified: $fwpids" || fail "could not identify the processes hosting Field"
sort -u "$SBX/listeners-seen.txt" | awk '{print $2, $9}' | sort -u > "$SBX/listener-owners.txt"
while read -r lpid laddr; do
  [ -n "$lpid" ] || continue
  cmd="$(grep -E "^ *$lpid " "$SBX/processes-seen.txt" | head -1 | cut -c1-200)"
  case " $fwpids " in *" $lpid "*) fail "listener $laddr owned by a process hosting Field ($cmd)" ;; esac
  note "listener $laddr owned by pid $lpid: ${cmd:-unknown}"
done < "$SBX/listener-owners.txt"

lc() { grep -qE "$2" "$LOG" && pass "$1" || fail "$1"; }
if [ "$ADAPTER_ACCEPTANCE" = 1 ]; then
  ! grep -qE 'Module loaded: lez_core( |$)' "$LOG" && pass "no competing LEZ Core module loaded" || fail "competing LEZ Core module loaded"
else
  lc "lez_core loaded" 'Module loaded: lez_core'
fi
lc "field_wallet core loaded" 'Module loaded: field_wallet( |$)'
lc "field_wallet_ui loaded in Basecamp" 'Successfully loaded UI module: "field_wallet_ui"'
lc "Basecamp sandboxed the Field UI" 'Sandbox configured for plugin=field_wallet_ui'
if [ "${SANDBOX_STATUS_CHECK:-fail}" = report ]; then
  grep -qE 'op=status ok=true' "$LOG" && note "field_wallet status answered ok" || note "field_wallet status did not answer ok (expected under this policy)"
else
  lc "field_wallet backend answered status" 'op=status ok=true'
fi
lc "Field installed in the sandbox profile" "install=\"?$PROFILE/plugins/field_wallet_ui"
! grep -q 'QmlInspector' "$LOG" && pass "no QmlInspector log line" || fail "QmlInspector in Basecamp log"
# Wallet lifecycle evidence (operation names and outcome codes only).
grep -oE 'field_wallet diag: op=[a-z_]+ ok=(true|false)( code=[a-z_]+)?' "$LOG" | sed 's/field_wallet diag: //' |
  sort | uniq -c | sed 's/^ */  /' > "$SBX/wallet-ops.txt"
[ -s "$SBX/wallet-ops.txt" ] && { note "Field operations this session:"; tee -a "$REP" < "$SBX/wallet-ops.txt"; }
if [ -n "${EXPECT_OPS:-}" ]; then
  for want in $EXPECT_OPS; do
    op="${want%%=*}"; res="${want#*=}"
    case "$res" in
      ok) pat="op=$op ok=true" ;;
      fail) pat="op=$op ok=false" ;;
      fail:*) pat="op=$op ok=false code=${res#fail:}" ;;
      *) fail "bad EXPECT_OPS entry: $want"; continue ;;
    esac
    grep -qE "field_wallet diag: $pat( |$)" "$LOG" && pass "lifecycle: $want observed" || fail "lifecycle: $want not observed"
  done
else
  note "runtime-only session: no wallet operation was required (EXPECT_OPS unset)"
fi
for op in ${FORBID_OPS:-}; do
  grep -qE "field_wallet diag: op=$op " "$LOG" && fail "lifecycle: $op reached the core" || pass "lifecycle: $op never reached the core"
done
for op in ${FORBID_SUCCESS_OPS:-}; do
  grep -qE "field_wallet diag: op=$op ok=true" "$LOG" && fail "lifecycle: $op succeeded" || pass "lifecycle: $op never succeeded"
done
grep -qE 'field_b1_probe: active=true' "$LOG" && note "TEST ONLY: field_b1_probe was active this session"
[ -z "${SANDBOX_B1_PROBE_FIXTURE:-}" ] && grep -qE 'field_b1_probe: (active=true|step=)' "$LOG" && fail "field_b1_probe acted in a session that did not enable it"
# Wallet files and Field markers: names, sizes and hashes only, never contents.
( cd "$PROFILE" && find . -type f \( -name config.json -o -name storage.json -o -name '.field-*' \) 2>/dev/null |
    sort | while read -r f; do printf '%s %s %s\n' "$(shasum -a 256 "$f" | cut -c1-16)" "$(wc -c < "$f" | tr -d ' ')" "$f"; done ) > "$SBX/wallet-files.txt"
note "wallet files and Field markers in the profile ($(wc -l < "$SBX/wallet-files.txt" | tr -d ' ')):"
sed 's/^/  /' "$SBX/wallet-files.txt" | tee -a "$REP"
prev="$SBX/sessions/$SESSION/previous-wallet-files.txt"
if [ -f "$prev" ]; then
  if diff -q "$prev" "$SBX/wallet-files.txt" >/dev/null; then note "wallet files unchanged since the previous session"
  else note "wallet files changed since the previous session:"; diff "$prev" "$SBX/wallet-files.txt" | grep '^[<>]' | sed 's/^/  /' | tee -a "$REP"; fi
fi
if [ "${EXPECT_WALLET_FILES_UNCHANGED:-0}" = 1 ]; then
  [ -f "$prev" ] && diff -q "$prev" "$SBX/wallet-files.txt" >/dev/null &&
    pass "wallet files and Field markers unchanged since the previous session" ||
    fail "wallet files changed, or no previous session to compare (EXPECT_WALLET_FILES_UNCHANGED)"
fi
# Field display metadata: location, key names and the labels asked for; never other values.
DISPLAY_INIS="$(find "$SBX" -type f \( -name display-metadata.ini -o -name field_wallet_ui-display.ini \) -not -path "$SBX/sessions/*" 2>/dev/null | sort)"
DISPLAY_INI="$(find "$PROFILE/module_data/field_wallet" -name display-metadata.ini -type f 2>/dev/null)"
{ for f in $DISPLAY_INIS; do echo "file ${f#$SBX/}"; python3 "$CHECKS" display-keys "$f" | sed -E 's#([0-9a-f]{12})[0-9a-f]{52}#\1…#g; s/^/  /'; done; } > "$SBX/display-metadata.txt"
[ -s "$SBX/display-metadata.txt" ] && { note "Field display metadata (key names only):"; sed 's/^/  /' "$SBX/display-metadata.txt" | tee -a "$REP"; }
if [ "${EXPECT_DISPLAY_METADATA:-0}" = 1 ]; then
  [ "$DISPLAY_MODE" = runtime ] || fail "EXPECT_DISPLAY_METADATA needs SANDBOX_DISPLAY_SETTINGS=runtime"
  if [ -n "$DISPLAY_INI" ] && [[ "$DISPLAY_INI" != *$'\n'* ]] && [ "$DISPLAY_INIS" = "$DISPLAY_INI" ]; then
    pass "display metadata created only in the Field instance directory: ${DISPLAY_INI#$SBX/}"
  else
    fail "display metadata not exactly one file under module_data/field_wallet (found: $(echo $DISPLAY_INIS))"
  fi
  [ ! -e "$PROFILE/field_wallet_ui-display.ini" ] && pass "no override display file" || fail "override display file present in runtime mode"
fi
display_label() {  # STORAGE_PATH -> label on stdout; rc 0 found, 3 none, other unreadable
  local p="$1" r rc=3 alt
  [ -n "$DISPLAY_INI" ] && [[ "$DISPLAY_INI" != *$'\n'* ]] || return 2
  r="$(python3 "$CHECKS" display-label "$DISPLAY_INI" "$p")"; rc=$?
  if [ $rc = 3 ]; then
    alt="$(python3 -c 'import os,sys; print(os.path.realpath(sys.argv[1]))' "$p")"
    [ "$alt" != "$p" ] && { r="$(python3 "$CHECKS" display-label "$DISPLAY_INI" "$alt")"; rc=$?; }
  fi
  printf '%s' "$r"; return $rc
}
while IFS= read -r want; do
  [ -n "$want" ] || continue
  got="$(display_label "${want%%|*}")"; rc=$?
  [ $rc = 0 ] && [ "$got" = "${want#*|}" ] && pass "display label '${want#*|}' stored for ${want%%|*}" ||
    fail "display label for ${want%%|*}: expected '${want#*|}', got '${got}' (rc $rc)"
done <<< "${EXPECT_DISPLAY_LABEL:-}"
while IFS= read -r bad; do
  [ -n "$bad" ] || continue
  got="$(display_label "${bad%%|*}")"; rc=$?
  case $rc in
    0|3) [ "$got" != "${bad#*|}" ] && pass "display label '${bad#*|}' not stored for ${bad%%|*}" || fail "display label '${bad#*|}' leaked into this profile" ;;
    *) [ "${EXPECT_DISPLAY_METADATA:-0}" = 1 ] && fail "display metadata unreadable for the forbidden-label check" || pass "no display metadata in this profile, so no '${bad#*|}'" ;;
  esac
done <<< "${FORBID_DISPLAY_LABEL:-}"
for m in "$PROFILE"/modules/*/manifest.json "$PROFILE"/plugins/*/manifest.json; do
  [ -f "$m" ] && python3 -c 'import json,sys; m=json.load(open(sys.argv[1])); print(m.get("name"), m.get("version"), m.get("type",""))' "$m"
done 2>/dev/null | sort > "$SBX/modules.txt"
note "modules in the profile: $(tr '\n' ';' < "$SBX/modules.txt")"
grep -q '^accounts_ui ' "$SBX/modules.txt" && fail "Accounts is installed in the sandbox (it can sign and relay; not part of this plan)"
if [ "${SANDBOX_TESTNET_SUBMISSION:-0}" = 1 ]; then
  grep -q 'Installing inter-module access policy:' "$LOG" &&
    pass "testnet: Basecamp installed the access policy" || fail "testnet: no access policy installation line in the log"
  python3 "$CHECKS" policy-denials "$LOG" > "$SBX/policy-denials.txt" &&
    pass "testnet: no access-policy denial (no other module tried to reach LEZ Core or Field)" ||
    fail "testnet: access-policy denials: $(tr '\n' ' ' < "$SBX/policy-denials.txt")"
  # Installed in the sandbox profile: must be Field and LEZ Core only.
  python3 "$CHECKS" "${COMPETITOR_CHECK:-lez-competitors}" $(find "$PROFILE/modules" "$PROFILE/plugins" -mindepth 2 -maxdepth 2 -name manifest.json 2>/dev/null) \
      > "$SBX/lez-competitors.txt" &&
    pass "testnet: no module installed in the profile other than Field can reach LEZ Core or Field" ||
    fail "testnet: $(tr '\n' ' ' < "$SBX/lez-competitors.txt")"
  # Bundled with the Basecamp app (cannot be removed): the policy must refuse
  # them, and any attempt shows up as a denial above.
  python3 "$CHECKS" "${COMPETITOR_CHECK:-lez-competitors}" $(find "$APP/Contents" -name manifest.json 2>/dev/null) \
      > "$SBX/lez-competitors-bundled.txt" &&
    pass "testnet: no module bundled with Basecamp declares LEZ Core or Field" ||
    note "testnet: bundled modules refused by the policy: $(tr '\n' ' ' < "$SBX/lez-competitors-bundled.txt")"
  [ -s "$SBX/listeners-seen.txt" ] &&
    fail "testnet: TCP listeners in Basecamp's process tree: $(awk '{print $1, $9}' "$SBX/listeners-seen.txt" | sort -u | tr '\n' ';')" ||
    pass "testnet: no TCP listener in Basecamp's process tree ($checks checks)"
  [ -s "$SBX/operators-seen.txt" ] &&
    fail "testnet: operator client seen while Basecamp ran: $(sort -u "$SBX/operators-seen.txt" | tr '\n' ';')" ||
    pass "testnet: no operator client (logosctl) seen while Basecamp ran ($checks checks)"
  if [ $AUTH_ISSUED = 1 ]; then
    pass "testnet: live isolation checkpoint passed at check $AUTH_FIRST (last renewed at check ${AUTH_LAST:-$AUTH_FIRST})"
  else
    fail "testnet: the live isolation checkpoint never passed; submission was never authorized"
  fi
  if ! monitor_history="$(monitor_access read)"; then
    fail "testnet: verified monitor history unavailable"
  elif printf '%s\n' "$monitor_history" | grep -q 'REVOKED: check'; then
    fail "testnet: authorization revoked during the session: $(printf '%s\n' "$monitor_history" | grep -m1 'REVOKED')"
  elif printf '%s\n' "$monitor_history" | grep -q 'REVOKED:'; then
    pass "testnet: authorization revoked only at the end of the session ($(printf '%s\n' "$monitor_history" | grep -m1 'REVOKED' | cut -d' ' -f3-))"
  else
    fail "testnet: monitor history lacks revocation evidence"
  fi
  wallets_outside="$(find "$SBX" -name storage.json -not -path '*/sessions/*' -not -path "$DROOT/*" 2>/dev/null | sed "s#^$SBX/##")"
  [ -z "$wallets_outside" ] && pass "testnet: every wallet in the sandbox is inside the disposable root" ||
    note "testnet: wallets outside the disposable root (Field refuses to send from them): $(echo $wallets_outside)"
fi
if [ -n "${REPORT_LOG:-}" ]; then
  while IFS= read -r pat; do
    [ -n "$pat" ] || continue
    note "log pattern '$pat': $(grep -cE "$pat" "$LOG") matches"
  done <<< "$REPORT_LOG"
fi
wallets="$(find "$SBX" -name storage.json -not -path '*/sessions/*' 2>/dev/null | sed "s#^$SBX/##")"
[ -n "$wallets" ] && note "wallet storage files (all inside the sandbox): $(echo $wallets)"
changed="$(find "$REALDATA" -newer "$STAMP" -print 2>/dev/null | head -5)"
[ -z "$changed" ] && pass "real Logos data not modified" || fail "real Logos data modified: $(echo $changed)"
changedhome="$(find "$HOME/.lee" "$HOME/.logos_storage" -newer "$STAMP" -print 2>/dev/null | head -3)"
[ -z "$changedhome" ] && pass "real LEZ wallet and storage folders not modified" || fail "real home data modified: $(echo $changedhome)"
mkdir -p "$SBX/prefs-after"
for f in "$PREFS"/*[Ll]ogos*.plist; do
  [ -f "$f" ] || continue; dom="$(basename "$f" .plist)"
  defaults export "$dom" "$SBX/prefs-after/$dom.plist" 2>/dev/null || cp -p "$f" "$SBX/prefs-after/"
done
ALLOWDOM=()
[ "${SANDBOX_CLEAN_ACCOUNT:-0}" = 1 ] && ALLOWDOM=(--allow-domain co.logos.LogosBasecamp --allow-domain '*ExecutionZoneWalletUI*')
python3 "$CHECKS" prefs-diff "$SBX/prefs-before" "$SBX/prefs-after" \
  --allow co.logos.LogosBasecamp:NSOSPLastRootDirectory \
  --allow 'co.logos.LogosBasecamp:NSWindow Frame GoToSheet' \
  --allow 'co.logos.LogosBasecamp:NSWindow Frame NSSpellCheckerSpellingPanel' \
  --allow 'co.logos.LogosBasecamp:NSWindow Frame NSSpellCheckerSubstitutionsPanel2' ${ALLOWDOM[@]+"${ALLOWDOM[@]}"} > "$SBX/prefs-diff.txt"
prc=$?; sed 's/^/  /' "$SBX/prefs-diff.txt" | tee -a "$REP"
[ $prc = 0 ] && pass "shared preferences: no change except the allowlisted AppKit file-dialog and window geometry keys" ||
  fail "shared preferences changed outside the allowlist (originals in $SBX/prefs-before)"
[ -f "$PROFILE/field_wallet_ui-display.ini" ] && note "Field display metadata kept in the sandbox: $PROFILE/field_wallet_ui-display.ini"
[ -n "$DISPLAY_INI_BEFORE" ] && [ "$DISPLAY_INI_BEFORE" = "$(find "$PROFILE/module_data/field_wallet" -name display-metadata.ini -type f -exec shasum -a 256 {} + 2>/dev/null | sort)" ] &&
  note "runtime display metadata unchanged this session"
echo "Log: $LOG"; echo "Report: $REP"
[ $FAILED = 0 ] && echo "SANDBOX CHECKPOINT: PASS" | tee -a "$REP" || echo "SANDBOX CHECKPOINT: FAIL" | tee -a "$REP"
exit $FAILED

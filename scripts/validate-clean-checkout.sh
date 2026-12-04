#!/usr/bin/env bash
# Validate a Field Wallet tester release from a clean checkout.
#
#   scripts/validate-clean-checkout.sh [repo-url] [ref]
#
# Clones <ref> into a fresh temporary directory, builds the release target
# (modules/field_wallet_ui#release), optionally runs the core unit tests
# (VALIDATE_TESTS=1), then starts the app once with a throwaway data folder
# and checks that it loads, stays isolated and does not hot-reload QML from a
# working tree. It never creates a wallet and never sends anything.
# EXPECT_LIFECYCLE (default disposable_validation; "verified" for the
# lifecycle review branch) is the lifecycle mode the app must report.
set -uo pipefail

SCRIPT_DIR="$(cd "$(dirname "$0")" && pwd -P)"
URL="${1:-https://github.com/0xterricola/field-wallet.git}"
REF="${2:-chore/testnet-v04-migration}"
WORK="$(mktemp -d "${TMPDIR:-/tmp}/field-wallet-clean.XXXXXX")"
WORK="$(cd "$WORK" && pwd -P)"   # macOS: /var is a symlink to /private/var
LOG="$WORK/validate.log"
DATA="$WORK/data"
APPLOG="$WORK/app.log"
FAIL=0

say() { printf '%s\n' "$*" | tee -a "$LOG"; }
check() { if eval "$2"; then say "PASS  $1"; else say "FAIL  $1"; FAIL=1; fi; }

say "Field Wallet clean-checkout validation  $(date -u +%FT%TZ)"
say "repo: $URL  ref: $REF"
say "work: $WORK"

if ! git clone --quiet --depth 1 --branch "$REF" "$URL" "$WORK/src" >>"$LOG" 2>&1; then
  say "FAIL  clone (see $LOG)"; exit 1
fi
say "commit: $(git -C "$WORK/src" rev-parse HEAD)"
check "checkout is clean" '[ -z "$(git -C "$WORK/src" status --porcelain)" ]'

say "--- building release target (first build can take a long time)"
if ! nix build "$WORK/src/modules/field_wallet_ui#release" --accept-flake-config \
      -o "$WORK/result" >>"$LOG" 2>&1; then
  say "FAIL  nix build .#release (see $LOG)"; exit 1
fi
say "PASS  nix build .#release -> $(readlink "$WORK/result")"

if [ "${VALIDATE_TESTS:-0}" = 1 ]; then
  say "--- core unit tests"
  if (cd "$WORK/src/modules/field_wallet" &&
      nix build .#unit-tests --accept-flake-config -o "$WORK/result-tests" &&
      for t in "$WORK"/result-tests/bin/*; do "$t" || exit 1; done) >>"$LOG" 2>&1; then
    say "PASS  core unit tests"
  else
    say "FAIL  core unit tests (see $LOG)"; FAIL=1
  fi
fi

say "--- startup smoke test (with decoy QML planted in the data folder)"
# A writable data folder must never supply the UI. Plant decoy views where a
# working-directory or DEV_QML_PATH lookup would find them; each one would
# print a marker if it were ever loaded.
# The launcher only adopts an empty folder or one that already carries the
# disposable marker, so plant the decoys in an existing testnet data folder:
# write the marker first, as a previous launch would have.
mkdir -p "$DATA"
printf 'field-wallet-v04-disposable\n' > "$DATA/.field-wallet-v04-disposable"
mkdir -p "$DATA/qml" "$DATA/src/qml" "$DATA/session/qml"
for decoy in "$DATA/qml" "$DATA/src/qml" "$DATA/session/qml"; do
  cat > "$decoy/FieldWalletView.qml" <<'QML'
import QtQuick
Item { Component.onCompleted: console.log("FIELD-WALLET-DECOY-QML-LOADED") }
QML
done
STAMP="$WORK/before.stamp"; touch "$STAMP"; sleep 1
# Hostile debugging variables: the launcher must drop them, and the release
# host has no QML inspector or debugger to honour them.
FIELD_WALLET_TESTNET_HOME="$DATA" FIELD_WALLET_DIAGNOSTICS=basic QT_FORCE_STDERR_LOGGING=1 \
  QML_INSPECTOR_PORT=3768 QT_QML_DEBUG=1 QML_DEBUG_ARGS=port:3768,block \
  "$WORK/result/bin/field-wallet-testnet" >"$APPLOG" 2>&1 &
APP=$!

loaded=0
for _ in $(seq 1 90); do
  if grep -q 'op=status ok=true' "$APPLOG" 2>/dev/null; then loaded=1; break; fi
  kill -0 "$APP" 2>/dev/null || break
  sleep 1
done

stop_tree() {
  local p="$1"
  for c in $(pgrep -P "$p" 2>/dev/null); do stop_tree "$c"; done
  kill "$p" 2>/dev/null
}

# The running release must expose no network listener (no QML inspector or
# debugger; see docs/SECURITY_ADVISORY_2026-12-QML_INSPECTOR.md). The check
# fails closed: it needs the app process, working lsof with visibility of
# every process in the tree, and definite refusals on loopback and on every
# active interface address.
NOLISTEN="$WORK/no-listeners.txt"
nolisten_rc="not run"
if [ "$loaded" = 1 ]; then
  sleep 3
  bash "$SCRIPT_DIR/check-no-listeners.sh" "$APP" 'logos-standalone-app' 3768 > "$NOLISTEN" 2>&1
  nolisten_rc=$?
  sed 's/^/  /' "$NOLISTEN" | tee -a "$LOG"
fi

# A second instance on the same data folder must refuse every wallet
# operation, not just report status.
APPLOG2="$WORK/app-second.log"
second_refused=0
if [ "$loaded" = 1 ]; then
  FIELD_WALLET_TESTNET_HOME="$DATA" FIELD_WALLET_DIAGNOSTICS=basic QT_FORCE_STDERR_LOGGING=1 \
    "$WORK/result/bin/field-wallet-testnet" >"$APPLOG2" 2>&1 &
  APP2=$!
  for _ in $(seq 1 60); do
    if grep -q 'code=another_instance_running' "$APPLOG2" 2>/dev/null; then second_refused=1; break; fi
    kill -0 "$APP2" 2>/dev/null || break
    sleep 1
  done
  sleep 5   # let the second UI try its follow-up calls
  stop_tree "$APP2"; wait "$APP2" 2>/dev/null
fi

stop_tree "$APP"; wait "$APP" 2>/dev/null

session="$(sed -n 's/^Session directory: "\(.*\)"$/\1/p' "$APPLOG" | head -1)"
check "app started and field_wallet answered status" '[ "$loaded" = 1 ]'
check "field_wallet module loaded" 'grep -q "Module loaded: field_wallet" "$APPLOG"'
check "UI plugin loaded" 'grep -q "Loaded UI plugin" "$APPLOG"'
check "session directory inside the throwaway data folder" 'case "$session" in "$DATA"/*) true ;; *) false ;; esac'
check "no QML hot-reload from a working tree" '! grep -qE "hot-reloading QML|DEV_QML_PATH override|QML hot reload active" "$APPLOG"'
check "decoy QML in the data folder never loaded" '! grep -q "FIELD-WALLET-DECOY-QML-LOADED" "$APPLOG"'
check "UI plugin loaded from the immutable store" 'grep -qE "Loaded UI plugin: \"?/nix/store/" "$APPLOG"'
EXPECT_LIFECYCLE="${EXPECT_LIFECYCLE:-disposable_validation}"
check "lifecycle mode is $EXPECT_LIFECYCLE" 'grep -q "lifecycleMode=$EXPECT_LIFECYCLE" "$APPLOG"'
check "no network listeners (fail-closed inspection of the app process tree)" '[ "$nolisten_rc" = 0 ]'
check "port 3768 refused on loopback and active interfaces" '[ "$nolisten_rc" = 0 ] && grep -q "PASS  127.0.0.1 port 3768 refused" "$NOLISTEN" && ! grep -q "^FAIL" "$NOLISTEN"'
check "testnet marker written" '[ -f "$DATA/.field-wallet-v04-disposable" ]'
check "second instance refused (another_instance_running)" '[ "$second_refused" = 1 ]'
check "second instance completed no wallet operation" '[ -f "$APPLOG2" ] && ! grep -q "\[field_wallet\] field_wallet diag: op=[a-z_]* ok=true" "$APPLOG2"'
real="$HOME/Library/Application Support/Logos"
check "existing Logos user data untouched" '[ ! -d "$real" ] || [ -z "$(find "$real" -newer "$STAMP" -print -quit 2>/dev/null)" ]'

say ""
if [ "$FAIL" = 0 ]; then say "RESULT: PASS"; else say "RESULT: FAIL (app log: $APPLOG)"; fi
command -v pbcopy >/dev/null && LC_CTYPE=UTF-8 pbcopy < "$LOG" && echo "(summary copied to clipboard)"
exit "$FAIL"

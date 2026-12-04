#!/usr/bin/env bash
# Launch Logos Basecamp against a fresh, disposable profile for Field Wallet.
#
#   scripts/basecamp/sandbox.sh [SANDBOX_DIR]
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
#   - Qt preferences on macOS are per user, not per data directory, so they
#     may be shared with the real profile: matching preference files are
#     backed up before launch and any change is reported as a failure.
#   - SANDBOX_DIR must not exist, must not be or contain a symlink, and must
#     not overlap the real Logos data or HOME.
#   - Only the installed LEZ Core module is copied in (to <profile>/modules);
#     no module_data, wallets or keys.
#
# Inspector check (fails closed): the Basecamp binary must not contain QML
# inspector markers; while Basecamp runs, its process must be found, lsof
# must see its open files, it must hold no listener on port 3768, and 3768
# must be refused on loopback and every active interface address. Other
# Basecamp listeners are recorded, not failed. Exit status is nonzero if any
# acceptance check fails.
set -uo pipefail
WT="$(cd "$(dirname "$0")/../.." && pwd -P)"
APP="${BASECAMP_APP:-/Applications/LogosBasecamp.app}"
REALDATA="$HOME/Library/Application Support/Logos"
SBX="${1:-$HOME/.field-wallet-basecamp-p1-$(date +%Y%m%d-%H%M%S)}"
FAILED=0
fail() { echo "FAIL  $*" | tee -a "${REP:-/dev/null}"; FAILED=1; }
pass() { echo "PASS  $*" | tee -a "${REP:-/dev/null}"; }
note() { echo "NOTE  $*" | tee -a "${REP:-/dev/null}"; }
die()  { echo "STOP: $*" >&2; exit 2; }

# --- sandbox path checks (before creating anything) ---
case "$SBX" in /*) ;; *) die "SANDBOX_DIR must be absolute" ;; esac
[ -e "$SBX" ] || [ -L "$SBX" ] && die "sandbox path already exists: $SBX"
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
pgrep -f "$EXE" >/dev/null && die "quit the running Basecamp first"
for t in lsof pgrep python3 strings shasum; do command -v "$t" >/dev/null || die "required tool unavailable: $t"; done

mkdir -m 700 "$SBX" || die "cannot create $SBX"
PROFILE="$SBX/profile"; mkdir -p "$PROFILE/modules" "$SBX/home" "$SBX/lee-home"
REP="$SBX/report.txt"; LOG="$SBX/basecamp.log"; : > "$REP"
echo "Sandbox: $SBX" | tee -a "$REP"
echo "Basecamp: $(/usr/libexec/PlistBuddy -c 'Print :CFBundleShortVersionString' "$APP/Contents/Info.plist" 2>/dev/null) ($EXE)" | tee -a "$REP"

# --user-dir support in the installed binary (--help prints and exits).
HOME="$SBX/home" "$EXE" --help > "$SBX/help.txt" 2>&1 &
hp=$!; for _ in $(seq 1 20); do kill -0 $hp 2>/dev/null || break; sleep 0.5; done; kill $hp 2>/dev/null
grep -q -- '--user-dir' "$SBX/help.txt" && pass "installed Basecamp supports --user-dir" ||
  { fail "installed Basecamp --help does not list --user-dir"; exit 1; }

# Static inspector check on the Basecamp executable and its bundle.
if grep -a -l -E 'QmlInspector|QML_INSPECTOR_PORT|InspectorServer' "$EXE" >/dev/null 2>&1; then
  fail "Basecamp executable contains QML inspector markers"
else
  hits="$(grep -a -r -l -E 'QmlInspector|QML_INSPECTOR_PORT|InspectorServer' "$APP/Contents" 2>/dev/null | head -3)"
  [ -z "$hits" ] && pass "no QML inspector markers in the Basecamp bundle" || fail "inspector markers in: $hits"
fi

# Stage LEZ Core into the selected profile.
src="$(ls -d "$REALDATA"/*/modules/lez_core 2>/dev/null | head -1)"
if [ -n "$src" ] && [ -f "$src/manifest.json" ]; then
  cp -R "$src" "$PROFILE/modules/lez_core"
  pass "LEZ Core $(python3 -c 'import json,sys; print(json.load(open(sys.argv[1])).get("version"))' "$src/manifest.json") staged in $PROFILE/modules (from $(dirname "$(dirname "$src")"))"
else
  fail "no installed lez_core found under $REALDATA/*/modules"
fi

# Qt preferences: back up per-user Logos preference files.
PREFS="$HOME/Library/Preferences"
mkdir -p "$SBX/prefs-before"
prefsum() { for f in "$PREFS"/*[Ll]ogos*.plist; do [ -f "$f" ] && echo "$(shasum -a 256 "$f" | cut -d' ' -f1) $(basename "$f")"; done | sort; }
for f in "$PREFS"/*[Ll]ogos*.plist; do [ -f "$f" ] && cp -p "$f" "$SBX/prefs-before/"; done
prefsum > "$SBX/prefs-before.sha256"
note "Logos preference files before launch: $(cut -d' ' -f2 "$SBX/prefs-before.sha256" | tr '\n' ' ')"

STAMP="$SBX/.stamp"; touch "$STAMP"; sleep 1

# --- launch ---
env HOME="$SBX/home" LOGOS_USER_DIR="$PROFILE" LEE_WALLET_HOME_DIR="$SBX/lee-home" \
    FIELD_WALLET_DIAGNOSTICS=basic \
    "$EXE" --user-dir "$PROFILE" > "$LOG" 2>&1 &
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
  echo ">>> Basecamp is running on the sandbox profile. Install, core first:"
  echo "      $WT/.basecamp-out/field_wallet.lgx"
  echo "      $WT/.basecamp-out/field_wallet_ui.lgx"
  echo "    then open Field Wallet (no wallet creation), and quit Basecamp."
else
  fail "effective data directory '${base:-unknown}' is not $PROFILE; stopping Basecamp"
  kill $BC 2>/dev/null; sleep 2; kill -9 $BC 2>/dev/null
fi

# --- fail-closed inspector check while Basecamp runs ---
tree() { echo "$1"; local c; for c in $(pgrep -P "$1" 2>/dev/null); do tree "$c"; done; }
ifaddrs() { ifconfig 2>/dev/null | awk '/^[a-z0-9]+:/{u=($0~/UP/&&$0!~/LOOPBACK/)} u&&$1=="inet"{print $2} u&&$1=="inet6"&&$2!~/^fe80/{sub(/%.*/,"",$2);print $2}'; }
probe() { python3 - "$1" 3768 <<'PY'
import socket, sys
h, p = sys.argv[1], int(sys.argv[2]); s = socket.socket(socket.AF_INET6 if ":" in h else socket.AF_INET); s.settimeout(3)
try: s.connect((h, p)); print("open")
except ConnectionRefusedError: print("refused")
except Exception as e: print("error:" + type(e).__name__)
finally: s.close()
PY
}
checks=0; insp_fail=0; visible=0
while kill -0 $BC 2>/dev/null; do
  pids="$(tree $BC | tr '\n' ',' | sed 's/,$//')"
  if "$(command -v lsof)" -nP -w -a -p "$pids" -F p 2>"$SBX/lsof.err" | grep -qx "p$BC" && [ ! -s "$SBX/lsof.err" ]; then
    visible=1
  else
    insp_fail=1; echo "$(date +%T) lsof cannot see Basecamp: $(cat "$SBX/lsof.err")" >> "$SBX/inspector.txt"
  fi
  out="$(lsof -nP -w -a -p "$pids" -iTCP:3768 -sTCP:LISTEN 2>&1)"; rc=$?
  if [ $rc = 0 ] && [ -n "$out" ]; then insp_fail=1; echo "$(date +%T) LISTEN 3768: $out" >> "$SBX/inspector.txt"
  elif [ $rc != 1 ] || [ -n "$out" ]; then insp_fail=1; echo "$(date +%T) lsof error rc=$rc: $out" >> "$SBX/inspector.txt"; fi
  for a in 127.0.0.1 ::1 $(ifaddrs); do
    r="$(probe "$a")"; [ "$r" = refused ] || { insp_fail=1; echo "$(date +%T) $a:3768 $r" >> "$SBX/inspector.txt"; }
  done
  lsof -nP -w -a -p "$pids" -iTCP -sTCP:LISTEN 2>/dev/null | tail -n +2 >> "$SBX/listeners-seen.txt"
  checks=$((checks + 1)); sleep 5
done
wait $BC 2>/dev/null

echo; echo "=== results" | tee -a "$REP"
grep -m1 '^LogosBasecamp version' "$LOG" | sed 's/^/  /' | tee -a "$REP"
if [ $checks -gt 0 ] && [ $visible = 1 ] && [ $insp_fail = 0 ]; then
  pass "inspector port 3768: $checks checks, Basecamp visible to lsof, no listener, refused on loopback and all interfaces"
else
  fail "inspector check (checks=$checks visible=$visible; see $SBX/inspector.txt)"
fi
[ -s "$SBX/listeners-seen.txt" ] && note "other Basecamp TCP listeners (recorded, not failed): $(awk '{print $1, $9}' "$SBX/listeners-seen.txt" | sort -u | tr '\n' ';')"
lc() { grep -qE "$2" "$LOG" && pass "$1" || fail "$1"; }
lc "lez_core loaded" 'Module loaded: lez_core'
lc "field_wallet core loaded" 'Module loaded: field_wallet( |$)'
lc "field_wallet_ui loaded in Basecamp" 'Successfully loaded UI module: "field_wallet_ui"'
lc "Basecamp sandboxed the Field UI" 'Sandbox configured for plugin=field_wallet_ui'
lc "field_wallet backend answered status" 'op=status ok=true'
lc "Field installed in the sandbox profile" "install=\"?$PROFILE/plugins/field_wallet_ui"
! grep -q 'QmlInspector' "$LOG" && pass "no QmlInspector log line" || fail "QmlInspector in Basecamp log"
changed="$(find "$REALDATA" -newer "$STAMP" -print 2>/dev/null | head -5)"
[ -z "$changed" ] && pass "real Logos data not modified" || fail "real Logos data modified: $(echo $changed)"
changedhome="$(find "$HOME/.lee" "$HOME/.logos_storage" -newer "$STAMP" -print 2>/dev/null | head -3)"
[ -z "$changedhome" ] && pass "real LEZ wallet and storage folders not modified" || fail "real home data modified: $(echo $changedhome)"
prefsum > "$SBX/prefs-after.sha256"
if cmp -s "$SBX/prefs-before.sha256" "$SBX/prefs-after.sha256"; then
  pass "shared Qt preference files unchanged"
else
  fail "Qt preferences changed outside the sandbox (shared despite --user-dir); originals in $SBX/prefs-before"
  diff "$SBX/prefs-before.sha256" "$SBX/prefs-after.sha256" | sed 's/^/  /' | tee -a "$REP"
fi
echo "Log: $LOG"; echo "Report: $REP"
[ $FAILED = 0 ] && echo "SANDBOX CHECKPOINT: PASS" | tee -a "$REP" || echo "SANDBOX CHECKPOINT: FAIL" | tee -a "$REP"
exit $FAILED

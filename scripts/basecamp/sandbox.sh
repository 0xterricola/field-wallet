#!/usr/bin/env bash
# Launch Logos Basecamp against a disposable profile for Field Wallet testing.
#
#   scripts/basecamp/sandbox.sh [SANDBOX_DIR]
#
# Basecamp keeps its data under $HOME/Library/Application Support/Logos, so
# running it with HOME set to a fresh folder isolates every module, plugin,
# wallet and setting from the real profile (the approach of the earlier
# working Field-in-Basecamp test). The installed LEZ Core module is copied
# (read-only source) into the sandbox so Field's dependency resolves without
# touching the real profile. No module_data, wallets or keys are copied.
#
# While Basecamp runs, port 3768 (QML inspector) is polled; it must never
# listen. After Basecamp quits, the log is checked for Field loading and the
# real profile is checked for modifications.
set -uo pipefail
WT="$(cd "$(dirname "$0")/../.." && pwd -P)"
APP="${BASECAMP_APP:-/Applications/LogosBasecamp.app}"
REAL="$HOME/Library/Application Support/Logos"
SBX="${1:-$HOME/.field-wallet-basecamp-p1-$(date +%Y%m%d-%H%M%S)}"
case "$SBX" in /*) ;; *) echo "SANDBOX_DIR must be absolute"; exit 64 ;; esac
[ "$SBX" = "$HOME" ] && { echo "refusing to use the real HOME"; exit 64; }
EXE="$APP/Contents/MacOS/$(/usr/libexec/PlistBuddy -c 'Print :CFBundleExecutable' "$APP/Contents/Info.plist")"
[ -x "$EXE" ] || { echo "Basecamp executable not found: $EXE"; exit 1; }
if pgrep -f "$EXE" >/dev/null; then echo "Quit the running Basecamp first."; exit 1; fi

mkdir -p "$SBX"; LOG="$SBX/basecamp.log"; REP="$SBX/report.txt"; : > "$REP"
say() { printf '%s\n' "$*" | tee -a "$REP"; }

# Copy the installed LEZ Core into the matching sandbox profile.
src="$(ls -d "$REAL"/*/modules/lez_core 2>/dev/null | head -1)"
if [ -n "$src" ]; then
  prof="$(basename "$(dirname "$(dirname "$src")")")"
  dst="$SBX/Library/Application Support/Logos/$prof/modules"
  mkdir -p "$dst"; [ -d "$dst/lez_core" ] || cp -R "$src" "$dst/"
  say "LEZ Core copied from profile '$prof' ($(python3 -c 'import json,sys; print(json.load(open(sys.argv[1])).get("version"))' "$src/manifest.json" 2>/dev/null))"
else
  say "NOTE  no installed lez_core found in the real profile; install LEZ Core in the sandbox"
fi

STAMP="$SBX/.real-profile-stamp"; touch "$STAMP"; sleep 1
say "Sandbox HOME: $SBX"
say "Install in Basecamp's Package Manager (local file), core first:"
say "  $WT/.basecamp-out/field_wallet.lgx"
say "  $WT/.basecamp-out/field_wallet_ui.lgx"
say "Then open Field Wallet, check it, and quit Basecamp to finish."

HOME="$SBX" FIELD_WALLET_DIAGNOSTICS=basic "$EXE" > "$LOG" 2>&1 &
BC=$!
seen3768=no
while kill -0 "$BC" 2>/dev/null; do
  if lsof -nP -iTCP:3768 -sTCP:LISTEN >/dev/null 2>&1; then seen3768=yes; lsof -nP -iTCP:3768 -sTCP:LISTEN >> "$SBX/port3768.txt"; fi
  sleep 3
done
wait "$BC" 2>/dev/null

say ""; say "=== results"
grep -m1 '^LogosBasecamp version' "$LOG" | sed 's/^/  /' | tee -a "$REP" >/dev/null
grep -m1 'Base data directory' "$LOG" | sed 's/^/  /' | tee -a "$REP" >/dev/null
chk() { if grep -qE "$2" "$LOG"; then say "PASS  $1"; else say "FAIL  $1"; fi; }
chk "lez_core loaded" 'Module loaded: lez_core'
chk "field_wallet core loaded" 'Module loaded: field_wallet$|Module loaded: field_wallet[^_]'
chk "field_wallet_ui loaded in Basecamp" 'Successfully loaded UI module: "field_wallet_ui"'
chk "Field UI sandboxed by Basecamp" 'Sandbox configured for plugin=field_wallet_ui'
chk "field_wallet backend answered status" 'op=status ok=true'
[ "$seen3768" = no ] && say "PASS  port 3768 never listened while Basecamp ran" || say "FAIL  port 3768 listened (see $SBX/port3768.txt)"
grep -nE 'field_wallet.*(error|fail|refus|code=)|Failed to load.*field|QmlInspector' "$LOG" | head -20 | sed 's/^/  log: /' | tee -a "$REP" >/dev/null
changed="$(find "$REAL" -newer "$STAMP" -print 2>/dev/null | head -5)"
[ -z "$changed" ] && say "PASS  real Logos profile not modified" || { say "FAIL  real Logos profile modified:"; echo "$changed" | sed 's/^/  /' | tee -a "$REP"; }
say "Log: $LOG"; say "Report: $REP"

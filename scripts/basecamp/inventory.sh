#!/usr/bin/env bash
# Read-only inventory of an installed Logos Basecamp (macOS).
#
#   scripts/basecamp/inventory.sh [OUT_DIR] [PROFILE_HOME]
#
# Records the Basecamp app version and build commits, and the manifests and
# metadata of installed modules and UI plugins (including LEZ Core and the
# JSON-RPC Bridge). Copies JSON/INI configuration only: never module_data,
# wallet files, keys or storage. PROFILE_HOME defaults to $HOME.
set -uo pipefail
OUT="${1:-$PWD/basecamp-inventory-$(date +%Y%m%dT%H%M%S)}"
PH="${2:-$HOME}"
APP="${BASECAMP_APP:-/Applications/LogosBasecamp.app}"
mkdir -p "$OUT"; R="$OUT/inventory.txt"; : > "$R"
say() { printf '%s\n' "$*" | tee -a "$R"; }

say "=== Basecamp app: $APP"
if [ -d "$APP" ]; then
  for k in CFBundleShortVersionString CFBundleVersion CFBundleIdentifier; do
    say "$k: $(/usr/libexec/PlistBuddy -c "Print :$k" "$APP/Contents/Info.plist" 2>/dev/null)"
  done
  BIN="$APP/Contents/MacOS/$(/usr/libexec/PlistBuddy -c 'Print :CFBundleExecutable' "$APP/Contents/Info.plist" 2>/dev/null)"
  say "executable: $BIN"
  # Build commits are embedded as plain strings; no launch needed.
  strings "$BIN" 2>/dev/null | grep -E '^(logos|nix-bundle)-[a-z0-9-]+ [0-9a-f]{40}$' | sort -u | sed 's/^/  /' | tee -a "$R" >/dev/null
  ls "$APP/Contents/Frameworks" 2>/dev/null | grep -iE 'qt|logos' | head -40 > "$OUT/frameworks.txt"
  say "bundled modules in app:"; find "$APP/Contents" -name manifest.json -o -name metadata.json 2>/dev/null | sed "s#^$APP/##;s/^/  /" | tee -a "$R" >/dev/null
  find "$APP/Contents" \( -name manifest.json -o -name metadata.json \) -print0 2>/dev/null |
    while IFS= read -r -d '' f; do d="$OUT/app/$(dirname "${f#$APP/}")"; mkdir -p "$d"; cp "$f" "$d/"; done
else
  say "MISSING: $APP"
fi

say ""; say "=== Profiles under $PH/Library/Application Support/Logos"
BASE="$PH/Library/Application Support/Logos"
find "$BASE" -maxdepth 1 -mindepth 1 -type d 2>/dev/null | sed 's/^/  /' | tee -a "$R" >/dev/null
for prof in "$BASE"/*/; do
  [ -d "$prof/modules" ] || [ -d "$prof/plugins" ] || continue
  name="$(basename "$prof")"; say ""; say "--- profile $name"
  for kind in modules plugins; do
    for m in "$prof/$kind"/*/; do
      [ -d "$m" ] || continue
      mn="$(basename "$m")"; dst="$OUT/profiles/$name/$kind/$mn"; mkdir -p "$dst"
      for f in manifest.json metadata.json .lgpm-source; do [ -f "$m/$f" ] && cp "$m/$f" "$dst/"; done
      python3 - "$m" "$kind" <<'PY' | tee -a "$R"
import json, os, sys
m, kind = sys.argv[1], sys.argv[2]
def load(n):
    try: return json.load(open(os.path.join(m, n)))
    except Exception: return {}
man, meta = load("manifest.json"), load("metadata.json")
src = ""
try: src = open(os.path.join(m, ".lgpm-source")).read().strip()
except Exception: pass
d = man or meta
print(f"  {kind}/{os.path.basename(m.rstrip('/'))}: version={d.get('version')} type={d.get('type')} "
      f"manifest={man.get('manifestVersion')} deps={d.get('dependencies')} main={d.get('main')} source={src or '-'}")
h = man.get("hashes", {})
if h: print(f"      hashes.root={h.get('root')} variants={ {k:v for k,v in h.items() if k.startswith('variants/')} }")
PY
    done
  done
  # Repository and settings files only (no module data).
  find "$prof" -maxdepth 1 -type f \( -name '*.ini' -o -name '*.json' \) -print0 2>/dev/null |
    while IFS= read -r -d '' f; do mkdir -p "$OUT/profiles/$name"; cp "$f" "$OUT/profiles/$name/"; done
  say "  module_data entries (names only): $(ls "$prof/module_data" 2>/dev/null | tr '\n' ' ')"
done

say ""; say "=== LEZ Core binary"
for d in "$BASE"/*/modules/lez_core; do
  [ -d "$d" ] || continue
  find "$d" -name '*.dylib' -maxdepth 3 | while read -r lib; do
    say "  $lib"; say "    sha256 $(shasum -a 256 "$lib" | cut -d' ' -f1)"
    otool -L "$lib" 2>/dev/null | tail -n +2 | grep -v '/usr/lib\|/System' | sed 's/^/    dep /' | tee -a "$R" >/dev/null
    strings "$lib" 2>/dev/null | grep -oE 'logos-execution-zone[^ ]{0,60}|v0\.4\.[0-9]+|[0-9a-f]{40}' | sort -u | head -8 | sed 's/^/    str /' | tee -a "$R" >/dev/null
  done
done

say ""; say "=== port 3768"
lsof -nP -iTCP:3768 -sTCP:LISTEN 2>&1 | sed 's/^/  /' | tee -a "$R" >/dev/null || true
lsof -nP -iTCP:3768 -sTCP:LISTEN >/dev/null 2>&1 && say "  LISTENING" || say "  no listener on 3768"
say ""; say "Inventory written to $OUT"

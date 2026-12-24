#!/usr/bin/env bash
# Post-build checks for one Basecamp package (.lgx).
#
#   scripts/basecamp/check-lgx.sh NAME LGX PLUGIN VARIANT WORK_DIR
#
# Checks that the archive lists and extracts, that the variant holds PLUGIN,
# that a readable manifest.json names NAME, that every library carries no
# /nix/store reference (portable), that no QML inspector code is present, and
# that nothing in it comes from the local-devnet demo build (any package, any
# file, whatever it is named: devnet-marker-scan.sh). The four catalog modules
# (field_wallet, field_wallet_ui, testimonial, testimonial_ui) must also carry Field's license texts and
# third-party notices in variants/VARIANT/notices/, byte-identical to the
# canonical files (scripts/release/check-notices.sh, scripts/release/release-notices.nix).
# A missing input, an empty extraction, a missing tool or a tool error is a
# failure: no check passes because it found nothing to inspect.
# Prints one PASS/FAIL line per check; exits 0 only when every check passed.
#
# OTOOL names the library inspector (default: otool, macOS). Tests set it.
set -uo pipefail

[ "$#" = 5 ] || { echo "usage: $0 NAME LGX PLUGIN VARIANT WORK_DIR" >&2; exit 2; }
NAME="$1" LGX="$2" PLUGIN="$3" VARIANT="$4" WORK="$5"
OTOOL="${OTOOL:-otool}"
FAILED=0
pass() { printf 'PASS  %s\n' "$*"; }
fail() { printf 'FAIL  %s\n' "$*"; FAILED=1; }
stop() { fail "$*"; exit 1; }

[ -n "$NAME" ] && [ -n "$PLUGIN" ] && [ -n "$VARIANT" ] || stop "$NAME: missing argument"
[ -f "$LGX" ] && [ -s "$LGX" ] || stop "$NAME: package missing or empty"
mkdir -p "$WORK" || stop "$NAME: work folder unusable"

list="$WORK/contents-$NAME.txt"
tar -tzf "$LGX" > "$list" 2>/dev/null || stop "$NAME: cannot list archive"
[ -s "$list" ] || stop "$NAME: archive is empty"
if grep -qx -E "(\./)?variants/$VARIANT/$PLUGIN" "$list"; then
  pass "$NAME: variants/$VARIANT/$PLUGIN present"
else
  fail "$NAME: variants/$VARIANT/$PLUGIN missing"
fi

x="$WORK/extract-$NAME"
rm -rf "$x" && mkdir -p "$x" || stop "$NAME: cannot prepare $x"
tar -xzf "$LGX" -C "$x" 2>/dev/null || stop "$NAME: cannot extract archive"
[ -s "$x/variants/$VARIANT/$PLUGIN" ] || stop "$NAME: extracted variant plugin missing or empty"
bash "$(dirname "$0")/devnet-marker-scan.sh" "$x" > "$WORK/devnet-scan-$NAME.txt" 2>&1
case $? in
  0) pass "$NAME: no local-devnet marker in the package" ;;
  1) stop "$NAME: local-devnet build cannot be a release candidate" ;;
  *) stop "$NAME: local-devnet scan failed" ;;
esac

man="$x/manifest.json"
if [ ! -s "$man" ]; then
  fail "$NAME: manifest.json missing"
elif python3 - "$man" "$NAME" <<'PY'
import json, sys
try:
    m = json.load(open(sys.argv[1]))
except Exception as e:
    sys.exit(f"unreadable manifest: {e}")
if m.get("name") != sys.argv[2] or not m.get("version"):
    sys.exit(f"manifest names {m.get('name')!r} version {m.get('version')!r}")
if sys.argv[2] in {"field_wallet", "field_wallet_ui", "testimonial", "testimonial_ui"}:
    if m.get("author") != "lns:terricola":
        sys.exit("catalog module must declare lns:terricola as author")
print(f"      manifest: name={m.get('name')} version={m.get('version')} type={m.get('type')} "
      f"manifestVersion={m.get('manifestVersion')} deps={m.get('dependencies')} main={m.get('main')}")
PY
then
  pass "$NAME: manifest readable"
else
  fail "$NAME: manifest unreadable or names another package"
fi

libs="$(find "$x" -type f \( -name '*.dylib' -o -name '*.so' \))" || stop "$NAME: library scan failed"
if [ -z "$libs" ]; then
  fail "$NAME: no libraries found to check portability"
elif ! command -v "$OTOOL" >/dev/null 2>&1; then
  fail "$NAME: $OTOOL not available, portability unchecked"
else
  refs=0; tool_ok=1
  while IFS= read -r lib; do
    if ! out="$("$OTOOL" -L "$lib" 2>&1)"; then
      tool_ok=0; fail "$NAME: $OTOOL failed on $(basename "$lib")"; break
    fi
    n="$(printf '%s\n' "$out" | grep -c '/nix/store')"
    refs=$((refs + n))
  done <<< "$libs"
  if [ "$tool_ok" = 1 ]; then
    if [ "$refs" = 0 ]; then pass "$NAME: no /nix/store library references (portable)"
    else fail "$NAME: $refs /nix/store library references"; fi
  fi
fi

case "$NAME" in
  field_wallet|field_wallet_ui|testimonial|testimonial_ui)
    bash "$(dirname "$0")/../release/check-notices.sh" "$x/variants/$VARIANT/notices" "$NAME" \
      || fail "$NAME: release notices incomplete"
    ;;
esac

grep -a -r -l -E 'QmlInspector|QML_INSPECTOR_PORT|InspectorServer' "$x" >/dev/null 2>&1
case $? in
  0) fail "$NAME: inspector markers in package" ;;
  1) pass "$NAME: no inspector markers" ;;
  *) fail "$NAME: inspector scan failed" ;;
esac

exit "$FAILED"

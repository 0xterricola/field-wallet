#!/usr/bin/env bash
# TEST ONLY. Build the field_b1_probe validation module as a portable LGX for
# the B6 native regression (bc5.sh). Never part of a release, catalog or Field
# dependency: the package goes to .basecamp-out/test-only/, which package.sh and
# the release workflow never read.
#
#   scripts/basecamp/build-b1-probe.sh
#
# Rebuilds only when the probe's sources changed since the last build (their
# sha256 is kept beside the package). Field itself is never rebuilt: the probe
# reads Field's interface from a committed copy of its LIDL contract
# (field_b1_probe/lidl/field_wallet.lidl) and LEZ Core's from the same pinned
# input Field uses. Prints "PROBE OK: <path>" and exits 0 on success.
set -uo pipefail
WT="$(cd "$(dirname "$0")/../.." && pwd -P)"
SRC="$WT/scripts/basecamp/field_b1_probe"
OUT="$WT/.basecamp-out/test-only"; mkdir -p "$OUT"
PKG="$OUT/field_b1_probe.lgx"; R="$OUT/build-b1-probe.txt"; : > "$R"
say() { printf '%s\n' "$*" | tee -a "$R"; }
FAIL=0; fail() { say "FAIL  $*"; FAIL=1; }; ok() { say "PASS  $*"; }
VARIANT="${VARIANT:-darwin-arm64}"
LGX="${LGX_REF:-github:logos-co/logos-package/4bdd9041ebfbd06c2b22134afdcd27fce8a43f3c}#lgx"

srcsum="$(cd "$SRC" && find . -type f -not -path './tests/*' -not -name '*.lgx' | LC_ALL=C sort | xargs shasum -a 256 | shasum -a 256 | cut -c1-64)"
if [ -f "$PKG" ] && [ "$(cat "$PKG.src-sha256" 2>/dev/null)" = "$srcsum" ]; then
  ok "reusing $PKG (sources unchanged, $srcsum)"
else
  command -v nix >/dev/null || { say "STOP: nix is required to build the test probe"; exit 1; }
  rm -f "$PKG" "$PKG.src-sha256"
  # path: flake reference, so the (possibly uncommitted) test sources are used as they are.
  ( nix build "path:$SRC#lgx-portable" -L --accept-flake-config -o "$OUT/result-field_b1_probe" ) > "$OUT/build-field_b1_probe.log" 2>&1 ||
    { say "STOP: probe build failed (see $OUT/build-field_b1_probe.log)"; exit 1; }
  lgx="$(find -L "$OUT/result-field_b1_probe" -name '*.lgx' | head -1)"
  [ -n "$lgx" ] || { say "STOP: no .lgx in the probe build output"; exit 1; }
  cp -f "$lgx" "$PKG"; chmod u+w "$PKG"
  printf '%s\n' "$srcsum" > "$PKG.src-sha256"
  ok "built $PKG ($srcsum)"
fi
nix run "$LGX" --accept-flake-config -- verify "$PKG" > "$OUT/verify-field_b1_probe.log" 2>&1 && ok "lgx verify" || fail "lgx verify (see $OUT/verify-field_b1_probe.log)"
list="$(tar -tzf "$PKG" 2>/dev/null)" || { say "STOP: cannot list $PKG"; exit 1; }
grep -q "variants/$VARIANT/field_b1_probe_plugin" <<< "$list" && ok "variants/$VARIANT plugin present" || fail "variants/$VARIANT plugin missing"
x="$OUT/extract-field_b1_probe"; rm -rf "$x"; mkdir -p "$x"; tar -xzf "$PKG" -C "$x"
python3 - "$x/manifest.json" <<'PY' | tee -a "$R"
import json, sys
m = json.load(open(sys.argv[1]))
ok = (m.get("name") == "field_b1_probe" and m.get("type") == "core"
      and str(m.get("version", "")).endswith("-test")
      and sorted(m.get("dependencies", [])) == ["field_wallet", "lez_core"])
print(("PASS  " if ok else "FAIL  ") + "manifest: name=%s type=%s version=%s deps=%s" %
      (m.get("name"), m.get("type"), m.get("version"), m.get("dependencies")))
sys.exit(0 if ok else 1)
PY
[ "${PIPESTATUS[0]}" = 0 ] || FAIL=1
refs="$(find "$x" -type f \( -name '*.dylib' -o -name '*.so' \) -exec otool -L {} \; 2>/dev/null | grep -c '/nix/store' || true)"
[ "$refs" = 0 ] && ok "no /nix/store library references (portable)" || fail "$refs /nix/store library references"
grep -a -r -l -E 'QmlInspector|QML_INSPECTOR_PORT|InspectorServer' "$x" >/dev/null 2>&1 && fail "inspector markers in package" || ok "no inspector markers"
[ "$FAIL" = 0 ] && say "PROBE OK: $PKG" || say "PROBE PACKAGE CHECKS FAILED"
exit "$FAIL"

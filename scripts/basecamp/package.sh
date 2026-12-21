#!/usr/bin/env bash
# Build and verify portable Basecamp packages (.lgx) for both Field modules.
#
#   scripts/basecamp/package.sh [OUT_DIR]
#
# Same procedure as Observer: each module flake's `lgx-portable` output, then
# `lgx verify`, a content listing, and checks that the variant contains the
# plugin, carries no /nix/store references (portable) and contains no QML
# inspector code. Writes field_wallet.lgx and field_wallet_ui.lgx to OUT_DIR.
set -uo pipefail
WT="$(cd "$(dirname "$0")/../.." && pwd -P)"
OUT="${1:-$WT/.basecamp-out}"; mkdir -p "$OUT"
R="$OUT/package-report.txt"; : > "$R"
say() { printf '%s\n' "$*" | tee -a "$R"; }
FAIL=0; fail() { say "FAIL  $*"; FAIL=1; }; ok() { say "PASS  $*"; }
VARIANT="${VARIANT:-darwin-arm64}"
# LGX_REF pins the lgx tool (the release workflow sets it); unset, the latest.

build() {  # build MODULE_DIR NAME PLUGIN
  local dir="$1" name="$2" plugin="$3"
  say ""; say "=== $name ($dir#lgx-portable)"
  ( cd "$WT/$dir" && nix build '.#lgx-portable' -L --accept-flake-config -o "$OUT/result-$name" ) > "$OUT/build-$name.log" 2>&1 ||
    { fail "$name build (see $OUT/build-$name.log)"; return; }
  local lgx; lgx="$(find -L "$OUT/result-$name" -name '*.lgx' | head -1)"
  [ -n "$lgx" ] || { fail "$name: no .lgx in build output"; return; }
  cp -f "$lgx" "$OUT/$name.lgx"; chmod u+w "$OUT/$name.lgx"
  ok "$name built: $(basename "$lgx") ($(du -h "$OUT/$name.lgx" | cut -f1)), sha256 $(shasum -a 256 "$OUT/$name.lgx" | cut -d' ' -f1)"
  nix run "${LGX_REF:-github:logos-co/logos-package}#lgx" --accept-flake-config -- verify "$OUT/$name.lgx" > "$OUT/verify-$name.log" 2>&1 &&
    ok "$name: lgx verify" || fail "$name: lgx verify (see $OUT/verify-$name.log)"
  if bash "$WT/scripts/basecamp/check-lgx.sh" "$name" "$OUT/$name.lgx" "$plugin" "$VARIANT" "$OUT" | tee -a "$R"; then
    :
  else
    fail "$name: post-build package checks failed"
  fi
}

build modules/field_wallet field_wallet field_wallet_plugin.dylib
build modules/field_wallet_ui field_wallet_ui field_wallet_ui_plugin.dylib
say ""; [ "$FAIL" = 0 ] && say "PACKAGES OK: $OUT/field_wallet.lgx $OUT/field_wallet_ui.lgx" || say "PACKAGING FAILED"
exit "$FAIL"

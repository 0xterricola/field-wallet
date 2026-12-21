#!/usr/bin/env bash
# Build and verify portable Basecamp packages (.lgx) for both Field modules.
#
#   scripts/basecamp/package.sh [OUT_DIR]
#
# Same procedure as Observer: each module flake's `lgx-portable` output, then
# `lgx verify`, a content listing, and checks that the variant contains the
# plugin, carries no /nix/store references (portable) and contains no QML
# inspector code. Writes field_wallet.lgx and field_wallet_ui.lgx to OUT_DIR.
set -euo pipefail
WT="$(cd "$(dirname "$0")/../.." && pwd -P)"
REV="$(git -C "$WT" rev-parse HEAD)" || exit 1
if [ -n "$(git -C "$WT" status --porcelain -- modules)" ]; then
  echo "FAIL: module sources must match the committed revision" >&2
  exit 1
fi
ROOT="$(python3 -c 'import pathlib,sys; print("git+" + pathlib.Path(sys.argv[1]).as_uri())' "$WT")?rev=$REV"
OUT="${1:-$WT/.basecamp-out}"; mkdir -p "$OUT"
OUT="$(cd "$OUT" && pwd -P)" || exit 1
R="$OUT/package-report.txt"; : > "$R"
say() { printf '%s\n' "$*" | tee -a "$R"; }
fail() { say "FAIL  $*"; exit 1; }
fail_status() { local status="$1"; shift; say "FAIL  $* (exit $status)"; exit "$status"; }
ok() { say "PASS  $*"; }
VARIANT="${VARIANT:-darwin-arm64}"
# Use the same pinned verification tool locally and in CI.
LGX_REF="${LGX_REF:-github:logos-co/logos-package/4bdd9041ebfbd06c2b22134afdcd27fce8a43f3c}"
say "Source revision: $REV"

build() {  # build MODULE_DIR NAME PLUGIN
  local dir="$1" name="$2" plugin="$3"
  say ""; say "=== $name ($dir#lgx-portable)"
  if nix build "$ROOT&dir=$dir#lgx-portable" \
    --no-update-lock-file --no-write-lock-file \
    -L --accept-flake-config -o "$OUT/result-$name" > "$OUT/build-$name.log" 2>&1; then :; else
    fail_status "$?" "$name build (see $OUT/build-$name.log)"
  fi
  local lgx; lgx="$(find -L "$OUT/result-$name" -name '*.lgx' -print -quit)"
  [ -n "$lgx" ] || { fail "$name: no .lgx in build output"; return; }
  cp -f "$lgx" "$OUT/$name.lgx"; chmod u+w "$OUT/$name.lgx"
  ok "$name built: $(basename "$lgx") ($(du -h "$OUT/$name.lgx" | cut -f1)), sha256 $(shasum -a 256 "$OUT/$name.lgx" | cut -d' ' -f1)"
  if nix run "${LGX_REF}#lgx" --accept-flake-config -- verify "$OUT/$name.lgx" > "$OUT/verify-$name.log" 2>&1; then
    ok "$name: lgx verify"
  else
    fail_status "$?" "$name: lgx verify (see $OUT/verify-$name.log)"
  fi
  if bash "$WT/scripts/basecamp/check-lgx.sh" "$name" "$OUT/$name.lgx" "$plugin" "$VARIANT" "$OUT" | tee -a "$R"; then
    :
  else
    fail_status "$?" "$name package checks"
  fi
}

build modules/field_wallet field_wallet field_wallet_plugin.dylib
build modules/field_wallet_ui field_wallet_ui field_wallet_ui_plugin.dylib
say ""; say "PACKAGES OK: $OUT/field_wallet.lgx $OUT/field_wallet_ui.lgx"

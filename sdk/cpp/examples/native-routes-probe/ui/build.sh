#!/usr/bin/env bash
# Build the Native Routes probe UI module (native_routes_probe_ui) from the checkout.
#
#   ui/build.sh                      build the plugin (lib)
#   ui/build.sh --package OUT_DIR    build, verify and copy native_routes_probe_ui.lgx
#
# The same as the catalog action's `nix build .#lgx-portable` in this
# directory: the committed flake and flake.lock (the reviewed pins of
# modules/field_wallet_ui), the probe core module as the committed sibling flake, no
# staging, no overrides, and the lock is never updated.
set -euo pipefail

HERE="$(cd "$(dirname "$0")" && pwd)"
LGX_REF="github:logos-co/logos-package/4bdd9041ebfbd06c2b22134afdcd27fce8a43f3c"

TARGET=lib
if [ "$#" -gt 0 ]; then
  [ "$#" = 2 ] && [ "$1" = --package ] || { echo "usage: $0 [--package OUT_DIR]" >&2; exit 2; }
  TARGET=lgx-portable
  OUT="$2"; mkdir -p "$OUT"; OUT="$(cd "$OUT" && pwd)"
fi

RESULT="$(cd "$HERE" && nix build ".#$TARGET" \
  --no-write-lock-file --no-update-lock-file --no-link --print-out-paths \
  --accept-flake-config --max-jobs 1 --cores 4)"
printf '%s\n' "$RESULT"
if [ "$TARGET" = lgx-portable ]; then
  LGX="$(find -L "$RESULT" -name '*.lgx' -type f | head -1)"
  [ -f "$LGX" ]
  cp "$LGX" "$OUT/native_routes_probe_ui.lgx"
  nix run "$LGX_REF#lgx" --accept-flake-config -- verify "$OUT/native_routes_probe_ui.lgx"
  echo "NATIVE ROUTES PROBE UI OK: $OUT/native_routes_probe_ui.lgx"
fi

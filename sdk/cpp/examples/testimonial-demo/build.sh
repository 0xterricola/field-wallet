#!/usr/bin/env bash
set -euo pipefail

HERE="$(cd "$(dirname "$0")" && pwd)"
SDK="$(cd "$HERE/../.." && pwd)"
ROOT="$(git -C "$HERE" rev-parse --show-toplevel)"

BUILD="$(mktemp -d)"
trap 'rm -rf "$BUILD"' EXIT

mkdir -p "$BUILD/module"

cp -R "$HERE/src" "$BUILD/module/src"
cp "$HERE/metadata.json" "$BUILD/module/"
cp "$HERE/CMakeLists.txt" "$BUILD/module/"
cp "$HERE/flake.nix" "$BUILD/module/"
cp -R "$SDK/include" "$BUILD/module/include"

cp "$ROOT/modules/field_wallet_ui/flake.lock" \
   "$BUILD/module/flake.lock"

TARGET=lib
if [ "$#" -gt 0 ]; then
  [ "$#" = 2 ] && [ "$1" = --package ] || exit 2
  TARGET=lgx-portable
  OUT="$2"
  mkdir -p "$OUT"
  OUT="$(cd "$OUT" && pwd)"
fi

RESULT="$(nix build "path:$BUILD/module#$TARGET" \
  --override-input field_wallet \
    "path:$ROOT/modules/field_wallet" \
  --no-write-lock-file \
  --no-link \
  --print-out-paths \
  --accept-flake-config \
  --max-jobs 1 \
  --cores 4)"
printf '%s\n' "$RESULT"
if [ "$TARGET" = lgx-portable ]; then
  LGX="$(find -L "$RESULT" -name '*.lgx' -type f)"
  [ -f "$LGX" ]
  cp "$LGX" "$OUT/testimonial_demo.lgx"
  nix run github:logos-co/logos-package/4bdd9041ebfbd06c2b22134afdcd27fce8a43f3c#lgx \
    --accept-flake-config -- verify "$OUT/testimonial_demo.lgx"
  echo "TESTIMONIAL DEMO OK: $OUT/testimonial_demo.lgx"
fi

#!/usr/bin/env bash
# Build the Testimonial demo UI module (testimonial_demo_ui) reproducibly.
#
#   ui/build.sh                      build the plugin (lib)
#   ui/build.sh --package OUT_DIR    build, verify and copy testimonial_demo_ui.lgx
#
# No lockfile is written or committed for this flake. Its GitHub inputs are
# pinned to the exact revisions locked in modules/field_wallet_ui/flake.lock
# (the reviewed builder pins), at this flake and at its nested
# testimonial_demo input, and both local inputs are passed as repo paths, so
# the result does not depend on the machine or on where the checkout lives.
set -euo pipefail

HERE="$(cd "$(dirname "$0")" && pwd)"
DEMO="$(cd "$HERE/.." && pwd)"
ROOT="$(git -C "$HERE" rev-parse --show-toplevel)"
LOCK="$ROOT/modules/field_wallet_ui/flake.lock"
LGX_REF="github:logos-co/logos-package/4bdd9041ebfbd06c2b22134afdcd27fce8a43f3c"

pin() {  # github:<owner>/<repo>/<rev> of a root input in the reviewed UI lock
  python3 - "$LOCK" "$1" <<'PY'
import json, sys
nodes = json.load(open(sys.argv[1]))["nodes"]
n = nodes[nodes["root"]["inputs"][sys.argv[2]]]["locked"]
assert n["type"] == "github", n
print(f"github:{n['owner']}/{n['repo']}/{n['rev']}")
PY
}
BUILDER="$(pin logos-module-builder)"
BUNDLER="$(pin nix-bundle-lgx)"

# The core demo stages the SDK headers beside its sources (../build.sh);
# stage the same tree so the nested testimonial_demo input is complete.
BUILD="$(mktemp -d)"
trap 'rm -rf "$BUILD"' EXIT
mkdir -p "$BUILD/testimonial-demo"
cp -R "$DEMO/src" "$DEMO/metadata.json" "$DEMO/CMakeLists.txt" "$DEMO/flake.nix" \
  "$BUILD/testimonial-demo/"
cp -R "$DEMO/../../include" "$BUILD/testimonial-demo/include"
mkdir -p "$BUILD/testimonial-demo/ui"
cp -R "$HERE/src" "$HERE/metadata.json" "$HERE/CMakeLists.txt" "$HERE/flake.nix" \
  "$HERE/icon.png" "$BUILD/testimonial-demo/ui/"

TARGET=lib
if [ "$#" -gt 0 ]; then
  [ "$#" = 2 ] && [ "$1" = --package ] || { echo "usage: $0 [--package OUT_DIR]" >&2; exit 2; }
  TARGET=lgx-portable
  OUT="$2"; mkdir -p "$OUT"; OUT="$(cd "$OUT" && pwd)"
fi

RESULT="$(nix build "path:$BUILD/testimonial-demo/ui#$TARGET" \
  --override-input logos-module-builder "$BUILDER" \
  --override-input nix-bundle-lgx "$BUNDLER" \
  --override-input testimonial_demo "path:$BUILD/testimonial-demo" \
  --override-input testimonial_demo/logos-module-builder "$BUILDER" \
  --override-input testimonial_demo/nix-bundle-lgx "$BUNDLER" \
  --override-input testimonial_demo/field_wallet "path:$ROOT/modules/field_wallet" \
  --no-write-lock-file --no-link --print-out-paths --accept-flake-config \
  --max-jobs 1 --cores 4)"
printf '%s\n' "$RESULT"
if [ "$TARGET" = lgx-portable ]; then
  LGX="$(find -L "$RESULT" -name '*.lgx' -type f | head -1)"
  [ -f "$LGX" ]
  cp "$LGX" "$OUT/testimonial_demo_ui.lgx"
  nix run "$LGX_REF#lgx" --accept-flake-config -- verify "$OUT/testimonial_demo_ui.lgx"
  echo "TESTIMONIAL DEMO UI OK: $OUT/testimonial_demo_ui.lgx"
fi

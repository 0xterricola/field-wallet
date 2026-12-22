#!/usr/bin/env bash
# SPDX-License-Identifier: MIT OR Apache-2.0
set -euo pipefail
HERE="$(cd "$(dirname "$0")" && pwd)"
OUT="${1:?usage: build-guest.sh output-directory [--resume]}"
MODE="${2:-}"
case "$MODE" in ""|--resume) ;; *) exit 2;; esac
test "$#" -le 2
mkdir -p "$OUT"
OUT="$(cd "$OUT" && pwd)"
SRC="$OUT/upstream"
ART="$OUT/artifacts"
if test "$MODE" = --resume; then
  test -d "$SRC/.git"
  test -d "$ART"
  test ! -e "$ART/field_testimonial.bin"
else
  test ! -e "$SRC"
  test ! -e "$ART"
  mkdir "$ART"
fi
command -v rustc >/dev/null
rustc --edition=2024 --test "$HERE/protocol.rs" -o "$OUT/protocol-tests"
"$OUT/protocol-tests"
command -v cargo >/dev/null
cargo risczero --version
command -v docker >/dev/null
docker info >/dev/null
# A disposable checkout of the official SDK, never the user's wallet or Core worktree.
if test "$MODE" != --resume; then
  git clone --depth 1 --branch v0.4.1 https://github.com/logos-blockchain/logos-execution-zone.git "$SRC"
fi
REV="$(git -C "$SRC" rev-parse HEAD)"
test "$REV" = 347821138182b9daf09b5a8472ef003d959f51b2
git -C "$SRC" diff --exit-code HEAD -- . ":!.cargo/config.toml"
printf '%s\n' "$REV" > "$ART/upstream-revision.txt"
GUEST="$SRC/examples/program_deployment/methods/guest"
if test "$MODE" = --resume; then
  cmp "$HERE/field_testimonial.rs" "$GUEST/src/bin/field_testimonial.rs"
  cmp "$HERE/protocol.rs" "$GUEST/src/field_testimonial_protocol.rs"
  cmp "$SRC/Cargo.lock" "$ART/upstream-Cargo.lock"
else
  test ! -e "$GUEST/src/bin/field_testimonial.rs"
  test ! -e "$GUEST/src/field_testimonial_protocol.rs"
  cp "$HERE/field_testimonial.rs" "$GUEST/src/bin/field_testimonial.rs"
  cp "$HERE/protocol.rs" "$GUEST/src/field_testimonial_protocol.rs"
  cp "$SRC/Cargo.lock" "$ART/upstream-Cargo.lock"
fi
# Cargo reads this config inside the Docker build context, not just on macOS.
python3 "$HERE/configure-fetch.py" "$SRC"
cp "$SRC/.cargo/config.toml" "$ART/cargo-build-config.toml"
(
  cd "$SRC"
  cargo risczero build --manifest-path examples/program_deployment/methods/guest/Cargo.toml
)
cmp "$SRC/Cargo.lock" "$ART/upstream-Cargo.lock"
BIN="$(python3 - "$SRC" <<'PYBIN'
import pathlib, sys
root = pathlib.Path(sys.argv[1])
paths = sorted(p for p in root.rglob("field_testimonial.bin")
               if p.is_file() and p.stat().st_size and "docker" in p.parts)
assert len(paths) == 1, f"Expected exactly one built guest, found {len(paths)}"
print(paths[0])
PYBIN
)"
test -s "$BIN"
cp "$BIN" "$ART/field_testimonial.bin"
cp "$HERE/field_testimonial.rs" "$HERE/protocol.rs" "$ART/"
(cd "$ART" && shasum -a 256 field_testimonial.bin field_testimonial.rs protocol.rs upstream-Cargo.lock upstream-revision.txt cargo-build-config.toml > SHA256SUMS && cat SHA256SUMS)
echo "PASS: testimonial guest built; artifacts: $ART"

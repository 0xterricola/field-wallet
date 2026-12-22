#!/usr/bin/env bash
# No real Nix, network, signing key or wallet. Runs scripts/release/
# build-packages.sh in a throwaway clone with a stub nix: every refusal must
# happen before nix is called, a clean checkout reaches the build step, and
# the temporary release worktree never outlives the run.
set -euo pipefail
ROOT="$(cd "$(dirname "$0")/../../.." && pwd)"
T="$(mktemp -d)"; trap 'rm -rf "$T"' EXIT
mkdir -p "$T/bin"
cat > "$T/bin/nix" <<'NIX'
#!/bin/sh
echo "$*" >> "$NIX_MARKER"
exit 97
NIX
chmod +x "$T/bin/nix"

R="$T/repo"
git clone -q --no-hardlinks "$ROOT" "$R"
# Test the script as it is in this checkout.
cp "$ROOT/scripts/release/build-packages.sh" "$R/scripts/release/build-packages.sh"
G=(git -C "$R" -c user.name=test -c user.email=test@example.invalid -c commit.gpgsign=false)
"${G[@]}" add scripts/release/build-packages.sh
"${G[@]}" commit -q -m "test: script under test" --allow-empty
BASE="$("${G[@]}" rev-parse HEAD)"

run() {  # run ARGS...: build-packages in the clone with the stub nix
  rm -f "$T/nix-called"; rm -rf "$T/out"
  PATH="$T/bin:$PATH" NIX_MARKER="$T/nix-called" HOME="$T" \
    bash "$R/scripts/release/build-packages.sh" "$@" > "$T/result" 2>&1
}
refuses() {  # refuses MESSAGE LABEL ARGS...
  local message="$1" label="$2"; shift 2
  if run "$@"; then echo "unexpectedly passed: $label" >&2; cat "$T/result" >&2; exit 1; fi
  grep -Fq "$message" "$T/result" || { echo "wrong refusal for $label" >&2; cat "$T/result" >&2; exit 1; }
  [ ! -e "$T/nix-called" ] || { echo "$label reached nix" >&2; exit 1; }
  printf 'ok    build-packages refuses %s before nix\n' "$label"
}
reset_repo() { "${G[@]}" reset -q --hard "$BASE"; "${G[@]}" clean -qfdx; }

refuses "usage:" "a missing OUT_DIR"
refuses "unknown option" "an unknown option" "$T/out" --working-tree

echo x >> "$R/README.md"
refuses "tracked files differ from HEAD" "a modified tracked file" "$T/out"
reset_repo

touch "$R/modules/field_wallet/src/stray.h"
refuses "untracked files under modules/" "an untracked source file" "$T/out"
reset_repo

sed -i.bak "s/6f12c2528ac9c113fbc40853dcde10f4eb12dbb2/0000000000000000000000000000000000000000/" \
  "$R/modules/field_wallet/flake.lock" && rm -f "$R/modules/field_wallet/flake.lock.bak"
"${G[@]}" commit -q -am "test: unofficial Core pin"
refuses "does not pin official Core" "an unofficial Core pin" "$T/out"
reset_repo

printf 'not-the-icon' > "$R/modules/field_wallet_ui/src/icons/field_wallet.png"
"${G[@]}" commit -q -am "test: changed icon"
refuses "Field Wallet icon is not the reviewed one" "a changed Field icon" "$T/out"
reset_repo

printf 'not-the-icon' > "$R/sdk/cpp/examples/testimonial-demo/ui/icon.png"
"${G[@]}" commit -q -am "test: changed Testimonial icon"
refuses "Testimonial app icon is not the reviewed one" "a changed Testimonial icon" "$T/out" --with-testimonial
run "$T/out" || true   # without --with-testimonial the Testimonial icon is not part of the build
grep -Fq "verification tool build failed" "$T/result"
reset_repo

rm -f "$T/nix-called"; rm -rf "$T/out"; mkdir -p "$T/out"; touch "$T/out/stale"
if PATH="$T/bin:$PATH" NIX_MARKER="$T/nix-called" HOME="$T" bash "$R/scripts/release/build-packages.sh" "$T/out" > "$T/result" 2>&1; then
  echo "non-empty OUT accepted" >&2; exit 1
fi
grep -Fq "OUT_DIR must be new or empty" "$T/result"; [ ! -e "$T/nix-called" ]
echo 'ok    build-packages refuses a non-empty output directory before nix'

# A clean checkout passes every gate, reaches the pinned lgx build (the stub
# fails it), stops, and leaves no release worktree behind.
if run "$T/out" --with-testimonial --with-cli; then echo "stub nix unexpectedly succeeded" >&2; exit 1; fi
grep -Fq "Source revision: $BASE" "$T/result"
grep -Fq "verification tool build failed" "$T/result"
grep -Fq "logos-package/4bdd9041ebfbd06c2b22134afdcd27fce8a43f3c#lgx" "$T/nix-called"
[ "$("${G[@]}" worktree list | wc -l | tr -d ' ')" = 1 ] || { echo "release worktree left behind" >&2; "${G[@]}" worktree list >&2; exit 1; }
echo 'ok    build-packages passes a clean checkout to the pinned build and removes its worktree'

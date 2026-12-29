#!/usr/bin/env bash
# Every supported native route through Field on a disposable standalone LEZ sequencer, on Linux.
#
#   ci/linux-all-routes-e2e.sh BUILD_DIR OUT_DIR
#
# 1. ci/linux-sequencer-e2e.sh build BUILD_DIR: official LEZ at 3478211 (standalone sequencer and
#    wallet CLI in that commit's own core environment) and the checksum-pinned r0vm 3.1.0 the
#    sequencer runs programs in.
# 2. Reuse the devnet-all-routes CLI built and smoke-tested by step 1 (official lez_core
#    6f12c25; marker share/FIELD_WALLET_DEVNET_ALL_ROUTES).
# 3. scripts/e2e/field-devnet-all-routes.py in LEZ's core environment, with RISC0_SERVER_PATH set
#    to that r0vm: R1-R7 plus the adversarial checks, on 127.0.0.1 only, RISC0_DEV_MODE.
#
# OUT_DIR/all-routes.json is the receipt. Exit 0 only when every route passed. No testnet, no
# secrets beyond LEZ's own published test accounts, nothing signed or published.
set -euo pipefail
die() { printf 'STOP: %s\n' "$*" >&2; exit 1; }
say() { printf '== %s\n' "$*"; }

BUILD="${1:?usage: BUILD_DIR OUT_DIR}"
OUT="${2:?usage: BUILD_DIR OUT_DIR}"
REPO="$(cd "$(dirname "$0")/.." && pwd)"
LEZ_PIN=347821138182b9daf09b5a8472ef003d959f51b2
NIX_FLAGS=(--no-update-lock-file --no-write-lock-file --accept-flake-config)
[ "$(uname -s)/$(uname -m)" = Linux/x86_64 ] || die "Linux x86_64 only"
[ ! -e "$OUT" ] || die "OUT_DIR must not exist"
mkdir -p "$OUT"; OUT="$(cd "$OUT" && pwd)"

say "LEZ and r0vm at the pins"
bash "$REPO/ci/linux-sequencer-e2e.sh" build "$BUILD"
BUILD="$(cd "$BUILD" && pwd)"
cli="$(sed -n 's/^CLI=//p' "$BUILD/inputs.env")"
LEZ_SRC="$(sed -n 's/^LEZ_SRC=//p' "$BUILD/inputs.env")"
R0VM_BIN="$(sed -n 's/^R0VM_BIN=//p' "$BUILD/inputs.env")"
R0VM_SHA256="$(sed -n 's/^R0VM_SHA256=//p' "$BUILD/inputs.env")"
[ "$(git -C "$LEZ_SRC" rev-parse HEAD)" = "$LEZ_PIN" ] || die "LEZ checkout is not the pin"
bash "$REPO/ci/linux-sequencer-e2e.sh" check-r0vm "$R0VM_BIN" "$R0VM_SHA256" "$LEZ_SRC"

say "Reuse the smoke-tested Field CLI with the devnet-all-routes Core"
[ "$(cat "$cli/share/FIELD_WALLET_LOCAL_DEVNET")" = devnet ] || die "devnet marker missing"
[ "$(cat "$cli/share/FIELD_WALLET_DEVNET_ALL_ROUTES")" = all-routes ] || die "devnet-all-routes marker missing"
[ -x "$cli/bin/field-wallet-cli" ] || die "devnet-all-routes CLI missing"

say "R1-R7 and adversarial checks on a disposable loopback sequencer"
rc=0
(cd "$LEZ_SRC" && REPO="$REPO" CLI="$cli" RISC0_SERVER_PATH="$R0VM_BIN" \
  nix develop "${NIX_FLAGS[@]}" "path:$LEZ_SRC#packages.x86_64-linux.core" --command bash -euo pipefail -c '
  PYTHONDONTWRITEBYTECODE=1 python3 "$REPO/scripts/e2e/field-devnet-all-routes.py" \
    --lez-checkout "$PWD" --cli-devnet-all-routes "$CLI"') > "$OUT/all-routes.json" 2> "$OUT/all-routes.err" || rc=$?
cat "$OUT/all-routes.json"
[ -z "$(git -C "$LEZ_SRC" status --porcelain --untracked-files=no)" ] || die "the run changed LEZ's tracked files"
printf 'exit %s\n' "$rc"
exit "$rc"

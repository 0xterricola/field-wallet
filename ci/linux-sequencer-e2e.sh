#!/usr/bin/env bash
# One Public Send through the Field CLI against a fresh standalone LEZ sequencer, on Linux,
# inside a network namespace that has only a loopback interface.
#
#   ci/linux-sequencer-e2e.sh build BUILD_DIR
#   ci/linux-sequencer-e2e.sh --inputs BUILD_DIR/inputs.env --out DIR [--amount N] [--max-fee N]
#   ci/linux-sequencer-e2e.sh --cli-devnet STORE_PATH --lez-src DIR \
#       --sequencer BIN --wallet BIN --r0vm BIN --r0vm-sha256 HEX --out DIR [--amount N] [--max-fee N]
#   ci/linux-sequencer-e2e.sh check-r0vm R0VM_BIN R0VM_SHA256 LEZ_SRC   (the r0vm preflight alone)
#
# `build` (used by .github/workflows/field-linux-sequencer-e2e.yml, which never names the
# devnet build itself):
#   - builds the devnet-all-routes CLI for x86_64-linux and smoke-tests its host with a closed wallet;
#   - fetches official LEZ at the pin and builds its standalone sequencer and wallet CLI
#     inside that commit's own core build environment;
#   - builds r0vm, the RISC Zero executor the sequencer runs programs in (see below);
#   - writes BUILD_DIR/inputs.env.
#
# r0vm: the standalone sequencer is built as LEZ's Justfile builds it, without `prove`, so
# lee's Program::execute_session calls risc0_zkvm::default_executor(). In risc0-zkvm 3.1.0,
# without `prove`, that is the out-of-process executor. It finds r0vm through
# RISC0_SERVER_PATH, then an rzup install under ~/.risc0, then plain `r0vm` on PATH, and runs
# `r0vm --version` before anything else. With none of those, genesis fails with
# ProgramExecutionFailed("No such file or directory (os error 2)"). LEZ's own sequencer
# image ships r0vm 3.1.0 and sets RISC0_SERVER_PATH (lez/sequencer/service/Dockerfile).
# Here r0vm is built from the risc0-r0vm 3.1.0 crate, checked against its crates.io sha256,
# using the crate's own Cargo.lock (its risc0-zkvm is the same 3.1.0 as LEZ's lock), in the
# same LEZ core environment. Its path and sha256 go to inputs.env, are checked again before
# and inside the namespace, and RISC0_SERVER_PATH is set to it explicitly: the namespace
# resets the environment. RISC0_DEV_MODE and RISC0_EXECUTOR are refused, never set.
#
# Inputs:
#   --cli-devnet  field_wallet_ui#cli-devnet-all-routes for x86_64-linux (official lez_core 6f12c25,
#                 LEZ 3478211, devnet Field Core). scripts/demo/cli-devnet-demo.py checks its
#                 markers and pins.
#   --lez-src     official LEZ checkout at exactly 347821138182b9daf09b5a8472ef003d959f51b2
#   --sequencer   sequencer_service from that checkout, built with --features standalone
#   --wallet      the official LEZ wallet CLI from that checkout
#
# Inside the namespace it:
#   1. sets up a fresh sequencer home from LEZ's lez/sequencer/service/networks/local.json
#      and starts it on 127.0.0.1, with metrics on 127.0.0.1;
#   2. reads the chain identity over loopback (scripts/demo/devnet_fixture.py);
#   3. imports LEZ's two funded test accounts (the secrets in LEZ's own Justfile) into a
#      fresh wallet with the official wallet CLI, and builds a disposable fixture;
#   4. runs scripts/demo/cli-devnet-demo.py once: an unsigned review at the given maximum, one
#      approval, and a poll correlated by request ID and transaction hash;
#   5. checks the result independently over RPC:
#      - the transaction is in a block, and its receipt says it was applied;
#      - the recipient was credited exactly the amount;
#      - the sender was debited exactly the amount plus the receipt's fee_base + tip;
#   6. records sequencer metrics before and after.
#
# Every process it starts lives in a new PID namespace and ends with it. The sequencer has
# its own process group, which cleanup signals by that PID. There is no pkill or killall.
# Nothing reaches a testnet: the namespace has no route off the host.
set -euo pipefail

CORE_PIN=6f12c2528ac9c113fbc40853dcde10f4eb12dbb2
LEZ_PIN=347821138182b9daf09b5a8472ef003d959f51b2
# risc0-r0vm on crates.io: the executor matching LEZ's risc0-zkvm 3.1.0.
R0VM_VERSION=3.1.0
R0VM_CRATE_SHA256=6bea073755e4e682273788d9db9da3b0d3e47eb3159eef59cb0c84038041efaf
R0VM_CRATE_URL=https://static.crates.io/crates/risc0-r0vm/risc0-r0vm-$R0VM_VERSION.crate
RPC_PORT=3040
METRICS_PORT=9000
HERE="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
SELF="$HERE/$(basename "${BASH_SOURCE[0]}")"
REPO="$(cd "$HERE/.." && pwd)"
DEMO="$REPO/scripts/demo"
PY=/usr/bin/python3

die() { printf 'STOP: %s\n' "$*" >&2; exit 1; }
say() { printf '== %s\n' "$*"; }

# The risc0-zkvm version a Cargo.lock pins (empty if none or more than one).
lock_zkvm() {
  awk '/^\[\[package\]\]/{n=""} /^name = "risc0-zkvm"$/{n=1} n && /^version = /{gsub(/"/,"",$3); print $3}' "$1" | sort -u \
    | awk 'END{if (NR==1) print v} {v=$0}'
}
# Fails with an actionable message unless R0VM is the recorded r0vm and matches LEZ's risc0-zkvm.
check_r0vm() {
  local bin="$1" want_sha="$2" lez="$3" got out ver zk
  case "$bin" in /*) ;; *) die "r0vm path is not absolute: $bin" ;; esac
  [ -e "$bin" ] || die "r0vm not found at $bin. The sequencer needs it to execute programs (risc0-zkvm without 'prove'); run '$0 build' to build it and pass it with --r0vm"
  [ -f "$bin" ] && [ ! -L "$bin" ] || die "r0vm at $bin is not a regular file"
  [ -x "$bin" ] || die "r0vm at $bin is not executable for $(id -un)"
  [[ "$want_sha" =~ ^[0-9a-f]{64}$ ]] || die "r0vm sha256 must be 64 lowercase hex characters"
  got="$(sha256sum "$bin" | cut -d' ' -f1)"
  [ "$got" = "$want_sha" ] || die "r0vm at $bin is not the recorded build (sha256 $got, expected $want_sha)"
  out="$("$bin" --version 2>&1 < /dev/null)" || die "r0vm --version failed: $out"
  ver="$(printf '%s\n' "$out" | head -n1 | awk '{print $NF}')"
  [ "$ver" = "$R0VM_VERSION" ] || die "r0vm reports version '$ver' ($out); expected $R0VM_VERSION"
  zk="$(lock_zkvm "$lez/Cargo.lock")"
  [ "${zk%.*}" = "${R0VM_VERSION%.*}" ] || die "LEZ pins risc0-zkvm '$zk', which r0vm $R0VM_VERSION does not serve (major.minor must match)"
  printf 'r0vm %s (sha256 %s) for risc0-zkvm %s\n' "$ver" "$got" "$zk"
}

if [ "${1:-}" = check-r0vm ]; then
  [ $# = 4 ] || die "usage: check-r0vm R0VM_BIN R0VM_SHA256 LEZ_SRC"
  check_r0vm "$2" "$3" "$4"
  exit 0
fi

if [ "${1:-}" = build ]; then
  # ---- build the inputs (network allowed here; nothing runs against a chain) ----
  BUILD="${2:?usage: build BUILD_DIR}"
  [ "$(uname -s)/$(uname -m)" = Linux/x86_64 ] || die "Linux x86_64 only"
  [ ! -e "$BUILD" ] || die "BUILD_DIR must not exist"
  mkdir -p "$BUILD"; BUILD="$(cd "$BUILD" && pwd)"
  NIX_FLAGS=(--no-update-lock-file --no-write-lock-file --accept-flake-config)
  say "devnet-all-routes CLI for x86_64-linux (official lez_core $CORE_PIN, LEZ $LEZ_PIN)"
  cli="$(nix build "${NIX_FLAGS[@]}" -L --no-link --print-out-paths \
    "path:$REPO?dir=modules/field_wallet_ui#cli-devnet-all-routes" \
    --override-input field_wallet "path:$REPO?dir=modules/field_wallet")"
  [ "$(cat "$cli/share/FIELD_WALLET_LOCAL_DEVNET")" = devnet ] || die "devnet marker missing"
  [ "$(cat "$cli/share/FIELD_WALLET_DEVNET_ALL_ROUTES")" = all-routes ] || die "devnet-all-routes marker missing"
  say "smoke test: closed-wallet status, no fixture, no network"
  smoke="$(mktemp -d "$BUILD/smoke.XXXXXX")"; mkdir -m 700 "$smoke/home" "$smoke/session"
  rc=0
  HOME="$smoke/home" TMPDIR="$smoke" "$cli/bin/field-wallet-cli" --session "$smoke/session" --timeout 30 status \
    > "$smoke/status.json" 2> "$smoke/status.err" || rc=$?
  printf 'exit %s\n' "$rc"; sed -n '1,20p' "$smoke/status.json"
  # One JSON result proves the host, ui-host, lez_core and Field Core loaded; the devnet Core
  # may refuse without a fixture. A host or module load failure prints none.
  "$PY" -c 'import json,sys
docs=[l for l in open(sys.argv[1]) if l.strip()]
sys.exit(0 if docs and "ok" in json.loads(docs[-1]) else 1)' "$smoke/status.json" \
    || { sed -n '1,80p' "$smoke/status.err"; die "the CLI host did not return a JSON result on Linux"; }
  rm -rf -- "$smoke"
  say "official LEZ at $LEZ_PIN: standalone sequencer and wallet CLI"
  lez="$BUILD/lez"
  git clone -q --filter=blob:none --no-checkout https://github.com/logos-blockchain/logos-execution-zone.git "$lez"
  git -C "$lez" checkout -q --detach "$LEZ_PIN"
  [ "$(git -C "$lez" rev-parse HEAD)" = "$LEZ_PIN" ] || die "LEZ checkout is not the pin"
  (cd "$lez" && nix develop "${NIX_FLAGS[@]}" "path:$lez#packages.x86_64-linux.core" --command bash -euo pipefail -c '
    cargo build --release --locked -p sequencer_service --features standalone --bin sequencer_service
    cargo build --release --locked -p wallet --bin wallet')
  [ -x "$lez/target/release/sequencer_service" ] && [ -x "$lez/target/release/wallet" ] || die "LEZ build produced no binaries"
  [ -z "$(git -C "$lez" status --porcelain --untracked-files=no)" ] || die "LEZ build changed tracked files"
  say "r0vm $R0VM_VERSION from the risc0-r0vm crate (sha256 $R0VM_CRATE_SHA256), with its own Cargo.lock"
  r0="$BUILD/r0vm"; mkdir -p "$r0/src"
  curl -fsSL --proto '=https' --tlsv1.2 -o "$r0/risc0-r0vm.crate" "$R0VM_CRATE_URL"
  [ "$(sha256sum "$r0/risc0-r0vm.crate" | cut -d' ' -f1)" = "$R0VM_CRATE_SHA256" ] || die "risc0-r0vm crate checksum mismatch"
  tar -xzf "$r0/risc0-r0vm.crate" -C "$r0/src"
  r0src="$r0/src/risc0-r0vm-$R0VM_VERSION"
  [ -f "$r0src/Cargo.lock" ] || die "risc0-r0vm crate has no Cargo.lock"
  [ "$(lock_zkvm "$r0src/Cargo.lock")" = "$(lock_zkvm "$lez/Cargo.lock")" ] \
    || die "risc0-r0vm's risc0-zkvm differs from LEZ's (r0vm: $(lock_zkvm "$r0src/Cargo.lock"), LEZ: $(lock_zkvm "$lez/Cargo.lock"))"
  (cd "$lez" && R0SRC="$r0src" R0ROOT="$r0" nix develop "${NIX_FLAGS[@]}" "path:$lez#packages.x86_64-linux.core" \
    --command bash -euo pipefail -c '
    CARGO_TARGET_DIR="$R0ROOT/target" cargo install --locked --no-track --path "$R0SRC" --root "$R0ROOT/install" --bin r0vm')
  r0bin="$r0/install/bin/r0vm"
  [ -x "$r0bin" ] || die "r0vm build produced no binary"
  r0sha="$(sha256sum "$r0bin" | cut -d' ' -f1)"
  check_r0vm "$r0bin" "$r0sha" "$lez"
  printf 'CLI=%s\nLEZ_SRC=%s\nSEQ_BIN=%s\nWALLET_BIN=%s\nR0VM_BIN=%s\nR0VM_SHA256=%s\n' "$cli" "$lez" \
    "$lez/target/release/sequencer_service" "$lez/target/release/wallet" "$r0bin" "$r0sha" > "$BUILD/inputs.env"
  say "inputs ready: $BUILD/inputs.env"
  exit 0
fi

INSIDE=0 CLI="" LEZ_SRC="" SEQ_BIN="" WALLET_BIN="" R0VM_BIN="" R0VM_SHA256="" OUT="" AMOUNT=1000 MAX_FEE=100000000
while [ $# -gt 0 ]; do
  case "$1" in
    --inside) INSIDE=1; shift ;;
    --inputs)
      [ -f "$2" ] || die "inputs file missing"
      while IFS='=' read -r k v; do
        case "$k" in
          CLI|LEZ_SRC|SEQ_BIN|WALLET_BIN|R0VM_BIN)
            [[ "$v" =~ ^/[A-Za-z0-9._/+-]+$ ]] || die "input $k is not a plain absolute path" ;;
          R0VM_SHA256) [[ "$v" =~ ^[0-9a-f]{64}$ ]] || die "input R0VM_SHA256 is not a sha256" ;;
          *) die "unexpected input $k" ;;
        esac
        printf -v "$k" '%s' "$v"
      done < "$2"; shift 2 ;;
    --cli-devnet) CLI="$2"; shift 2 ;;
    --lez-src) LEZ_SRC="$2"; shift 2 ;;
    --sequencer) SEQ_BIN="$2"; shift 2 ;;
    --wallet) WALLET_BIN="$2"; shift 2 ;;
    --r0vm) R0VM_BIN="$2"; shift 2 ;;
    --r0vm-sha256) R0VM_SHA256="$2"; shift 2 ;;
    --out) OUT="$2"; shift 2 ;;
    --amount) AMOUNT="$2"; shift 2 ;;
    --max-fee) MAX_FEE="$2"; shift 2 ;;
    *) die "unknown argument: $1" ;;
  esac
done
for v in CLI LEZ_SRC SEQ_BIN WALLET_BIN OUT; do [ -n "${!v}" ] || die "missing --${v,,}"; done
[ -n "$R0VM_BIN" ] && [ -n "$R0VM_SHA256" ] \
  || die "missing --r0vm/--r0vm-sha256 (R0VM_BIN/R0VM_SHA256 in inputs.env): the sequencer needs r0vm $R0VM_VERSION; rerun '$0 build'"
[[ "$AMOUNT" =~ ^[1-9][0-9]{0,30}$ && "$MAX_FEE" =~ ^[1-9][0-9]{0,30}$ ]] || die "amount and max fee must be positive integers"

if [ "$INSIDE" = 0 ]; then
  # ---- outside: check the inputs, then re-enter in a loopback-only namespace ----
  [ "$(uname -s)/$(uname -m)" = Linux/x86_64 ] || die "Linux x86_64 only"
  [ "$(git -C "$LEZ_SRC" rev-parse HEAD)" = "$LEZ_PIN" ] || die "LEZ checkout is not $LEZ_PIN"
  [ -z "$(git -C "$LEZ_SRC" status --porcelain --untracked-files=no)" ] || die "LEZ checkout has local changes"
  [ -x "$SEQ_BIN" ] && [ -x "$WALLET_BIN" ] || die "sequencer or wallet binary missing"
  [ -f "$CLI/share/FIELD_WALLET_LOCAL_DEVNET" ] || die "not a cli-devnet package"
  grep -qx "{\"coreRev\":\"$CORE_PIN\",\"lezRev\":\"$LEZ_PIN\"}" <(tr -d ' \n' < "$CLI/share/FIELD_WALLET_DEVNET_PINS.json"; echo) \
    || die "cli-devnet pins are not the reviewed ones"
  say "r0vm preflight"
  check_r0vm "$R0VM_BIN" "$R0VM_SHA256" "$LEZ_SRC"
  [ ! -e "$OUT" ] || die "--out must not exist"
  mkdir -p "$OUT"; OUT="$(cd "$OUT" && pwd)"
  say "entering a new network and PID namespace (loopback only)"
  # Root only to create the namespaces and bring lo up; the test runs as this user.
  exec sudo unshare --net --pid --fork --mount-proc -- /bin/sh -c '
    ip link set lo up || exit 1
    uid="$1"; gid="$2"; home="$3"; r0vm="$4"; shift 4
    exec setpriv --reuid="$uid" --regid="$gid" --init-groups --reset-env -- \
      env HOME="$home" PATH=/usr/local/bin:/usr/bin:/bin:/usr/sbin:/sbin RISC0_SERVER_PATH="$r0vm" "$@"' sh \
    "$(id -u)" "$(id -g)" "$HOME" "$R0VM_BIN" /bin/bash "$SELF" --inside --cli-devnet "$CLI" --lez-src "$LEZ_SRC" \
    --sequencer "$SEQ_BIN" --wallet "$WALLET_BIN" --r0vm "$R0VM_BIN" --r0vm-sha256 "$R0VM_SHA256" \
    --out "$OUT" --amount "$AMOUNT" --max-fee "$MAX_FEE"
fi

# ---- inside the namespace ------------------------------------------------------------
[ "$(id -u)" != 0 ] || die "refusing to run the test as root"
say "loopback-only check"
links="$(ip -o link show | awk -F': ' '{print $2}' | tr '\n' ' ')"
[ "$links" = "lo " ] || die "namespace has interfaces other than lo: $links"
[ -z "$(ip -4 route show)" ] || die "namespace has an IPv4 route off the host"
"$PY" -c 'import socket,sys
s=socket.socket(); s.settimeout(3)
try: s.connect(("1.1.1.1",443))
except OSError: sys.exit(0)
sys.exit(1)' || die "an outside address is reachable"
printf 'interfaces: %s\n' "$links" | tee "$OUT/namespace.txt"

say "r0vm in the namespace (as the test user)"
[ "${RISC0_SERVER_PATH:-}" = "$R0VM_BIN" ] || die "RISC0_SERVER_PATH is not the checked r0vm inside the namespace"
[ -z "${RISC0_DEV_MODE+x}" ] || die "RISC0_DEV_MODE is set; this test runs real execution only"
[ -z "${RISC0_EXECUTOR+x}" ] || die "RISC0_EXECUTOR is set; the sequencer must use its default executor"
check_r0vm "$R0VM_BIN" "$R0VM_SHA256" "$LEZ_SRC" | tee "$OUT/r0vm.txt"

WORK="$(mktemp -d /tmp/fwe2e.XXXXXX)"; chmod 0700 "$WORK"
SEQ_PID=""
cleanup() {
  rc=$?
  if [ -n "$SEQ_PID" ] && kill -0 "$SEQ_PID" 2>/dev/null; then
    kill -TERM -- "-$SEQ_PID" 2>/dev/null || true
    for _ in $(seq 1 40); do kill -0 "$SEQ_PID" 2>/dev/null || break; sleep 0.5; done
    kill -KILL -- "-$SEQ_PID" 2>/dev/null || true
  fi
  rm -rf -- "$WORK"   # disposable wallet, fixture and chain data; never uploaded
  printf 'FINISH linux-sequencer-e2e rc=%s\n' "$rc"
  exit "$rc"
}
trap cleanup EXIT

# Official provenance, read from the pinned LEZ checkout rather than restated here.
FUNDING_KEY="$(sed -n 's/^BEDROCK_FUNDING_PUBLIC_KEY := "\([0-9a-f]\{64\}\)"$/\1/p' "$LEZ_SRC/Justfile")"
mapfile -t SECRETS < <(sed -n '/^wallet-import-test-accounts:/,/^$/s/.*account import public --secret \([0-9a-f]\{64\}\).*/\1/p' "$LEZ_SRC/Justfile")
[ -n "$FUNDING_KEY" ] && [ "${#SECRETS[@]}" = 2 ] || die "LEZ Justfile does not name the funding key and two test accounts"
NETWORK_CONFIG="$LEZ_SRC/lez/sequencer/service/networks/local.json"
[ -f "$NETWORK_CONFIG" ] || die "LEZ local network config missing"

say "fresh standalone sequencer on 127.0.0.1:$RPC_PORT (metrics 127.0.0.1:$METRICS_PORT)"
"$SEQ_BIN" setup "$WORK/seq" --config "$NETWORK_CONFIG" --funding-public-key "$FUNDING_KEY" --create-channel \
  > "$OUT/sequencer-setup.log" 2>&1 || die "sequencer setup failed (see sequencer-setup.log)"
# Not a process-group leader here, so setsid execs in place: $! is the sequencer and its group.
RUST_LOG="info,risc0_zkvm=warn,kameo=warn" setsid "$SEQ_BIN" start "$WORK/seq" \
  --rpc-listen-address "127.0.0.1:$RPC_PORT" \
  --metrics-listen-address "127.0.0.1:$METRICS_PORT" \
  --gossip-listen-addr "127.0.0.1:0" > "$OUT/sequencer.log" 2>&1 < /dev/null &
SEQ_PID=$!
[ "$(ps -o pgid= -p "$SEQ_PID" | tr -d ' ')" = "$SEQ_PID" ] || die "sequencer is not its own process group"

export FW_DEMO="$DEMO" FW_RPC_PORT="$RPC_PORT" FW_METRICS_PORT="$METRICS_PORT" FW_OUT="$OUT" FW_WORK="$WORK"
pyrun() { "$PY" -I - "$@"; }
COMMON='
import json, os, sys, time, http.client
sys.path.insert(0, os.environ["FW_DEMO"])
import devnet_fixture as fx
def _stop(kind, exc, tb):
    if issubclass(kind, fx.Refusal):
        sys.stderr.write("STOP: %s\n" % exc); sys.exit(1)
    sys.__excepthook__(kind, exc, tb)
sys.excepthook = _stop
rpc = fx.loopback_rpc(int(os.environ["FW_RPC_PORT"]), timeout=10)
def metrics(name):
    c = http.client.HTTPConnection("127.0.0.1", int(os.environ["FW_METRICS_PORT"]), timeout=5)
    c.request("GET", "/metrics"); r = c.getresponse(); body = r.read(8 << 20); c.close()
    fx.require(r.status == 200 and b"actor_state" in body, "sequencer metrics unavailable")
    open(os.path.join(os.environ["FW_OUT"], name), "wb").write(body)
'

seq_failed() {
  printf -- '-- last lines of sequencer.log --\n'; tail -n 25 "$OUT/sequencer.log" || true
  if grep -q 'ProgramExecutionFailed("No such file or directory' "$OUT/sequencer.log" 2>/dev/null; then
    die "the sequencer could not start r0vm to execute genesis: check RISC0_SERVER_PATH=$R0VM_BIN (r0vm.txt)"
  fi
  die "sequencer did not come up (see sequencer.log)"
}

say "waiting for block 1"
pyrun "$SEQ_PID" <<PY || seq_failed
$COMMON
pid = int(sys.argv[1])
for _ in range(300):
    try: os.kill(pid, 0)
    except OSError: sys.exit("sequencer exited")
    try:
        if rpc("getBlock", [1]) is not None:
            break
    except fx.Refusal:
        pass
    time.sleep(2)
else:
    sys.exit("no block 1")
ident = {"channelId": rpc("getChannelId", []), "genesisHash": fx.genesis_hash(rpc("getBlock", [1])),
         "zoneId": rpc("getZoneId", [])}
fx.require(ident["zoneId"] == fx.derive_zone(ident["channelId"], ident["genesisHash"]), "zone mismatch")
json.dump(ident, open(os.path.join(os.environ["FW_WORK"], "ident.json"), "w"))
json.dump(ident, open(os.path.join(os.environ["FW_OUT"], "chain.json"), "w"), indent=1)
metrics("metrics-before.prom")
print("chain", ident["zoneId"])
PY

say "disposable wallet with LEZ's two funded test accounts (official wallet CLI)"
LEE="$WORK/lee"; mkdir -m 0700 "$LEE" "$WORK/home"
PASSWORD="$("$PY" -c 'import secrets; print(secrets.token_hex(24))')"
pyrun "$LEZ_SRC/lez/wallet/configs/debug/wallet_config.json" "$LEE/wallet_config.json" <<PY
$COMMON
src, dst = sys.argv[1], sys.argv[2]
cfg = json.load(open(src))
ident = json.load(open(os.path.join(os.environ["FW_WORK"], "ident.json")))
cfg["sequencer"]["sequencer_addr"] = "http://127.0.0.1:%s" % os.environ["FW_RPC_PORT"]
cfg["zone_id"] = ident["zoneId"]
fd = os.open(dst, os.O_WRONLY | os.O_CREAT | os.O_EXCL, 0o600)
os.write(fd, json.dumps(cfg, indent=2).encode()); os.close(fd)
PY
IDS=()
for s in "${SECRETS[@]}"; do
  # Wallet output stays in the disposable folder: it is never printed or uploaded.
  env -i HOME="$WORK/home" PATH=/usr/bin:/bin LEE_WALLET_HOME_DIR="$LEE" LEE_WALLET_PASSWORD="$PASSWORD" \
    "$WALLET_BIN" account import public --secret "$s" > "$WORK/import.out" 2>&1 < /dev/null \
    || die "official wallet could not import a test account"
  id="$(sed -n 's/^Imported public account Public\/\([1-9A-HJ-NP-Za-km-z]\{32,44\}\)$/\1/p' "$WORK/import.out")"
  [ -n "$id" ] || die "wallet import did not report an account ID"
  IDS+=("$id")
done
[ -f "$LEE/storage.json" ] || die "official wallet wrote no storage.json"

say "fixture"
FX="$WORK/fixture"
pyrun "$FX" "$LEE" "$PASSWORD" "${IDS[@]}" "$CORE_PIN" "$LEZ_PIN" <<PY
$COMMON
sys.path.insert(0, os.environ["FW_DEMO"])
from importlib import util
spec = util.spec_from_file_location("demo", os.path.join(os.environ["FW_DEMO"], "cli-devnet-demo.py"))
demo = util.module_from_spec(spec); spec.loader.exec_module(demo)
root, lee, password, sender_b58, recipient_b58, core, lez = sys.argv[1:8]
ident = json.load(open(os.path.join(os.environ["FW_WORK"], "ident.json")))
os.mkdir(root, 0o700)
def put(name, data):
    fd = os.open(os.path.join(root, name), os.O_WRONLY | os.O_CREAT | os.O_EXCL, 0o600)
    os.write(fd, data); os.close(fd)
put(fx.MARKER_FILE, fx.MARKER_TEXT)
put("config.json", open(os.path.join(lee, "wallet_config.json"), "rb").read())
put("storage.json", open(os.path.join(lee, "storage.json"), "rb").read())
put("password", password.encode())
fixture = {"network": fx.NETWORK, "coreRev": core, "lezRev": lez,
           "sequencer": "http://127.0.0.1:%s" % os.environ["FW_RPC_PORT"],
           "channelId": ident["channelId"], "genesisHash": ident["genesisHash"], "zoneId": ident["zoneId"],
           "senderId": demo.account_bytes(sender_b58).hex(), "recipientId": demo.account_bytes(recipient_b58).hex()}
put("fixture.json", json.dumps(fixture, indent=1).encode())
_, m = fx.load_fixture(root)
fx.observe(m)
balances = {k: rpc("getAccountBalance", [b]) for k, b in (("sender", sender_b58), ("recipient", recipient_b58))}
fx.require(all(isinstance(v, int) for v in balances.values()), "balance reply is not an integer")
json.dump({"ids": {"sender": sender_b58, "recipient": recipient_b58}, "before": balances},
          open(os.path.join(os.environ["FW_WORK"], "before.json"), "w"))
print("sender", sender_b58, balances["sender"], "recipient", recipient_b58, balances["recipient"])
PY
ZONE="$("$PY" -c 'import json,sys; print(json.load(open(sys.argv[1]))["zoneId"])' "$WORK/ident.json")"

say "one reviewed Public Send through the Field CLI (amount $AMOUNT, maximum $MAX_FEE)"
set +e
timeout 900 "$PY" -I "$DEMO/cli-devnet-demo.py" --cli-devnet "$CLI" --fixture "$FX" \
  --amount "$AMOUNT" --max-fee "$MAX_FEE" --confirm-disposable-send "$ZONE" 2>&1 | tee "$OUT/driver.txt"
demo_rc=${PIPESTATUS[0]}
set -e
[ "$demo_rc" = 0 ] || die "the CLI demo did not pass (rc $demo_rc; see driver.txt)"

say "independent check over RPC: inclusion, receipt, exact balance changes"
pyrun "$AMOUNT" <<PY
$COMMON
import re
amount = int(sys.argv[1])
line = open(os.path.join(os.environ["FW_OUT"], "driver.txt")).read().strip().splitlines()[-1]
m = re.fullmatch(r"PASS: disposable Public Send included \(([0-9a-f]{64})\); sender debit=([0-9]+), "
                 r"recipient credit=([0-9]+) base units\.", line)
fx.require(bool(m), "driver did not report a correlated inclusion")
tx, debit_cli, credit_cli = m.group(1), int(m.group(2)), int(m.group(3))
before = json.load(open(os.path.join(os.environ["FW_WORK"], "before.json")))
found = rpc("getTransaction", [tx])
fx.require(isinstance(found, list) and len(found) == 2 and isinstance(found[1], int) and found[1] > 1,
           "transaction is not in a block")
receipt = rpc("getTransactionReceipt", [tx])
fx.require(isinstance(receipt, dict) and receipt.get("success") is True, "receipt does not show an applied transfer")
fee = receipt["fee"]
charged = int(fee["fee_base"]) + int(fee["tip"])
after = {k: rpc("getAccountBalance", [before["ids"][k]]) for k in ("sender", "recipient")}
debit = before["before"]["sender"] - after["sender"]
credit = after["recipient"] - before["before"]["recipient"]
result = {"txHash": tx, "block": found[1], "receipt": receipt, "amount": amount,
          "senderDebit": debit, "recipientCredit": credit, "chargedFee": charged,
          "cliSenderDebit": debit_cli, "cliRecipientCredit": credit_cli}
json.dump(result, open(os.path.join(os.environ["FW_OUT"], "result.json"), "w"), indent=1)
fx.require(credit == amount == credit_cli, "recipient credit is not exactly the amount")
fx.require(debit == amount + charged == debit_cli, "sender debit is not exactly the amount plus the charged fee")
metrics("metrics-after.prom")
print("PASS: included in block %d; credit %d; debit %d = amount + fee %d" % (found[1], credit, debit, charged))
PY

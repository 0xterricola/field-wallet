#!/usr/bin/env bash
# One Public Send through the Field CLI against a fresh standalone LEZ sequencer, on Linux,
# inside a network namespace that has only a loopback interface.
#
#   ci/linux-sequencer-e2e.sh build BUILD_DIR
#   ci/linux-sequencer-e2e.sh --inputs BUILD_DIR/inputs.env --out DIR [--amount N] [--max-fee N]
#   ci/linux-sequencer-e2e.sh --cli-devnet STORE_PATH --lez-src DIR \
#       --sequencer BIN --wallet BIN --out DIR [--amount N] [--max-fee N]
#
# `build` (used by .github/workflows/field-linux-sequencer-e2e.yml, which never names the
# devnet build itself):
#   - builds the devnet CLI for x86_64-linux and smoke-tests its host with a closed wallet;
#   - fetches official LEZ at the pin and builds its standalone sequencer and wallet CLI
#     inside that commit's own core build environment;
#   - writes BUILD_DIR/inputs.env.
#
# Inputs:
#   --cli-devnet  field_wallet_ui#cli-devnet for x86_64-linux (official lez_core 6f12c25,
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
RPC_PORT=3040
METRICS_PORT=9000
HERE="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
SELF="$HERE/$(basename "${BASH_SOURCE[0]}")"
REPO="$(cd "$HERE/.." && pwd)"
DEMO="$REPO/scripts/demo"
PY=/usr/bin/python3

die() { printf 'STOP: %s\n' "$*" >&2; exit 1; }
say() { printf '== %s\n' "$*"; }

if [ "${1:-}" = build ]; then
  # ---- build the inputs (network allowed here; nothing runs against a chain) ----
  BUILD="${2:?usage: build BUILD_DIR}"
  [ "$(uname -s)/$(uname -m)" = Linux/x86_64 ] || die "Linux x86_64 only"
  [ ! -e "$BUILD" ] || die "BUILD_DIR must not exist"
  mkdir -p "$BUILD"; BUILD="$(cd "$BUILD" && pwd)"
  NIX_FLAGS=(--no-update-lock-file --no-write-lock-file --accept-flake-config)
  say "devnet CLI for x86_64-linux (official lez_core $CORE_PIN, LEZ $LEZ_PIN)"
  cli="$(nix build "${NIX_FLAGS[@]}" -L --no-link --print-out-paths \
    "path:$REPO?dir=modules/field_wallet_ui#cli-devnet" \
    --override-input field_wallet "path:$REPO?dir=modules/field_wallet")"
  [ "$(cat "$cli/share/FIELD_WALLET_LOCAL_DEVNET")" = devnet ] || die "devnet marker missing"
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
  printf 'CLI=%s\nLEZ_SRC=%s\nSEQ_BIN=%s\nWALLET_BIN=%s\n' "$cli" "$lez" \
    "$lez/target/release/sequencer_service" "$lez/target/release/wallet" > "$BUILD/inputs.env"
  say "inputs ready: $BUILD/inputs.env"
  exit 0
fi

INSIDE=0 CLI="" LEZ_SRC="" SEQ_BIN="" WALLET_BIN="" OUT="" AMOUNT=1000 MAX_FEE=100000000
while [ $# -gt 0 ]; do
  case "$1" in
    --inside) INSIDE=1; shift ;;
    --inputs)
      [ -f "$2" ] || die "inputs file missing"
      while IFS='=' read -r k v; do
        [[ "$v" =~ ^/[A-Za-z0-9._/+-]+$ ]] || die "input $k is not a plain absolute path"
        case "$k" in CLI|LEZ_SRC|SEQ_BIN|WALLET_BIN) printf -v "$k" '%s' "$v" ;; *) die "unexpected input $k" ;; esac
      done < "$2"; shift 2 ;;
    --cli-devnet) CLI="$2"; shift 2 ;;
    --lez-src) LEZ_SRC="$2"; shift 2 ;;
    --sequencer) SEQ_BIN="$2"; shift 2 ;;
    --wallet) WALLET_BIN="$2"; shift 2 ;;
    --out) OUT="$2"; shift 2 ;;
    --amount) AMOUNT="$2"; shift 2 ;;
    --max-fee) MAX_FEE="$2"; shift 2 ;;
    *) die "unknown argument: $1" ;;
  esac
done
for v in CLI LEZ_SRC SEQ_BIN WALLET_BIN OUT; do [ -n "${!v}" ] || die "missing --${v,,}"; done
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
  [ ! -e "$OUT" ] || die "--out must not exist"
  mkdir -p "$OUT"; OUT="$(cd "$OUT" && pwd)"
  say "entering a new network and PID namespace (loopback only)"
  # Root only to create the namespaces and bring lo up; the test runs as this user.
  exec sudo unshare --net --pid --fork --mount-proc -- /bin/sh -c '
    ip link set lo up || exit 1
    uid="$1"; gid="$2"; home="$3"; shift 3
    exec setpriv --reuid="$uid" --regid="$gid" --init-groups --reset-env -- \
      env HOME="$home" PATH=/usr/local/bin:/usr/bin:/bin:/usr/sbin:/sbin "$@"' sh \
    "$(id -u)" "$(id -g)" "$HOME" /bin/bash "$SELF" --inside --cli-devnet "$CLI" --lez-src "$LEZ_SRC" \
    --sequencer "$SEQ_BIN" --wallet "$WALLET_BIN" --out "$OUT" --amount "$AMOUNT" --max-fee "$MAX_FEE"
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

say "waiting for block 1"
pyrun "$SEQ_PID" <<PY || die "sequencer did not come up (see sequencer.log)"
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

#!/bin/bash
# P1.1b headless LEZ Core interoperability and access-policy checks.
#
#   scripts/basecamp/lez-interop.sh                    run every phase in a fresh disposable session
#   scripts/basecamp/lez-interop.sh --field-wallet DIR --expect ACCOUNT_ID
#                                                      read a Field-created disposable wallet folder
#                                                      (a copy) through LEZ Core alone
#
# Uses logosctl (pinned to the liblogos revision Basecamp 0.4.0 ships) in its
# own session folder: no Basecamp profile, preference, Keychain item or
# personal wallet is touched. Wallets are disposable and unfunded. Only these
# LEZ Core calls are made: wallet_dir, create_new, open, save,
# create_account_public, list_accounts, get_sequencer_addr, version. Field is
# called only as the operator, to confirm it refuses (wallet_status,
# wallet_display_metadata_location, wallet_create_named) or for
# lez_core_version under a policy. Nothing signs, submits or exports keys.
# Recovery phrases returned by create_new are discarded unread.
set -uo pipefail
umask 077
WT="$(cd "$(dirname "$0")/../.." && pwd -P)"
TS="$(date +%Y%m%d-%H%M%S)"
OUT="$WT/.basecamp-out/lez-interop-$TS"; mkdir -p "$OUT"
REP="$OUT/report.txt"; : > "$REP"
SBX="$HOME/.field-wallet-lez-interop-$TS"
PW="p1b-disposable-pass"
SEQ="https://testnet.lez.logos.co"           # Field's default testnet sequencer
LCLI_REV="75ecb73"                            # logos-logoscore-cli pinned to liblogos af19e51 (Basecamp 0.4.0)
LEZ_URL="https://github.com/logos-co/logos-modules-release/releases/download/lez_core-v0.8.0/lez_core-0.8.0.lgx"
LEZ_ROOT="52c320d772dfa7543c753f94ceb0d40018116a491e2d7bb95e493bf81af2f6a5"   # root hash of the installed 0.8.0
FAILED=0
pass() { echo "PASS  $*" | tee -a "$REP"; }
fail() { echo "FAIL  $*" | tee -a "$REP"; FAILED=1; }
note() { echo "NOTE  $*" | tee -a "$REP"; }
die()  { echo "STOP: $*" | tee -a "$REP" >&2; exit 2; }
for t in python3 curl shasum; do command -v $t >/dev/null || die "missing tool: $t"; done

MODE=all; FWDIR=""; EXPECT=""
while [ $# -gt 0 ]; do
  case "$1" in
    --field-wallet) MODE=field; FWDIR="${2:?DIR}"; shift 2 ;;
    --expect) EXPECT="${2:?ID prefix}"; shift 2 ;;
    *) die "unknown argument $1" ;;
  esac
done

# --- tools and packages (reused when present; nothing of Field is rebuilt) ---
# The portable build is required: the default (dev) build only installs
# "-dev" package variants, while catalog and Field packages carry the portable
# darwin-arm64 variant. Same pinned revision; the dev build is kept unused.
LOGOSCTL="${LOGOSCTL:-}"
if [ -z "$LOGOSCTL" ]; then
  link="$WT/.basecamp-out/logosctl-$LCLI_REV-portable"
  if [ ! -e "$link" ]; then
    note "building portable logosctl $LCLI_REV once (upstream tool, kept at $link)"
    nix build "github:logos-co/logos-logoscore-cli/$LCLI_REV#ctl-bundle-dir" --out-link "$link" >> "$OUT/build.log" 2>&1 ||
      die "could not build portable logosctl (see $OUT/build.log)"
  fi
  LOGOSCTL="$(find -L "$link" -name logosctl -type f -perm -u+x 2>/dev/null | head -1)"
fi
[ -x "$LOGOSCTL" ] || die "logosctl not executable: $LOGOSCTL"
note "logosctl: $("$LOGOSCTL" --version 2>/dev/null | head -1)"

LEZ_LGX="$WT/.basecamp-out/lez_core-0.8.0.lgx"
[ -f "$LEZ_LGX" ] || curl -fsSL -o "$LEZ_LGX" "$LEZ_URL" || die "could not download LEZ Core 0.8.0"
FIELD_LGX="$WT/.basecamp-out/field_wallet.lgx"
[ -f "$FIELD_LGX" ] || die "missing $FIELD_LGX (built by bc3.sh)"
# --- disposable session ---
[ -e "$SBX" ] && die "$SBX exists"
mkdir -m 700 "$SBX" "$SBX/session" "$SBX/lee" "$SBX/fixtures" || die "cannot create $SBX"
export LEE_WALLET_HOME_DIR="$SBX/lee"
S="$SBX/session"
L() { "$LOGOSCTL" --config-dir "$S" "$@"; }
echo "Session: $SBX" | tee -a "$REP"

# call MODULE METHOD ARGS... -> sets R (result as JSON text) and RC (exit code)
call() {
  local raw
  raw="$(L call "$@" --json 2>>"$OUT/calls.err")"; RC=$?
  R="$(printf '%s' "$raw" | python3 -c '
import json, sys
t = sys.stdin.read().strip()
try:
    d = json.loads(t)
except Exception:
    print(json.dumps(t)); sys.exit()
r = d.get("result", d) if isinstance(d, dict) else d
if isinstance(r, str):
    try: r = json.loads(r)
    except Exception: pass
print(json.dumps(r))')"
}
jget() { printf '%s' "$1" | python3 -c "import json,sys; d=json.load(sys.stdin); print(eval(sys.argv[1]))" "$2" 2>/dev/null; }

start_daemon() {  # $1 phase name, $2 access policy JSON or ""
  { echo "signature_policy: warn"
    if [ -n "$2" ]; then echo "access_policy: |"; printf '%s\n' "$2" | sed 's/^/  /'; fi
  } > "$SBX/config-$1.yaml"
  L daemon config set "$SBX/config-$1.yaml" >/dev/null 2>>"$OUT/calls.err" || die "daemon config ($1) refused"
  L daemon start --detach >/dev/null 2>>"$OUT/calls.err" || die "daemon would not start ($1)"
  echo "--- phase $1 ${2:+(policy: $(printf '%s' "$2" | tr -d ' \n'))}" | tee -a "$REP"
}
stop_daemon() { L daemon stop >/dev/null 2>&1; sleep 1; }
trap 'stop_daemon' EXIT
load() { L module load "$1" >/dev/null 2>>"$OUT/calls.err" || { fail "module $1 did not load"; return 1; }; }

ids() { printf '%s' "$1" | python3 -c '
import json, sys
d = json.load(sys.stdin)
import re
assert isinstance(d, list) and d
out = [a["account_id"] for a in d]
assert all(isinstance(a, str) and re.fullmatch(r"[0-9a-fA-F]{64}", a) for a in out)
assert len(out) == len(set(out))
print(",".join(sorted(out)))' 2>/dev/null; }

pkg_install() {  # $1 label, $2 file; output kept; a platform-variant mismatch is named as such
  local log="$OUT/install-$1.log"
  if ! L package install --file "$2" -y > "$log" 2>&1; then
    tail -5 "$log" | sed 's/^/      /' | tee -a "$REP"
    grep -q 'no variant matching this platform' "$log" "$S"/logs/daemon*.log 2>/dev/null &&
      die "$1: runtime/package variant mismatch (not an integrity failure): $(grep -ho 'tried \[[^]]*\], package provides \[[^]]*\]' "$S"/logs/daemon*.log | tail -1)"
    die "$1 package did not install (see $log)"
  fi
}
install_pkgs() {
  # Integrity: --root-hash only picks between catalog releases, so the pin is
  # checked here against the installed manifest (the package manager verifies
  # the package's own hashes while installing).
  pkg_install lez_core "$LEZ_LGX"
  local m; m="$(find "$S" -path '*/lez_core/manifest.json' -not -path '*/cache/*' 2>/dev/null | head -1)"
  [ -n "$m" ] || die "LEZ Core installed but its manifest was not found"
  local root; root="$(python3 -c 'import json,sys; print(json.load(open(sys.argv[1])).get("hashes",{}).get("root",""))' "$m")"
  [ "$root" = "$LEZ_ROOT" ] && pass "LEZ Core 0.8.0 installed; root hash matches the pin (${LEZ_ROOT:0:12})" ||
    die "integrity: installed LEZ Core root hash ${root:-none} does not match the pin $LEZ_ROOT"
  pkg_install field_wallet "$FIELD_LGX"
  return 0
}

# ======================================================== --field-wallet mode
if [ "$MODE" = field ]; then
  [[ "$EXPECT" =~ ^[0-9a-fA-F]{64}$ ]] ||
    die "read-back requires an exact 64-character account ID"

  [ -f "$FWDIR/config.json" ] && [ -f "$FWDIR/storage.json" ] || die "$FWDIR has no config.json and storage.json"
  case "$(cd "$FWDIR" && pwd -P)/" in "$HOME/.field-wallet-basecamp-"*) ;; *) die "only disposable sandbox wallets under ~/.field-wallet-basecamp-* are accepted" ;; esac
  cp -p "$FWDIR/config.json" "$FWDIR/storage.json" "$SBX/fixtures/" || die "copy failed"
  start_daemon field-read ""; install_pkgs; load lez_core || die "LEZ Core did not load"
  call lez_core open "$SBX/fixtures/config.json" "$SBX/fixtures/storage.json" "$PW" true
  [ $RC = 0 ] && [ "$(jget "$R" d)" = 0 ] && pass "T2 Field-created wallet opens through LEZ Core alone (the official app's path)" ||
    fail "T2 Field-created wallet did not open through LEZ Core (rc $RC, $R)"
  call lez_core list_accounts
  [ "$RC" = 0 ] || die "read-back list_accounts failed"
  got="$(ids "$R")" || die "invalid read-back account IDs"
  note "account IDs: $got"
  [ -z "$EXPECT" ] || { case ",$got," in *",$EXPECT,"*) pass "account $EXPECT present, as Field showed" ;; *) fail "account $EXPECT not found" ;; esac; }
  stop_daemon
  echo "Report: $REP"; [ $FAILED = 0 ] && echo "LEZ INTEROP: PASS" | tee -a "$REP" || echo "LEZ INTEROP: FAIL" | tee -a "$REP"
  exit $FAILED
fi

# ======================================================== phase A: no policy
start_daemon A ""
install_pkgs
load lez_core || die "LEZ Core did not load"
F="$SBX/fixtures/official"; mkdir -p "$F"
# An official-LEZ-Wallet-style wallet: the config shape its createNew writes, then create_new + save.
python3 - "$F/config.json" "$SEQ" <<'PY'
import json, sys
json.dump({"seq_poll_timeout": "30s", "seq_tx_poll_max_blocks": 15, "seq_poll_max_retries": 10,
           "seq_block_poll_max_amount": 100, "sequencer": {"sequencer_addr": sys.argv[2], "basic_auth": None}},
          open(sys.argv[1], "w"), indent=2)
PY
call lez_core create_new "$F/config.json" "$F/storage.json" "$PW" true
MN_LEN="$(jget "$R" 'len(d) if isinstance(d,str) else 0')"; R=""      # the phrase itself is never kept
[ "${MN_LEN:-0}" -gt 0 ] && pass "fixture W0 created the way the official LEZ Wallet creates one" || die "create_new failed (rc $RC)"
call lez_core create_account_public; [ $RC = 0 ] || fail "create_account_public failed"
call lez_core save; [ "$(jget "$R" d)" = 0 ] && [ -s "$F/storage.json" ] && pass "W0 saved to storage.json" || fail "save failed ($R)"
call lez_core list_accounts; [ "$RC" = 0 ] || die "list_accounts failed"; W0_IDS="$(ids "$R")" || die "invalid W0 account IDs"; note "W0 public account IDs: $W0_IDS"
[ -n "$W0_IDS" ] || fail "W0 lists no account"

# Externally opened wallet: what any other client of the shared lez_core sees.
call lez_core get_sequencer_addr
[ -n "$(jget "$R" 'd if isinstance(d,str) else ""')" ] && pass "E2 signal: get_sequencer_addr is non-empty while a wallet is open (detectable by another app)" ||
  fail "get_sequencer_addr empty with a wallet open"
G="$SBX/fixtures/second"; mkdir -p "$G"; cp "$F/config.json" "$G/config.json"
call lez_core create_new "$G/config.json" "$G/storage.json" "$PW" true
L2="$(jget "$R" 'len(d) if isinstance(d,str) else 0')"; R=""
[ "${L2:-0}" = 0 ] && [ ! -s "$G/storage.json" ] && pass "single handle: a second create_new is refused while W0 is open, and writes nothing" ||
  fail "a second wallet was created while W0 was open"
call lez_core open "$F/config.json" "$F/storage.json" "$PW" true
note "open while a wallet is already open returns $(jget "$R" d) (the code Field must map to 'opened elsewhere')"

# Operator authorization check.
load field_wallet || die "Field module did not load"

call field_wallet wallet_status
printf '%s' "$R" | grep -q approval_not_authorized && pass "boundary: Field refuses wallet methods to the operator CLI" || fail "Field answered the operator: $R"
# Lifecycle and metadata-location requests from the operator CLI. This is the
# operator boundary only: rejection of another native module (a module caller
# inside Basecamp) needs a separate caller module and is not covered here.
call field_wallet wallet_display_metadata_location
printf '%s' "$R" | grep -q approval_not_authorized && ! printf '%s' "$R" | grep -q display-metadata &&
  pass "boundary (operator CLI): metadata location refused, no path disclosed" || fail "Field answered metadata location to the operator: $R"
call field_wallet wallet_create_named "b6-operator" "$PW" "http://127.0.0.1:9"
printf '%s' "$R" | grep -q approval_not_authorized && [ -z "$(find "$SBX" -path '*field_wallet*' -name storage.json 2>/dev/null)" ] &&
  pass "boundary (operator CLI): named wallet creation refused, nothing written" || fail "Field answered wallet_create_named to the operator: $R"
stop_daemon

# ======================================================== phase B: reopen (compatibility round trip)
start_daemon B ""
load lez_core || die "LEZ Core did not load"
call lez_core open "$F/config.json" "$F/storage.json" "wrong-$PW" true
[ "$RC" = 0 ] && [ "$(jget "$R" 'type(d) is int and d != 0')" = True ] && pass "wrong password refused" || fail "wrong password accepted"
call lez_core open "$F/config.json" "$F/storage.json" "$PW" true
[ "$(jget "$R" d)" = 0 ] && pass "W0 reopens from its files after a runtime restart" || fail "W0 did not reopen ($R)"
call lez_core list_accounts
[ "$RC" = 0 ] && [ "$(ids "$R")" = "$W0_IDS" ] && pass "W0 accounts identical after reopen" || fail "W0 accounts changed after reopen"
stop_daemon

# Native Field -> LEZ Core authorization controls.
for phase in C D; do
  case "$phase" in
    C) policy_file="$WT/scripts/basecamp/policies/lez-core-field-only.json" ;;
    D) policy_file="$WT/scripts/basecamp/policies/lez-core-lez-wallet-only.json" ;;
  esac

  start_daemon "$phase" "$(cat "$policy_file")"

  load lez_core || die "LEZ Core did not load"
  load field_wallet || die "Field did not load"

  call lez_core version
  [ "$RC" = 0 ] && [ "$(jget "$R" d)" = "0.8.0" ] ||
    die "$phase: operator positive control failed"

  call field_wallet lez_core_version

  if [ "$phase" = C ]; then
    [ "$RC" = 0 ] && [ "$(jget "$R" d)" = "0.8.0" ] &&
      pass "C: native Field -> LEZ Core allowed" ||
      fail "C: authorized native call failed"
  else
    [ "$RC" = 0 ] &&
      [ "$(jget "$R" 'type(d) is str and d == ""')" = True ] &&
      grep -Fq "access policy denies 'field_wallet' -> 'lez_core'" "$S/logs/daemon.log" &&
      pass "D: native Field -> LEZ Core explicitly denied" ||
      fail "D: native authorization denial not established"
  fi

  stop_daemon
done

note "Independent module -> Field authorization tests remain pending"

echo "Evidence: $OUT (no wallet files); disposable session: $SBX"
[ $FAILED = 0 ] && echo "LEZ INTEROP: PASS" | tee -a "$REP" || echo "LEZ INTEROP: FAIL" | tee -a "$REP"
exit $FAILED

#!/usr/bin/env bash
# Fail-closed check that a running application exposes no network listener.
#
#   scripts/check-no-listeners.sh ROOT_PID EXPECTED_PROCESS_REGEX PORT...
#
# Passes only with positive evidence:
#   - the root process runs and its process tree contains a process whose
#     command line matches EXPECTED_PROCESS_REGEX;
#   - lsof is available and can see open files of every process in the tree
#     (an empty result is never taken as proof on its own);
#   - lsof reports no TCP listening socket and no unconnected (bound) UDP
#     socket in the tree, and produced no error;
#   - every PORT is refused on loopback (127.0.0.1, ::1) and on every address
#     of every active non-loopback interface, and at least one such address
#     exists.
# Anything else fails: missing tools, a missing or exited process, an lsof
# error, incomplete visibility, a listener, an open port or a connection
# attempt whose result is not a definite refusal. LSOF overrides the lsof
# command (used by the self-tests). NO_LISTENER_ALLOW_NO_INTERFACE=1 lets a
# self-test run on a host without any active interface; release validation
# never sets it.
set -uo pipefail

LSOF="${LSOF:-lsof}"
FAILED=0
pass() { echo "PASS  $*"; }
fail() { echo "FAIL  $*"; FAILED=1; }
finish() { [ "$FAILED" = 0 ] && echo "NO-LISTENER CHECK: PASS" || echo "NO-LISTENER CHECK: FAIL"; exit "$FAILED"; }

root="${1:-}"; expect="${2:-}"
[ "$#" -ge 2 ] && shift 2 || shift "$#"
ports=("$@")

[[ "$root" =~ ^[0-9]+$ ]] || { fail "root pid missing or invalid: '$root'"; finish; }
[ -n "$expect" ] || { fail "expected process pattern missing"; finish; }
for tool in "$LSOF" pgrep ps python3; do
  command -v "$tool" >/dev/null 2>&1 || { fail "required tool unavailable: $tool"; finish; }
done
kill -0 "$root" 2>/dev/null || { fail "root process $root is not running"; finish; }

tree() { echo "$1"; local c; for c in $(pgrep -P "$1" 2>/dev/null); do tree "$c"; done; }
pids="$(tree "$root" | sort -un | tr '\n' ' ')"
pids="${pids% }"
pass "process tree of $root: $pids"

app=""
for p in $pids; do
  cmd="$(ps -o command= -p "$p" 2>/dev/null)" || continue
  if [[ "$cmd" =~ $expect ]]; then app="$p"; break; fi
done
[ -n "$app" ] && pass "expected application process found: pid $app" ||
  fail "no process matching /$expect/ in the process tree"

tmp="$(mktemp -d "${TMPDIR:-/tmp}/no-listeners.XXXXXX")"
csv="${pids// /,}"

# Visibility: lsof must report open files for every process in the tree.
"$LSOF" -nP -w -a -p "$csv" -F p >"$tmp/vis.out" 2>"$tmp/vis.err"; vis_rc=$?
if [ -s "$tmp/vis.err" ]; then
  fail "lsof visibility query reported errors (rc $vis_rc): $(tr '\n' ' ' < "$tmp/vis.err")"
fi
missing=""
for p in $pids; do grep -qx "p$p" "$tmp/vis.out" || missing="$missing $p"; done
if [ -z "$missing" ] && [ "$vis_rc" = 0 ]; then
  pass "lsof sees open files of every process in the tree"
else
  fail "lsof cannot see open files of:${missing:- (rc $vis_rc)}"
fi

# Listeners: TCP LISTEN and bound, unconnected UDP sockets.
"$LSOF" -nP -w -a -p "$csv" -iTCP -sTCP:LISTEN >"$tmp/tcp.out" 2>"$tmp/tcp.err"; tcp_rc=$?
if [ -s "$tmp/tcp.err" ] || { [ "$tcp_rc" != 0 ] && [ "$tcp_rc" != 1 ]; }; then
  fail "lsof TCP query failed (rc $tcp_rc): $(tr '\n' ' ' < "$tmp/tcp.err")"
elif [ "$(tail -n +2 "$tmp/tcp.out" | grep -c .)" != 0 ]; then
  fail "TCP listening sockets: $(tail -n +2 "$tmp/tcp.out" | tr '\n' ';')"
else
  pass "no TCP listening sockets (lsof rc $tcp_rc, no error)"
fi
"$LSOF" -nP -w -a -p "$csv" -iUDP >"$tmp/udp.out" 2>"$tmp/udp.err"; udp_rc=$?
if [ -s "$tmp/udp.err" ] || { [ "$udp_rc" != 0 ] && [ "$udp_rc" != 1 ]; }; then
  fail "lsof UDP query failed (rc $udp_rc): $(tr '\n' ' ' < "$tmp/udp.err")"
else
  bound="$(tail -n +2 "$tmp/udp.out" | grep -v -- '->' || true)"
  [ -z "$bound" ] && pass "no bound UDP sockets" || fail "bound UDP sockets: $(echo "$bound" | tr '\n' ';')"
fi

# Connection checks on loopback and on every active interface address.
addrs="127.0.0.1 ::1"
iface=""
if command -v ifconfig >/dev/null 2>&1; then
  iface="$(ifconfig 2>/dev/null | awk '
    /^[a-z0-9]+:/ { up = ($0 ~ /UP/ && $0 !~ /LOOPBACK/) }
    up && $1 == "inet" { print $2 }
    up && $1 == "inet6" && $2 !~ /^fe80/ { sub(/%.*/, "", $2); print $2 }')"
elif command -v ip >/dev/null 2>&1; then
  iface="$(ip -o addr show up scope global 2>/dev/null | awk '{ split($4, a, "/"); print a[1] }')"
fi
if [ -n "$iface" ]; then
  pass "active interface addresses: $(echo $iface)"
elif [ "${NO_LISTENER_ALLOW_NO_INTERFACE:-}" = 1 ]; then
  echo "NOTE  no active non-loopback interface (allowed for self-tests only)"
else
  fail "no active non-loopback interface address found to test"
fi
if [ "${#ports[@]}" -gt 0 ]; then
  for port in "${ports[@]}"; do
    for a in $addrs $iface; do
      r="$(python3 - "$a" "$port" <<'PY'
import socket, sys
host, port = sys.argv[1], int(sys.argv[2])
fam = socket.AF_INET6 if ":" in host else socket.AF_INET
s = socket.socket(fam, socket.SOCK_STREAM); s.settimeout(3)
try:
    s.connect((host, port)); print("open")
except ConnectionRefusedError:
    print("refused")
except Exception as e:
    print("error:" + type(e).__name__)
finally:
    s.close()
PY
)"
      case "$r" in
        refused) pass "$a port $port refused" ;;
        open) fail "$a port $port accepts connections" ;;
        *) fail "$a port $port not proven closed ($r)" ;;
      esac
    done
  done
fi
rm -rf "$tmp"
finish

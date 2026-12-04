#!/usr/bin/env bash
# Self-tests for scripts/check-no-listeners.sh: one positive case and
# negative cases for listeners, missing processes, missing tools, lsof
# errors and incomplete visibility. Uses only throwaway local processes.
set -uo pipefail
HERE="$(cd "$(dirname "$0")" && pwd -P)"
CHECK="$HERE/../check-no-listeners.sh"
T="$(mktemp -d "${TMPDIR:-/tmp}/no-listeners-test.XXXXXX")"
FAILS=0; RAN=0
PIDS=()
cleanup() { for p in "${PIDS[@]:-}"; do [ -n "$p" ] && kill "$p" 2>/dev/null; done; rm -rf "$T"; }
trap cleanup EXIT

free_port() { python3 -c 'import socket; s=socket.socket(); s.bind(("127.0.0.1",0)); print(s.getsockname()[1]); s.close()'; }

# start NAME PYTHON_BODY: background python process tagged NAME; prints pid
start() {
  local name="$1" body="$2"
  python3 -c "$body" "$name" >/dev/null 2>&1 &
  local pid=$!; PIDS+=("$pid"); sleep 1; echo "$pid"
}
SLEEP='import time,sys; time.sleep(120)'
TCP_ANY='import socket,sys,time,os
s=socket.socket(socket.AF_INET6); s.setsockopt(socket.IPPROTO_IPV6, socket.IPV6_V6ONLY, 0)
s.bind(("::", int(os.environ["PORT"]))); s.listen(); time.sleep(120)'
TCP_LO='import socket,sys,time,os
s=socket.socket(); s.bind(("127.0.0.1", int(os.environ["PORT"]))); s.listen(); time.sleep(120)'
UDP='import socket,sys,time
s=socket.socket(socket.AF_INET, socket.SOCK_DGRAM); s.bind(("0.0.0.0", 0)); time.sleep(120)'
CHILD_TCP='import subprocess,sys,time,os
subprocess.Popen([sys.executable, "-c", os.environ["CHILD"], "fw-test-child"]); time.sleep(120)'

expect() {  # expect DESCRIPTION WANT_RC [GREP] -- command...
  local desc="$1" want="$2" grep_for="$3"; shift 4
  RAN=$((RAN + 1))
  local out rc; out="$("$@" 2>&1)"; rc=$?
  if [ "$rc" = "$want" ] && { [ -z "$grep_for" ] || grep -q -- "$grep_for" <<<"$out"; }; then
    echo "ok    $desc"
  else
    echo "NOT OK $desc (rc $rc, want $want, expected '$grep_for')"; echo "$out" | sed 's/^/      /'
    FAILS=$((FAILS + 1))
  fi
}

P="$(free_port)"
if [ -z "$(ifconfig 2>/dev/null | awk '/^[a-z0-9]+:/{u=($0~/UP/&&$0!~/LOOPBACK/)} u&&$1=="inet"{print}')" ] &&
   [ -z "$(ip -o addr show up scope global 2>/dev/null)" ]; then
  echo "note: no active non-loopback interface on this host"
  pid="$(start fw-test-app "$SLEEP")"
  expect "negative: no interface to test fails without opt-in" 1 "no active non-loopback interface address" -- "$CHECK" "$pid" fw-test-app "$P"
  kill "$pid" 2>/dev/null; wait "$pid" 2>/dev/null
  export NO_LISTENER_ALLOW_NO_INTERFACE=1
fi

pid="$(start fw-test-app "$SLEEP")"
expect "positive: no listeners passes" 0 "NO-LISTENER CHECK: PASS" -- "$CHECK" "$pid" fw-test-app "$P"
expect "negative: expected process absent" 1 "no process matching" -- "$CHECK" "$pid" no-such-app "$P"
expect "negative: lsof unavailable" 1 "required tool unavailable" -- env LSOF=/nonexistent/lsof "$CHECK" "$pid" fw-test-app "$P"
cat > "$T/lsof-error" <<'S'
#!/bin/sh
echo "lsof: permission denied" >&2; exit 1
S
cat > "$T/lsof-blind" <<'S'
#!/bin/sh
exit 1
S
chmod +x "$T/lsof-error" "$T/lsof-blind"
expect "negative: lsof error" 1 "reported errors" -- env LSOF="$T/lsof-error" "$CHECK" "$pid" fw-test-app "$P"
expect "negative: lsof sees nothing (no visibility)" 1 "cannot see open files" -- env LSOF="$T/lsof-blind" "$CHECK" "$pid" fw-test-app "$P"
kill "$pid" 2>/dev/null; wait "$pid" 2>/dev/null
expect "negative: process exited" 1 "is not running" -- "$CHECK" "$pid" fw-test-app "$P"
expect "negative: invalid pid" 1 "invalid" -- "$CHECK" "notapid" fw-test-app "$P"

pid="$(PORT="$P" start fw-test-app "$TCP_ANY")"
expect "negative: listener on all interfaces" 1 "TCP listening sockets" -- "$CHECK" "$pid" fw-test-app "$P"
expect "negative: all-interface port open on loopback" 1 "127.0.0.1 port $P accepts" -- "$CHECK" "$pid" fw-test-app "$P"
kill "$pid" 2>/dev/null; wait "$pid" 2>/dev/null

pid="$(PORT="$P" start fw-test-app "$TCP_LO")"
Q="$(free_port)"
expect "negative: loopback-only listener on an unlisted port" 1 "TCP listening sockets" -- "$CHECK" "$pid" fw-test-app "$Q"
kill "$pid" 2>/dev/null; wait "$pid" 2>/dev/null

LAN="$(ifconfig 2>/dev/null | awk '/^[a-z0-9]+:/{u=($0~/UP/&&$0!~/LOOPBACK/)} u&&$1=="inet"{print $2; exit}')"
[ -n "$LAN" ] || LAN="$(ip -o -4 addr show up scope global 2>/dev/null | awk '{split($4,a,"/"); print a[1]; exit}')"
if [ -n "$LAN" ]; then
  TCP_IF='import socket,sys,time,os
s=socket.socket(); s.bind((os.environ["ADDR"], int(os.environ["PORT"]))); s.listen(); time.sleep(120)'
  pid="$(ADDR="$LAN" PORT="$P" start fw-test-app "$TCP_IF")"
  expect "negative: listener on the active interface only ($LAN)" 1 "$LAN port $P accepts" -- "$CHECK" "$pid" fw-test-app "$P"
  kill "$pid" 2>/dev/null; wait "$pid" 2>/dev/null
fi

pid="$(start fw-test-app "$UDP")"
expect "negative: bound UDP socket" 1 "bound UDP sockets" -- "$CHECK" "$pid" fw-test-app "$P"
kill "$pid" 2>/dev/null; wait "$pid" 2>/dev/null

pid="$(CHILD="$TCP_LO" PORT="$P" start fw-test-app "$CHILD_TCP")"
expect "negative: listener in a child process" 1 "TCP listening sockets" -- "$CHECK" "$pid" fw-test-app "$P"
pkill -P "$pid" 2>/dev/null; kill "$pid" 2>/dev/null; wait "$pid" 2>/dev/null

echo
echo "$((RAN - FAILS))/$RAN validator self-tests passed"
[ "$FAILS" = 0 ]

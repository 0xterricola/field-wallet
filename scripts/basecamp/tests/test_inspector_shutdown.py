import subprocess
import tempfile
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[3]


class InspectorShutdown(unittest.TestCase):
    def test_visibility_loss(self):
        source = (ROOT / "scripts/basecamp/sandbox.sh").read_text()
        helper = source.split(
            "# --- inspector visibility handling (begin) ---", 1
        )[1].split(
            "# --- inspector visibility handling (end) ---", 1
        )[0]

        cases = {
            "clean": 0,
            "live": 1,
            "no_previous_check": 1,
            "previous_failure": 1,
            "survivor": 1,
            "lsof_error": 1,
            "lsof_output": 1,
            "abnormal_exit": 1,
        }

        for mode, expected in cases.items():
            with self.subTest(mode=mode):
                with tempfile.TemporaryDirectory() as directory:
                    script = r'''
set -uo pipefail
SBX="$1"
mode="$2"
SANDBOX_TESTNET_SUBMISSION=1
AUTH_ISSUED=1
AUTH_REVOKED=0
AUTH_FAILED=0
checks=3
visible=1
insp_fail=0
LOG="$SBX/basecamp.log"
: > "$LOG"
visibility_marker_floor=0

auth_revoke() {
    AUTH_REVOKED=1
    echo "REVOKE: $1"
}

if [ "$mode" = live ]; then
    sleep 30 &
else
    if [ "$mode" = abnormal_exit ]; then
        (exit 7) &
    else
        (exit 0) &
    fi
fi

BC=$!
trap 'kill "$BC" 2>/dev/null || true' EXIT
pids="$BC"

if [ "$mode" != live ]; then
    for _ in $(seq 1 100); do
        kill -0 "$BC" 2>/dev/null || break
        sleep 0.01
    done
    if kill -0 "$BC" 2>/dev/null; then
        exit 99
    fi
fi

printf '%s\n' "$BC" > "$SBX/processes-seen.txt"
: > "$SBX/lsof.err"

rc=1
output=""

case "$mode" in
    no_previous_check) checks=0; visible=0 ;;
    previous_failure) insp_fail=1 ;;
    survivor) echo "$$" >> "$SBX/processes-seen.txt" ;;
    lsof_error) echo "permission denied" > "$SBX/lsof.err" ;;
    lsof_output) output="unexpected output" ;;
esac
''' + helper + r'''
result=0
inspector_visibility_lost "$rc" "$output" || result=$?
echo "RESULT=$result"
echo "REVOKED=$AUTH_REVOKED"
echo "CHECKS=$checks"
'''

                    result = subprocess.run(
                        ["bash", "-c", script, "test", directory, mode],
                        capture_output=True,
                        text=True,
                        timeout=10,
                    )

                    self.assertEqual(result.returncode, 0, result.stderr)
                    self.assertIn(f"RESULT={expected}", result.stdout)
                    self.assertIn("REVOKED=1", result.stdout)
                    self.assertIn(
                        f"CHECKS={0 if mode == 'no_previous_check' else 3}",
                        result.stdout,
                    )

                    evidence = (Path(directory) / "inspector.txt").read_text()
                    self.assertIn("visibility interruption", evidence)

                    if mode == "clean":
                        self.assertIn("check not counted", evidence)
                    else:
                        self.assertNotIn("check not counted", evidence)

                    print(f"PASS: {mode}")


if __name__ == "__main__":
    unittest.main()

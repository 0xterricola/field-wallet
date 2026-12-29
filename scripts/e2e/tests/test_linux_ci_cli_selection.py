"""Regression for CI fixture selection; no network, real build, or wallet."""
import os
from pathlib import Path
import shutil
import subprocess
import tempfile
import unittest

REPO = Path(__file__).resolve().parents[3]
PIN = "347821138182b9daf09b5a8472ef003d959f51b2"


class CliSelectionTests(unittest.TestCase):
    def setUp(self):
        self.tmp = tempfile.TemporaryDirectory()
        self.addCleanup(self.tmp.cleanup)
        self.root = Path(self.tmp.name)
        self.bin = self.root / "bin"
        self.bin.mkdir()
        self.cli = self.root / "fixture-cli"
        (self.cli / "share").mkdir(parents=True)
        (self.cli / "bin").mkdir()
        (self.cli / "share/FIELD_WALLET_LOCAL_DEVNET").write_text("devnet\n")
        (self.cli / "share/FIELD_WALLET_DEVNET_ALL_ROUTES").write_text("all-routes\n")
        self.executable(self.cli / "bin/field-wallet-cli", "printf '{\"ok\":false}\\n'\n")
        self.executable(self.bin / "uname", 'case "$1" in -s) echo Linux;; -m) echo x86_64;; esac\n')
        self.env = dict(os.environ, PATH=str(self.bin) + os.pathsep + os.environ["PATH"],
                        FIXTURE_CLI=str(self.cli), FIXTURE_LOG=str(self.root / "commands"))
        self.executable(self.bin / "git", f'''
case "$*" in
  *" clone "*|clone\ *) echo clone >> "$FIXTURE_LOG"; exit 27;;
  *"rev-parse HEAD") echo {PIN};;
  *"status --porcelain"*) ;;
  *) exit 90;;
esac
''')

    def executable(self, path, body):
        path.write_text("#!/bin/bash\nset -euo pipefail\n" + body)
        path.chmod(0o700)

    def run_script(self, *args):
        return subprocess.run(["bash", *map(str, args)], env=self.env,
                              capture_output=True, text=True, timeout=30)

    def test_common_builder_selects_allowed_fixture_before_lez_build(self):
        self.executable(self.bin / "nix", '''
printf '%s\\n' "$*" >> "$FIXTURE_LOG"
case "$*" in *"#cli-devnet-all-routes "*) echo "$FIXTURE_CLI";; *) exit 91;; esac
''')
        r = self.run_script(REPO / "ci/linux-sequencer-e2e.sh", "build", self.root / "build")
        # The mock clone is the deliberate stop, *after* the fixture host smoke test.
        self.assertEqual(r.returncode, 27, r.stdout + r.stderr)
        log = (self.root / "commands").read_text()
        self.assertIn("#cli-devnet-all-routes ", log)
        self.assertIn("clone\n", log)

    def check_reuse(self, valid):
        ci = self.root / "ci"
        ci.mkdir()
        shutil.copyfile(REPO / "ci/linux-all-routes-e2e.sh", ci / "linux-all-routes-e2e.sh")
        self.executable(ci / "linux-sequencer-e2e.sh", '''
case "$1" in
 build)
   mkdir -p "$2/lez"
   printf 'CLI=%s\\nLEZ_SRC=%s/lez\\nR0VM_BIN=/fake/r0vm\\nR0VM_SHA256=mock\\n' "$FIXTURE_CLI" "$2" > "$2/inputs.env"
   ;;
 check-r0vm) ;;
 *) exit 92;;
esac
''')
        self.executable(self.bin / "nix", '''
printf '%s\\n' "$1" >> "$FIXTURE_LOG"
[ "$1" = develop ]
[ "$CLI" = "$FIXTURE_CLI" ]
printf '{"result":"mock"}\\n'
''')
        if not valid:
            (self.cli / "share/FIELD_WALLET_DEVNET_ALL_ROUTES").unlink()
        r = self.run_script(ci / "linux-all-routes-e2e.sh", self.root / "build", self.root / "out")
        if valid:
            self.assertEqual(r.returncode, 0, r.stdout + r.stderr)
            self.assertEqual((self.root / "commands").read_text().count("\n"), 1)
            self.assertTrue((self.root / "commands").read_text().startswith("develop\n"))
        else:
            self.assertNotEqual(r.returncode, 0)
            self.assertIn("devnet-all-routes marker missing", r.stderr)
            self.assertFalse((self.root / "commands").exists())

    def test_all_routes_uses_the_shared_builder_output(self):
        self.check_reuse(True)

    def test_all_routes_refuses_missing_fixture_marker_before_execution(self):
        self.check_reuse(False)

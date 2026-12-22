"""Offline checks for the r0vm preflight in ci/linux-sequencer-e2e.sh.

The standalone sequencer executes programs through risc0's out-of-process executor, so the
Linux end-to-end run needs r0vm 3.1.0 at an explicit RISC0_SERVER_PATH inside its
reset-environment namespace. These tests run `check-r0vm` against fake r0vm binaries: no
build, no network, no sudo, no namespace.
"""
import hashlib
import os
from pathlib import Path
import re
import shutil
import subprocess
import tempfile
import unittest

ROOT = Path(__file__).resolve().parents[3]
SCRIPT = ROOT / "ci/linux-sequencer-e2e.sh"
LOCK = """[[package]]
name = "risc0-zkvm"
version = "{zkvm}"
source = "registry+https://github.com/rust-lang/crates.io-index"
"""


class R0vmPreflightTests(unittest.TestCase):
    def setUp(self):
        self.tmp = Path(tempfile.mkdtemp())
        self.lez = self.tmp / "lez"
        self.lez.mkdir()
        self.lock("3.1.0")

    def tearDown(self):
        shutil.rmtree(self.tmp)

    def lock(self, *versions):
        (self.lez / "Cargo.lock").write_text("".join(LOCK.format(zkvm=v) for v in versions))

    def fake(self, version_line="risc0-r0vm 3.1.0", mode=0o755, name="r0vm"):
        path = self.tmp / name
        path.write_text("#!/bin/sh\n[ \"$1\" = --version ] && echo '%s'\n" % version_line)
        path.chmod(mode)
        return path, hashlib.sha256(path.read_bytes()).hexdigest()

    def check(self, binary, sha):
        env = {"PATH": "/usr/bin:/bin", "HOME": str(self.tmp)}
        return subprocess.run(["bash", str(SCRIPT), "check-r0vm", str(binary), sha, str(self.lez)],
                              capture_output=True, text=True, env=env, timeout=30)

    def assertRefused(self, result, text):
        self.assertNotEqual(result.returncode, 0, result.stdout)
        self.assertIn(text, result.stderr)

    def test_accepts_the_recorded_r0vm_for_lez_risc0_zkvm(self):
        binary, sha = self.fake()
        result = self.check(binary, sha)
        self.assertEqual(result.returncode, 0, result.stderr)
        self.assertIn("r0vm 3.1.0 (sha256 %s) for risc0-zkvm 3.1.0" % sha, result.stdout)

    def test_missing_r0vm_is_actionable(self):
        result = self.check(self.tmp / "absent/r0vm", "0" * 64)
        self.assertRefused(result, "r0vm not found at")
        self.assertIn("build", result.stderr)
        self.assertIn("--r0vm", result.stderr)

    def test_refuses_a_relative_path_a_symlink_and_a_non_executable(self):
        binary, sha = self.fake()
        self.assertRefused(self.check("r0vm", sha), "not absolute")
        link = self.tmp / "link"
        link.symlink_to(binary)
        self.assertRefused(self.check(link, sha), "not a regular file")
        plain, plain_sha = self.fake(mode=0o644, name="plain")
        self.assertRefused(self.check(plain, plain_sha), "not executable")

    def test_refuses_another_build_or_version(self):
        binary, _ = self.fake()
        self.assertRefused(self.check(binary, "a" * 64), "not the recorded build")
        self.assertRefused(self.check(binary, "not-a-sha"), "64 lowercase hex")
        for line in ("risc0-r0vm 3.2.0", "risc0-r0vm 3.0.9", "r0vm", ""):
            other, sha = self.fake(version_line=line, name="r0vm-" + str(abs(hash(line))))
            self.assertRefused(self.check(other, sha), "expected 3.1.0")

    def test_refuses_when_lez_pins_another_or_an_ambiguous_risc0_zkvm(self):
        binary, sha = self.fake()
        self.lock("3.2.0")
        self.assertRefused(self.check(binary, sha), "LEZ pins risc0-zkvm '3.2.0'")
        self.lock("3.1.0", "2.3.0")
        self.assertRefused(self.check(binary, sha), "LEZ pins risc0-zkvm ''")

    def test_missing_r0vm_input_stops_before_the_namespace(self):
        args = ["--cli-devnet", "/x", "--lez-src", "/x", "--sequencer", "/x", "--wallet", "/x", "--out", "/x"]
        result = subprocess.run(["bash", str(SCRIPT), *args], capture_output=True, text=True,
                                env={"PATH": "/usr/bin:/bin"}, timeout=30)
        self.assertRefused(result, "missing --r0vm")


class ScriptContractTests(unittest.TestCase):
    """Static checks on what the script passes into the namespace and what it never sets."""

    def setUp(self):
        self.text = SCRIPT.read_text()

    def test_namespace_gets_risc0_server_path_and_no_dev_mode_or_executor_override(self):
        env_line = [l for l in self.text.splitlines() if "--reset-env" in l]
        self.assertEqual(len(env_line), 1)
        start = self.text.index("--reset-env")
        exec_env = self.text[start:start + 200]
        self.assertIn('RISC0_SERVER_PATH="$r0vm"', exec_env)
        self.assertNotIn("RISC0_DEV_MODE=", self.text.replace('"${RISC0_DEV_MODE+x}"', ""))
        self.assertNotIn("RISC0_EXECUTOR=", self.text.replace('"${RISC0_EXECUTOR+x}"', ""))

    def test_r0vm_is_pinned_to_the_reviewed_crate(self):
        self.assertIn("R0VM_VERSION=3.1.0\n", self.text)
        self.assertIn("R0VM_CRATE_SHA256=6bea073755e4e682273788d9db9da3b0d3e47eb3159eef59cb0c84038041efaf\n",
                      self.text)
        self.assertIn("cargo install --locked --no-track --path", self.text)
        self.assertIn("R0VM_BIN=%s\\nR0VM_SHA256=%s\\n", self.text)

    def test_inside_checks_run_before_the_sequencer_starts(self):
        inside = self.text.index('say "r0vm in the namespace (as the test user)"')
        start = self.text.index('setsid "$SEQ_BIN" start')
        self.assertLess(inside, start)
        self.assertIn("loopback-only check", self.text[:inside])


if __name__ == "__main__":
    unittest.main()

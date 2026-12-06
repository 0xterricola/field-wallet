#!/usr/bin/env python3
"""Entry-point scripts stay executable, in the working tree and in git."""
import os, subprocess, unittest

WT = os.path.abspath(os.path.join(os.path.dirname(__file__), "..", "..", ".."))
ENTRY_POINTS = [
    "scripts/basecamp/bc5.sh",
    "scripts/basecamp/build-b1-probe.sh",
    "scripts/basecamp/inventory.sh",
    "scripts/basecamp/lez-interop.sh",
    "scripts/basecamp/package.sh",
]


class ScriptModes(unittest.TestCase):
    def test_entry_points_executable_on_disk(self):
        for rel in ENTRY_POINTS:
            self.assertTrue(os.access(os.path.join(WT, rel), os.X_OK), rel)

    def test_entry_points_executable_in_git(self):
        # Recorded mode (index), or an unstaged change that restores 100755.
        out = subprocess.run(["git", "-C", WT, "ls-files", "-s", "--"] + ENTRY_POINTS,
                             capture_output=True, text=True, check=True).stdout
        modes = {line.split("\t")[1]: line.split()[0] for line in out.splitlines()}
        diff = subprocess.run(["git", "-C", WT, "diff", "--summary", "--"] + ENTRY_POINTS,
                              capture_output=True, text=True, check=True).stdout
        for rel in ENTRY_POINTS:
            self.assertIn(rel, modes, rel + " is not tracked")
            fixed = ("mode change 100644 => 100755 " + rel) in diff
            self.assertTrue(modes[rel] == "100755" or fixed, rel + " is " + modes[rel] + " in git")
            self.assertNotIn("mode change 100755 => 100644 " + rel, diff)


if __name__ == "__main__":
    unittest.main()

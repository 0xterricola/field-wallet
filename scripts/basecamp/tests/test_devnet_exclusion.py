"""The loopback demo build stays out of every release and catalog path.

Static checks over the repository (no nix, no network): the devnet Core and
cli-devnet are reachable only through their own outputs; release packaging,
the release workflow, signing verification and the ordinary CLI use the
ordinary Core; official pins and flake inputs are unchanged.
"""
from pathlib import Path
import re
import unittest

ROOT = Path(__file__).resolve().parents[3]
DEVNET_NAMES = ("devnet-lgx-portable", "devnet-lib", "cli-devnet", "FIELD_WALLET_LOCAL_DEVNET")


def read(rel):
    return (ROOT / rel).read_text()


class DevnetExclusionTests(unittest.TestCase):
    def test_release_paths_never_name_the_devnet_build(self):
        for rel in (".github/workflows/field-release-candidates.yml",
                    "scripts/basecamp/package.sh", "scripts/release/verify-signed-lgx.sh",
                    "docs/RELEASE_SIGNING.md"):
            text = read(rel)
            for name in DEVNET_NAMES:
                self.assertNotIn(name, text, f"{rel} names {name}")
        for path in (ROOT / ".github/workflows").glob("*.yml"):
            for name in DEVNET_NAMES:
                self.assertNotIn(name, path.read_text(), f"{path.name} names {name}")

    def test_release_packaging_builds_the_ordinary_core(self):
        package = read("scripts/basecamp/package.sh")
        # Each module is built from the committed revision, always its ordinary
        # lgx-portable output.
        self.assertEqual(re.findall(r'nix build "([^"]+)"', package), ["$ROOT&dir=$dir#lgx-portable"])
        self.assertIn("check-lgx.sh", package)
        self.assertIn("devnet-marker-scan.sh", read("scripts/basecamp/check-lgx.sh"))
        self.assertIn("devnet-marker-scan.sh", read("scripts/release/verify-signed-lgx.sh"))

    def test_only_cli_devnet_consumes_the_devnet_core(self):
        ui = read("modules/field_wallet_ui/flake.nix")
        self.assertEqual(ui.count("packages.${system}.devnet-lgx-portable"), 1)
        ordinary = ui[ui.index("cliFor = system:"):ui.index("cliDevnetFor = system:")]
        self.assertIn("inputs.field_wallet.packages.${system}.lgx-portable", ordinary)
        self.assertNotIn("devnet", ordinary.split("# Loopback-only demo CLI")[0])
        devnet = ui[ui.index("cliDevnetFor = system:"):ui.index("cliWith = system:")]
        self.assertIn('name = "field-wallet-cli-devnet";', devnet)
        self.assertIn("devnet-lgx-portable", devnet)
        self.assertIn("assert coreRev == reviewedCoreRev;", devnet)
        self.assertIn("assert lezRev == reviewedLezRev;", devnet)
        self.assertIn('reviewedCoreRev = "6f12c2528ac9c113fbc40853dcde10f4eb12dbb2";', ui)
        self.assertIn('reviewedLezRev = "347821138182b9daf09b5a8472ef003d959f51b2";', ui)
        # The ordinary CLI keeps its name and script; only the devnet one marks itself.
        self.assertIn("chmod +x $out/bin/field-wallet-cli${extra}", ui)
        self.assertIn('name = "field-wallet-cli";', ordinary)
        self.assertIn('extra = "";', ordinary)
        # Exposed for Apple silicon only, beside the ordinary cli.
        self.assertIn("cli-devnet = cliDevnetFor system;", ui)
        self.assertNotIn("cli-devnet", ui[ui.index("apps = lib.mapAttrs"):])

    def test_core_flake_keeps_the_flag_inside_the_devnet_outputs(self):
        core = read("modules/field_wallet/flake.nix")
        for line in ("assert !(carriesDevnet pkgs.lib);",
                     "assert !(pkgs ? lib-portable) || !(carriesDevnet pkgs.lib-portable);",
                     "assert !(carriesDevnet testnetLib);", "assert carriesDevnet devnetLib;",
                     "assert !(carriesFlag devnetLib);"):
            self.assertIn(line, core)
        inputs = core[core.index("inputs = {"):core.index("outputs =")]
        self.assertEqual(re.findall(r"^\s*([A-Za-z_-]+)\.url", inputs, re.M),
                         ["logos-module-builder", "nix-bundle-lgx", "lez_core"])
        self.assertIn("logos-execution-zone-module?rev=6f12c2528ac9c113fbc40853dcde10f4eb12dbb2", inputs)

    def test_platform_discovery_is_lazy_but_all_package_values_are_guarded(self):
        core = read("modules/field_wallet/flake.nix")
        guards = core.split("safetyChecks =", 1)[1].split("checkedPackages =", 1)[0]
        self.assertEqual(len(re.findall(r"^\s*assert ", guards, re.M)), 20)
        self.assertIn("builtins.mapAttrs (_: value: assert safetyChecks; value) checkedPackages", core)
        workflow = read(".github/workflows/field-linux-all-routes-e2e.yml")
        self.assertIn("Verify catalog platform discovery (no build)", workflow)
        self.assertIn('builtins.tryEval ((builtins.getAttr s p) ? "lgx-portable")', workflow)

    def test_cmake_keeps_devnet_off_and_exclusive(self):
        cmake = read("modules/field_wallet/CMakeLists.txt")
        self.assertRegex(cmake, r'option\(FIELD_WALLET_LOCAL_DEVNET\s+"[^"]+"\s+OFF\)')
        self.assertIn("The local devnet build excludes every testnet submission mode", cmake)
        gate = read("modules/field_wallet/src/submission_gate.h")
        self.assertIn('#error "The local devnet build excludes every testnet submission mode"', gate)

    def test_ordinary_module_source_compiles_no_devnet_code(self):
        src = read("modules/field_wallet/src/field_wallet_module.cpp")
        marker = "FIELD_WALLET_LOCAL_DEVNET_BUILD_NOT_FOR_RELEASE"
        self.assertNotIn(marker, src)
        self.assertEqual(read("modules/field_wallet/src/local_devnet.h").count(marker), 1)
        header = read("modules/field_wallet/src/local_devnet.h")
        at = header.index(marker)
        self.assertGreater(at, header.rindex("#if defined(FIELD_WALLET_LOCAL_DEVNET_BUILD)", 0, at))
        self.assertIn('#if defined(FIELD_WALLET_LOCAL_DEVNET_BUILD)\n#include "local_devnet.h"\n#endif', src)


if __name__ == "__main__":
    unittest.main()

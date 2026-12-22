"""The Testimonial demo flakes build directly from a checkout with the reviewed pins.

Offline, no nix. Their locks must be modules/field_wallet_ui/flake.lock with
only the local inputs changed:
- the core demo: field_wallet -> ../../../../modules/field_wallet;
- the UI demo: testimonial_demo -> .., and its field_wallet -> the same
  committed Field Core.
Their inputs and sources must resolve inside the committed tree, with no
staging. Update these locks together with the UI lock.
"""
import json
from pathlib import Path
import re
import unittest

ROOT = Path(__file__).resolve().parents[3]
DEMO = ROOT / "sdk/cpp/examples/testimonial-demo"
CORE_REV = "6f12c2528ac9c113fbc40853dcde10f4eb12dbb2"
LEZ_REV = "347821138182b9daf09b5a8472ef003d959f51b2"
BUILDER_REV = "4b7998272c5ec014bcac4bf1c7dbe7602c63a3c1"
FIELD = "../../../../modules/field_wallet"


def load(rel):
    return json.loads((ROOT / rel).read_text())


def without(nodes, *names):
    return {k: v for k, v in nodes.items() if k not in names}


class DemoFlakeLockTests(unittest.TestCase):
    def setUp(self):
        self.ui = load("modules/field_wallet_ui/flake.lock")
        self.core = load("sdk/cpp/examples/testimonial-demo/flake.lock")
        self.demo_ui = load("sdk/cpp/examples/testimonial-demo/ui/flake.lock")

    def test_core_demo_lock_is_the_reviewed_ui_lock(self):
        n = self.core["nodes"]
        self.assertEqual(self.core["version"], self.ui["version"])
        self.assertEqual(n["root"], self.ui["nodes"]["root"])
        self.assertEqual(without(n, "field_wallet"), without(self.ui["nodes"], "field_wallet"))
        fw = n["field_wallet"]
        self.assertEqual(fw["inputs"], self.ui["nodes"]["field_wallet"]["inputs"])
        self.assertEqual(fw["locked"], {"path": FIELD, "type": "path"})
        self.assertEqual(fw["original"], fw["locked"])
        self.assertEqual(fw["parent"], [])

    def test_ui_demo_lock_shares_the_reviewed_pins(self):
        n = self.demo_ui["nodes"]
        r = self.ui["nodes"]["root"]["inputs"]
        self.assertEqual(n["root"]["inputs"], {
            "logos-module-builder": r["logos-module-builder"],
            "nix-bundle-lgx": r["nix-bundle-lgx"],
            "testimonial_demo": "testimonial_demo"})
        demo = n["testimonial_demo"]
        self.assertEqual(demo["locked"], {"path": "..", "type": "path"})
        self.assertEqual(demo["parent"], [])
        self.assertEqual(demo["inputs"], {"field_wallet": "field_wallet",
                                          "logos-module-builder": r["logos-module-builder"],
                                          "nix-bundle-lgx": r["nix-bundle-lgx"]})
        fw = n["field_wallet"]
        self.assertEqual(fw["locked"], {"path": FIELD, "type": "path"})
        self.assertEqual(fw["parent"], ["testimonial_demo"])
        self.assertEqual(without(n, "root", "testimonial_demo", "field_wallet"),
                         without(self.ui["nodes"], "root", "field_wallet"))

    def test_reviewed_pins(self):
        for lock in (self.core, self.demo_ui):
            text = json.dumps(lock)
            for rev in (CORE_REV, LEZ_REV, BUILDER_REV):
                self.assertIn(rev, text)
            n = lock["nodes"]
            self.assertEqual(n[n["root"]["inputs"]["logos-module-builder"]]["locked"]["rev"], BUILDER_REV)

    def test_inputs_and_headers_resolve_inside_the_source(self):
        core = (DEMO / "flake.nix").read_text()
        self.assertIn(f'field_wallet.url = "path:{FIELD}";', core)
        self.assertTrue((DEMO / FIELD / "flake.nix").resolve().is_file())
        self.assertIn("FIELD_PROVIDER_SDK_INCLUDE=${../../include}", core)
        self.assertTrue((DEMO / "../../include/field/provider/client.hpp").is_file())
        self.assertIn('testimonial_demo.url = "path:..";', (DEMO / "ui/flake.nix").read_text())
        for src in ("src/testimonial_demo.cpp", "src/testimonial_demo_flow.hpp"):
            self.assertNotRegex((DEMO / src).read_text(), r'#include "\.\./include/')
        for script in ("build.sh", "ui/build.sh"):
            text = (DEMO / script).read_text()
            self.assertNotIn("mktemp", text)
            self.assertNotIn("--override-input", text)
            self.assertIn("--no-update-lock-file", text)
            self.assertIn('nix build ".#$TARGET"', text)

    def test_publication_stays_closed(self):
        self.assertIn("inline constexpr bool kReleaseWalletTestimonial = false;",
                      (ROOT / "modules/field_wallet_ui/src/ReleaseRoutes.h").read_text())


if __name__ == "__main__":
    unittest.main()

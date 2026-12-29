"""The Testimonial flakes build directly from a checkout with the reviewed pins.

Offline, no nix. Their locks must be modules/field_wallet_ui/flake.lock with
only the local inputs changed:
- testimonial (core): field_wallet -> ../../../../modules/field_wallet;
- testimonial_ui: testimonial -> .., and its field_wallet -> the same
  committed Field Core. Because field_wallet sits one level deeper there,
  every `follows` path into it gains the `testimonial` prefix: follows paths
  are absolute from the lock root.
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


def resolve(nodes, path):
    """The node a follows path names, from the lock root (KeyError if none)."""
    cur = "root"
    for seg in path:
        target = nodes[cur]["inputs"][seg]
        cur = target if isinstance(target, str) else resolve(nodes, target)
    return cur


def follows(nodes):
    for key, node in nodes.items():
        for name, target in node.get("inputs", {}).items():
            if isinstance(target, list):
                yield key, name, target


class TestimonialFlakeLockTests(unittest.TestCase):
    def setUp(self):
        self.ui = load("modules/field_wallet_ui/flake.lock")
        self.core = load("sdk/cpp/examples/testimonial-demo/flake.lock")
        self.demo_ui = load("sdk/cpp/examples/testimonial-demo/ui/flake.lock")

    def test_core_lock_is_the_reviewed_ui_lock(self):
        n = self.core["nodes"]
        self.assertEqual(self.core["version"], self.ui["version"])
        self.assertEqual(n["root"], self.ui["nodes"]["root"])
        self.assertEqual(without(n, "field_wallet"), without(self.ui["nodes"], "field_wallet"))
        fw = n["field_wallet"]
        self.assertEqual(fw["inputs"], self.ui["nodes"]["field_wallet"]["inputs"])
        self.assertEqual(fw["locked"], {"path": FIELD, "type": "path"})
        self.assertEqual(fw["original"], fw["locked"])
        self.assertEqual(fw["parent"], [])

    def test_ui_lock_shares_the_reviewed_pins(self):
        n = self.demo_ui["nodes"]
        r = self.ui["nodes"]["root"]["inputs"]
        self.assertEqual(n["root"]["inputs"], {
            "logos-module-builder": r["logos-module-builder"],
            "nix-bundle-lgx": r["nix-bundle-lgx"],
            "testimonial": "testimonial"})
        demo = n["testimonial"]
        self.assertEqual(demo["locked"], {"path": "..", "type": "path"})
        self.assertEqual(demo["parent"], [])
        self.assertEqual(demo["inputs"], {"field_wallet": "field_wallet",
                                          "logos-module-builder": r["logos-module-builder"],
                                          "nix-bundle-lgx": r["nix-bundle-lgx"]})
        fw = n["field_wallet"]
        self.assertEqual(fw["locked"], {"path": FIELD, "type": "path"})
        self.assertEqual(fw["parent"], ["testimonial"])
        # Apart from the prefix, every node is the reviewed one.
        unprefixed = json.loads(json.dumps(without(n, "root", "testimonial")))
        for node in unprefixed.values():
            for name, target in node.get("inputs", {}).items():
                if isinstance(target, list) and target[:1] == ["testimonial"]:
                    node["inputs"][name] = target[1:]
        unprefixed["field_wallet"]["locked"] = self.ui["nodes"]["field_wallet"]["locked"]
        unprefixed["field_wallet"]["original"] = self.ui["nodes"]["field_wallet"]["original"]
        unprefixed["field_wallet"]["parent"] = []
        self.assertEqual(unprefixed, without(self.ui["nodes"], "root"))

    def test_every_follows_resolves_to_the_reviewed_node(self):
        ref = self.ui["nodes"]
        for lock, prefix in ((self.core, []), (self.demo_ui, ["testimonial"])):
            n = lock["nodes"]
            count = 0
            for key, name, target in follows(n):
                node = resolve(n, target)   # KeyError: a follows into nothing
                orig = target[len(prefix):] if target[:1] == ["testimonial"] else target
                self.assertEqual(node, resolve(ref, orig), (key, name, target))
                count += 1
            self.assertGreater(count, 500)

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
        self.assertIn('testimonial.url = "path:..";', (DEMO / "ui/flake.nix").read_text())
        for src in ("src/testimonial.cpp", "src/testimonial_flow.hpp"):
            self.assertNotRegex((DEMO / src).read_text(), r'#include "\.\./include/')
        for script in ("build.sh", "ui/build.sh"):
            text = (DEMO / script).read_text()
            self.assertNotIn("mktemp", text)
            self.assertNotIn("--override-input", text)
            self.assertIn("--no-update-lock-file", text)
            self.assertIn('nix build ".#$TARGET"', text)

    def test_wallet_has_no_testimonial_specific_release_route(self):
        routes = (ROOT / "modules/field_wallet_ui/src/ReleaseRoutes.h").read_text()
        self.assertNotRegex(routes, r"(?i)testimonial")

    def test_generic_review_never_authorizes_execution_and_requires_submission_gate(self):
        core = ROOT / "modules/field_wallet/src"
        gate = (core / "generic_execution_gate.h").read_text()
        self.assertRegex(gate, r"kGenericProgramExecutionCapability\s*=\s*false\s*;")
        self.assertIn("official_core_actor_authorization_unavailable", gate)
        module = (core / "field_wallet_module.cpp").read_text()
        # Registry evidence alone never authorizes execution. The adapter may
        # advertise publication only after context + decoded IDL + activation.
        _, separator, rest = module.partition(
            "std::string FieldWalletModule::approval_verify_program_source(")
        self.assertTrue(separator, "Generic program-source review entry point missing")
        review = rest.split("std::string FieldWalletModule::", 1)[0]
        self.assertRegex(review, r'\{"executionAuthorized",\s*false\}')
        self.assertRegex(review, r'bool available\s*=\s*false;')
        self.assertIn("available=programApprovalContext(*request)&&", review)
        self.assertIn('=="decoded"&&', review)
        self.assertIn("!field::configuredSubmissionRefusal(", review)
        self.assertIn('{"publicationAvailable", available}', review)
        self.assertIn('User and acceptance packages require the manifest-covered source-built quote executable',
                      (core.parent / 'CMakeLists.txt').read_text())


if __name__ == "__main__":
    unittest.main()

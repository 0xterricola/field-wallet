#!/usr/bin/env python3
"""The TEST-ONLY field_b1_probe stays out of release packages, catalogs and
Field's dependencies."""
import json, os, re, unittest

WT = os.path.abspath(os.path.join(os.path.dirname(__file__), "..", "..", ".."))
PROBE = os.path.join(WT, "scripts", "basecamp", "field_b1_probe")
RELEASE_PATHS = ["modules", ".github", "scripts/release", "scripts/basecamp/package.sh"]


def files_under(rel):
    p = os.path.join(WT, rel)
    if os.path.isfile(p):
        yield p
        return
    for root, dirs, names in os.walk(p):
        dirs[:] = [d for d in dirs if d not in ("result", "result-tests", "build", ".git")]
        for n in names:
            yield os.path.join(root, n)


class ProbeIsolation(unittest.TestCase):
    def test_release_and_module_sources_never_name_the_probe(self):
        hits = []
        for rel in RELEASE_PATHS:
            for f in files_under(rel):
                try:
                    if "field_b1_probe" in open(f, encoding="utf-8", errors="ignore").read():
                        hits.append(os.path.relpath(f, WT))
                except OSError:
                    pass
        self.assertEqual(hits, [])

    def test_no_catalog_lists_the_probe(self):
        hits = [os.path.relpath(f, WT) for f in files_under(".")
                if re.search(r"catalog", os.path.basename(f), re.I) and f.endswith((".json", ".yml", ".yaml"))
                and "field_b1_probe" in open(f, encoding="utf-8", errors="ignore").read()]
        self.assertEqual(hits, [])

    def test_field_modules_do_not_depend_on_the_probe(self):
        for m in ("field_wallet", "field_wallet_ui"):
            meta = json.load(open(os.path.join(WT, "modules", m, "metadata.json")))
            deps = json.dumps(meta.get("dependencies", [])) + json.dumps(meta.get("optional_dependencies", []))
            self.assertNotIn("field_b1_probe", deps, m)

    def test_probe_is_marked_test_only(self):
        meta = json.load(open(os.path.join(PROBE, "metadata.json")))
        self.assertEqual(meta["name"], "field_b1_probe")
        self.assertEqual(meta["category"], "test")
        self.assertTrue(meta["version"].endswith("-test"))
        self.assertIn("TEST ONLY", meta["description"])

    def test_probe_package_goes_to_the_test_only_folder(self):
        s = open(os.path.join(WT, "scripts", "basecamp", "build-b1-probe.sh")).read()
        self.assertIn('OUT="$WT/.basecamp-out/test-only"', s)
        self.assertNotIn("field_b1_probe.lgx\" \"$WT/.basecamp-out/field", s)

    def test_probe_contract_copy_matches_field_methods_it_calls(self):
        lidl = open(os.path.join(PROBE, "lidl", "field_wallet.lidl")).read()
        for m in ("wallet_display_metadata_location()", "wallet_create_named(wallet_name: tstr, password: tstr, sequencer_addr: tstr)", "wallet_status()"):
            self.assertIn("method " + m, lidl)
        hdr = open(os.path.join(WT, "modules", "field_wallet", "src", "field_wallet_module.h")).read()
        for m in ("std::string wallet_display_metadata_location();",
                  "std::string wallet_create_named(const std::string& wallet_name, const std::string& password, const std::string& sequencer_addr);",
                  "std::string wallet_status();"):
            self.assertIn(m, hdr)


if __name__ == "__main__":
    unittest.main()

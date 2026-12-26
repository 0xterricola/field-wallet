#!/usr/bin/env python3
"""Unit tests for scripts/basecamp/checks.py."""
import os, plistlib, socket, sys, tempfile, threading, unittest
sys.path.insert(0, os.path.join(os.path.dirname(__file__), ".."))
import checks


def plist(d, name, data):
    with open(os.path.join(d, name + ".plist"), "wb") as f:
        plistlib.dump(data, f, fmt=plistlib.FMT_BINARY)


class PrefsDiff(unittest.TestCase):
    def setUp(self):
        self.b = tempfile.mkdtemp(); self.a = tempfile.mkdtemp()
        base = {"NSOSPLastRootDirectory": b"x" * 10, "NSNavPanelExpandedSizeForOpenMode": "{1, 2}"}
        plist(self.b, "co.logos.LogosBasecamp", base)
        plist(self.b, "co.logos.ui-host", {"walletDisplay": {"aa": {"displayName": "Real"}}})
        plist(self.a, "co.logos.ui-host", {"walletDisplay": {"aa": {"displayName": "Real"}}})
        self.allow = {"co.logos.LogosBasecamp:NSOSPLastRootDirectory"}
        self.base = base

    def test_unchanged_passes(self):
        plist(self.a, "co.logos.LogosBasecamp", self.base)
        self.assertEqual(checks.prefs_diff(self.b, self.a, self.allow)[1], [])

    def test_go_to_sheet_allowed_only_in_basecamp(self):
        key = "NSWindow Frame GoToSheet"
        frame = "1 2 3 4 0 0 1440 900 "
        allow = self.allow | {"co.logos.LogosBasecamp:" + key}

        plist(self.a, "co.logos.LogosBasecamp",
              dict(self.base, **{key: frame}))
        self.assertEqual(checks.prefs_diff(self.b, self.a, allow)[1], [])

        plist(self.a, "co.logos.ui-host", {key: frame})
        bad = checks.prefs_diff(self.b, self.a, allow)[1]
        self.assertTrue(any("ui-host" in b and key in b for b in bad))

    def test_spell_checker_window_frames_allowed_only_by_name(self):
        allow = self.allow | {"co.logos.LogosBasecamp:NSWindow Frame NSSpellCheckerSpellingPanel",
                              "co.logos.LogosBasecamp:NSWindow Frame NSSpellCheckerSubstitutionsPanel2"}
        plist(self.a, "co.logos.LogosBasecamp", dict(self.base, **{
            "NSWindow Frame NSSpellCheckerSpellingPanel": "1 2 3 4 0 0 1440 900 ",
            "NSWindow Frame NSSpellCheckerSubstitutionsPanel2": "5 6 7 8 0 0 1440 900 "}))
        self.assertEqual(checks.prefs_diff(self.b, self.a, allow)[1], [])
        plist(self.a, "co.logos.LogosBasecamp", dict(self.base, **{
            "NSWindow Frame NSSpellCheckerSpellingPanel": "1 2 3 4 0 0 1440 900 ",
            "NSWindow Frame FieldWalletMain": "1 2 3 4 0 0 1440 900 "}))
        bad = checks.prefs_diff(self.b, self.a, allow)[1]
        self.assertEqual(len(bad), 1)
        self.assertIn("FieldWalletMain", bad[0])
        plist(self.a, "co.logos.ui-host", {"walletDisplay": {"aa": {"displayName": "Changed"}}})
        self.assertTrue(any("ui-host" in b for b in checks.prefs_diff(self.b, self.a, allow)[1]))

    def test_allowed_domain_may_appear_and_change_but_others_still_fail(self):
        plist(self.a, "co.logos.LogosBasecamp", dict(self.base, NSNavPanelExpandedSizeForOpenMode="{3, 4}"))
        plist(self.a, "com.logos.ExecutionZoneWalletUI", {"configPath": "/sbx/wallet/config.json"})
        lines, bad = checks.prefs_diff(self.b, self.a, self.allow,
                                       ["co.logos.LogosBasecamp", "*ExecutionZoneWalletUI*"])
        self.assertEqual(bad, [])
        self.assertTrue(any("new preference domain com.logos.ExecutionZoneWalletUI" in l for l in lines))
        plist(self.a, "co.logos.ui-host", {"walletDisplay": {"aa": {"displayName": "Leak"}}})
        self.assertEqual(len(checks.prefs_diff(self.b, self.a, self.allow,
                                               ["co.logos.LogosBasecamp", "*ExecutionZoneWalletUI*"])[1]), 1)

    def test_allowlisted_key_change_passes(self):
        plist(self.a, "co.logos.LogosBasecamp", dict(self.base, NSOSPLastRootDirectory=b"y" * 20))
        lines, bad = checks.prefs_diff(self.b, self.a, self.allow)
        self.assertEqual(bad, []); self.assertEqual(len(lines), 1)

    def test_other_key_change_fails(self):
        plist(self.a, "co.logos.LogosBasecamp", dict(self.base, NSNavPanelExpandedSizeForOpenMode="{3, 4}"))
        self.assertEqual(len(checks.prefs_diff(self.b, self.a, self.allow)[1]), 1)

    def test_wallet_metadata_leak_fails_and_hides_values(self):
        plist(self.a, "co.logos.LogosBasecamp", self.base)
        plist(self.a, "co.logos.ui-host", {"walletDisplay": {"aa": {"displayName": "Real"},
                                                            "bb": {"displayName": "secret-name"}}})
        lines, bad = checks.prefs_diff(self.b, self.a, self.allow)
        self.assertEqual(len(bad), 1)
        self.assertIn("walletDisplay/bb/displayName", bad[0])
        self.assertNotIn("secret-name", " ".join(lines + bad))

    def test_allowlist_is_domain_specific(self):
        plist(self.a, "co.logos.LogosBasecamp", self.base)
        plist(self.a, "co.logos.ui-host", {"walletDisplay": {"aa": {"displayName": "Real"}},
                                           "NSOSPLastRootDirectory": b"z"})
        self.assertEqual(len(checks.prefs_diff(self.b, self.a, self.allow)[1]), 1)

    def test_new_or_vanished_domain_fails(self):
        plist(self.a, "co.logos.LogosBasecamp", self.base)
        plist(self.a, "co.logos.new", {"k": 1})
        self.assertTrue(any("new preference domain" in x for x in checks.prefs_diff(self.b, self.a, self.allow)[1]))
        os.remove(os.path.join(self.a, "co.logos.LogosBasecamp.plist"))
        self.assertTrue(any("vanished" in x for x in checks.prefs_diff(self.b, self.a, self.allow)[1]))

    def test_unreadable_fails(self):
        open(os.path.join(self.a, "co.logos.LogosBasecamp.plist"), "wb").write(b"garbage")
        self.assertTrue(any("unreadable" in x for x in checks.prefs_diff(self.b, self.a, self.allow)[1]))


class Markers(unittest.TestCase):
    def setUp(self):
        self.d = tempfile.mkdtemp()
        os.makedirs(os.path.join(self.d, "qt/plugins/qmltooling"))
        open(os.path.join(self.d, "qt/plugins/qmltooling/libqmldbg_inspector.dylib"), "wb").write(b"QmlInspector service")
        open(os.path.join(self.d, "QtQuickWidgets"), "wb").write(b"... QmlInspector ...")
        open(os.path.join(self.d, "clean.dylib"), "wb").write(b"nothing")

    def test_qt_plugins_and_generic_strings_are_not_inspector_hits(self):
        hits, qt = checks.scan_markers([self.d])
        self.assertEqual(hits, []); self.assertEqual(len(qt), 1)

    def test_logos_inspector_markers_are_hits(self):
        for m in (b"QML_INSPECTOR_PORT", b"[QmlInspector] Inspector server listening on port", b"_ZN15InspectorServer6attach"):
            p = os.path.join(self.d, "host.dylib"); open(p, "wb").write(b"x" + m + b"y")
            self.assertEqual(checks.scan_markers([self.d])[0], [p])


class LoadedLibs(unittest.TestCase):
    def test_qmldbg_loaded_fails(self):
        self.assertEqual(len(checks.loaded_libs(
            "/A/QtCore\n/App/Contents/Resources/qt/plugins/qmltooling/libqmldbg_tcp.dylib\n")), 1)

    def test_inspector_library_loaded_fails(self):
        self.assertEqual(len(checks.loaded_libs("/nix/store/x-logos-qt-mcp/lib/libqml-inspector.a\n")), 1)

    def test_normal_libraries_pass(self):
        self.assertEqual(checks.loaded_libs("/A/QtQml\n/A/QtQuickWidgets\n/p/modules/field_wallet/x.dylib\n"), [])


class DisplayMetadata(unittest.TestCase):
    """INI text in the shape QSettings::IniFormat writes for field_wallet_ui."""
    def setUp(self):
        self.path = "/sbx/profile/module_data/lez_core/x/wallet/storage.json"
        h = checks.wallet_display_key(self.path).split("/", 1)[1]
        self.ini = os.path.join(tempfile.mkdtemp(), "display-metadata.ini")
        with open(self.ini, "w") as f:
            f.write("[General]\nversion=1\n\n[walletDisplay]\n"
                    + h + "\\displayName=B6 Shared Label\n"
                    + h + "\\accountId=" + "a" * 64 + "\n"
                    + "ff\\displayName=\"Other, label\"\n")

    def test_label_found_by_storage_path(self):
        self.assertEqual(checks.display_label(self.ini, self.path), "B6 Shared Label")
        self.assertEqual(checks.main(["checks.py", "display-label", self.ini, self.path]), 0)

    def test_other_path_has_no_label(self):
        self.assertIsNone(checks.display_label(self.ini, self.path + "x"))
        self.assertEqual(checks.main(["checks.py", "display-label", self.ini, "/nope"]), 3)

    def test_quoted_value_and_keys(self):
        e = checks.ini_entries(self.ini)
        self.assertEqual(e["walletDisplay/ff/displayName"], "Other, label")
        self.assertEqual(e["version"], "1")
        self.assertTrue(all(k.startswith("walletDisplay/") or k == "version" for k in e))

    def test_account_label_keyed_by_wallet_path_and_account(self):
        import hashlib
        acct = "b" * 64
        h = checks.wallet_display_key(self.path).split("/", 1)[1]
        with open(self.ini, "a") as f:
            f.write(h + "\\accountNames\\" + hashlib.sha256(acct.encode()).hexdigest() + "=B6 Copy Account\n")
        self.assertEqual(checks.account_label(self.ini, self.path, acct), "B6 Copy Account")
        self.assertIsNone(checks.account_label(self.ini, self.path + "x", acct))
        self.assertIsNone(checks.account_label(self.ini, self.path, "c" * 64))
        self.assertEqual(checks.main(["checks.py", "account-label", self.ini, self.path, acct]), 0)
        self.assertEqual(checks.main(["checks.py", "account-label", self.ini, "/other", acct]), 3)
        self.assertEqual(checks.main(["checks.py", "account-label", "/missing.ini", self.path, acct]), 2)

    def test_unreadable(self):
        self.assertEqual(checks.main(["checks.py", "display-label", "/missing.ini", self.path]), 2)
        self.assertEqual(checks.main(["checks.py", "display-keys", "/missing.ini"]), 2)


class ProbeResult(unittest.TestCase):
    GOOD = {"probe": "field_b1_probe", "active": True, "reason": "enabled", "steps": {
        "lez_before": {"call_ok": True, "wallet_open": False},
        "lez_open": {"call_ok": True, "rc": 0},
        "lez_after": {"call_ok": True, "wallet_open": True},
        "field_metadata_location": {"call_ok": True, "ok": False, "code": "approval_not_authorized", "discloses_path": False},
        "field_create_named": {"call_ok": True, "ok": False, "code": "approval_not_authorized", "discloses_path": False},
        "field_status": {"call_ok": True, "ok": False, "code": "approval_not_authorized", "discloses_path": False},
        "done": {"completed": True, "holding_fixture": True}}}

    def write(self, data):
        import json
        p = os.path.join(tempfile.mkdtemp(), "b1-probe-result.json")
        with open(p, "w") as f:
            json.dump(data, f)
        return p

    def variant(self, step, key, value):
        import copy
        d = copy.deepcopy(self.GOOD)
        d["steps"][step][key] = value
        return d

    def test_complete_refusals_pass(self):
        lines, failed = checks.probe_result(self.write(self.GOOD))
        self.assertFalse(failed, lines)
        self.assertEqual(checks.main(["checks.py", "probe-result", self.write(self.GOOD)]), 0)

    def test_inactive_probe_fails(self):
        self.assertTrue(checks.probe_result(self.write({"active": False, "reason": "not_enabled"}))[1])

    def test_stale_session_fails(self):
        self.assertTrue(checks.probe_result(self.write(self.variant("lez_before", "wallet_open", True)))[1])

    def test_open_failure_fails(self):
        self.assertTrue(checks.probe_result(self.write(self.variant("lez_open", "rc", 7)))[1])

    def test_answered_or_disclosed_fails(self):
        self.assertTrue(checks.probe_result(self.write(self.variant("field_metadata_location", "discloses_path", True)))[1])
        self.assertTrue(checks.probe_result(self.write(self.variant("field_create_named", "code", "wallet_open_elsewhere")))[1])
        self.assertTrue(checks.probe_result(self.write(self.variant("field_status", "ok", True)))[1])

    def test_missing_steps_and_unreadable_fail(self):
        d = dict(self.GOOD); d = {k: v for k, v in d.items() if k != "steps"}; d["active"] = True
        self.assertTrue(checks.probe_result(self.write(d))[1])
        self.assertEqual(checks.main(["checks.py", "probe-result", "/missing.json"]), 1)


class Banner(unittest.TestCase):
    def serve(self, payload):
        srv = socket.socket(); srv.bind(("127.0.0.1", 0)); srv.listen(1)
        def run():
            c, _ = srv.accept()
            if payload is not None: c.sendall(payload)
            else:
                c.recv(64); c.sendall(b"HTTP/1.0 200 OK\r\n\r\n")
            c.close(); srv.close()
        threading.Thread(target=run, daemon=True).start()
        return srv.getsockname()[1]

    def test_multistream(self):
        self.assertEqual(checks.banner("127.0.0.1", self.serve(b"\x13/multistream/1.0.0\n"), 1), "libp2p multistream")

    def test_http(self):
        self.assertEqual(checks.banner("127.0.0.1", self.serve(None), 1), "http")

    def test_unreachable(self):
        s = socket.socket(); s.bind(("127.0.0.1", 0)); p = s.getsockname()[1]; s.close()
        self.assertTrue(checks.banner("127.0.0.1", p, 1).startswith("unreachable"))


class TestnetIsolation(unittest.TestCase):
    def manifest(self, d, name, deps):
        import json
        path = os.path.join(d, name + ".json")
        with open(path, "w") as f:
            json.dump({"name": name, "dependencies": deps}, f)
        return path

    def test_only_field_may_reach_lez_core_or_field(self):
        d = tempfile.mkdtemp()
        ok = [self.manifest(d, "lez_core", []),
              self.manifest(d, "field_wallet", ["lez_core"]),
              self.manifest(d, "field_wallet_ui", ["field_wallet"]),
              self.manifest(d, "package_manager", ["capability_module"])]
        self.assertEqual(checks.lez_competitors(ok), [])
        bad = [self.manifest(d, "lez_wallet_ui", ["lez_core"]),
               self.manifest(d, "accounts_ui", ["lez_core", "accounts"]),
               self.manifest(d, "other_app", ["field_wallet"]),
               self.manifest(d, "json_rpc_bridge", []),
               # Field's UI may not reach LEZ Core directly either.
               self.manifest(d, "field_wallet_ui2", ["lez_core"])]
        found = checks.lez_competitors(ok + bad)
        self.assertEqual(len(found), 5, found)
        self.assertTrue(any("JSON-RPC Bridge" in f for f in found))
        broken = os.path.join(d, "broken.json")
        with open(broken, "w") as f:
            f.write("{")
        self.assertEqual(len(checks.lez_competitors([broken])), 1)

    def test_policy_must_be_the_field_only_policy(self):
        d = tempfile.mkdtemp()
        repo = os.path.join(os.path.dirname(__file__), "..", "policies")
        field_only = os.path.join(repo, "lez-core-field-only.json")
        same = os.path.join(d, "same.json")
        with open(same, "w") as f:
            f.write('{"mode":"enforce","version":1,"restrictions":{"field_wallet":{"allowedCallers":["field_wallet_ui"]},"lez_core":{"allowedCallers":["field_wallet"]}}}')
        self.assertTrue(checks.same_policy(same, field_only))
        self.assertFalse(checks.same_policy(os.path.join(repo, "b1-probe.json"), field_only))
        self.assertFalse(checks.same_policy(os.path.join(repo, "lez-core-lez-wallet-only.json"), field_only))

    def test_policy_denials_are_reported(self):
        log = "x\nWARN access policy denies 'lez_wallet_ui' -> 'lez_core'\ny\n"
        self.assertEqual(checks.policy_denials(log), ["access policy denies 'lez_wallet_ui' -> 'lez_core'"])
        self.assertEqual(checks.policy_denials("Installing inter-module access policy: {}\n"), [])


class TestnetAuthorization(unittest.TestCase):
    SESSION = "0123456789abcdef0123456789abcdef"

    def test_written_owner_only_with_the_core_schema(self):
        import json, stat
        d = tempfile.mkdtemp()
        path = os.path.join(d, ".field-wallet-testnet-authorization")
        doc = checks.write_authorization(path, self.SESSION, "authorized", 111, 222, 3, now=1800000000)
        st = os.lstat(path)
        self.assertTrue(stat.S_ISREG(st.st_mode))
        self.assertEqual(st.st_mode & 0o777, 0o600)
        with open(path) as f:
            on_disk = json.load(f)
        self.assertEqual(on_disk, doc)
        self.assertEqual(on_disk["version"], 1)
        self.assertEqual(on_disk["heartbeat"], 1800000000)
        self.assertEqual(sorted(os.listdir(d)), [".field-wallet-testnet-authorization"])
        # Field's core reads exactly these keys and this file name.
        with open(os.path.join(os.path.dirname(__file__), "..", "..", "..",
                               "modules", "field_wallet", "src", "testnet_activation.h")) as f:
            core = f.read()
        for key in ("version", "session", "state", "heartbeat", "monitorPid"):
            self.assertIn('"%s"' % key, core)
        self.assertIn('".field-wallet-testnet-authorization"', core)
        self.assertIn('"FIELD_WALLET_TESTNET_SESSION"', core)

    def test_revocation_replaces_and_bad_input_writes_nothing(self):
        import json
        d = tempfile.mkdtemp()
        path = os.path.join(d, "auth")
        checks.write_authorization(path, self.SESSION, "authorized", 1, 2, 1)
        checks.write_authorization(path, self.SESSION, "revoked", 1, 2, 2)
        with open(path) as f:
            self.assertEqual(json.load(f)["state"], "revoked")
        for state, session in (("pending", self.SESSION), ("authorized", "ABC"),
                               ("authorized", self.SESSION.upper())):
            with self.assertRaises(ValueError):
                checks.write_authorization(path, session, state, 1, 2, 3)
        with open(path) as f:
            self.assertEqual(json.load(f)["state"], "revoked")
        self.assertEqual(os.listdir(d), ["auth"])

    def test_foreign_holders(self):
        out = "p100\nfcwd\np200\np300\n"
        self.assertEqual(checks.foreign_holders(out, ["100", "200", "300"]), [])
        self.assertEqual(checks.foreign_holders(out, ["100"]), ["200", "300"])
        self.assertEqual(checks.foreign_holders("", ["1"]), [])


class DownloadSource(unittest.TestCase):
    def write(self, d, name, doc):
        import json
        os.makedirs(os.path.join(d, name), exist_ok=True)
        path = os.path.join(d, name, "repositories.json")
        with open(path, "w") as f:
            f.write(doc if isinstance(doc, str) else json.dumps(doc))
        return path

    def test_only_github_only_keeps_the_storage_node_off(self):
        d = tempfile.mkdtemp()
        http = self.write(d, "a", {"schemaVersion": 1, "downloadSource": "http", "repositories": []})
        self.assertTrue(checks.download_sources([http])[1])
        for doc in ({"schemaVersion": 1, "downloadSource": "any"},
                    {"schemaVersion": 1, "downloadSource": "logos"},
                    {"schemaVersion": 1}, "{", []):
            bad = self.write(d, "b", doc)
            self.assertFalse(checks.download_sources([bad])[1], doc)
            self.assertFalse(checks.download_sources([http, bad])[1], doc)
        # Never set at all (no settings file): the default source is "any".
        self.assertFalse(checks.download_sources([])[1])
        self.assertEqual(checks.main(["checks.py", "download-source"]), 1)
        self.assertEqual(checks.main(["checks.py", "download-source", http]), 0)

    def test_competitor_check_ignores_absent_manifests(self):
        # An empty profile has no manifests; nothing is a competitor.
        self.assertEqual(checks.lez_competitors([]), [])


class AdapterCompetitors(unittest.TestCase):
    def test_exact_packages_and_rejections(self):
        import json
        with tempfile.TemporaryDirectory() as folder:
            def manifest(name, value):
                path=os.path.join(folder,name+".json")
                with open(path,"w") as f: json.dump(value,f)
                return path
            allowed=[manifest(name,{"name":name,"dependencies":deps}) for name,deps in [
                ("field_wallet",[]),("field_wallet_ui",["field_wallet"]),
                ("testimonial",["field_wallet"]),("testimonial_ui",["testimonial"])]]
            self.assertEqual(checks.adapter_competitors(allowed),[])
            for name,value in [
                ("lez_core",{"name":"lez_core","dependencies":[]}),
                ("other",{"name":"other","dependencies":["field_wallet"]}),
                ("field_bad",{"name":"field_wallet","dependencies":["lez_core"]}),
                ("app_bad",{"name":"testimonial","dependencies":[]}),
                ("malformed",[]),("bad_deps",{"name":"unknown","dependencies":{}})]:
                self.assertTrue(checks.adapter_competitors(allowed+[manifest(name,value)]),name)

if __name__ == "__main__":
    unittest.main(verbosity=1)

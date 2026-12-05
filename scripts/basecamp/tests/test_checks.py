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


if __name__ == "__main__":
    unittest.main(verbosity=1)

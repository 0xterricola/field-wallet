"""Fail-closed rules of the disposable loopback fixture (synthetic only)."""
import json
import os
import shutil
import unittest

from fixture_support import (Sequencer, answers_for, block_one, chain, fx, make_fixture, write)


class FixtureTests(unittest.TestCase):
    def setUp(self):
        self.chain = chain()
        self.seq = Sequencer(answers_for(self.chain))
        self.roots = []

    def tearDown(self):
        self.seq.close()
        for r in self.roots:
            shutil.rmtree(r, ignore_errors=True)

    def fixture(self, **override):
        root = make_fixture(self.seq.origin, self.chain, **override)
        self.roots.append(root)
        return root

    def refused(self, root, message):
        with self.assertRaises(fx.Refusal) as caught:
            fx.load_fixture(root)
        self.assertIn(message, str(caught.exception))
        self.assertNotIn(str(root), str(caught.exception))

    def test_valid_fixture_and_observed_chain(self):
        root, meta = fx.load_fixture(self.fixture())
        seen = fx.observe(meta)
        self.assertEqual(seen["zoneId"], self.chain["zone"])
        self.assertEqual(self.seq.calls, ["getChannelId", "getBlock", "getZoneId"])

    def test_root_must_be_owner_only(self):
        root = self.fixture()
        os.chmod(root, 0o755)
        self.refused(root, "0700")
        os.chmod(root, 0o700)
        link = root.with_name(root.name + "-link")
        os.symlink(root, link)
        try:
            self.refused(link, "0700")
        finally:
            link.unlink()
        self.refused(root.relative_to(root.anchor), "absolute")

    def test_files_must_be_owner_only_single_links(self):
        for name in ("fixture.json", "config.json", "storage.json", "password", fx.MARKER_FILE):
            root = self.fixture()
            os.chmod(root / name, 0o644)
            self.refused(root, "0600")
        root = self.fixture()
        os.link(root / "storage.json", root / "copy.json")
        self.refused(root, "single-linked")
        root = self.fixture()
        (root / "config.json").rename(root / "real-config.json")
        os.symlink(root / "real-config.json", root / "config.json")
        self.refused(root, "0600")
        root = self.fixture()
        (root / "password").unlink()
        self.refused(root, "missing")

    def test_marker_must_be_exact(self):
        root = self.fixture()
        write(root / fx.MARKER_FILE, fx.MARKER_TEXT + b"\n")
        self.refused(root, "marker")

    def test_fixture_must_be_local_devnet_with_reviewed_pins(self):
        self.refused(self.fixture(network="lez-testnet"), "local devnet")
        self.refused(self.fixture(coreRev="0" * 40), "reviewed official pins")
        self.refused(self.fixture(lezRev="0" * 40), "reviewed official pins")

    def test_endpoint_must_be_exact_loopback(self):
        for origin in ("https://testnet.lez.logos.co", "http://localhost:8545",
                       "http://127.0.0.1:8545/", "http://127.0.0.2:8545",
                       "http://127.0.0.1:80", "http://[::1]:8545", "http://127.0.0.1:08545"):
            self.refused(self.fixture(sequencer=origin), "http://127.0.0.1:PORT")

    def test_identity_must_be_canonical_and_derived(self):
        self.refused(self.fixture(zoneId="e" * 64), "zone does not match")
        self.refused(self.fixture(channelId="A" * 64), "invalid fixture identity")
        self.refused(self.fixture(recipientId=self.chain["zone"], senderId=self.chain["zone"]),
                     "must differ")

    def test_config_must_be_bound_to_the_fixture(self):
        root = self.fixture()
        write(root / "config.json", json.dumps({"zone_id": "e" * 64,
                                                "sequencer": {"sequencer_addr": self.seq.origin}}))
        self.refused(root, "not bound")
        write(root / "config.json", json.dumps({"zone_id": self.chain["zone"],
                                                "sequencer": {"sequencer_addr": "https://testnet.lez.logos.co"}}))
        self.refused(root, "not bound")

    def observe_refused(self, answers, message, status=200):
        seq = Sequencer(answers, status)
        try:
            _, meta = fx.load_fixture(make_fixture(seq.origin, self.chain))
            with self.assertRaises(fx.Refusal) as caught:
                fx.observe(meta)
            self.assertIn(message, str(caught.exception))
        finally:
            seq.close()

    def test_observation_refuses_another_chain(self):
        good = answers_for(self.chain)
        self.observe_refused(dict(good, getChannelId="5" * 64), "not the fixture's chain")
        regenesis = chain(timestamp=8)
        self.observe_refused(dict(good, getBlock=regenesis["block"]), "not the fixture's chain")
        self.observe_refused(dict(good, getZoneId="9" * 64), "zone does not match")
        tampered = bytearray(block_one())
        tampered[72] ^= 1
        import base64
        self.observe_refused(dict(good, getBlock=base64.b64encode(bytes(tampered)).decode()),
                             "hash does not match")
        self.observe_refused(dict(good, getBlock=base64.b64encode(block_one(block_id=2)).decode()),
                             "not block 1")
        self.observe_refused(dict(good, getBlock="%%%"), "not base64")
        self.observe_refused(dict(good, getChannelId=None), "malformed")

    def test_observation_never_follows_redirects_or_proxies(self):
        self.observe_refused(answers_for(self.chain), "refused or redirected", status=302)
        os.environ["HTTP_PROXY"] = os.environ["http_proxy"] = "http://127.0.0.1:9"
        os.environ["ALL_PROXY"] = "socks5://127.0.0.1:9"
        try:
            _, meta = fx.load_fixture(self.fixture())
            self.assertEqual(fx.observe(meta)["zoneId"], self.chain["zone"])
        finally:
            for k in ("HTTP_PROXY", "http_proxy", "ALL_PROXY"):
                os.environ.pop(k, None)

    def test_unreachable_endpoint_is_refused(self):
        _, meta = fx.load_fixture(self.fixture())
        self.seq.close()
        with self.assertRaises(fx.Refusal):
            fx.observe(meta)
        self.seq = Sequencer(answers_for(self.chain))


if __name__ == "__main__":
    unittest.main()

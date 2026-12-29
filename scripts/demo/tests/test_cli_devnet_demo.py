"""No subprocesses, wallet access, actual transactions or network beyond the
in-process loopback stand-in."""
import importlib.util
import os
from pathlib import Path
import shutil
import stat
import subprocess
import tempfile
import unittest
from unittest import mock

from fixture_support import RECIPIENT, SENDER, chain, fx, make_fixture

SPEC = importlib.util.spec_from_file_location(
    "demo", Path(__file__).resolve().parents[1] / "cli-devnet-demo.py")
d = importlib.util.module_from_spec(SPEC)
SPEC.loader.exec_module(d)


class Base58Tests(unittest.TestCase):
    # Vectors from the project's own codec (FieldWalletView.qml base58FromAccountHex,
    # tests/account_ui and the upstream LEZ account for initial key [7; 32]).
    VECTORS = {
        "aa" * 32: "CVDFLCAjXhVWiPXH9nTCTpCgVzmDVoiPzNJYuccr1dqB",
        "05632aee65b44d0049d2bdef740a5528d4174a379147586752b5a3943a7bf809":
            "N2k68narJVM21VGmt8V6nM5o9E38ASXxAwvLZzt7XjE",
    }

    def test_matches_the_project_codec(self):
        for hex_id, b58 in self.VECTORS.items():
            self.assertEqual(d.b58encode(bytes.fromhex(hex_id)), b58)
            self.assertEqual(d.account_bytes(b58), bytes.fromhex(hex_id))
            self.assertEqual(d.account_bytes(hex_id), bytes.fromhex(hex_id))
            self.assertTrue(d.same_account(b58, hex_id))

    def test_only_exact_32_byte_ids(self):
        b58 = self.VECTORS["aa" * 32]
        for bad in ("1" + b58, b58[:-1], b58 + "1", b58.replace("C", "0"), "AA" * 32,
                    "0x" + "aa" * 32, d.b58encode(bytes(31) + b"\x01"), d.b58encode(b"\x01" * 33), "", None):
            with self.subTest(bad=bad):
                self.assertFalse(d.same_account(bad, "aa" * 32))
        self.assertFalse(d.same_account(b58, "bb" * 32))
        zero = d.b58encode(bytes(32))
        self.assertEqual(zero, "1" * 32)
        self.assertTrue(d.same_account(zero, "00" * 32))


class DemoTests(unittest.TestCase):
    def setUp(self):
        self.chain = chain()
        self.fixture = {"network": fx.NETWORK, "coreRev": d.CORE_PIN, "lezRev": d.LEZ_PIN,
                        "senderId": SENDER, "recipientId": RECIPIENT,
                        "sequencer": "http://127.0.0.1:3040", "channelId": self.chain["channel"],
                        "genesisHash": self.chain["genesis"], "zoneId": self.chain["zone"]}

    def stub(self, *, review=None, approval=None, poll=None, after=(983, 11)):
        f = self.fixture
        calls = []
        looked = {f["senderId"]: 0, f["recipientId"]: 0}
        tx = "ab" * 32
        # As the real Core shows it: the payer in Base58.
        bounded = dict(kind="public", estimateUnavailable=False, maxCharge="20", requestId="1",
                       feeAtHead="9", reserveAtHead="9", quoteZone=f["zoneId"],
                       payer=d.b58encode(bytes.fromhex(f["senderId"])), tip="0", limitChosenBy="network_exact")
        approved_review = dict(ok=False, error="approval_required", requestId="1",
                               feeReview=bounded, amountBaseUnits="10",
                               **{"from": f["senderId"], "to": f["recipientId"]})

        def run(cmd, *args):
            calls.append((cmd, *args))
            if cmd == "status":
                return 0, dict(ok=True, walletState="open", executionAvailable=True, syncIncomplete=False)
            if cmd == "zone":
                return 0, dict(ok=True, zoneBinding=dict(
                    code="zone_already_bound", network=fx.NETWORK, pendingReopen=False,
                    **{k: f[k] for k in ("sequencer", "channelId", "genesisHash", "zoneId")}))
            if cmd == "balance":
                acct = args[0]
                index = 0 if acct == f["senderId"] else 1
                value = (1000, 1)[index] if not looked[acct] else after[index]
                looked[acct] += 1
                return 0, dict(ok=True, accountId=acct, accountKind="public",
                               balanceBaseUnits=str(value), syncIncomplete=False)
            if cmd == "send":
                for key, value in (review or {}).items():
                    if key == "feeReview":
                        approved_review["feeReview"].update(value)
                    else:
                        approved_review[key] = value
                return 2, approved_review
            if cmd == "approve":
                if isinstance(approval, Exception):
                    raise approval
                return approval if approval is not None else (
                    0, dict(ok=True, state="submitted", requestId="1", txHash=tx))
            if cmd == "poll":
                outcome = (poll or {}).get("outcome", "included")
                hash_value = (poll or {}).get("txHash", tx)
                return 0, dict(ok=True, request=dict(requestId="1", outcome=outcome, txHash=hash_value))
            self.fail(f"unexpected command {cmd}")

        return f, run, calls

    def exercise(self, stub, observe=None):
        f, run, calls = stub

        def observed(fixture):
            calls.append(("observe",))
            if observe:
                observe(len([c for c in calls if c[0] == "observe"]))

        return d.demo(run, f, 10, 20, observe=observed, sleep=lambda _: None, poll_attempts=2)

    def case_refuses(self, stub, text, approvals=0, polls=None, observe=None):
        with self.assertRaisesRegex(d.Refusal, text):
            self.exercise(stub, observe)
        names = [c[0] for c in stub[2]]
        self.assertEqual(names.count("approve"), approvals)
        if polls is not None:
            self.assertEqual(names.count("poll"), polls)

    def test_exact_intent_one_approval_and_expected_deltas(self):
        stub = self.stub()
        self.assertEqual(self.exercise(stub), ("ab" * 32, 17, 10))
        f, _, calls = stub
        names = [c[0] for c in calls]
        # Observed before any CLI call and again immediately before approval.
        self.assertEqual(names[0], "observe")
        self.assertEqual(names[names.index("approve") - 1], "observe")
        self.assertEqual(names.count("observe"), 2)
        self.assertIn(("send", "--from", f["senderId"], "--to", f["recipientId"],
                       "--amount", "10", "--max-fee", "20"), calls)
        self.assertIn(("approve", "1", "--accept-max-charge", "20"), calls)
        self.assertEqual(names.count("approve"), 1)

    def test_hex_payer_is_the_same_account(self):
        self.assertEqual(self.exercise(self.stub(review={"feeReview": {"payer": SENDER}}))[2], 10)

    def test_payer_of_another_account_refused_in_either_form(self):
        other = "cc" * 32
        for payer in (other, d.b58encode(bytes.fromhex(other)), "1" + d.b58encode(bytes.fromhex(SENDER)),
                      SENDER.upper(), None):
            with self.subTest(payer=payer):
                self.case_refuses(self.stub(review={"feeReview": {"payer": payer}}), "did not bind")

    def test_changed_chain_blocks_everything(self):
        def at_start(n):
            raise d.Refusal("loopback chain is not the fixture's chain")
        stub = self.stub()
        self.case_refuses(stub, "not the fixture's chain", observe=at_start)
        self.assertEqual([c[0] for c in stub[2]], ["observe"])

        def before_approval(n):
            if n == 2:
                raise d.Refusal("loopback zone does not match the fixture")
        stub = self.stub()
        self.case_refuses(stub, "zone does not match", 0, 0, observe=before_approval)
        self.assertIn("send", [c[0] for c in stub[2]])

    def test_mismatching_maximum_refused_before_approve(self):
        self.case_refuses(self.stub(review={"feeReview": {"maxCharge": "21"}}), "did not bind")

    def test_mismatching_recipient_refused_before_approve(self):
        self.case_refuses(self.stub(review={"to": "cc" * 32}), "did not bind")

    def test_signing_preview_shape_refused_before_approve(self):
        for revision in ({"estimateUnavailable": True}, {"feeAtHead": "21"}, {"tip": "1"},
                         {"kind": "shielding"}, {"limitChosenBy": "core"}):
            with self.subTest(revision=revision):
                self.case_refuses(self.stub(review={"feeReview": revision}), "did not bind")

    def test_unknown_reply_never_approved_twice_or_polled(self):
        self.case_refuses(self.stub(approval=(3, dict(ok=False, error="outcome_unknown"))),
                          "submission not confirmed", 1, 0)

    def test_lost_cli_reply_never_approved_twice_or_polled(self):
        self.case_refuses(self.stub(approval=d.Refusal("no response")), "outcome unknown", 1, 0)

    def test_poll_indeterminate_stops_without_resubmission(self):
        self.case_refuses(self.stub(poll=dict(outcome="indeterminate")), "unknown outcome", 1, 1)

    def test_poll_wrong_hash_refused(self):
        self.case_refuses(self.stub(poll=dict(txHash="ef" * 32)), "not correlated", 1, 1)

    def test_poll_wait_is_bounded(self):
        self.case_refuses(self.stub(poll=dict(outcome="submitted")), "inclusion not confirmed", 1, 2)

    def test_balance_evidence_required(self):
        for after in [(983, 10), (969, 11), (991, 11)]:
            with self.subTest(after=after):
                self.case_refuses(self.stub(after=after), "balance changes", 1, 1)

    def test_wrong_bound_zone_prevents_send_or_approval(self):
        f, run, calls = self.stub()

        def wrong_zone(cmd, *args):
            code, obj = run(cmd, *args)
            if cmd == "zone":
                obj["zoneBinding"]["zoneId"] = "00" * 32
            return code, obj
        self.case_refuses((f, wrong_zone, calls), "did not confirm")
        self.assertNotIn("send", [call[0] for call in calls])

    def test_ordinary_package_is_refused_before_invocation(self):
        with tempfile.TemporaryDirectory() as temp:
            with self.assertRaisesRegex(d.Refusal, "ordinary CLI"):
                d.packaged_cli(Path(temp))

    def test_fixture_lock_survives_repeat_invocation(self):
        root = make_fixture("http://127.0.0.1:3040", self.chain)
        try:
            resolved, fixture = d.load_fixture(root)
            d.make_runner(Path("/not/executed"), resolved, fixture)
            self.assertEqual(os.stat(resolved / "demo-session").st_mode & 0o777, 0o700)
            with self.assertRaisesRegex(d.Refusal, "already attempted"):
                d.make_runner(Path("/not/executed"), resolved, fixture)
        finally:
            shutil.rmtree(root)

    def test_host_sockets_get_a_short_owner_only_folder(self):
        # A deep fixture root (as on macOS under /private/var/folders) must not
        # put the host's sockets past the 103-byte Unix socket path limit.
        deep = tempfile.mkdtemp()
        os.chmod(deep, 0o700)
        nested = Path(deep, "d" * 60, "e" * 60)
        nested.mkdir(mode=0o700, parents=True)
        os.chmod(nested.parent, 0o700)
        root = nested / "fixture"
        os.rename(make_fixture("http://127.0.0.1:3040", self.chain), root)
        seen = {}

        def fake_run(argv, env, **kwargs):
            seen.update(env)
            return subprocess.CompletedProcess(argv, 0, b'{"ok":true}\n', b"")
        try:
            resolved, fixture = d.load_fixture(root)
            with mock.patch.object(d.subprocess, "run", fake_run):
                d.make_runner(Path("/not/executed"), resolved, fixture)("status")
            tmp = seen["TMPDIR"]
            self.assertEqual(tmp, os.path.realpath(tmp))
            self.assertFalse(tmp.startswith(str(resolved)))
            info = os.lstat(tmp)
            self.assertEqual((info.st_uid, stat.S_IMODE(info.st_mode)), (os.geteuid(), 0o700))
            self.assertLessEqual(len(tmp + "/logos_capability_module_c9f8c7aee4dd"), d.SOCKET_PATH_MAX)
            self.assertLessEqual(len(tmp) + 1 + d.SOCKET_NAME_MAX, d.SOCKET_PATH_MAX)
            self.assertEqual(seen["HOME"], str(resolved / "demo-session" / "home"))
            self.assertGreater(len(str(resolved / "demo-session")), d.SOCKET_DIR_MAX)
            shutil.rmtree(tmp)
        finally:
            shutil.rmtree(deep)

    def test_long_socket_folder_refused_and_removed(self):
        base = tempfile.mkdtemp()
        long_base = Path(base, "x" * 60)
        long_base.mkdir(mode=0o700)
        try:
            with self.assertRaisesRegex(d.Refusal, "too long for a local socket"):
                d.socket_dir(str(long_base))
            self.assertEqual(os.listdir(long_base), [])
        finally:
            shutil.rmtree(base)

    def test_socket_folder_must_be_fresh_and_owner_only(self):
        base = tempfile.mkdtemp()
        try:
            for mode, content in ((0o755, False), (0o700, True)):
                made = Path(base, "fwd.case")
                made.mkdir()
                os.chmod(made, mode)
                if content:
                    (made / "stale").write_text("")
                with mock.patch.object(d.tempfile, "mkdtemp", return_value=str(made)):
                    with self.assertRaisesRegex(d.Refusal, "fresh owner-only"):
                        d.socket_dir(base)
                shutil.rmtree(made, ignore_errors=True)
        finally:
            shutil.rmtree(base)


if __name__ == "__main__":
    unittest.main()

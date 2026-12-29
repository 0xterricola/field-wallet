"""Offline checks of the all-routes harness logic against a SIMULATED ledger.

Mock evidence only: no CLI, wallet, chain or network. It proves the harness
fails on a duplicate submission, an inexact credit, a credit before receipt,
a debit beyond the approved fee, and accepted incomplete keys; and that its
funding plan carries every private sender through R7 when each private route
costs a full reserve (the simulated ledger refuses a review the sender cannot
pay, as LEZ does with insufficient_balance_for_fee). The simulated recipient
wallet charges each receipt a privacy-preserving reserve and, without
--fee-payer, picks the receiving account as payer, as the official LEZ CLI
did when R6's receipt failed.

    PYTHONDONTWRITEBYTECODE=1 python3 -m unittest discover -s scripts/e2e/tests -v
"""
import importlib.util
from pathlib import Path
import tempfile
import unittest

HERE = Path(__file__).resolve().parent.parent
spec = importlib.util.spec_from_file_location("allroutes", HERE / "field-devnet-all-routes.py")
allroutes = importlib.util.module_from_spec(spec)
spec.loader.exec_module(allroutes)
fl = allroutes.fl

B58 = "123456789ABCDEFGHJKLMNPQRSTUVWXYZabcdefghijkmnopqrstuvwxyz"


def b58(byte):
    n = int.from_bytes(bytes([byte]) * 32, "big")
    out = ""
    while n:
        n, r = divmod(n, 58)
        out = B58[r] + out
    return out


P1, P2, Q1, Q2, FPUB = (b58(b) for b in (1, 2, 3, 4, 5))
OBSERVED_RESERVE = 5_170_328   # R3's reviewed reserve on the disposable LEZ 3478211 chain
HEX = {m: allroutes.lifecycle.b58_hex(m) for m in (P1, P2, Q1, Q2, FPUB)}


class Ledger:
    def __init__(self, faults=()):
        # P1 as LEZ's genesis-funded test account; the private senders start empty.
        self.bal = {HEX[P1]: 10**13, HEX[P2]: 0, HEX[Q1]: 0, HEX[Q2]: 0, HEX[FPUB]: 5000}
        self.reserve = OBSERVED_RESERVE
        self.public_fee = 50
        self.min_balance = {}   # lowest balance each private sender reached
        self.receipt_reserve = OBSERVED_RESERVE
        self.payer = None        # the recipient's fee payer, once created
        self.payer_bal = 0
        self.receipt_payers = []
        self.priv = 0
        self.pending = {}        # position -> (to, amount); positions never shift
        self.next_position = 100
        self.receipt_fee = 1_000_000   # what a receipt really costs; the rest is refunded
        self.requests = {}
        self.next = 1
        self.faults = set(faults)
        self.attempted = set()


def _publish(self, to, amount):
    self.pending[self.next_position] = (to, amount)
    self.next_position += 1


Ledger.publish = _publish


class FakeField:
    def __init__(self, ledger):
        self.l = ledger

    def balance(self, account):
        return self.l.bal[account]

    def __call__(self, *args):
        l = self.l
        cmd = args[0]
        if cmd == "status":
            return 0, {"ok": True, "walletState": "open"}
        if cmd == "send":
            sender, amount = args[2], int(args[args.index("--amount") + 1])
            if args[3] == "--to-keys":
                if "incomplete" in args[4] and "accept_bad_keys" not in l.faults:
                    return 2, {"ok": False, "error": "recipient_keys_invalid"}
                dest = "keys"
            else:
                dest = args[4]
            private = sender in (HEX[Q1], HEX[Q2])
            fee = l.reserve if private else l.public_fee
            # LEZ refuses a review the sender cannot pay.
            if l.bal[sender] < amount + fee:
                return 2, {"ok": False, "error": "insufficient_balance_for_fee"}
            rid = str(l.next)
            l.next += 1
            l.requests[rid] = (sender, dest, amount, fee)
            return 2, {"ok": False, "error": "approval_required", "requestId": rid,
                       "feeReview": {"maxCharge": str(fee) if private
                                     else "100",
                                     "feeAtHead": "90", "reserveAtHead": "90",
                                     "estimateUnavailable": False, "limitChosenBy": "network_buffer"}}
        if cmd == "approve":
            rid = args[1]
            if rid in l.attempted and "double_submit" not in l.faults:
                return 3, {"ok": False, "code": "approval_already_attempted"}
            l.attempted.add(rid)
            sender, dest, amount, fee = l.requests[rid]
            if "overcharge" in l.faults:
                fee = 10**5
            # Worst case: the whole reserve is spent (no surplus comes back).
            l.bal[sender] -= amount + fee
            if sender in (HEX[Q1], HEX[Q2]):
                l.min_balance[sender] = min(l.min_balance.get(sender, l.bal[sender]), l.bal[sender])
            if dest == "keys":
                l.publish("rp-address", amount)
                if "extra_payment" in l.faults:
                    l.publish("rp-address", amount)
                if "early_credit" in l.faults:
                    l.priv += amount
            else:
                l.bal[dest] += amount + (1 if "inexact" in l.faults else 0)
            return 0, {"ok": True, "state": "submitted", "txHash": "e" * 64}
        if cmd == "poll":
            return 0, {"ok": True, "request": {"outcome": "included"}}
        raise AssertionError(cmd)


class FakeRecipient:
    def __init__(self, ledger):
        self.l = ledger

    def balance(self, mention):
        if mention == "Private/rp":
            return self.l.priv
        if mention == self.l.payer:
            return self.l.payer_bal
        return self.l.bal[HEX[FPUB]]

    def new(self, kind, label):
        assert kind == "private"
        self.l.payer = f"Private/{label}"
        return self.l.payer

    def send(self, *args):
        # A shielding from the recipient's public account to its fee payer.
        src, dst, amount = args[1], args[3], int(args[5])
        assert src == f"Public/{FPUB}" and dst == self.l.payer, args
        self.l.bal[HEX[FPUB]] -= amount + self.l.public_fee
        self.l.payer_bal += amount
        return "f" * 64

    def pending(self):
        return sorted(self.l.pending)

    def __call__(self, *args, check=True):
        l = self.l
        payer = refund_to = None
        while args and args[0] in ("--fee-payer", "--refund-to"):
            if args[0] == "--fee-payer":
                payer = args[1]
            else:
                refund_to = args[1]
            args = args[2:]
        result = lambda code, out="": type("R", (), {"returncode": code, "stdout": out})()
        if args[:2] == ("pending", "list"):
            lines = [f"Syncing..."] + [
                f"Message {p}: to {to} at program authprog, from sender at program authprog, 96 bytes"
                for p, (to, _) in sorted(l.pending.items())]
            return result(0, "\n".join(lines) + "\n")
        if args[:2] == ("pending", "receive"):
            pos = int(args[3])
            if refund_to is not None and "refund_to_rejected" in l.faults:
                return result(2)   # option refused; nothing happens
            if pos not in l.pending or l.pending[pos][0] != "rp-address":
                return result(1)
            # The receipt reserve: from the named payer, else (as the LEZ CLI
            # chose) the receiving account itself, before it is credited.
            if payer is not None:
                if payer != l.payer or l.payer_bal < l.receipt_reserve:
                    return result(1)
                l.payer_bal -= l.receipt_reserve
            elif l.priv < l.receipt_reserve:
                return result(1)
            else:
                l.priv -= l.receipt_reserve
            l.receipt_payers.append(payer)
            refund = l.receipt_reserve - min(l.receipt_fee, l.receipt_reserve)
            if refund_to == FPUB and "ignore_refund_to" not in l.faults:
                l.bal[HEX[FPUB]] += refund          # public refund
            else:
                l.publish("payer-alias", refund)    # refund published to the payer's alias
            if "early_credit" not in l.faults:
                l.priv += l.pending[pos][1]
            del l.pending[pos]
            return result(0)
        raise AssertionError(args)


def run(faults=(), reserve=None, ledger_out=None):
    ledger = Ledger(faults)
    if reserve is not None:
        ledger.reserve = reserve
    if ledger_out is not None:
        ledger_out.append(ledger)
    work = tempfile.mkdtemp()
    (Path(work) / "recipient-receive-keys.txt").write_text("k\n")
    (Path(work) / "recipient-incomplete-keys.txt").write_text("k\n")
    state = {"work": work, "recipientPrivate": "Private/rp", "foreignPublic": f"Public/{FPUB}",
             "fieldAccounts": {"public": [f"Public/{P1}", f"Public/{P2}"],
                               "private": [f"Private/{Q1}", f"Private/{Q2}"]}}
    allroutes.lifecycle.recipient_wallet = lambda s: FakeRecipient(ledger)
    return allroutes.run_routes(FakeField(ledger), state)


class Harness(unittest.TestCase):
    def test_all_seven_routes_and_the_adversarial_case_pass(self):
        receipt = run()
        names = [r["route"].split()[0] for r in receipt]
        self.assertEqual(names, ["R1", "R2", "F2", "R3", "R4", "R5", "adversarial:", "fixture:", "R6", "R7"])
        for r in receipt:
            if "amount" in r:
                self.assertEqual(r["recipientCredit"], r["amount"])
                self.assertTrue(r["duplicateApprovalRefused"])

    def test_every_private_sender_is_funded_through_r7(self):
        ledgers = []
        receipt = run(ledger_out=ledgers)
        ledger = ledgers[0]
        # Q1 (R3, R4, R5) and Q2 (R7) never went negative with full reserves.
        self.assertGreaterEqual(ledger.min_balance[HEX[Q1]], 0)
        self.assertGreaterEqual(ledger.min_balance[HEX[Q2]], 0)
        by = {r["route"].split()[0]: r for r in receipt}
        self.assertEqual(by["R2"]["amount"], allroutes.private_funding("Q1"))
        self.assertTrue(by["F2"]["funding"])
        self.assertEqual(by["F2"]["amount"], allroutes.private_funding("Q2"))
        for name in ("R3", "R4", "R5", "R7"):
            self.assertEqual(by[name]["feeKind"], "private")
            self.assertEqual(by[name]["approvedFee"], OBSERVED_RESERVE)

    def test_the_failed_run_is_reproduced_by_the_old_funding(self):
        # The old plan credited Q1 with 9,000: R3's reserve alone was 5,170,328.
        saved = allroutes.private_funding
        allroutes.private_funding = lambda sender: 9000 if sender == "Q1" else 0
        try:
            with self.assertRaises(fl.Stop) as stop:
                run()
            self.assertIn("R3", str(stop.exception))
            self.assertIn("funding insufficient", str(stop.exception))
        finally:
            allroutes.private_funding = saved

    def test_a_reserve_beyond_the_budget_stops_before_submission(self):
        ledgers = []
        with self.assertRaises(fl.Stop) as stop:
            run(reserve=allroutes.PRIVATE_RESERVE_BUDGET + 1, ledger_out=ledgers)
        self.assertIn("exceeds the harness budget", str(stop.exception))
        # Nothing was approved for the refused private route.
        self.assertNotIn(HEX[Q1], ledgers[0].min_balance)

    def test_receipts_are_paid_by_the_recipients_funded_fee_payer(self):
        ledgers = []
        receipt = run(ledger_out=ledgers)
        ledger = ledgers[0]
        self.assertEqual(ledger.receipt_payers, [ledger.payer, ledger.payer])
        by = {r["route"].split()[0]: r for r in receipt}
        self.assertEqual(by["fixture:"]["funding"], allroutes.receipt_payer_funding())
        for name in ("R6", "R7"):
            self.assertEqual(by[name]["recipientCredit"], by[name]["amount"])
            self.assertEqual(by[name]["receiptFeeDebit"], OBSERVED_RESERVE)
            self.assertEqual(by[name]["receiptRefund"], OBSERVED_RESERVE - 1_000_000)
            self.assertEqual(by[name]["receiptNetFee"], 1_000_000)
            self.assertEqual(by[name]["receiptRefundRoute"], "public (--refund-to)")
            self.assertEqual(by[name]["receiptRefundPublications"], 0)
            self.assertTrue(by[name]["duplicateReceiveRefused"])
        self.assertEqual(ledger.payer_bal, allroutes.receipt_payer_funding() - 2 * OBSERVED_RESERVE)

    def test_the_failed_receipt_is_reproduced_without_a_fee_payer(self):
        # As in the real run: the empty receiving account pays and cannot.
        ledger = Ledger()
        ledger.publish("rp-address", 1100)
        rcpt = FakeRecipient(ledger)
        self.assertEqual(rcpt("pending", "receive", "--position", "100", check=False).returncode, 1)
        self.assertEqual(ledger.priv, 0)
        self.assertEqual(ledger.pending, {100: ("rp-address", 1100)})

    def test_an_underfunded_fee_payer_stops_before_a_receipt(self):
        saved = allroutes.receipt_payer_funding
        allroutes.receipt_payer_funding = lambda: allroutes.RECEIPT_RESERVE_BUDGET   # covers one
        try:
            with self.assertRaises(fl.Stop) as stop:
                run()
            self.assertIn("cannot cover both receipt reserves", str(stop.exception))
        finally:
            allroutes.receipt_payer_funding = saved

    def test_a_receipt_fee_beyond_the_budget_fails(self):
        ledgers = []
        saved = allroutes.receipt_payer_funding
        allroutes.receipt_payer_funding = lambda: 10 * allroutes.RECEIPT_RESERVE_BUDGET
        try:
            with self.assertRaises(fl.Stop) as stop:
                # A receipt that charges more than the budget.
                orig = Ledger.__init__
                def init(self, faults=()):
                    orig(self, faults)
                    self.receipt_reserve = allroutes.RECEIPT_RESERVE_BUDGET + 1
                Ledger.__init__ = init
                try:
                    run()
                finally:
                    Ledger.__init__ = orig
            self.assertIn("receipt fee debit", str(stop.exception))
        finally:
            allroutes.receipt_payer_funding = saved

    def test_a_refund_publication_is_never_taken_for_the_next_payment(self):
        # The failed run: R6's receipt published its fee refund to the payer's
        # alias, so R7 saw two owned pending messages. The diff picks R7's own.
        ledgers = []
        receipt = run({"refund_to_rejected"}, ledger_out=ledgers)
        by = {r["route"].split()[0]: r for r in receipt}
        self.assertEqual(by["R7"]["otherPendingAtReceipt"], 1)
        self.assertEqual(by["R7"]["recipientCredit"], by["R7"]["amount"])
        self.assertEqual(ledgers[0].priv, by["R6"]["amount"] + by["R7"]["amount"])
        # Both refund publications stay pending, unreceived and accounted apart.
        self.assertEqual(sorted(to for to, _ in ledgers[0].pending.values()),
                         ["payer-alias", "payer-alias"])

    def test_a_refund_published_despite_refund_to_stops_with_diagnostics(self):
        with self.assertRaises(fl.Stop) as stop:
            run({"ignore_refund_to"})
        self.assertIn("a refund was published although it was routed publicly", str(stop.exception))
        self.assertIn("pendingAfterReceipt", str(stop.exception))

    def test_old_count_based_selection_would_have_stopped(self):
        ledger = Ledger()
        ledger.publish("payer-alias", 4_000_000)   # R6's receipt refund
        ledger.publish("rp-address", 800)          # R7's payment
        self.assertEqual(len(FakeRecipient(ledger).pending()), 2)
        before = [{"position": 100, "to": "payer-alias", "toProgram": "authprog",
                   "from": "sender", "fromProgram": "authprog", "bytes": 96}]
        after = allroutes.pending_messages(FakeRecipient(ledger))
        new = [m for m in after if m["position"] not in {b["position"] for b in before}]
        self.assertEqual([m["to"] for m in new], ["rp-address"])

    def test_refused_refund_to_falls_back_only_when_nothing_changed(self):
        receipt = run({"refund_to_rejected"})
        by = {r["route"].split()[0]: r for r in receipt}
        for name in ("R6", "R7"):
            self.assertEqual(by[name]["receiptRefundRoute"], "payer alias (pending publication)")
            self.assertEqual(by[name]["receiptRefund"], 0)
            self.assertEqual(by[name]["receiptRefundPublications"], 1)
            self.assertEqual(by[name]["recipientCredit"], by[name]["amount"])

    def test_two_new_messages_from_one_route_stop_with_diagnostics(self):
        with self.assertRaises(fl.Stop) as stop:
            run({"extra_payment"})
        text = str(stop.exception)
        self.assertIn("expected exactly one new pending message from the route, found 2", text)
        self.assertIn("diagnostics", text)
        self.assertIn("pendingAfterRoute", text)

    def test_duplicate_submission_fails(self):
        with self.assertRaises(fl.Stop):
            run({"double_submit"})

    def test_inexact_credit_fails(self):
        with self.assertRaises(fl.Stop):
            run({"inexact"})

    def test_credit_before_receipt_fails(self):
        with self.assertRaises(fl.Stop):
            run({"early_credit"})

    def test_debit_beyond_the_approved_fee_fails(self):
        with self.assertRaises(fl.Stop):
            run({"overcharge"})

    def test_accepted_incomplete_keys_fail(self):
        with self.assertRaises(fl.Stop):
            run({"accept_bad_keys"})


if __name__ == "__main__":
    unittest.main()

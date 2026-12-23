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
        self.pending = []
        self.requests = {}
        self.next = 1
        self.faults = set(faults)
        self.attempted = set()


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
                                     else ("5000" if "--max-fee" in args else "100")}}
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
                l.pending.append(amount)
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
        return list(range(len(self.l.pending)))

    def __call__(self, *args, check=True):
        l = self.l
        payer = None
        if args[:1] == ("--fee-payer",):
            payer, args = args[1], args[2:]
        if args[:2] == ("pending", "receive"):
            pos = int(args[3])
            fail = type("R", (), {"returncode": 1})()
            if pos >= len(l.pending):
                return fail
            # The receipt reserve: from the named payer, else (as the LEZ CLI
            # chose) the receiving account itself, before it is credited.
            if payer is not None:
                if payer != l.payer or l.payer_bal < l.receipt_reserve:
                    return fail
                l.payer_bal -= l.receipt_reserve
            elif l.priv < l.receipt_reserve:
                return fail
            else:
                l.priv -= l.receipt_reserve
            l.receipt_payers.append(payer)
            if "early_credit" not in l.faults:
                l.priv += l.pending[pos]
            l.pending.pop(pos)
            return type("R", (), {"returncode": 0})()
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
            self.assertTrue(by[name]["duplicateReceiveRefused"])
        self.assertEqual(ledger.payer_bal, allroutes.receipt_payer_funding() - 2 * OBSERVED_RESERVE)

    def test_the_failed_receipt_is_reproduced_without_a_fee_payer(self):
        # As in the real run: the empty receiving account pays and cannot.
        ledger = Ledger()
        ledger.pending.append(1100)
        rcpt = FakeRecipient(ledger)
        self.assertEqual(rcpt("pending", "receive", "--position", "0", check=False).returncode, 1)
        self.assertEqual(ledger.priv, 0)
        self.assertEqual(ledger.pending, [1100])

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

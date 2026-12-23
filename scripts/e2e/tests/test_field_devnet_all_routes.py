"""Offline checks of the all-routes harness logic against a SIMULATED ledger.

Mock evidence only: no CLI, wallet, chain or network. It proves the harness
fails on a duplicate submission, an inexact credit, a credit before receipt,
a debit beyond the approved fee, and accepted incomplete keys.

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
HEX = {m: allroutes.lifecycle.b58_hex(m) for m in (P1, P2, Q1, Q2, FPUB)}


class Ledger:
    def __init__(self, faults=()):
        self.bal = {HEX[P1]: 10**6, HEX[P2]: 0, HEX[Q1]: 0, HEX[Q2]: 0, HEX[FPUB]: 5000}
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
            rid = str(l.next)
            l.next += 1
            fee = 50
            l.requests[rid] = (sender, dest, amount, fee)
            return 2, {"ok": False, "error": "approval_required", "requestId": rid,
                       "feeReview": {"maxCharge": "5000" if "--max-fee" in args else "100"}}
        if cmd == "approve":
            rid = args[1]
            if rid in l.attempted and "double_submit" not in l.faults:
                return 3, {"ok": False, "code": "approval_already_attempted"}
            l.attempted.add(rid)
            sender, dest, amount, fee = l.requests[rid]
            if "overcharge" in l.faults:
                fee = 10**5
            l.bal[sender] -= amount + fee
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
        return self.l.priv if mention == "Private/rp" else self.l.bal[HEX[FPUB]]

    def pending(self):
        return list(range(len(self.l.pending)))

    def __call__(self, *args, check=True):
        l = self.l
        if args[:2] == ("pending", "receive"):
            pos = int(args[3])
            if pos >= len(l.pending):
                return type("R", (), {"returncode": 1})()
            if "early_credit" not in l.faults:
                l.priv += l.pending[pos]
            l.pending.pop(pos)
            return type("R", (), {"returncode": 0})()
        raise AssertionError(args)


def run(faults=()):
    ledger = Ledger(faults)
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
        self.assertEqual(names, ["R1", "R2", "R3", "R4", "R5", "adversarial:", "R6", "R7"])
        for r in receipt:
            if "amount" in r:
                self.assertEqual(r["recipientCredit"], r["amount"])
                self.assertTrue(r["duplicateApprovalRefused"])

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

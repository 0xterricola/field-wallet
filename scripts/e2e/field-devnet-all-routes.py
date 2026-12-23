#!/usr/bin/env python3
"""Field-level lifecycle of every supported native route on a disposable chain.

REAL EXECUTION, disposable only. Field itself is the sender: the Field CLI
built with the devnet-all-routes Core (`field_wallet_ui#cli-devnet-all-routes`)
opens a disposable fixture wallet and, for each route, prepares, reviews,
is approved exactly once and submits through Field Core and official LEZ Core
0.8.1. The recipient side is measured independently with the official LEZ
wallet CLI (and Field's own CLI for Field's own accounts). The sequencer runs
on 127.0.0.1 in RISC0_DEV_MODE (proofs skipped), started by this script in a
fresh owner-only folder. Nothing touches a shared network, a personal wallet,
Basecamp or the public testnet.

Routes (Field accounts P1, P2 public; Q1, Q2 private; recipient F_pub public,
F_priv private by receive keys). P1 (genesis-funded) funds the private senders:
R2 credits Q1 and a funding shield F2 credits Q2, each with the routes' amounts
plus a full private reserve budget per route (PRIVATE_RESERVE_BUDGET):
  R1 public -> public                P1 -> P2
  R2 public -> owned private         P1 -> Q1
  R3 owned private -> owned private  Q1 -> Q2
  R4 owned private -> owned public   Q1 -> P2
  R5 owned private -> foreign public Q1 -> F_pub   (admitted; no receive step)
  R6 public -> foreign private       P1 -> keys    (recipient must receive)
  R7 owned private -> foreign private Q2 -> keys   (recipient must receive)
For each: the recipient's credit is exactly the amount; the sender's debit is
at least the amount and at most amount + the approved maximum (public fee) or
reviewed reserve (private fee); a second `approve` is refused
(approval_already_attempted) and changes no balance and no pending message.
For R6/R7: no credit before the recipient's `pending receive`; exactly the
amount after; a second receive is refused and credits nothing. The recipient
pays each receipt fee from its own funded private fee payer (--fee-payer),
whose debit is checked separately. Adversarial:
incomplete receive keys are refused by Field before anything is prepared.

    python3 scripts/e2e/field-devnet-all-routes.py \\
        --lez-checkout <clean LEZ at 347821138182b9daf09b5a8472ef003d959f51b2> \\
        --cli-devnet-all-routes <nix out path of field_wallet_ui#cli-devnet-all-routes> \\
        [--port 3042]

Prints one JSON receipt. Exit 0 only when every route passed. The work folder
(disposable data only) is kept; the sequencer is stopped on exit.
"""
import argparse
import importlib.util
import json
import os
from pathlib import Path
import signal
import subprocess
import sys
import time

HERE = Path(__file__).resolve().parent


def load(name, path):
    spec = importlib.util.spec_from_file_location(name, path)
    module = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(module)
    return module


lifecycle = load("fdl", HERE / "field-devnet-lifecycle.py")
fl, fx = lifecycle.fl, lifecycle.fx
demo = load("demo", HERE.parent / "demo" / "cli-devnet-demo.py")

AMOUNTS = {"R1": 4000, "R3": 1500, "R4": 700, "R5": 600, "R6": 1100, "R7": 800}

# Private senders pay their own fee from a reviewed reserve. LEZ re-prices it
# at submission; any surplus is not counted on as spendable here (on official
# Core 0.8.1 it may come back as a private pending credit Field cannot
# receive), so every private-sender route is funded for its amount plus a full
# reserve budget. Observed on the disposable LEZ 3478211 chain: 5,170,328 for
# R3; the budget leaves about 10x headroom. A review whose reserve exceeds the
# budget stops the run (the funding plan below would no longer hold) instead
# of failing later with insufficient_balance_for_fee.
PRIVATE_RESERVE_BUDGET = 50_000_000
# Which owned private account sends which routes.
PRIVATE_SENDER_ROUTES = {"Q1": ("R3", "R4", "R5"), "Q2": ("R7",)}


def private_funding(sender):
    """Base units an owned private sender needs for all its routes."""
    return sum(AMOUNTS[r] + PRIVATE_RESERVE_BUDGET for r in PRIVATE_SENDER_ROUTES[sender])


# The recipient's receipt of a foreign private payment (R6, R7) also pays a
# privacy-preserving fee. Left to choose, the official LEZ CLI picks the empty
# receiving account as payer and the receipt fails (observed: a 5,170,328
# reserve). The recipient fixture therefore gets its own owned private fee
# payer, shielded from its genesis-funded public account before R6 and named
# explicitly (--fee-payer) for both receipts, funded for a full reserve budget
# per receipt. Its debit is checked on its own; the receiving account's credit
# stays exact.
RECEIPT_RESERVE_BUDGET = 50_000_000
RECEIPTS = ("R6", "R7")


def receipt_payer_funding():
    return RECEIPT_RESERVE_BUDGET * len(RECEIPTS)


# R2 (public -> owned private, Q1) is Q1's funding; Q2 gets its own shielded
# funding step (F2) before R7. P1, the genesis-funded public account, pays
# both and all public fees.
AMOUNTS["R2"] = private_funding("Q1")
AMOUNTS["F2"] = private_funding("Q2")


class FieldCli:
    """The Field CLI on the disposable fixture, as the devnet demo runs it."""

    def __init__(self, package, state):
        package = Path(package)
        fl.require((package / "share/FIELD_WALLET_LOCAL_DEVNET").read_text() == "devnet\n" and
                   (package / "share/FIELD_WALLET_DEVNET_ALL_ROUTES").is_file(),
                   "not a cli-devnet-all-routes package")
        pins = json.loads((package / "share/FIELD_WALLET_DEVNET_PINS.json").read_text())
        fl.require(pins == {"coreRev": fx.CORE_PIN, "lezRev": fx.LEZ_PIN},
                   "cli pins are not the reviewed official ones")
        root = Path(state["fixture"])
        self.session = Path(state["work"]) / "field-session"
        self.session.mkdir(mode=0o700)
        home = self.session / "home"
        home.mkdir(mode=0o700)
        sockets = demo.socket_dir()
        self.env = {"HOME": str(home), "TMPDIR": str(sockets), "PATH": "/usr/bin:/bin:/usr/sbin:/sbin",
                    "FIELD_WALLET_DEVNET_SEQUENCER": state["sequencer"],
                    "FIELD_WALLET_DEVNET_CHANNEL_ID": state["channelId"],
                    "FIELD_WALLET_DEVNET_GENESIS_HASH": state["genesisHash"],
                    "FIELD_WALLET_V04_DISPOSABLE_ROOT": str(root),
                    "RISC0_DEV_MODE": "1"}
        self.home = home
        self.prefix = [str(package / "bin/field-wallet-cli"), "--session", str(self.session),
                       "--timeout", "1200",
                       "--wallet-config", str(root / "config.json"),
                       "--wallet-storage", str(root / "storage.json"),
                       "--password-file", str(root / "password")]

    def __call__(self, *args):
        result = subprocess.run(self.prefix + list(args), env=self.env, cwd=self.home,
                                stdin=subprocess.DEVNULL, capture_output=True, timeout=1800)
        lines = result.stdout.splitlines()
        fl.require(bool(lines), "Field CLI produced no result")
        return result.returncode, fx.parse(lines[-1])

    def balance(self, account_hex):
        code, data = self("balance", account_hex)
        fl.require(code == 0 and data.get("ok") is True and data.get("syncIncomplete") is False and
                   (data.get("accountKind") == "public" or data.get("privateStateSynced") is True),
                   "Field balance not verified")
        return int(data["balanceBaseUnits"])


def hexid(mention):
    return lifecycle.b58_hex(mention.split("/", 1)[1])


def run_routes(field, state):
    # Funding follows the reserve budget in force for this run.
    amounts = dict(AMOUNTS, R2=private_funding("Q1"), F2=private_funding("Q2"))
    receipt = []
    recipient = lifecycle.recipient_wallet(state)
    keys_file = Path(state["work"]) / "recipient-receive-keys.txt"
    accounts = state["fieldAccounts"]
    p1, p2 = hexid(accounts["public"][0]), hexid(accounts["public"][1])
    q1, q2 = hexid(accounts["private"][0]), hexid(accounts["private"][1])
    f_pub = state["foreignPublic"]

    code, status = field("status")
    fl.require(code == 0 and status.get("walletState") == "open", "Field did not open the fixture")

    def field_side(name, sender, args, amount, flag, credit, approve_extra=None):
        before_sender = field.balance(sender)
        before_credit = credit()
        code, review = field("send", "--from", sender, *args, "--amount", str(amount), *(approve_extra or []))
        if review.get("error") == "insufficient_balance_for_fee" or review.get("code") == "insufficient_balance_for_fee":
            raise fl.Stop(f"{name}: harness funding insufficient: sender balance {before_sender}, "
                          f"amount {amount}; fund it for amount + reviewed fee")
        fl.require(review.get("error") == "approval_required", f"{name}: review refused: {review.get('error')} {review.get('code')}")
        request = review["requestId"]
        charge = review["feeReview"]["maxCharge"] if "feeReview" in review else None
        if flag == "--accept-reserve":
            fl.require(charge is not None and int(charge) <= PRIVATE_RESERVE_BUDGET,
                       f"{name}: reviewed reserve {charge} exceeds the harness budget {PRIVATE_RESERVE_BUDGET}")
            fl.require(before_sender >= amount + int(charge),
                       f"{name}: harness funding insufficient: balance {before_sender} < amount {amount} + reserve {charge}")
        if flag == "--accept-max-charge" and approve_extra:
            charge = approve_extra[1]
        code, sent = field("approve", request, flag, str(charge))
        fl.require(code == 0 and sent.get("state") == "submitted", f"{name}: not submitted: {sent.get('error')} {sent.get('code')}")
        # No duplicate submission.
        code, again = field("approve", request, flag, str(charge))
        fl.require(again.get("code") == "approval_already_attempted", f"{name}: a second approval was not refused")
        for _ in range(60):
            code, polled = field("poll", request)
            if polled.get("request", {}).get("outcome") == "included":
                break
            time.sleep(2)
        else:
            raise fl.Stop(f"{name}: not included")
        after_sender = field.balance(sender)
        debit = before_sender - after_sender
        fl.require(amount <= debit <= amount + int(charge),
                   f"{name}: sender debit {debit} outside [amount, amount + approved fee]")
        return {"route": name, "requestId": request, "txHash": sent.get("txHash"),
                "amount": amount, "senderDebit": debit, "approvedFee": int(charge),
                "feeKind": "private" if flag == "--accept-reserve" else "public",
                "duplicateApprovalRefused": True, "before": before_credit}

    # R1 public -> public (Public Send at a user maximum)
    r = field_side("R1 public->public", p1, ["--to", p2], amounts["R1"], "--accept-max-charge",
                   lambda: field.balance(p2), approve_extra=["--max-fee", "5000"])
    after = field.balance(p2)
    fl.require(after - r["before"] == amounts["R1"], "R1: recipient credit is not exact")
    receipt.append(dict(r, recipientCredit=after - r["before"]))

    # R2 public -> owned private (shielding)
    r = field_side("R2 public->owned-private", p1, ["--to", q1], amounts["R2"], "--accept-max-charge",
                   lambda: field.balance(q1))
    after = field.balance(q1)
    fl.require(after - r["before"] == amounts["R2"], "R2: credit is not exact")
    receipt.append(dict(r, recipientCredit=after - r["before"]))

    # F2 funding: public -> owned private Q2 (a shielding with the same checks)
    r = field_side("F2 public->owned-private (funding Q2)", p1, ["--to", q2], amounts["F2"],
                   "--accept-max-charge", lambda: field.balance(q2))
    after = field.balance(q2)
    fl.require(after - r["before"] == amounts["F2"], "F2: credit is not exact")
    receipt.append(dict(r, recipientCredit=after - r["before"], funding=True))

    # R3 owned private -> owned private
    r = field_side("R3 private->owned-private", q1, ["--to", q2], amounts["R3"], "--accept-reserve",
                   lambda: field.balance(q2))
    after = field.balance(q2)
    fl.require(after - r["before"] == amounts["R3"], "R3: credit is not exact")
    receipt.append(dict(r, recipientCredit=after - r["before"]))

    # R4 owned private -> owned public (P2 is admitted by R1)
    r = field_side("R4 private->owned-public", q1, ["--to", p2], amounts["R4"], "--accept-reserve",
                   lambda: field.balance(p2))
    after = field.balance(p2)
    fl.require(after - r["before"] == amounts["R4"], "R4: credit is not exact")
    receipt.append(dict(r, recipientCredit=after - r["before"]))

    # R5 owned private -> another user's admitted public account
    r = field_side("R5 private->foreign-public", q1, ["--to", hexid(f_pub)], amounts["R5"],
                   "--accept-reserve", lambda: recipient.balance(f_pub))
    after = recipient.balance(f_pub)
    fl.require(after - r["before"] == amounts["R5"], "R5: credit is not exact")
    receipt.append(dict(r, recipientCredit=after - r["before"], recipientAction="none"))

    # Adversarial: incomplete keys are refused before anything is prepared.
    pending_before = recipient.pending()
    code, refused = field("send", "--from", p1, "--to-keys",
                          str(Path(state["work"]) / "recipient-incomplete-keys.txt"), "--amount", "1")
    fl.require(refused.get("error") == "recipient_keys_invalid", "incomplete keys were not refused")
    fl.require(recipient.pending() == pending_before, "something reached the recipient after a refusal")
    receipt.append({"route": "adversarial: incomplete receive keys", "refused": True})

    # The recipient's own fee payer for its receipts (disposable fixture only):
    # a new owned private account, shielded from the recipient's funded public
    # account, credited exactly, able to cover both receipt reserves.
    payer = recipient.new("private", "receipt-fee")
    payer_funding = receipt_payer_funding()
    payer_before = recipient.balance(payer)
    recipient.send("--from", f_pub, "--to", payer, "--amount", str(payer_funding))
    fl.require(recipient.balance(payer) - payer_before == payer_funding,
               "recipient fee payer: funding credit is not exact")
    fl.require(recipient.balance(payer) >= RECEIPT_RESERVE_BUDGET * len(RECEIPTS),
               "recipient fee payer cannot cover both receipt reserves")
    receipt.append({"route": "fixture: recipient receipt fee payer", "funding": payer_funding,
                    "payer": "owned private (recipient)"})

    # R6 / R7: foreign private by receive keys, then the recipient receives,
    # paying the receipt fee from its named fee payer.
    credited = {"total": recipient.balance(state["recipientPrivate"])}
    for name, sender, flag in (("R6 public->foreign-private", p1, "--accept-max-charge"),
                               ("R7 private->foreign-private", q2, "--accept-reserve")):
        amount = amounts[name.split()[0]]
        r = field_side(name, sender, ["--to-keys", str(keys_file)], amount, flag,
                       lambda: recipient.balance(state["recipientPrivate"]))
        positions = recipient.pending()
        fl.require(len(positions) == 1, f"{name}: expected exactly one pending message")
        unreceived = recipient.balance(state["recipientPrivate"])
        fl.require(unreceived == credited["total"], f"{name}: credited before the recipient received it")
        fee_before = recipient.balance(payer)
        fl.require(fee_before >= RECEIPT_RESERVE_BUDGET,
                   f"{name}: recipient fee payer holds {fee_before}, below the receipt reserve budget")
        recipient("--fee-payer", payer, "pending", "receive", "--position", str(positions[0]))
        after = recipient.balance(state["recipientPrivate"])
        fl.require(after - unreceived == amount, f"{name}: recipient credit is not exact")
        fee_debit = fee_before - recipient.balance(payer)
        fl.require(0 < fee_debit <= RECEIPT_RESERVE_BUDGET,
                   f"{name}: receipt fee debit {fee_debit} outside (0, {RECEIPT_RESERVE_BUDGET}]")
        fee_after = recipient.balance(payer)
        again = recipient("--fee-payer", payer, "pending", "receive", "--position", str(positions[0]),
                          check=False)
        fl.require(again.returncode != 0 and recipient.balance(state["recipientPrivate"]) == after,
                   f"{name}: a second receive was accepted or credited")
        fl.require(recipient.balance(payer) == fee_after, f"{name}: a refused second receive charged a fee")
        credited["total"] = after
        receipt.append(dict(r, pendingBeforeReceive=True, creditBeforeReceive=0,
                            recipientCredit=after - unreceived, duplicateReceiveRefused=True,
                            receiptFeePayer="recipient owned private", receiptFeeDebit=fee_debit))
    return receipt


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--lez-checkout", required=True, type=Path)
    ap.add_argument("--cli-devnet-all-routes", required=True, type=Path)
    ap.add_argument("--port", type=int, default=3042)
    args = ap.parse_args()
    fl.require(1024 <= args.port <= 65535, "port out of range")
    state = lifecycle.provision(args.lez_checkout, args.port, field_private=2, field_extra_public=1)
    out = {"evidence": "REAL EXECUTION on a disposable loopback sequencer (RISC0_DEV_MODE, proofs "
                       "skipped): Field CLI (devnet-all-routes Core, official LEZ Core 0.8.1) as "
                       "sender; recipient measured with the official LEZ CLI. Not public testnet.",
           "core": fx.CORE_PIN, "lez": fx.LEZ_PIN, "work": state["work"]}
    try:
        field = FieldCli(args.cli_devnet_all_routes, state)
        out["routes"] = run_routes(field, state)
        out["result"] = "pass"
    except (fl.Stop, fx.Refusal, demo.Refusal, KeyError, ValueError, subprocess.TimeoutExpired) as failure:
        out["result"] = "fail"
        out["reason"] = str(failure)
    finally:
        try:
            os.killpg(state["seqPid"], signal.SIGTERM)
        except ProcessLookupError:
            pass
    print(json.dumps(out, indent=2))
    return 0 if out["result"] == "pass" else 1


if __name__ == "__main__":
    try:
        sys.exit(main())
    except (fl.Stop, fx.Refusal) as failure:
        print(json.dumps({"result": "fail", "reason": str(failure)}))
        sys.exit(1)

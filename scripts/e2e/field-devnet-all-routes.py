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
F_priv private by receive keys):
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
amount after; a second receive is refused and credits nothing. Adversarial:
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

AMOUNTS = {"R1": 4000, "R2": 9000, "R3": 1500, "R4": 700, "R5": 600, "R6": 1100, "R7": 800}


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
        fl.require(review.get("error") == "approval_required", f"{name}: review refused: {review.get('error')} {review.get('code')}")
        request = review["requestId"]
        charge = review["feeReview"]["maxCharge"] if "feeReview" in review else None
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
    r = field_side("R1 public->public", p1, ["--to", p2], AMOUNTS["R1"], "--accept-max-charge",
                   lambda: field.balance(p2), approve_extra=["--max-fee", "5000"])
    after = field.balance(p2)
    fl.require(after - r["before"] == AMOUNTS["R1"], "R1: recipient credit is not exact")
    receipt.append(dict(r, recipientCredit=after - r["before"]))

    # R2 public -> owned private (shielding)
    r = field_side("R2 public->owned-private", p1, ["--to", q1], AMOUNTS["R2"], "--accept-max-charge",
                   lambda: field.balance(q1))
    after = field.balance(q1)
    fl.require(after - r["before"] == AMOUNTS["R2"], "R2: credit is not exact")
    receipt.append(dict(r, recipientCredit=after - r["before"]))

    # R3 owned private -> owned private
    r = field_side("R3 private->owned-private", q1, ["--to", q2], AMOUNTS["R3"], "--accept-reserve",
                   lambda: field.balance(q2))
    after = field.balance(q2)
    fl.require(after - r["before"] == AMOUNTS["R3"], "R3: credit is not exact")
    receipt.append(dict(r, recipientCredit=after - r["before"]))

    # R4 owned private -> owned public (P2 is admitted by R1)
    r = field_side("R4 private->owned-public", q1, ["--to", p2], AMOUNTS["R4"], "--accept-reserve",
                   lambda: field.balance(p2))
    after = field.balance(p2)
    fl.require(after - r["before"] == AMOUNTS["R4"], "R4: credit is not exact")
    receipt.append(dict(r, recipientCredit=after - r["before"]))

    # R5 owned private -> another user's admitted public account
    r = field_side("R5 private->foreign-public", q1, ["--to", hexid(f_pub)], AMOUNTS["R5"],
                   "--accept-reserve", lambda: recipient.balance(f_pub))
    after = recipient.balance(f_pub)
    fl.require(after - r["before"] == AMOUNTS["R5"], "R5: credit is not exact")
    receipt.append(dict(r, recipientCredit=after - r["before"], recipientAction="none"))

    # Adversarial: incomplete keys are refused before anything is prepared.
    pending_before = recipient.pending()
    code, refused = field("send", "--from", p1, "--to-keys",
                          str(Path(state["work"]) / "recipient-incomplete-keys.txt"), "--amount", "1")
    fl.require(refused.get("error") == "recipient_keys_invalid", "incomplete keys were not refused")
    fl.require(recipient.pending() == pending_before, "something reached the recipient after a refusal")
    receipt.append({"route": "adversarial: incomplete receive keys", "refused": True})

    # R6 / R7: foreign private by receive keys, then the recipient receives.
    credited = {"total": recipient.balance(state["recipientPrivate"])}
    for name, sender, flag in (("R6 public->foreign-private", p1, "--accept-max-charge"),
                               ("R7 private->foreign-private", q2, "--accept-reserve")):
        amount = AMOUNTS[name.split()[0]]
        r = field_side(name, sender, ["--to-keys", str(keys_file)], amount, flag,
                       lambda: recipient.balance(state["recipientPrivate"]))
        positions = recipient.pending()
        fl.require(len(positions) == 1, f"{name}: expected exactly one pending message")
        unreceived = recipient.balance(state["recipientPrivate"])
        fl.require(unreceived == credited["total"], f"{name}: credited before the recipient received it")
        recipient("pending", "receive", "--position", str(positions[0]))
        after = recipient.balance(state["recipientPrivate"])
        fl.require(after - unreceived == amount, f"{name}: recipient credit is not exact")
        again = recipient("pending", "receive", "--position", str(positions[0]), check=False)
        fl.require(again.returncode != 0 and recipient.balance(state["recipientPrivate"]) == after,
                   f"{name}: a second receive was accepted or credited")
        credited["total"] = after
        receipt.append(dict(r, pendingBeforeReceive=True, creditBeforeReceive=0,
                            recipientCredit=after - unreceived, duplicateReceiveRefused=True))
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

#!/usr/bin/env python3
"""First and repeat public-funded foreign private payments on disposable loopback.
Requires the pinned standalone sequencer and Field devnet-all-routes CLI.
Both routes submit once; no real wallet or official testnet transaction."""
import argparse
import importlib.util
import json
import os
import signal
import time
from pathlib import Path

spec = importlib.util.spec_from_file_location("routes", Path(__file__).with_name("field-devnet-all-routes.py"))
routes = importlib.util.module_from_spec(spec)
spec.loader.exec_module(routes)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--lez-checkout", type=Path, required=True)
    parser.add_argument("--cli-devnet-all-routes", type=Path, required=True)
    parser.add_argument("--port", type=int, default=3170)
    args = parser.parse_args()
    require = routes.fl.require
    require(1024 <= args.port <= 65535, "invalid port")
    os.environ["FIELD_DEVNET_VERIFY_LISTENERS"] = "1"
    state = None
    try:
        state = routes.lifecycle.provision(args.lez_checkout, args.port, field_private=0, field_extra_public=0)
        field = routes.FieldCli(args.cli_devnet_all_routes, state)
        recipient = routes.lifecycle.recipient_wallet(state)
        sender = routes.hexid(state["fieldAccounts"]["public"][0])
        dest = state["recipientPrivate"]
        keys = Path(state["work"]) / "recipient-receive-keys.txt"
        require(keys.is_file() and state["sequencer"] == f"http://127.0.0.1:{args.port}", "fixture invalid")
        evidence = []
        before_private = recipient.balance(dest)
        for i, amount in enumerate([1100, 1300]):
            before = field.balance(sender)
            old = routes.pending_messages(recipient)
            _, review = field("send", "--from", sender, "--to-keys", str(keys), "--amount", str(amount), "--fee-buffer", "10")
            require(review.get("error") == "approval_required", "review refused")
            terms = review["feeReview"]
            cap, gas, estimate, reserve = (int(terms[k]) for k in ("maxCharge", "gasLimit", "feeAtHead", "reserveAtHead"))
            require(gas == (409764 if i == 0 else 0), "unexpected first/bound route gas")
            require(cap == (reserve * 110 + 99) // 100 and estimate == reserve and estimate > 0, "wrong fee or buffer")
            require(field.balance(sender) == before and routes.pending_messages(recipient) == old, "review moved funds")
            request = str(review["requestId"])
            code, sent = field("approve", request, "--accept-max-charge", str(cap))
            require(code == 0 and sent.get("state") == "submitted", "submission refused")
            _, again = field("approve", request, "--accept-max-charge", str(cap))
            require(again.get("code") == "approval_already_attempted", "duplicate approval accepted")
            for _ in range(60):
                _, polled = field("poll", request)
                if polled.get("request", {}).get("outcome") == "included":
                    break
                time.sleep(1)
            else:
                raise routes.fl.Stop("not included")
            debit = before - field.balance(sender)
            require(amount < debit <= amount + cap, "debit outside approved maximum")
            after = routes.pending_messages(recipient)
            new = [m for m in after if m["position"] not in {x["position"] for x in old}]
            require(len(new) == 1 and recipient.balance(dest) == before_private, "expected a single unclaimed pending credit")
            evidence.append(dict(payment=i + 1, gas=gas, estimate=estimate, cap=cap, charged=debit - amount,
                                 amount=amount, pendingMessages=len(new), duplicateRefused=True))
        require(evidence[1]["charged"] < evidence[0]["charged"], "bound payment not cheaper")
        print(json.dumps(dict(result="pass", evidence=evidence), indent=2))
    finally:
        if state:
            try:
                os.killpg(state["seqPid"], signal.SIGTERM)
            except ProcessLookupError:
                pass


if __name__ == "__main__":
    main()

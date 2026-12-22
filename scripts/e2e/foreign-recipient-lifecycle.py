#!/usr/bin/env python3
"""Disposable foreign-recipient lifecycle on a standalone LEZ sequencer.

What it proves, and what it does not:
- It drives the official LEZ wallet CLI at the pinned LEZ commit against a
  sequencer it starts itself on 127.0.0.1 in standalone RISC0_DEV_MODE (no
  Bedrock, proofs skipped), in a fresh owner-only folder. Nothing touches a
  shared network, a personal wallet or Basecamp.
- It exercises the protocol behaviour Field's foreign routes rely on:
    1. public -> foreign private by receive keys (what Field calls with
       transfer_shielded): the sender gets a hash; the recipient's credit
       appears only after the recipient's wallet receives the pending message;
    2. owned private -> foreign private (transfer_private): same;
    3. owned private -> another user's existing public account (deshielding,
       transfer_deshielded): credited without a receive step;
    4. adversarial: incomplete receive keys are refused before anything is
       sent; a second receive of the same message is refused and credits
       nothing twice.
- It is LEZ CLI evidence on a disposable DEV-MODE chain. It is NOT Field
  evidence, NOT public-testnet evidence and NOT proof that proofs verify.
  Field's own handling is covered by its unit, backend and QML tests (mock
  evidence) and by the Basecamp acceptance procedure.

Run (Apple silicon or Linux, with the LEZ toolchain installed):

    python3 scripts/e2e/foreign-recipient-lifecycle.py \\
        --lez-checkout <clean LEZ checkout at 347821138182b9daf09b5a8472ef003d959f51b2> \\
        --port 3040

It builds `wallet` and `sequencer_service` (standalone feature) in that
checkout, writes everything under a new owner-only folder in /tmp, prints one
sanitized JSON receipt, and stops the sequencer on exit. The folder is kept
for inspection; it holds only disposable data.
"""
import argparse
import json
import os
from pathlib import Path
import re
import signal
import subprocess
import sys
import tempfile
import time
import urllib.request

LEZ_PIN = "347821138182b9daf09b5a8472ef003d959f51b2"
# The local network's funding key and the two test accounts the LEZ
# repository's own `just wallet-import-test-accounts` imports (public test
# data shipped in LEZ; disposable chain only).
FUNDING_PUBLIC_KEY = "2e03b2eff5a45478e7e79668d2a146cf2c5c7925bce927f2b1c67f2ab4fc0d26"
TEST_SECRETS = (
    "10a26a9aec7d34b82364eeae45c5294dbb0a764b000b94eeb9b58511dc487c4d",
    "717940b1cc55e5d6b2066dbf1d9a3f26f212f4db08d02388177fcfedd8a9be1b",
)
ACCOUNT = re.compile(r"(Public|Private)/([1-9A-HJ-NP-Za-km-z]{32,44})")
BALANCE = re.compile(r"Balance (\d+)")
TX = re.compile(r"\b([0-9a-f]{64})\b")


class Stop(Exception):
    pass


def require(ok, message):
    if not ok:
        raise Stop(message)


def run(cmd, env=None, cwd=None, stdin=None, check=True, timeout=1800):
    proc = subprocess.run(cmd, env=env, cwd=cwd, input=stdin, text=True,
                          capture_output=True, timeout=timeout)
    if check and proc.returncode != 0:
        raise Stop(f"command failed ({proc.returncode}): {cmd[0]} {cmd[1] if len(cmd) > 1 else ''}"
                   f" :: {proc.stderr.strip().splitlines()[-1:] if proc.stderr.strip() else ''}")
    return proc


class Wallet:
    def __init__(self, binary, home, port):
        self.binary, self.home = binary, home
        home.mkdir(mode=0o700)
        (home / "wallet_config.json").write_text(json.dumps({
            "sequencer": {"sequencer_addr": f"http://127.0.0.1:{port}"},
            "seq_poll_timeout": "2s", "seq_tx_poll_max_blocks": 30,
            "seq_poll_max_retries": 30, "seq_block_poll_max_amount": 100}))
        os.chmod(home / "wallet_config.json", 0o600)

    def env(self):
        env = dict(os.environ)
        env["LEE_WALLET_HOME_DIR"] = str(self.home)
        env["LEE_WALLET_PASSWORD"] = ""   # disposable, unencrypted
        env["RISC0_DEV_MODE"] = "1"
        return env

    def __call__(self, *args, check=True):
        return run([str(self.binary), *args], env=self.env(), check=check)

    def new(self, kind, label):
        out = self("account", "new", kind, "--label", label).stdout
        m = ACCOUNT.search(out)
        require(m and m.group(1).lower() == kind, f"no {kind} account created")
        return f"{m.group(1)}/{m.group(2)}"

    def import_public(self, secret):
        out = self("account", "import", "public", "--secret", secret).stdout
        m = ACCOUNT.search(out)
        require(m and m.group(1) == "Public", "public import failed")
        return f"Public/{m.group(2)}"

    def balance(self, mention):
        if mention.startswith("Private/") or not mention.startswith("Public/"):
            self("account", "sync-private", "--yes")
        out = self("account", "get", "--account-id", mention).stdout
        m = BALANCE.search(out)
        require(m, f"no balance for {mention.split('/')[0]}")
        return int(m.group(1))

    def send(self, *args):
        out = self("auth-transfer", "send", *args).stdout
        hashes = TX.findall(out)
        return hashes[-1] if hashes else None

    def pending(self):
        out = self("pending", "list").stdout
        return [int(p) for p in re.findall(r"Message (\d+):", out)]


def rpc(port, method, params):
    body = json.dumps({"jsonrpc": "2.0", "id": 1, "method": method, "params": params}).encode()
    req = urllib.request.Request(f"http://127.0.0.1:{port}", data=body,
                                 headers={"content-type": "application/json"})
    with urllib.request.urlopen(req, timeout=3) as resp:
        return json.loads(resp.read())


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--lez-checkout", required=True, type=Path)
    ap.add_argument("--port", type=int, default=3040)
    args = ap.parse_args()
    require(1024 <= args.port <= 65535, "port out of range")
    lez = args.lez_checkout.resolve()
    head = run(["git", "-C", str(lez), "rev-parse", "HEAD"]).stdout.strip()
    require(head == LEZ_PIN, "LEZ checkout is not at the pinned commit")
    require(run(["git", "-C", str(lez), "status", "--porcelain"]).stdout.strip() == "",
            "LEZ checkout has local changes")

    work = Path(tempfile.mkdtemp(prefix="field-foreign-e2e-", dir="/tmp"))
    os.chmod(work, 0o700)
    receipt = {"evidence": "LEZ CLI on a disposable standalone RISC0_DEV_MODE sequencer; "
                           "not Field, not public testnet, proofs skipped",
               "lez": LEZ_PIN, "phases": []}
    env = dict(os.environ, RISC0_DEV_MODE="1")
    run(["cargo", "build", "--release", "-p", "wallet"], env=env, cwd=lez, timeout=7200)
    run(["cargo", "build", "--release", "-p", "sequencer_service", "--features", "standalone"],
        env=env, cwd=lez, timeout=7200)
    wallet_bin = lez / "target" / "release" / "wallet"
    seq_bin = lez / "target" / "release" / "sequencer_service"
    require(wallet_bin.exists() and seq_bin.exists(), "built binaries missing")

    seq_home = work / "sequencer_home"
    network = json.loads((lez / "lez/sequencer/service/networks/local.json").read_text())
    network["home"] = str(seq_home)
    network.pop("gossip", None)   # no gossip listener: a single local sequencer
    cfg = work / "local.json"
    cfg.write_text(json.dumps(network))
    run([str(seq_bin), "setup", str(seq_home), "--config", str(cfg),
         "--funding-public-key", FUNDING_PUBLIC_KEY, "--create-channel"], env=env)
    log = open(work / "sequencer.log", "w")
    seq = subprocess.Popen([str(seq_bin), "start", str(seq_home),
                            "--rpc-listen-address", f"127.0.0.1:{args.port}"], env=env, stdout=log,
                           stderr=subprocess.STDOUT, start_new_session=True)
    try:
        for _ in range(120):
            try:
                if "result" in rpc(args.port, "getLastBlockId", []):
                    break
            except OSError:
                pass
            time.sleep(1)
        else:
            raise Stop("sequencer did not answer on 127.0.0.1:PORT")

        sender = Wallet(wallet_bin, work / "sender", args.port)
        recipient = Wallet(wallet_bin, work / "recipient", args.port)
        src = sender.import_public(TEST_SECRETS[0])
        foreign_public = recipient.import_public(TEST_SECRETS[1])   # exists on chain
        sender_private = sender.new("private", "sp")
        rcpt = recipient.new("private", "rp")
        keys = work / "recipient.keys"
        keys.write_text(recipient("account", "show-keys", "--account-id", rcpt).stdout)
        lines = [l for l in keys.read_text().splitlines() if l.strip()]
        require(len(lines) == 2 and len(lines[0]) == 64 and len(lines[1]) == 2368,
                "recipient keys are not npk + vpk")

        # Fund the sender's private account (owned shielding).
        sender.send("--from", src, "--to", sender_private, "--amount", "5000")
        require(sender.balance(sender_private) == 5000, "sender private funding missing")

        credited = {"total": recipient.balance(rcpt)}

        def receive_all(expected_amount, phase):
            positions = recipient.pending()
            require(len(positions) == 1, f"{phase}: expected one pending message")
            pending_balance = recipient.balance(rcpt)
            # Submitted is not received: nothing is credited before receive.
            require(pending_balance == credited["total"],
                    f"{phase}: credited before the recipient received it")
            recipient("pending", "receive", "--position", str(positions[0]))
            after = recipient.balance(rcpt)
            require(after - pending_balance == expected_amount,
                    f"{phase}: recipient credit is not exactly the amount")
            again = recipient("pending", "receive", "--position", str(positions[0]), check=False)
            require(again.returncode != 0, f"{phase}: a second receive was accepted")
            require(recipient.balance(rcpt) == after, f"{phase}: a second receive credited again")
            credited["total"] = after
            return {"phase": phase, "pendingBeforeReceive": True,
                    "creditBeforeReceive": pending_balance, "creditAfterReceive": after,
                    "duplicateReceiveRefused": True, "position": positions[0]}

        # 1. public -> foreign private
        tx1 = sender.send("--from", src, "--to-keys", str(keys), "--amount", "1000")
        receipt["phases"].append(dict(receive_all(1000, "public_to_foreign_private"),
                                      submittedTx=tx1))
        # 2. owned private -> foreign private
        tx2 = sender.send("--from", sender_private, "--to-keys", str(keys), "--amount", "700")
        receipt["phases"].append(dict(receive_all(700, "private_to_foreign_private"),
                                      submittedTx=tx2))
        # 3. owned private -> another user's existing public account
        before = recipient.balance(foreign_public)
        tx3 = sender.send("--from", sender_private, "--to", foreign_public, "--amount", "500")
        after = recipient.balance(foreign_public)
        require(after - before == 500, "foreign deshield credit is not exactly the amount")
        receipt["phases"].append({"phase": "private_to_foreign_public", "submittedTx": tx3,
                                  "receiveStep": False, "credit": after - before})
        # 4. adversarial: incomplete keys are refused before sending
        bad = work / "incomplete.keys"
        bad.write_text(lines[0] + "\n")
        refused = sender("auth-transfer", "send", "--from", src, "--to-keys", str(bad),
                         "--amount", "1", check=False)
        require(refused.returncode != 0, "incomplete receive keys were accepted")
        require(recipient.pending() == [], "something reached the recipient after a refusal")
        receipt["phases"].append({"phase": "incomplete_keys_refused", "refused": True})
        receipt["result"] = "pass"
    except Stop as stop:
        receipt["result"] = "fail"
        receipt["reason"] = str(stop)
    finally:
        os.killpg(seq.pid, signal.SIGTERM)
        seq.wait(timeout=30)
        log.close()
    receipt["workdir"] = "kept (disposable data only)"
    print(json.dumps(receipt, indent=2))
    return 0 if receipt["result"] == "pass" else 1


if __name__ == "__main__":
    try:
        sys.exit(main())
    except Stop as stop:
        print(json.dumps({"result": "fail", "reason": str(stop)}))
        sys.exit(1)

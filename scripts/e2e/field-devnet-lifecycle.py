#!/usr/bin/env python3
"""Field-level foreign-recipient lifecycle on a disposable loopback sequencer.

Field (the devnet-all-routes Core in a disposable Basecamp profile) is the
SENDER; the official LEZ wallet CLI is the RECIPIENT, because official Core
0.8.1 has no pending-receive call. Everything runs on a sequencer this script
starts on 127.0.0.1 in a fresh owner-only folder; nothing touches a shared
network, a personal wallet, or your Basecamp profile.

    setup    build LEZ at the pin, start the sequencer, provision
             - Field's disposable fixture (LEZ test account 1, public, funded)
             - the recipient's CLI wallet: LEZ test account 2 (an existing
               public account outside Field: the deshielding target) and a
               fresh private account, whose PUBLIC receive keys are written
               to recipient-receive-keys.txt
             and print the environment for the Basecamp session.
    observe  read-only: recipient pending messages and balances, sender
             public balance. Never receives.
    receive  the recipient's wallet receives each pending message once; checks
             that nothing was credited before receipt, the credit is exact,
             and a second receive is refused and credits nothing.
    stop     stop the sequencer (the folder is kept for inspection).

Evidence labels (printed in every receipt):
- "field_submission": what Field reported (you paste the request IDs and
  outcomes from Field's Activity into `observe --field-request ...`).
- "recipient_receipt": measured with the LEZ CLI on this chain.
- dev mode (default): RISC0_DEV_MODE=1 on the sequencer and in the session;
  proofs are skipped. Not public-testnet evidence.

    python3 scripts/e2e/field-devnet-lifecycle.py setup --lez-checkout DIR [--port 3041]
    python3 scripts/e2e/field-devnet-lifecycle.py observe --work DIR
    python3 scripts/e2e/field-devnet-lifecycle.py receive --work DIR --expect AMOUNT[,AMOUNT...]
    python3 scripts/e2e/field-devnet-lifecycle.py stop --work DIR
"""
import argparse
import importlib.util
import json
import os
import re
from pathlib import Path
import signal
import subprocess
import sys
import tempfile
import time

HERE = Path(__file__).resolve().parent
_spec = importlib.util.spec_from_file_location("fl", HERE / "foreign-recipient-lifecycle.py")
fl = importlib.util.module_from_spec(_spec)
_spec.loader.exec_module(fl)
_spec = importlib.util.spec_from_file_location("fx", HERE.parent / "demo" / "devnet_fixture.py")
fx = importlib.util.module_from_spec(_spec)
_spec.loader.exec_module(fx)

B58 = "123456789ABCDEFGHJKLMNPQRSTUVWXYZabcdefghijkmnopqrstuvwxyz"


def b58_hex(text):
    n = 0
    for c in text:
        n = n * 58 + B58.index(c)
    raw = n.to_bytes(32, "big")
    fl.require(len(raw) == 32, "account id is not 32 bytes")
    return raw.hex()


def state_of(work):
    return json.loads((Path(work) / "state.json").read_text())


def recipient_wallet(state):
    w = fl.Wallet.__new__(fl.Wallet)
    w.binary, w.home = Path(state["walletBin"]), Path(state["recipientHome"])
    return w


def verify_loopback_listeners(seq, port):
    # Mac acceptance can require independent process/socket evidence before
    # any fixture wallet is created. lsof uses numeric addresses and ports.
    expected = f"127.0.0.1:{port}"
    for _ in range(40):
        fl.require(seq.poll() is None, "sequencer exited before listener verification")
        scan = fl.run(["lsof", "-nP", "-a", "-p", str(seq.pid), "-i", "-FnPT"],
                      check=False, timeout=5)
        addresses = [line[1:] for line in scan.stdout.splitlines() if line.startswith("n")]
        # Standalone startup can use an internal established TCP connection.
        # Require both ends to be literal loopback. No wildcard/interface or
        # external endpoint, and the exact RPC listener must actually listen.
        fl.require(all(re.fullmatch(r"127\.0\.0\.1:[0-9]+(?:->127\.0\.0\.1:[0-9]+)?", address)
                       for address in addresses),
                   "sequencer opened a non-loopback socket; refusing fixture provisioning")
        listeners = []
        address = None
        for line in scan.stdout.splitlines():
            if line.startswith("n"):
                address = line[1:]
            if line == "TST=LISTEN" and address is not None:
                listeners.append(address)
        if expected in listeners and len(set(listeners)) >= 2:
            return
        time.sleep(0.25)
    raise fl.Stop("could not verify both sequencer RPC and metrics loopback sockets")


def provision(lez_checkout, port, field_private=0, field_extra_public=0):
    """Build LEZ at the pin, start the disposable sequencer and provision the
    Field fixture and the recipient's CLI wallet. Returns the state dict
    (also written to WORK/state.json). Extra Field accounts are created with
    the official LEZ CLI in the fixture wallet before Field ever opens it."""
    lez = Path(lez_checkout).resolve()
    fl.require(fl.run(["git", "-C", str(lez), "rev-parse", "HEAD"]).stdout.strip() == fl.LEZ_PIN,
               "LEZ checkout is not at the pinned commit")
    fl.require(fl.run(["git", "-C", str(lez), "status", "--porcelain"]).stdout.strip() == "",
               "LEZ checkout has local changes")
    env = dict(os.environ, RISC0_DEV_MODE="1")
    fl.run(["cargo", "build", "--release", "-p", "wallet"], env=env, cwd=lez, timeout=7200)
    fl.run(["cargo", "build", "--release", "-p", "sequencer_service", "--features", "standalone"],
           env=env, cwd=lez, timeout=7200)
    wallet_bin, seq_bin = lez / "target/release/wallet", lez / "target/release/sequencer_service"

    work = Path(tempfile.mkdtemp(prefix="field-devnet-lifecycle-", dir="/tmp")).resolve()
    os.chmod(work, 0o700)
    seq_home = work / "sequencer_home"
    network = json.loads((lez / "lez/sequencer/service/networks/local.json").read_text())
    network["home"] = str(seq_home)
    network.pop("gossip", None)
    (work / "local.json").write_text(json.dumps(network))
    fl.run([str(seq_bin), "setup", str(seq_home), "--config", str(work / "local.json"),
            "--funding-public-key", fl.FUNDING_PUBLIC_KEY, "--create-channel"], env=env)
    log = open(work / "sequencer.log", "w")
    seq = subprocess.Popen([str(seq_bin), "start", str(seq_home),
                            "--rpc-listen-address", f"127.0.0.1:{port}",
                            "--metrics-listen-address", "127.0.0.1:0"],
                           env=env, stdout=log, stderr=subprocess.STDOUT, start_new_session=True)
    if os.environ.get("FIELD_DEVNET_VERIFY_LISTENERS") == "1":
        try:
            verify_loopback_listeners(seq, port)
        except Exception:
            os.killpg(seq.pid, signal.SIGTERM)
            raise
    rpc = fx.loopback_rpc(port, timeout=5)
    for _ in range(150):
        try:
            if rpc("getBlock", [1]) is not None:
                break
        except fx.Refusal:
            pass
        time.sleep(2)
    else:
        os.killpg(seq.pid, signal.SIGTERM)
        raise fl.Stop("sequencer did not produce block 1")
    ident = {"channelId": rpc("getChannelId", []),
             "genesisHash": fx.genesis_hash(rpc("getBlock", [1])),
             "zoneId": rpc("getZoneId", [])}
    fl.require(ident["zoneId"] == fx.derive_zone(ident["channelId"], ident["genesisHash"]),
               "zone does not match channel and genesis")
    origin = f"http://127.0.0.1:{port}"

    # Field's fixture: one funded public test account (and any extra
    # accounts), a disposable password.
    lee = work / "lee"
    lee.mkdir(mode=0o700)
    cfg = json.loads((lez / "lez/wallet/configs/debug/wallet_config.json").read_text())
    cfg["sequencer"]["sequencer_addr"] = origin
    cfg["zone_id"] = ident["zoneId"]
    (lee / "wallet_config.json").write_text(json.dumps(cfg, indent=2))
    os.chmod(lee / "wallet_config.json", 0o600)
    import secrets
    password = secrets.token_hex(24)
    lee_env = dict(env, LEE_WALLET_HOME_DIR=str(lee), LEE_WALLET_PASSWORD=password)
    out = fl.run([str(wallet_bin), "account", "import", "public", "--secret", fl.TEST_SECRETS[0]],
                 env=lee_env).stdout
    sender = fl.ACCOUNT.search(out)
    fl.require(sender and sender.group(1) == "Public", "fixture import failed")
    field_accounts = {"public": [f"Public/{sender.group(2)}"], "private": []}
    for kind, count in (("public", field_extra_public), ("private", field_private)):
        for n in range(count):
            made = fl.run([str(wallet_bin), "account", "new", kind, "--label", f"f{kind[1]}{n}"],
                          env=lee_env).stdout
            m = fl.ACCOUNT.search(made)
            fl.require(m and m.group(1).lower() == kind, f"fixture {kind} account failed")
            field_accounts[kind].append(f"{m.group(1)}/{m.group(2)}")

    # This acceptance harness needs admitted public recipients. Fund each
    # extra owned public account once using the official fixture CLI, not
    # Field: the unsigned Field quote deliberately refuses unknown admission.
    try:
        for admitted in field_accounts["public"][1:]:
            out = fl.run([str(wallet_bin), "auth-transfer", "send", "--from",
                          field_accounts["public"][0], "--to", admitted, "--amount", "1"],
                         env=lee_env).stdout
            fl.require(bool(fl.TX.findall(out)), "fixture public admission returned no transaction hash")
            for _ in range(30):
                out = fl.run([str(wallet_bin), "account", "get", "--account-id", admitted],
                             env=lee_env, check=False).stdout
                match = fl.BALANCE.search(out)
                if match and int(match.group(1)) == 1:
                    break
                time.sleep(1)
            else:
                raise fl.Stop("fixture public admission was not confirmed by exact balance")
    except Exception:
        os.killpg(seq.pid, signal.SIGTERM)
        raise

    # Recipient: LEZ CLI wallet with the second test account and a private account.
    recipient = fl.Wallet(wallet_bin, work / "recipient", port)
    foreign_public = recipient.import_public(fl.TEST_SECRETS[1])
    rp = recipient.new("private", "rp")
    keys = recipient("account", "show-keys", "--account-id", rp).stdout
    lines = [l.strip() for l in keys.splitlines() if l.strip()]
    fl.require(len(lines) == 2 and len(lines[0]) == 64 and len(lines[1]) == 2368,
               "recipient keys are not npk + vpk")
    (work / "recipient-receive-keys.txt").write_text(lines[0] + "\n" + lines[1] + "\n")
    (work / "recipient-incomplete-keys.txt").write_text(lines[0] + "\n")

    root = work / "fixture"
    root.mkdir(mode=0o700)

    def put(name, data):
        fd = os.open(root / name, os.O_WRONLY | os.O_CREAT | os.O_EXCL, 0o600)
        os.write(fd, data)
        os.close(fd)
    put(fx.MARKER_FILE, fx.MARKER_TEXT)
    put("config.json", (lee / "wallet_config.json").read_bytes())
    put("storage.json", (lee / "storage.json").read_bytes())
    put("password", password.encode())
    put("fixture.json", json.dumps({
        "network": fx.NETWORK, "coreRev": fx.CORE_PIN, "lezRev": fx.LEZ_PIN, "sequencer": origin,
        **ident, "senderId": b58_hex(sender.group(2)),
        "recipientId": b58_hex(foreign_public.split("/", 1)[1])}, indent=1).encode())
    fx.load_fixture(root)   # the same checks Field's devnet driver applies

    state = {"work": str(work), "port": port, "seqPid": seq.pid, "walletBin": str(wallet_bin),
             "recipientHome": str(recipient.home), "recipientPrivate": rp,
             "foreignPublic": foreign_public, "fieldSender": f"Public/{sender.group(2)}",
             "fieldAccounts": field_accounts, "fixture": str(root), "sequencer": origin, **ident}
    (work / "state.json").write_text(json.dumps(state, indent=1))
    return state


def setup(args):
    state = provision(args.lez_checkout, args.port)
    work, root, origin = Path(state["work"]), Path(state["fixture"]), state["sequencer"]
    print(json.dumps({
        "result": "ready", "work": str(work), "evidence": "disposable loopback chain, dev mode",
        "basecampEnvironment": {
            "FIELD_WALLET_DEVNET_SEQUENCER": origin,
            "FIELD_WALLET_DEVNET_CHANNEL_ID": state["channelId"],
            "FIELD_WALLET_DEVNET_GENESIS_HASH": state["genesisHash"],
            "FIELD_WALLET_V04_DISPOSABLE_ROOT": str(root),
            "RISC0_DEV_MODE": "1"},
        "fieldWallet": {"config": str(root / "config.json"), "storage": str(root / "storage.json"),
                        "passwordFile": str(root / "password")},
        "fieldSenderPublic": state["fieldSender"],
        "recipientReceiveKeysFile": str(work / "recipient-receive-keys.txt"),
        "recipientIncompleteKeysFile": str(work / "recipient-incomplete-keys.txt"),
        "foreignPublicRecipient": state["foreignPublic"]}, indent=2))
    return 0


def observe(args):
    st = state_of(args.work)
    r = recipient_wallet(st)
    receipt = {"evidence": {"recipient_receipt": "LEZ CLI on the disposable chain (read-only)",
                            "field_submission": "as reported by Field (pasted)"},
               "recipientPending": r.pending(),
               "recipientPrivateBalance": r.balance(st["recipientPrivate"]),
               "foreignPublicBalance": r.balance(st["foreignPublic"]),
               "fieldReported": args.field_request or []}
    print(json.dumps(receipt, indent=2))
    return 0


def receive(args):
    st = state_of(args.work)
    r = recipient_wallet(st)
    expected = [int(x) for x in args.expect.split(",")]
    positions = r.pending()
    fl.require(len(positions) == len(expected),
               f"expected {len(expected)} pending message(s), found {len(positions)}")
    phases = []
    for position, amount in zip(positions, expected):
        before = r.balance(st["recipientPrivate"])
        r("pending", "receive", "--position", str(position))
        after = r.balance(st["recipientPrivate"])
        fl.require(after - before == amount, f"message {position}: credit is not exactly {amount}")
        again = r("pending", "receive", "--position", str(position), check=False)
        fl.require(again.returncode != 0, f"message {position}: a second receive was accepted")
        fl.require(r.balance(st["recipientPrivate"]) == after,
                   f"message {position}: a second receive credited again")
        phases.append({"position": position, "creditBeforeReceive": before,
                       "creditAfterReceive": after, "duplicateReceiveRefused": True})
    print(json.dumps({"result": "pass", "evidence": "recipient receipt measured with the LEZ CLI "
                      "on the disposable chain; sender submissions made by Field", "phases": phases},
                     indent=2))
    return 0


def stop(args):
    st = state_of(args.work)
    try:
        os.killpg(st["seqPid"], signal.SIGTERM)
    except ProcessLookupError:
        pass
    print(json.dumps({"result": "stopped", "work": "kept (disposable data only)"}))
    return 0


def main():
    ap = argparse.ArgumentParser()
    sub = ap.add_subparsers(dest="cmd", required=True)
    s = sub.add_parser("setup")
    s.add_argument("--lez-checkout", required=True, type=Path)
    s.add_argument("--port", type=int, default=3041)
    o = sub.add_parser("observe")
    o.add_argument("--work", required=True)
    o.add_argument("--field-request", action="append",
                   help="ID:OUTCOME as Field's Activity shows it (repeatable)")
    rc = sub.add_parser("receive")
    rc.add_argument("--work", required=True)
    rc.add_argument("--expect", required=True)
    sp = sub.add_parser("stop")
    sp.add_argument("--work", required=True)
    args = ap.parse_args()
    if args.cmd == "setup":
        fl.require(1024 <= args.port <= 65535, "port out of range")
    return {"setup": setup, "observe": observe, "receive": receive, "stop": stop}[args.cmd](args)


if __name__ == "__main__":
    try:
        sys.exit(main())
    except (fl.Stop, fx.Refusal) as failure:
        print(json.dumps({"result": "fail", "reason": str(failure)}))
        sys.exit(1)

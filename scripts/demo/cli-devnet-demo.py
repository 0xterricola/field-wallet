#!/usr/bin/env python3
"""Run one reviewed Public Send on an explicitly provisioned loopback fixture.

Uses only the isolated cli-devnet package and the existing approval-gated
Public Send (unsigned review at a user maximum, one explicit approval, no
retry). Never shields, never uses another route, never reruns a fixture.
"""
import argparse
import atexit
import os
from pathlib import Path
import re
import shutil
import stat
import subprocess
import sys
import tempfile
import time

sys.path.insert(0, str(Path(__file__).resolve().parent))
import devnet_fixture as fx  # noqa: E402
from devnet_fixture import Refusal, require  # noqa: E402

CORE_PIN, LEZ_PIN = fx.CORE_PIN, fx.LEZ_PIN
HEX64 = fx.HEX64
POS = re.compile(r"[1-9][0-9]{0,38}")
U128 = (1 << 128) - 1
B58 = "123456789ABCDEFGHJKLMNPQRSTUVWXYZabcdefghijkmnopqrstuvwxyz"
load_fixture = fx.load_fixture


def scalar(value, pattern):
    return isinstance(value, str) and bool(pattern.fullmatch(value))


def units(value, allow_zero=False):
    require(scalar(value, POS) or (allow_zero and value == "0"), "invalid base-unit field")
    amount = int(value)
    require(amount <= U128, "base-unit field exceeds u128")
    return amount


# ---- account identifiers: hex (CLI, fixture) or Base58 (Core's review) -----

def b58encode(raw):
    n = int.from_bytes(raw, "big")
    out = ""
    while n:
        n, r = divmod(n, 58)
        out = B58[r] + out
    return "1" * (len(raw) - len(raw.lstrip(b"\0"))) + out


def b58decode(text):
    n = 0
    for c in text:
        n = n * 58 + B58.index(c)
    body = n.to_bytes((n.bit_length() + 7) // 8, "big") if n else b""
    return b"\0" * (len(text) - len(text.lstrip("1"))) + body


def account_bytes(value):
    """The 32 account bytes of a canonical lowercase-hex or Base58 ID."""
    if scalar(value, HEX64):
        return bytes.fromhex(value)
    require(isinstance(value, str) and 32 <= len(value) <= 44 and all(c in B58 for c in value),
            "account ID is neither hex nor Base58")
    raw = b58decode(value)
    require(len(raw) == 32 and b58encode(raw) == value, "account ID is not a canonical 32-byte Base58 ID")
    return raw


def same_account(value, hex_id):
    try:
        return account_bytes(value) == bytes.fromhex(hex_id)
    except Refusal:
        return False


# ---- package and process -----------------------------------------------------

def packaged_cli(root):
    path = root.resolve(strict=True)
    require(path.parent == Path("/nix/store") and bool(re.fullmatch(
        r"[0-9a-z]{32}-field-wallet-cli-devnet(?:-[A-Za-z0-9.-]+)?", path.name)),
        "ordinary CLI packages are not a substitute for the isolated cli-devnet build")
    share = path / "share"
    require((share / "FIELD_WALLET_LOCAL_DEVNET").read_bytes() == b"devnet\n",
            "missing isolated package marker")
    pins = fx.parse((share / "FIELD_WALLET_DEVNET_PINS.json").read_bytes())
    require(pins == {"coreRev": CORE_PIN, "lezRev": LEZ_PIN},
            "missing or unexpected packaged pin provenance")
    cli = path / "bin" / "field-wallet-cli"
    require(cli.is_file() and os.access(cli, os.X_OK), "packaged CLI is not executable")
    return cli


# The host's module sockets are TMPDIR/logos_<module>_<id>. macOS limits a
# Unix socket path to 103 bytes (sun_path[104] with its NUL), so the folder
# that holds them gets a short canonical path: never the fixture root.
SOCKET_PATH_MAX = 103
SOCKET_NAME_MAX = len("logos_") + 32 + len("_") + 16   # module name <= 32, id <= 16
SOCKET_DIR_MAX = SOCKET_PATH_MAX - len("/") - SOCKET_NAME_MAX


def socket_dir(base="/tmp"):
    """A fresh owner-only folder with a short canonical path, or Refusal."""
    made = tempfile.mkdtemp(prefix="fwd.", dir=base)
    try:
        canonical = os.path.realpath(made)
        info = os.lstat(canonical)
        require(stat.S_ISDIR(info.st_mode) and info.st_uid == os.geteuid()
                and stat.S_IMODE(info.st_mode) == 0o700 and not os.listdir(canonical),
                "host socket folder is not a fresh owner-only folder")
        require(len(os.fsencode(canonical)) <= SOCKET_DIR_MAX,
                "host socket folder path is too long for a local socket")
    except BaseException:
        try:
            os.rmdir(made)   # only ever an empty folder; never delete contents
        except OSError:
            pass
        raise
    return Path(canonical)


def make_runner(cli, root, fixture, socket_base="/tmp"):
    # Atomic, intentionally retained on success, failure or interruption. A
    # fixture is single-run even if the process never gets a reply to approve.
    session = root / "demo-session"
    try:
        session.mkdir(mode=0o700)
    except FileExistsError as exc:
        raise Refusal("fixture already attempted; do not retry it") from exc
    home = session / "home"
    home.mkdir(mode=0o700)
    sockets = socket_dir(socket_base)
    atexit.register(shutil.rmtree, sockets, True)
    # A fresh environment: no proxy settings, no inherited wallet variables.
    env = {
        "HOME": str(home), "TMPDIR": str(sockets), "PATH": "/usr/bin:/bin:/usr/sbin:/sbin",
        "FIELD_WALLET_DEVNET_SEQUENCER": fixture["sequencer"],
        "FIELD_WALLET_DEVNET_CHANNEL_ID": fixture["channelId"],
        "FIELD_WALLET_DEVNET_GENESIS_HASH": fixture["genesisHash"],
        "FIELD_WALLET_V04_DISPOSABLE_ROOT": str(root),
    }
    prefix = [str(cli), "--session", str(session), "--timeout", "20",
              "--wallet-config", str(root / "config.json"),
              "--wallet-storage", str(root / "storage.json"),
              "--password-file", str(root / "password")]

    def run(*args):
        try:
            result = subprocess.run(prefix + list(args), env=env, cwd=home,
                                    stdin=subprocess.DEVNULL, capture_output=True,
                                    timeout=100, check=False)
            # The host can log before the CLI emits its final JSON line.
            lines = result.stdout.splitlines()
            require(bool(lines), "CLI produced no result")
            return result.returncode, fx.parse(lines[-1])
        except (OSError, subprocess.TimeoutExpired, Refusal) as exc:
            # Never include exceptions, command output, wallet paths or input
            # contents in the published transcript.
            raise Refusal("CLI response missing, invalid or interrupted") from exc

    return run


# ---- the demo ----------------------------------------------------------------

def demo(run, fixture, amount, maximum, observe, sleep=time.sleep, poll_attempts=16):
    a, b = fixture["senderId"], fixture["recipientId"]

    def good(*args):
        code, data = run(*args)
        require(code == 0 and data.get("ok") is True, "CLI " + args[0] + " refused")
        return data

    def balance(account):
        data = good("balance", account)
        require(data.get("accountId") == account and data.get("accountKind") == "public"
                and data.get("syncIncomplete") is False,
                "balance is not verified for the requested public account")
        return units(data.get("balanceBaseUnits"), allow_zero=True)

    # Independent of Field: the loopback chain is the fixture's chain.
    observe(fixture)

    status = good("status")
    require(status.get("walletState") == "open" and status.get("executionAvailable") is True
            and status.get("syncIncomplete") is False, "disposable wallet cannot execute")
    zone = good("zone").get("zoneBinding")
    require(isinstance(zone, dict) and zone.get("code") == "zone_already_bound"
            and zone.get("pendingReopen") is False and zone.get("network") == fx.NETWORK
            and all(zone.get(k) == fixture[k] for k in ("sequencer", "channelId", "genesisHash", "zoneId")),
            "CLI did not confirm the exact loopback zone")
    before_a, before_b = balance(a), balance(b)
    require(before_a >= amount + maximum and before_b > 0,
            "fixture needs a funded sender and an already-funded recipient")

    code, review = run("send", "--from", a, "--to", b, "--amount", str(amount), "--max-fee", str(maximum))
    review_fee = review.get("feeReview")
    request = review.get("requestId")
    require(code == 2 and review.get("ok") is False and review.get("error") == "approval_required"
            and scalar(request, POS) and int(request) < 1 << 64
            and isinstance(review_fee, dict) and review_fee.get("maxCharge") == str(maximum)
            and review.get("from") == a and review.get("to") == b
            and review.get("amountBaseUnits") == str(amount)
            and review_fee.get("requestId") == request
            and same_account(review_fee.get("payer"), a)
            and review_fee.get("kind") == "public" and review_fee.get("estimateUnavailable") is False
            and review_fee.get("tip") == "0" and review_fee.get("limitChosenBy") == "network_exact"
            and scalar(review_fee.get("feeAtHead"), POS)
            and review_fee.get("reserveAtHead") == review_fee.get("feeAtHead")
            and int(review_fee["feeAtHead"]) <= maximum
            and review_fee.get("quoteZone") == fixture["zoneId"],
            "unsigned review did not bind the requested intent and maximum; nothing will be approved")

    # Again immediately before the one approval: still the same chain.
    observe(fixture)

    try:
        code, result = run("approve", request, "--accept-max-charge", str(maximum))
    except Refusal as exc:
        raise Refusal("approval outcome unknown; never rerun this fixture") from exc
    tx = result.get("txHash")
    require(code == 0 and result.get("ok") is True and result.get("state") == "submitted"
            and result.get("requestId") == request and scalar(tx, HEX64),
            "submission not confirmed; never rerun this fixture")

    for attempt in range(poll_attempts):
        status = good("poll", request).get("request")
        require(isinstance(status, dict) and status.get("requestId") == request
                and status.get("txHash") == tx, "poll not correlated; never rerun this fixture")
        outcome = status.get("outcome")
        if outcome == "included":
            break
        require(outcome == "submitted", "unexpected or unknown outcome; never rerun this fixture")
        if attempt + 1 < poll_attempts:
            sleep(2)
    else:
        raise Refusal("inclusion not confirmed; never rerun this fixture")

    after_a, after_b = balance(a), balance(b)
    debit, credit = before_a - after_a, after_b - before_b
    require(credit == amount and amount <= debit <= amount + maximum,
            "balance changes did not prove an applied transfer within the approved debit")
    return tx, debit, credit


def main():
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument("--cli-devnet", required=True, type=Path, help="reviewed isolated Nix package output")
    p.add_argument("--fixture", required=True, type=Path, help="fresh owner-only disposable fixture")
    p.add_argument("--amount", required=True, help="positive decimal base units")
    p.add_argument("--max-fee", required=True, help="positive decimal approved network fee maximum")
    p.add_argument("--confirm-disposable-send", required=True, metavar="ZONE_ID")
    args = p.parse_args()
    try:
        amount, maximum = units(args.amount), units(args.max_fee)
        require(amount + maximum <= U128, "maximum debit exceeds u128")
        cli = packaged_cli(args.cli_devnet)
        root, fixture = load_fixture(args.fixture)
        require(args.confirm_disposable_send == fixture["zoneId"],
                "explicit consent must match the fixture zone")
        tx, debit, credit = demo(make_runner(cli, root, fixture), fixture, amount, maximum,
                                 observe=fx.observe)
    except OSError:
        p.exit(1, "STOP: required isolated package or fixture files are missing or unusable.\n")
    except Refusal as exc:
        p.exit(1, f"STOP: {exc}\n")
    print(f"PASS: disposable Public Send included ({tx}); sender debit={debit}, "
          f"recipient credit={credit} base units.")


if __name__ == "__main__":
    main()

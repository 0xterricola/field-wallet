#!/usr/bin/env python3
"""Bounded-mitigation test for the restore-from-phrase oversized response.

Trace (docs in the checkpoint's RECOVERY_DESIGN.md): LEZ Core's
restore_storage -> wallet restore_keys -> sync from genesis ->
poll_block_range, one getBlockRange RPC per `seq_block_poll_max_amount`
blocks (100 in Field's generated config). The sequencer applies jsonrpsee's
default 10 MiB response limit, so a heavy 100-block window is refused with
-32008 "Response is too big", which Core reports as StorageError (7).

This script tests a smaller scan chunk as a bounded mitigation, in disposable
state only:
- it creates a brand-new throwaway LEZ wallet (no funds, never used) in a
  fresh owner-only folder, and restores that throwaway wallet's own phrase,
  once per chunk size (default: 100, then 25, 10 and 5);
- the restore only reads blocks from the chosen sequencer: nothing is signed
  or sent, no limit or timeout is raised, and there is no retry: each chunk
  size runs exactly once in its own fresh wallet;
- it reports, per chunk size, the exit code, the elapsed time and whether the
  oversized-response error appeared. It never prints the throwaway phrase or
  raw logs; they stay in the folder.

It never touches an existing wallet, Field data or Basecamp.

    python3 scripts/e2e/restore-chunk-mitigation.py \\
        --wallet-bin <LEZ wallet CLI built at 347821138182b9daf09b5a8472ef003d959f51b2> \\
        --sequencer <sequencer URL the failing restore used> \\
        --confirm-read-only-scan
"""
import argparse
import json
import os
from pathlib import Path
import re
import subprocess
import sys
import tempfile
import time

OVERSIZED = re.compile(r"Response is too big|Exceeded max limit of 10485760|-32008")


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--wallet-bin", required=True, type=Path)
    ap.add_argument("--sequencer", required=True)
    ap.add_argument("--chunks", default="100,25,10,5")
    ap.add_argument("--field-restore-batch", type=int, default=10,
                    help="the batch Field writes for a new restore (kRestoreBlockPollMaxAmount)")
    ap.add_argument("--depth", type=int, default=5)
    ap.add_argument("--timeout-minutes", type=int, default=120)
    ap.add_argument("--confirm-read-only-scan", action="store_true", required=True)
    args = ap.parse_args()
    chunks = [int(c) for c in args.chunks.split(",")]
    if not all(1 <= c <= 1000 for c in chunks):
        print(json.dumps({"result": "refused", "reason": "chunk sizes must be 1..1000"}))
        return 2
    if not re.fullmatch(r"https?://[A-Za-z0-9.:\-\[\]]+/?", args.sequencer):
        print(json.dumps({"result": "refused", "reason": "invalid sequencer URL"}))
        return 2

    work = Path(tempfile.mkdtemp(prefix="field-restore-chunk-", dir="/tmp"))
    os.chmod(work, 0o700)
    results = []
    phrase_file = work / "throwaway.phrase"   # never printed

    def wallet(home, *cli, stdin=None, timeout=None):
        env = dict(os.environ, LEE_WALLET_HOME_DIR=str(home), LEE_WALLET_PASSWORD="")
        with open(home / "cli.log", "a") as log:
            return subprocess.run([str(args.wallet_bin), *cli], env=env, input=stdin, text=True,
                                  stdout=subprocess.PIPE, stderr=log, timeout=timeout)

    def fresh_home(name, chunk):
        home = work / name
        home.mkdir(mode=0o700)
        (home / "wallet_config.json").write_text(json.dumps({
            "sequencer": {"sequencer_addr": args.sequencer},
            "seq_poll_timeout": "30s", "seq_tx_poll_max_blocks": 15,
            "seq_poll_max_retries": 10, "seq_block_poll_max_amount": chunk}))
        os.chmod(home / "wallet_config.json", 0o600)
        return home

    # One throwaway wallet, created once; its phrase is restored per chunk.
    origin = fresh_home("origin", chunks[0])
    created = wallet(origin, "account", "list", timeout=600)
    words = re.search(r"Recovery phrase:\s*\n\s*([a-z ]+)\n", created.stdout or "")
    if created.returncode != 0 or not words or len(words.group(1).split()) not in (12, 24):
        print(json.dumps({"result": "fail", "reason": "could not create the throwaway wallet",
                          "folder": str(work)}))
        return 1
    phrase_file.write_text(words.group(1).strip() + "\n")
    os.chmod(phrase_file, 0o600)

    for chunk in chunks:
        home = fresh_home(f"restore-{chunk}", chunk)
        # The CLI needs storage before restore-keys; creating it starts at the
        # tip, and restore-keys then rescans from genesis.
        wallet(home, "account", "list", timeout=600)
        start = time.monotonic()
        try:
            proc = wallet(home, "restore-keys", "--depth", str(args.depth), "--yes",
                          stdin=phrase_file.read_text(), timeout=args.timeout_minutes * 60)
            code = proc.returncode
        except subprocess.TimeoutExpired:
            code = "timeout"
        elapsed = round(time.monotonic() - start, 1)
        log = (home / "cli.log").read_text(errors="replace")
        results.append({"chunk": chunk, "exit": code, "seconds": elapsed,
                        "oversizedResponse": bool(OVERSIZED.search(log))})

    # Field's mitigation is verified only if its batch restored cleanly here.
    field_run = next((r for r in results if r["chunk"] == args.field_restore_batch), None)
    if field_run is None:
        verdict = "not_tested"
    elif field_run["exit"] == 0 and not field_run["oversizedResponse"]:
        verdict = "field_batch_restored_without_oversized_response"
    else:
        verdict = "field_batch_failed"
    print(json.dumps({
        "evidence": "read-only restore of a throwaway wallet; nothing signed or sent; "
                    "one run per chunk size, no retry, no limit change",
        "sequencer": args.sequencer, "depth": args.depth, "results": results,
        "fieldRestoreBatch": args.field_restore_batch, "verdict": verdict,
        "folder": "kept (throwaway data only; contains the throwaway phrase)"}, indent=2))
    return 0 if verdict == "field_batch_restored_without_oversized_response" else 1


if __name__ == "__main__":
    sys.exit(main())

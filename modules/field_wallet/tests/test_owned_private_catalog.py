#!/usr/bin/env python3
"""Check package-controlled token catalog reconstruction without wallet/network.
Usage: python3 test_owned_private_catalog.py /absolute/field-unsigned-quote /absolute/pinned-token-elf
The second input is the exact public user ELF reconstructed from the deployed
loader segments, never a wallet file. No source or artifact is fetched here.
"""
import hashlib
import json
from pathlib import Path
import subprocess
import sys

IMAGE = "f55beffbaebed497c90ad487eab990d9d975987f37e215ec42418aa096536170"
ELF_SHA = "543b39e2c967ba5b92356933c9e9864e4315e4f19fb177b72491e2d2a597d313"
BINARY_SHA = "8daaac667a75fb92b0914d61d417a5fd93448d97e2918fd785e13d4acac2313b"

def main():
    helper, path = (Path(p).resolve(strict=True) for p in sys.argv[1:])
    elf = path.read_bytes()
    assert len(elf) == 225476 and hashlib.sha256(elf).hexdigest() == ELF_SHA
    request = {"format": "field-token-private-catalog/1", "image": IMAGE,
               "user_elf": elf.hex()}

    def run(value, valid):
        result = subprocess.run([str(helper)], input=json.dumps(value), text=True,
                                capture_output=True, timeout=30, check=False)
        assert len(result.stdout) <= 1024 * 1024 + 4096
        reply = json.loads(result.stdout)
        assert (result.returncode == 0 and reply["ok"] is True) == valid
        return reply

    reply = run(request, True)
    binary = bytes.fromhex(reply["binary"])
    assert reply["format"] == request["format"] and reply["image"] == IMAGE
    assert 225476 < len(binary) <= 512 * 1024 and elf in binary
    assert hashlib.sha256(binary).hexdigest() == BINARY_SHA
    for key in ("image", "user_elf"):
        wrong = dict(request)
        wrong[key] = ("ff" if wrong[key].startswith("00") else "00") + wrong[key][2:]
        run(wrong, False)
    run(dict(request, program_binary="00"), False)
    run(dict(request, actor_state="00"), False)
    run(dict(request, user_elf=request["user_elf"][:-2]), False)
    print("PASS exact pinned catalog and 5 rejected variants")

if __name__ == "__main__":
    main()

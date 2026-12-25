#!/usr/bin/env python3
"""Render local fixture account labels; never use a real wallet or password."""
import argparse
import importlib.util
import json
import os
import re
from pathlib import Path

spec = importlib.util.spec_from_file_location("fx", Path(__file__).resolve().parents[1] / "demo/devnet_fixture.py")
fx = importlib.util.module_from_spec(spec)
spec.loader.exec_module(fx)
p = argparse.ArgumentParser(description=__doc__)
p.add_argument("--fixture-run", type=Path, required=True)
a = p.parse_args()
os.umask(0o077)
run = a.fixture_run.resolve(strict=True)
data = json.loads((run / "readiness.json").read_text())
root, manifest = fx.load_fixture(run / "fixture")
fx.observe(manifest)
fx.require(data["fixture"] == str(root) and data["result"] == "verified", "verified fixture required")
def address(name):
    hint, value = data["accounts"][name].split("/")
    fx.require(hint in ("Private", "Public") and re.fullmatch(r"[1-9A-HJ-NP-Za-km-z]{32,44}", value), "invalid fixture address")
    return value
def short(name):
    value = address(name)
    return value[:8] + "..." + value[-6:]
values = {
    "FOREIGN_PUBLIC": address("foreignPublic"),
    "OWNED_PRIVATE": address("ownedPrivate"),
    "OWNED_PRIVATE_SHORT": short("ownedPrivate"),
    "OWNED_PUBLIC_SHORT": short("ownedPublic"),
}
keys_path = run / "recipient-receive-keys.txt"
if keys_path.is_file():
    keys = keys_path.read_text()
    fx.require(re.fullmatch(r"[0-9a-fA-F]{64}\n[0-9a-fA-F]{2368}\n", keys), "invalid synthetic receive key file")
    values["FOREIGN_KEYS_JSON"] = json.dumps(keys)
for template in Path(__file__).resolve().parent.glob("*.journey.in"):
    text = template.read_text()
    for k, v in values.items():
        text = text.replace("@" + k + "@", v)
    fx.require(not re.search(r"@[A-Z_]+@", text), "unresolved template")
    with (run / template.name[:-3]).open("x") as f:
        f.write(text)
print("PASS: synthetic loopback account labels rendered; password not accessed")

#!/usr/bin/env python3
"""Stage Field's own experimental Rust session crate in an exact upstream source archive.
No upstream implementation, lock dependency entry, or external pin is modified.
"""
import argparse
import pathlib
import re
import shutil
import subprocess
PIN = "347821138182b9daf09b5a8472ef003d959f51b2"
PACKAGE = "field-wallet-session"
DEPS = ("base64 0.22.1", "bip39", "borsh", "common", "fee_core", "hex", "lee", "lee_core", "libc", "ml-kem",
        "sequencer_service_rpc", "serde_json", "sha2 0.10.9", "tempfile", "tokio", "tracing", "wallet", "zeroize")
p=argparse.ArgumentParser()
p.add_argument("--official-checkout",required=True,type=pathlib.Path)
p.add_argument("--out",required=True,type=pathlib.Path)
args=p.parse_args()
src=args.official_checkout.resolve(strict=True); out=args.out.absolute()
own=pathlib.Path(__file__).resolve().parent
assert not out.exists(), "output must be new"
assert subprocess.check_output(["git","-C",str(src),"rev-parse",PIN],text=True).strip()==PIN
out.mkdir(mode=0o700)
with subprocess.Popen(["git","-C",str(src),"archive","--format=tar",PIN],stdout=subprocess.PIPE) as archive:
    assert archive.stdout
    subprocess.run(["tar","-xf","-","-C",str(out)],stdin=archive.stdout,check=True)
    archive.stdout.close()
    assert archive.wait()==0
member=out/PACKAGE; member.mkdir()
shutil.copy2(own/"Cargo.toml",member/"Cargo.toml")
shutil.copytree(own/"src",member/"src")
manifest=out/"Cargo.toml"; old=manifest.read_text(); key="members = [\n"; assert old.count(key)==1
manifest.write_text(old.replace(key,key+f'  "{PACKAGE}",\n',1))
lock=out/"Cargo.lock"; original=lock.read_text()
for name in DEPS:
    parts=name.split();base=parts[0]
    if len(parts)==2:
        assert len(re.findall(r'^name = "'+re.escape(base)+r'"\nversion = "'+re.escape(parts[1])+r'"$',original,re.M))==1,name
    else:
        assert len(re.findall(r'^name = "'+re.escape(name)+r'"$',original,re.M))==1,name
entry=f'[[package]]\nname = "{PACKAGE}"\nversion = "0.1.0"\ndependencies = [\n'+''.join(f' "{d}",\n' for d in DEPS)+']\n\n'
matches=list(re.finditer(r'^\[\[package\]\]\nname = "([^"]+)"',original,re.M))
assert not any(m.group(1)==PACKAGE for m in matches)
at=next((m.start() for m in matches if m.group(1)>PACKAGE),len(original))
lock.write_text(original[:at]+entry+original[at:])
assert lock.read_text().replace(entry,'',1)==original
print("PASS: pinned source archive plus new Field-only workspace/lock member")

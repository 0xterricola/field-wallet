#!/usr/bin/env python3
"""Prepare an isolated Field quote crate build overlay at the exact official LEZ pin.
Does not edit LEZ source/lock in place or access wallet material. Output must not exist.
"""
import argparse, pathlib, subprocess, shutil, re
PIN='347821138182b9daf09b5a8472ef003d959f51b2'
DEPS=('borsh','common','fee_core','lee','lee_core','risc0-binfmt','risc0-zkos-v1compat','sequencer_service_rpc','serde_json','tokio')
a=argparse.ArgumentParser();a.add_argument('--official-checkout',required=True,type=pathlib.Path);a.add_argument('--out',required=True,type=pathlib.Path);args=a.parse_args()
src=args.official_checkout.resolve(strict=True);out=args.out.absolute();own=pathlib.Path(__file__).resolve().parent
assert not out.exists(),'output must be a new directory'
assert subprocess.check_output(['git','-C',str(src),'rev-parse',PIN],text=True).strip()==PIN
out.mkdir(mode=0o700)
p=subprocess.Popen(['git','-C',str(src),'archive','--format=tar',PIN],stdout=subprocess.PIPE)
assert p.stdout is not None
subprocess.run(['tar','-xf','-','-C',str(out)],stdin=p.stdout,check=True);p.stdout.close();assert p.wait()==0
quote=out/'field-unsigned-quote';quote.mkdir();shutil.copy2(own/'Cargo.toml',quote/'Cargo.toml');shutil.copytree(own/'src',quote/'src')
manifest=out/'Cargo.toml';s=manifest.read_text();needle='members = [\n';assert s.count(needle)==1;manifest.write_text(s.replace(needle,needle+'  "field-unsigned-quote",\n',1))
lock=out/'Cargo.lock';s=lock.read_text()
for name in DEPS:assert len(re.findall(r'^name = "'+re.escape(name)+r'"$',s,re.M))==1,name
assert 'name = "field-unsigned-quote"' not in s
entry='[[package]]\nname = "field-unsigned-quote"\nversion = "0.1.0"\ndependencies = [\n'+''.join(f' "{d}",\n' for d in DEPS)+']\n\n'
# Keep the canonical package order; no existing dependency entry changed.
needle='[[package]]\nname = "field-unsigned-quote"';matches=list(re.finditer(r'^\[\[package\]\]\nname = "([^"]+)"',s,re.M));at=next((m.start() for m in matches if m.group(1)>'field-unsigned-quote'),len(s));lock.write_text(s[:at]+entry+s[at:]);assert (lock.read_text().replace(entry,'',1))==s
# Reuse the official flake's exact toolchain and common build args. The overlay
# adds a package output only; it does not modify upstream implementations.
f=out/'flake.nix';s=f.read_text();needle='          indexerFfiPackage = craneLib.buildPackage (';assert s.count(needle)==1;s=s.replace(needle,'''          fieldQuotePackage = craneLib.buildPackage (
            commonArgs // {
              pname = "field-unsigned-quote";
              version = "0.1.0";
              cargoExtraArgs = "-p field-unsigned-quote --locked";
            }
          );

'''+needle,1);needle='          core = coreFfiPackage;';assert s.count(needle)==1;s=s.replace(needle,needle+'\n          field-unsigned-quote = fieldQuotePackage;',1);f.write_text(s)
print('PASS: exact official LEZ source overlay, unchanged dependency entries, Field-owned quote crate')

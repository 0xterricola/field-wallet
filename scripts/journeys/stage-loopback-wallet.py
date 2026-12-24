#!/usr/bin/env python3
"""Copy ONLY a verified fresh synthetic fixture into a stopped isolated kit run.
Never supply an existing real profile. Use the package-only staging helper first.
The fixture preparer must be held live, and this run must have no wallet yet.
"""
import argparse, importlib.util, json, os, pathlib, re, shutil, subprocess, sys
P=pathlib.Path
spec=importlib.util.spec_from_file_location('fx',P(__file__).resolve().parents[1]/'demo/devnet_fixture.py')
fx=importlib.util.module_from_spec(spec); spec.loader.exec_module(fx)
p=argparse.ArgumentParser(description=__doc__)
p.add_argument('--fixture-run',type=P,required=True); p.add_argument('--run',required=True)
a=p.parse_args(); os.umask(0o077)
fx.require(re.fullmatch(r'field-journey-[A-Za-z0-9._-]+',a.run),'isolated run name required')
# Run path is derived, never supplied as an arbitrary wallet directory.
work=a.fixture_run.resolve(strict=True); readiness=json.loads((work/'readiness.json').read_text())
root,m=fx.load_fixture(work/'fixture'); fx.observe(m)
fx.require(readiness.get('fixture')==str(root) and readiness.get('result')=='verified','fixture readiness missing')
run=work/'headless'/'headless-ui-runs'/a.run
user=run/'user'; fx.require(user.is_dir() and user.resolve(strict=True)==user,'fresh kit run missing or symlink')
fx.require((run/'home').is_dir() and (run/'run.log').is_file(),'kit run evidence missing')
ps=subprocess.run(['ps','-axww','-o','args='],capture_output=True,text=True,check=True).stdout
fx.require(not any(('--user-dir '+str(user)) in line or (str(user)+'/') in line and 'logos_host' in line for line in ps.splitlines()),'stop the isolated kit run first')
wallets=list((user/'module_data'/'lez_core').glob('*/wallet'))
fx.require(len(wallets)==1,'expected exactly one new LEZ module wallet directory')
wallet=wallets[0]; fx.require(wallet.resolve(strict=True)==wallet and wallet.is_dir() and not any(wallet.iterdir()),'wallet directory is not fresh and empty')
# No user profile imported; all destination files are exclusive creations.
os.chmod(wallet,0o700)
for name in ('config.json','storage.json','fixture.json','password',fx.MARKER_FILE):
    src=root/name; dest=wallet/name
    with dest.open('xb') as f, src.open('rb') as g: shutil.copyfileobj(g,f)
    dest.chmod(0o600)
fx.load_fixture(wallet)
# Output only nonsecret environment; the password remains in the owner-only file.
print(json.dumps(dict(readiness['environment'],FIELD_WALLET_V04_DISPOSABLE_ROOT=str(wallet)),indent=2))
print('PASS: staged only disposable wallet into stopped isolated kit run',file=sys.stderr)

#!/usr/bin/env python3
"""New unfunded random wallet for review-only Testimonial on the pinned official testnet.

No real keys, import, funding, signing, publication, or submit. Requires a clean,
already-built pinned LEZ checkout; output is exclusive. No credentials in logs.
"""
import argparse, json, os, pathlib, re, secrets, subprocess
if not __debug__: raise SystemExit("Run without Python optimization; fixture checks are required")
p=argparse.ArgumentParser(description=__doc__)
p.add_argument('--lez-checkout',type=pathlib.Path,required=True)
p.add_argument('--out',type=pathlib.Path,required=True)
a=p.parse_args()
os.umask(0o077)
lez=a.lez_checkout.resolve(strict=True)
assert subprocess.check_output(['git','-C',str(lez),'rev-parse','HEAD'],text=True).strip()=='347821138182b9daf09b5a8472ef003d959f51b2'
assert not subprocess.check_output(['git','-C',str(lez),'status','--porcelain'],text=True).strip()
assert not a.out.exists() and not a.out.is_symlink()
a.out.mkdir(mode=0o700)
out=a.out.resolve(strict=True)
assert out not in (pathlib.Path.home(),pathlib.Path('/'))
home=out/'home'; home.mkdir(mode=0o700)
wallet=out/'fixture'; wallet.mkdir(mode=0o700)
cfg=json.loads((lez/'lez/wallet/configs/debug/wallet_config.json').read_text())
cfg['sequencer']['sequencer_addr']='https://testnet.lez.logos.co'
cfg['zone_id']='52a0e23142834d7fd34215a14622015982d3c0b2e5c0252a74addf9bb6671bcb'
(wallet/'wallet_config.json').write_text(json.dumps(cfg))
pw=secrets.token_hex(24)
env=dict(PATH=os.environ.get('PATH','/usr/bin:/bin:/usr/sbin:/sbin'),HOME=str(home),
         TMPDIR=str(out),XDG_CONFIG_HOME=str(home/'config'),XDG_DATA_HOME=str(home/'data'),
         XDG_CACHE_HOME=str(home/'cache'),LEE_WALLET_HOME_DIR=str(wallet),LEE_WALLET_PASSWORD=pw)
cli=lez/'target/release/wallet'
assert cli.is_file() and os.access(cli,os.X_OK)
r=subprocess.run([str(cli),'account','new','public','--label','journey-readonly-public'],
                 env=env,stdout=subprocess.PIPE,stderr=subprocess.PIPE,text=True,timeout=120)
assert r.returncode==0,'Local wallet creation refused'
m=re.search(r'Public/([1-9A-HJ-NP-Za-km-z]+)',r.stdout)
assert m,'Synthetic account not returned'
address=m.group(1)
n=0
for c in address:n=n*58+'123456789ABCDEFGHJKLMNPQRSTUVWXYZabcdefghijkmnopqrstuvwxyz'.index(c)
assert n.bit_length()<=256
hexid=n.to_bytes(32,'big').hex()
assert (wallet/'storage.json').is_file()
(wallet/'wallet_config.json').rename(wallet/'config.json')
(wallet/'password').write_text(pw)
(wallet/'.field-wallet-v04-disposable').write_text('field-wallet-v04-disposable')
for f in wallet.iterdir():
 if f.is_file():f.chmod(0o600)
(out/'readiness.json').write_text(json.dumps(dict(result='new-unfunded-readonly',fixture=str(wallet),
 zoneId=cfg['zone_id'],senderId=hexid,sequencer=cfg['sequencer']['sequencer_addr']),indent=2))
print('PASS: new random public account generated locally; no funding or transaction requested')

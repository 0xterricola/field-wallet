#!/usr/bin/env python3
"""Stage only the new unfunded review fixture in a stopped isolated kit run."""
import argparse,json,os,pathlib,re,shutil,stat,subprocess
if not __debug__: raise SystemExit("Run without Python optimization; fixture checks are required")
p=argparse.ArgumentParser(description=__doc__)
p.add_argument('--fixture-run',type=pathlib.Path,required=True)
p.add_argument('--run',required=True)
a=p.parse_args(); os.umask(0o077)
assert re.fullmatch(r'field-journey-[A-Za-z0-9._-]+',a.run)
work=a.fixture_run.resolve(strict=True)
m=json.loads((work/'readiness.json').read_text())
fixture=work/'fixture'
assert m['result']=='new-unfunded-readonly' and m['fixture']==str(fixture)
assert m['zoneId']=='52a0e23142834d7fd34215a14622015982d3c0b2e5c0252a74addf9bb6671bcb'
assert re.fullmatch(r'[0-9a-f]{64}',m['senderId'])
cfg=json.loads((fixture/'config.json').read_text())
assert cfg['zone_id']==m['zoneId'] and cfg['sequencer']['sequencer_addr']==m['sequencer']=='https://testnet.lez.logos.co'
assert fixture.resolve()==fixture
assert stat.S_IMODE(fixture.stat().st_mode)==0o700
run=work/'headless'/'headless-ui-runs'/a.run
user=run/'user'; assert user.is_dir() and user.resolve(strict=True)==user
assert (run/'home').is_dir() and (run/'run.log').is_file()
ps=subprocess.check_output(['ps','-axww','-o','args='],text=True)
assert not any('--user-dir '+str(user) in line or str(user)+'/' in line and 'logos_host' in line for line in ps.splitlines()),'stop isolated run first'
wallets=list((user/'module_data'/'lez_core').glob('*/wallet'))
assert len(wallets)==1,'expected one default wallet dir'
wallet=wallets[0]
assert wallet.is_dir() and wallet.resolve()==wallet and not any(wallet.iterdir()),'expected empty wallet dir'
wallet.chmod(0o700)
for name in ('config.json','storage.json','password','.field-wallet-v04-disposable'):
 src=fixture/name
 s=src.lstat()
 assert stat.S_ISREG(s.st_mode) and s.st_uid==os.geteuid() and stat.S_IMODE(s.st_mode)==0o600 and s.st_nlink==1
 with src.open('rb') as g,(wallet/name).open('xb') as f:shutil.copyfileobj(g,f)
 (wallet/name).chmod(0o600)
print('PASS: staged previously generated isolated wallet; no transactions requested')

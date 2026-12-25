#!/usr/bin/env python3
"""Render fixed journey placeholders, only from generated fixture metadata."""
import argparse,json,pathlib,re
p=argparse.ArgumentParser(description=__doc__)
p.add_argument('--fixture-run',type=pathlib.Path,required=True)
p.add_argument('--kind',choices=['testimonial','native','native-review','native-cancel'],required=True)
p.add_argument('--out',type=pathlib.Path,required=True)
a=p.parse_args()
m=json.loads((a.fixture_run/'readiness.json').read_text())
base=pathlib.Path(__file__).resolve().parent
def account_hex(address):
 alphabet='123456789ABCDEFGHJKLMNPQRSTUVWXYZabcdefghijkmnopqrstuvwxyz'
 n=0
 for c in address.split('/')[-1]:n=n*58+alphabet.index(c)
 if n.bit_length()>256:raise SystemExit('bad account')
 return n.to_bytes(32,'big').hex()
if a.kind=='testimonial':
 if m['result']!='new-unfunded-readonly' or m['sequencer']!='https://testnet.lez.logos.co':raise SystemExit('fresh synthetic official review wallet required')
 def b58_from_hex(h):
  if not re.fullmatch(r'[0-9a-f]{64}',h):raise SystemExit('bad fixture identity')
  b=bytes.fromhex(h);n=int(h,16);a='123456789ABCDEFGHJKLMNPQRSTUVWXYZabcdefghijkmnopqrstuvwxyz';v=''
  while n:n,r=divmod(n,58);v=a[r]+v
  return '1'*(len(b)-len(b.lstrip(b'\0')))+v
 address=b58_from_hex(m['senderId'])
 values={'ACCOUNT':m['senderId'],'ACCOUNT_SHORT':address[:8]+'...'+address[-6:]}
 template=base/'testimonial-connected.journey'
else:
 if m['result']!='verified' or not re.fullmatch(r'http://127\.0\.0\.1:[0-9]+',m['sequencer']):raise SystemExit('fresh verified loopback fixture required')
 fixture=json.loads((a.fixture_run/'fixture'/'fixture.json').read_text())
 values={'ZONE':m['zoneId'],'SENDER':fixture['senderId'],'RECIPIENT':fixture['recipientId'],'PRIVATE':account_hex(m['accounts']['ownedPrivate'])}
 def short_address(a):
  address=a.split('/')[-1]
  if not re.fullmatch(r'[1-9A-HJ-NP-Za-km-z]{40,45}',address):raise SystemExit('bad base58 fixture address')
  return address[:8]+'...'+address[-6:]
 values['SENDER_SHORT']=short_address(m['accounts']['sender'])
 values['PRIVATE_SHORT']=short_address(m['accounts']['ownedPrivate'])
 values['RECIPIENT_SHORT']=short_address(m['accounts']['foreignPublic'])
 values['RECIPIENT_B58']=m['accounts']['foreignPublic'].split('/')[-1]
 template=base/({'native':'native-app-permissions.journey','native-review':'native-review-direct.journey','native-cancel':'native-cancel-existing-draft.journey'}[a.kind])
text=template.read_text()
for k,v in values.items():
 if not (re.fullmatch(r'[1-9A-HJ-NP-Za-km-z]{40,45}',v) if k.endswith('_B58') else re.fullmatch(r'[1-9A-HJ-NP-Za-km-z]{8}\.\.\.[1-9A-HJ-NP-Za-km-z]{6}',v) if k.endswith('_SHORT') else re.fullmatch(r'[0-9a-f]{64}',v)):raise SystemExit('bad fixture identity')
 text=text.replace('@'+k+'@',v)
if re.search('@[A-Z]+@',text):raise SystemExit('unresolved fixture placeholders')
with a.out.open('x') as f:f.write(text)
print('PASS: rendered fixed app journey from generated synthetic fixture metadata')

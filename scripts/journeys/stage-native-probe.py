#!/usr/bin/env python3
"""Add ONLY the independently checksummed disposable Native Routes probe pair."""
import hashlib,json,pathlib,shutil,sys,tarfile
def require(ok,msg):
 if not ok: raise SystemExit(msg)
packages,profile=map(pathlib.Path,sys.argv[1:])
require(profile.is_dir() and not profile.is_symlink(),'fresh profile required')
require(not (profile/'module_data').exists(),'must not stage additional packages in wallet profile')
expected={}
for line in (packages/'SHA256SUMS').read_text().splitlines():
 digest,name=line.split(maxsplit=1);require(name not in expected,'duplicate checksum');expected[name]=digest
for name in ('native_routes_probe','native_routes_probe_ui'):
 archive=packages/(name+'.lgx')
 require(hashlib.sha256(archive.read_bytes()).hexdigest()==expected.get(archive.name),'probe checksum mismatch')
 out=profile/('plugins' if name.endswith('_ui') else 'modules')/name
 out.mkdir()
 with tarfile.open(archive) as tf:
  for member in tf:
   path=pathlib.Path(member.name)
   require(not path.is_absolute() and '..' not in path.parts and (member.isdir() or member.isfile()),'unsafe archive member')
   if member.isdir():continue
   if path.parts==('manifest.json',):dest=out/'manifest.json'
   elif path.parts[:2]==('variants','darwin-arm64') and len(path.parts)>2:dest=out.joinpath(*path.parts[2:])
   elif path.parts and path.parts[0]=='assets':dest=out/path
   else:continue
   dest.parent.mkdir(parents=True,exist_ok=True)
   with tf.extractfile(member) as source,dest.open('xb') as target:shutil.copyfileobj(source,target)
   dest.chmod(0o600|(member.mode&0o111))
 manifest=json.loads((out/'manifest.json').read_text())
 require(manifest['name']==name and manifest['version']=='0.1.0-sandbox','Unexpected probe identity/version')
 (out/'variant').write_text('darwin-arm64\n')
print('PASS: verified two noncatalogued probe packages, no wallet/profile import')

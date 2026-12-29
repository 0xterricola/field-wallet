#!/usr/bin/env python3
"""Build a new package-only profile. Never open/copy a wallet or existing profile."""
import hashlib
import json
from pathlib import Path
import shutil
import sys
import tarfile

core, packages, profile = map(Path, sys.argv[1:])
names = ('field_wallet', 'field_wallet_ui', 'testimonial', 'testimonial_ui')
core_manifest = json.loads((core / 'manifest.json').read_text())
if core_manifest.get('name') != 'lez_core' or core_manifest.get('version') != '0.8.1':
    raise SystemExit('Official Core 0.8.1 module directory required')
profile.mkdir(mode=0o700)
core_out = profile / 'modules' / 'lez_core'
core_out.mkdir(parents=True)
# Explicit non-wallet module-file allowlist, never recurse into an existing profile.
for name in ('manifest.json', 'manifest.sig', 'variant', 'lez_core_plugin.dylib',
             'libboost_system.dylib', 'libcore_ffi.dylib', 'libcrypto.3.dylib', 'libssl.3.dylib',
             'assets/lidl/lez_core.lidl'):
    src = core / name
    if not src.is_file() or src.resolve() != src:
        raise SystemExit('Official module file missing or is a symlink: ' + name)
    dest = core_out / name
    dest.parent.mkdir(parents=True, exist_ok=True)
    shutil.copyfile(src, dest)
expected = {}
for line in (packages / 'SHA256SUMS').read_text().splitlines():
    digest, name = line.split(maxsplit=1)
    if name in expected:
        raise SystemExit('Duplicate checksum entry')
    expected[name] = digest
for name in names:
    archive = packages / (name + '.lgx')
    if hashlib.sha256(archive.read_bytes()).hexdigest() != expected.get(archive.name):
        raise SystemExit('Package checksum mismatch: ' + name)
    out = profile / ('plugins' if name.endswith('_ui') else 'modules') / name
    out.mkdir(parents=True)
    with tarfile.open(archive) as tf:
        for member in tf:
            path = Path(member.name)
            if path.is_absolute() or '..' in path.parts or not (member.isdir() or member.isfile()):
                raise SystemExit('Unsafe package member')
            if member.isdir():
                continue
            if path.parts == ('manifest.json',):
                dest = out / 'manifest.json'
            elif path.parts[:2] == ('variants', 'darwin-arm64') and len(path.parts) > 2:
                dest = out.joinpath(*path.parts[2:])
            elif path.parts[0] == 'assets':
                dest = out / path
            else:
                continue
            dest.parent.mkdir(parents=True, exist_ok=True)
            with tf.extractfile(member) as source, dest.open('xb') as target:
                shutil.copyfileobj(source, target)
            dest.chmod(0o600 | (member.mode & 0o111))
    manifest = json.loads((out / 'manifest.json').read_text())
    if manifest.get('name') != name or manifest.get('version') != '0.2.0':
        raise SystemExit('Unexpected module identity/version: ' + name)
    (out / 'variant').write_text('darwin-arm64\n')
print('Prepared four verified release packages and explicit Core module files; no module_data/profile import')

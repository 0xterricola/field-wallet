#!/usr/bin/env python3
"""Fresh, synthetic, loopback-only Field native receipt transport acceptance.

Uses the unchanged pinned LEZ ABI and exact Field session. DEV MODE: runs the
proving/submission/receipt path with dev proofs, NOT a cryptographic proof test.
Requires trusted, already built pinned LEZ wallet and sequencer binaries, R0VM
3.1.0, the official core FFI dylib, its transitive dependencies, C++20 and
nlohmann_json. Does not touch a preexisting wallet or chain.
"""
import argparse
import os
from pathlib import Path
import subprocess
import time
import signal
import json

PIN='347821138182b9daf09b5a8472ef003d959f51b2'

def main():
    if not __debug__:
        raise RuntimeError("Run without Python -O; fixture safety assertions must be active.")
    ap=argparse.ArgumentParser(description=__doc__)
    ap.add_argument('--repo-root',type=Path,required=True)
    ap.add_argument('--lez-checkout',type=Path,required=True)
    ap.add_argument('--r0vm',type=Path,required=True)
    ap.add_argument('--core-ffi',type=Path,required=True,help='official pinned libcore_ffi.dylib or libcore_ffi.so')
    ap.add_argument('--nlohmann-include',type=Path,required=True)
    ap.add_argument('--out',type=Path,required=True,help='new dedicated working directory (must not exist)')
    ap.add_argument('--cxx',default='clang++')
    ap.add_argument('--library-path',default='',help='trusted official FFI dependency library dirs only')
    args=ap.parse_args()
    os.umask(0o077)
    repo=args.repo_root.resolve(strict=True)
    lez=args.lez_checkout.resolve(strict=True)
    r0vm=args.r0vm.resolve(strict=True)
    ffi=args.core_ffi.resolve(strict=True)
    includes=args.nlohmann_include.resolve(strict=True)
    assert subprocess.check_output(['git','-C',str(lez),'rev-parse','HEAD'],text=True).strip()==PIN
    assert not subprocess.check_output(['git','-C',str(lez),'status','--porcelain'],text=True).strip()
    assert ffi.name in ('libcore_ffi.dylib','libcore_ffi.so')
    assert (includes/'nlohmann/json.hpp').is_file()
    assert not args.out.exists() and not args.out.is_symlink()
    args.out.mkdir(mode=0o700)
    out=args.out.resolve(strict=True)
    fixture=out/'fixture-run'
    source=Path(__file__).resolve().with_name('private-receipt-pair.cpp')
    src=repo/'modules/field_wallet/src'
    (out/ffi.name).symlink_to(ffi)
    exe=out/'private-receipt-pair'
    # Keep assertions enabled, resolve the exact ABI header from the verified checkout.
    subprocess.run([args.cxx,'-std=c++20','-O0','-UNDEBUG',
        '-I'+str(src),'-I'+str(lez/'lez/core_ffi'),'-I'+str(includes),
        str(source),str(src/'official_compat/lez_core_ffi_marshalling.cpp'),
        str(out/ffi.name),'-o',str(exe)],check=True)
    fixture_script=repo/'scripts/journeys/prepare-loopback-fixture.py'
    env={'PATH':os.environ.get('PATH','/usr/bin:/bin:/usr/sbin:/sbin')}
    if args.library_path:
        env['DYLD_LIBRARY_PATH']=args.library_path
        env['LD_LIBRARY_PATH']=args.library_path
    with (out/'fixture.log').open('w') as log:
        proc=subprocess.Popen(['python3',str(fixture_script),'--lez-checkout',str(lez),
            '--r0vm',str(r0vm),'--out',str(fixture),'--hold'],env=env,
            stdout=log,stderr=subprocess.STDOUT,start_new_session=True)
        try:
            for _ in range(180):
                if proc.poll() is not None:raise RuntimeError('synthetic fixture exited')
                if (fixture/'readiness.json').exists():break
                time.sleep(1)
            else:raise RuntimeError('synthetic fixture timeout')
            ready=json.loads((fixture/'readiness.json').read_text())
            root=fixture/'fixture'
            assert ready['sequencer'].startswith('http://127.0.0.1:') and ready['fixture']==str(root)
            assert (root/'.field-wallet-v04-disposable').is_file()
            runenv=dict(env,HOME=str(fixture/'home'),TMPDIR=str(fixture),
                RISC0_DEV_MODE='1',RISC0_SERVER_PATH=str(r0vm))
            print('PASS: fresh verified synthetic loopback; DEV MODE (proofs skipped)',flush=True)
            with (out/'receipt-pair.log').open('w') as result:
                proc_result=subprocess.run([str(exe),str(root),'DISPOSABLE_LOOPBACK_ONLY','fresh-both'],
                    env=runenv,stdout=result,stderr=subprocess.STDOUT,timeout=600)
            for line in (out/'receipt-pair.log').read_text().splitlines():
                if line.startswith(('confirmed tx','PASS','Route refused','Assertion','receipt ',
                    'public->','private->','synthetic private')):
                    print(line[:800],flush=True)
            if proc_result.returncode:raise RuntimeError(f'harness failed: {proc_result.returncode}')
        finally:
            if proc.poll() is None:
                os.killpg(proc.pid,signal.SIGINT)
                try:proc.wait(timeout=20)
                except subprocess.TimeoutExpired:
                    os.killpg(proc.pid,signal.SIGKILL)
                    proc.wait()
            print('Stopped synthetic loopback sequencer',flush=True)

if __name__=='__main__':
    main()

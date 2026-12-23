#!/usr/bin/env python3
# SPDX-License-Identifier: MIT OR Apache-2.0
"""Offline conformance of official registry codec, C++ app bytes, Rust guest parser.
Usage: python3 check-registry-codec.py /absolute/path/to/checksummed/lezreg
No registry/wallet/network calls, installs, or writes outside a temporary folder.
"""
import json, os, pathlib, subprocess, sys, tempfile
here=pathlib.Path(__file__).resolve().parent
root=here.parent.parent
cli=pathlib.Path(sys.argv[1]).resolve()
submission='f0b52a488ca929b0f4af04f29ba87ba2eea4e4390a2d3d8852f20008dfd8c0fc'
cases=[(100,'Field Wallet','tester'),(1,'I use Field 🚀',''),(123456789,'éclair','álîçé'),(99,'x'*512,'y'*64)]
with tempfile.TemporaryDirectory(prefix='testimonial-v2-codec-') as td:
    work=pathlib.Path(td)
    home=work/'isolated';home.mkdir()
    env=dict(os.environ,HOME=str(home),LEE_WALLET_HOME_DIR=str(home),LEZREG_CONFIG_DIR=str(home),LEZREG_NO_GIT='1')
    cpp=work/'encoder.cpp';cpp.write_text('''#include "testimonial_v2_encoding.hpp"
#include <iostream>
int main(int argc,char** argv){if(argc!=4)return 2;auto s=field::testimonial_v2::encodeInstruction(argv[2],argv[3],std::stoull(argv[1])); if(!s)return 1;std::cout<<*s;}
''')
    rust=work/'decode.rs';rust.write_text(f'''#[path = {json.dumps(str(here/'protocol.rs'))}]
mod protocol;
fn main() {{let a:Vec<String>=std::env::args().collect();let h=&a[1];let b:Vec<u8>=(0..h.len()).step_by(2).map(|n|u8::from_str_radix(&h[n..n+2],16).unwrap()).collect();let r=protocol::validate_publish(true,true,&[],&b).unwrap();assert_eq!(r.timestamp_ms,a[2].parse::<u64>().unwrap()); assert_eq!(r.text,a[3]); assert_eq!(r.username,if a[4].is_empty(){{None}}else{{Some(a[4].as_str())}});}}
''')
    subprocess.run(['c++','-std=c++20','-I',str(root/'sdk/cpp/examples/testimonial-demo/src'),str(cpp),'-o',str(work/'encode')],check=True)
    subprocess.run(['rustc','--edition','2021',str(rust),'-o',str(work/'decode')],check=True)
    for stamp,text,user in cases:
        val={'submission_id':submission,'timestamp_ms':stamp,'text':text,'username':user or None}
        argv=[str(cli),'--json','idl','encode','--idl',str(here/'idl.json'),'--kind','message','--name','publish','--value',json.dumps(val,ensure_ascii=False)]
        registry=json.loads(subprocess.check_output(argv,env=env,text=True))['bytes']
        app=subprocess.check_output([str(work/'encode'),str(stamp),text,user],text=True)
        assert registry==app,'registry and app encoded different bytes'
        decoded=json.loads(subprocess.check_output([str(cli),'--json','idl','decode','--idl',str(here/'idl.json'),'--kind','message','--data',app],env=env,text=True))
        assert decoded['name']=='publish' and decoded['value']==val,decoded
        subprocess.run([str(work/'decode'),app,str(stamp),text,user],check=True)
        print(f'PASS {len(text.encode())} text bytes / {len(user.encode())} username bytes: registry == app, guest parses')
    assert subprocess.run([str(cli),'--json','idl','decode','--idl',str(here/'idl.json'),'--kind','message','--data','01'+app[2:]],env=env,capture_output=True).returncode!=0
    print('PASS v1/unknown message tag rejected by registry decoder')

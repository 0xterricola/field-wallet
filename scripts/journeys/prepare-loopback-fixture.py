#!/usr/bin/env python3
"""Provision a fresh offline-only LEZ fixture; no Basecamp launch.
Default runs submit no transactions; --fund-private explicitly funds synthetic
owned accounts using the verified local dev-mode sequencer only.
Requires an already-built trusted clean pinned LEZ checkout. By default verifies
then shuts down the new sequencer; --hold retains it until Ctrl-C. Do not reuse.
"""
import argparse, importlib.util, json, os, pathlib, re, secrets, signal, socket, subprocess, time

P = pathlib.Path
spec = importlib.util.spec_from_file_location('lifecycle', P(__file__).resolve().parents[1] / 'e2e/field-devnet-lifecycle.py')
lifecycle = importlib.util.module_from_spec(spec)
spec.loader.exec_module(lifecycle)
fl, fx = lifecycle.fl, lifecycle.fx


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--lez-checkout', required=True, type=P)
    parser.add_argument('--r0vm', required=True, type=P, help='trusted existing r0vm 3.1.0')
    parser.add_argument('--out', required=True, type=P, help='new dedicated directory; must not exist')
    parser.add_argument("--fund-private", action="store_true", help="Fund synthetic private and owned-public accounts on the verified local dev-mode chain")
    parser.add_argument('--hold', action='store_true', help='keep local sequencer running until Ctrl-C')
    args = parser.parse_args()
    os.umask(0o077)
    lez = args.lez_checkout.resolve(strict=True)
    require = fl.require
    require(fl.run(['git','-C',str(lez),'rev-parse','HEAD']).stdout.strip() == fl.LEZ_PIN, 'LEZ pin mismatch')
    require(not fl.run(['git','-C',str(lez),'status','--porcelain']).stdout.strip(), 'LEZ checkout must be clean')
    wb, sb = [lez/'target/release'/name for name in ('wallet','sequencer_service')]
    require(all(p.is_file() and os.access(p,os.X_OK) for p in (wb,sb)), 'trusted prebuilt pinned binaries required; no build or fetch')
    r0vm=args.r0vm.resolve(strict=True)
    require(os.access(r0vm,os.X_OK) and fl.run([str(r0vm),'--version']).stdout.strip()=='risc0-r0vm 3.1.0','r0vm 3.1.0 required')
    # No inherited app, wallet, proxy, or network configuration.
    require(not args.out.exists() and not args.out.is_symlink(), 'output already exists')
    args.out.mkdir(mode=0o700, parents=False)
    out = args.out.resolve(strict=True)
    require(out != P.home() and out != P('/'), 'dedicated output required')
    home = out/'home'; home.mkdir(mode=0o700)
    env = {'PATH':os.environ.get('PATH','/usr/bin:/bin:/usr/sbin:/sbin'), 'HOME':str(home),
           'RISC0_DEV_MODE':'1', 'RISC0_SERVER_PATH':str(r0vm), 'TMPDIR':str(out), 'XDG_CONFIG_HOME':str(home/'config'),
           'XDG_DATA_HOME':str(home/'data'), 'XDG_CACHE_HOME':str(home/'cache')}
    with socket.socket() as s:
        s.bind(('127.0.0.1',0)); port=s.getsockname()[1]
    origin = f'http://127.0.0.1:{port}'
    net = json.loads((lez/'lez/sequencer/service/networks/local.json').read_text())
    net['home'] = str(out/'sequencer_home'); net.pop('gossip',None)
    (out/'local.json').write_text(json.dumps(net))
    fl.run([str(sb),'setup',net['home'],'--config',str(out/'local.json'),'--funding-public-key',fl.FUNDING_PUBLIC_KEY,'--create-channel'],env=env)
    with (out/'sequencer.log').open('w') as log:
        seq = subprocess.Popen([str(sb),'start',net['home'],'--rpc-listen-address',f'127.0.0.1:{port}','--metrics-listen-address','127.0.0.1:0'],env=env,stdout=log,stderr=subprocess.STDOUT,start_new_session=True)
        try:
            # RISC0 may briefly connect to a local executor during genesis.
            # Permit only literal loopback-to-loopback TCP; do not count
            # established connections as the RPC/metrics listeners.
            for _ in range(80):
                require(seq.poll() is None,'sequencer exited before loopback verification')
                scan=fl.run(['lsof','-nP','-a','-p',str(seq.pid),'-i','-Fn'],check=False,timeout=5)
                addresses=[line[1:] for line in scan.stdout.splitlines() if line.startswith('n')]
                require(all(re.fullmatch(r'127\.0\.0\.1:\d+(?:->127\.0\.0\.1:\d+)?',a) for a in addresses),'sequencer opened a non-loopback socket')
                listeners=fl.run(['lsof','-nP','-a','-p',str(seq.pid),'-iTCP','-sTCP:LISTEN','-Fn'],check=False,timeout=5)
                listening=[line[1:] for line in listeners.stdout.splitlines() if line.startswith('n')]
                if f'127.0.0.1:{port}' in listening and len(set(listening))>=2: break
                time.sleep(.25)
            else: raise fl.Stop('RPC/metrics listener verification failed')
            rpc = fx.loopback_rpc(port, timeout=5)
            for _ in range(150):
                try:
                    block = rpc('getBlock',[1])
                    if block is not None: break
                except fx.Refusal: pass
                time.sleep(2)
            else: raise fl.Stop('no genesis from loopback sequencer')
            ident = dict(channelId=rpc('getChannelId',[]),genesisHash=fx.genesis_hash(block),zoneId=rpc('getZoneId',[]))
            require(ident['zoneId'] == fx.derive_zone(ident['channelId'],ident['genesisHash']), 'chain identity mismatch')
            cfg=json.loads((lez/'lez/wallet/configs/debug/wallet_config.json').read_text()); cfg['sequencer']['sequencer_addr']=origin; cfg['zone_id']=ident['zoneId']
            # Official CLI local account creation/import only. No auth-transfer,
            # no submit, no proof/signing, no old key material. Genesis funds
            # the public test account; the second public test account is external.
            def wallet(folder, password):
                folder.mkdir(mode=0o700)
                (folder/'wallet_config.json').write_text(json.dumps(cfg))
                e=dict(env,LEE_WALLET_HOME_DIR=str(folder),LEE_WALLET_PASSWORD=password)
                def call(*cmd):
                    return fl.run([str(wb),*cmd],env=e,timeout=120).stdout
                return call
            def account(output, expected):
                m=fl.ACCOUNT.search(output)
                require(m and m.group(1)==expected,'local account missing')
                return f'{m.group(1)}/{m.group(2)}'
            password=secrets.token_hex(24)
            root=out/'fixture'; w=wallet(root,password)
            sender=account(w('account','import','public','--secret',fl.TEST_SECRETS[0]),'Public')
            owned_pub=account(w('account','new','public','--label','journey-owned-public'),'Public')
            owned_priv=account(w('account','new','private','--label','journey-owned-private'),'Private')
            owned_priv_other=account(w("account","new","private","--label","journey-owned-private-other"),"Private")
            recipient_password=secrets.token_hex(24)
            recipient=wallet(out/'recipient',recipient_password)
            # Disposable encrypted fixture only; retained locally for independently receipting the two foreign credits.
            (out/'recipient'/'password').write_text(recipient_password)
            foreign=account(recipient('account','import','public','--secret',fl.TEST_SECRETS[1]),'Public')
            foreign_priv=account(recipient('account','new','private','--label','journey-foreign-private'),'Private')
            keys=recipient('account','show-keys','--account-id',foreign_priv).strip().splitlines()
            require(len(keys)==2 and re.fullmatch(r'[0-9a-fA-F]{64}',keys[0]) and re.fullmatch(r'[0-9a-fA-F]{2368}',keys[1]),'foreign synthetic public receive key pair invalid')
            (out/'recipient-receive-keys.txt').write_text('\n'.join(keys)+'\n')
            def balance(who, account_id):
                m=fl.BALANCE.search(who('account','get','--account-id',account_id))
                require(m,'missing public balance')
                return int(m.group(1))
            sender_balance=balance(w,sender); foreign_balance=balance(recipient,foreign)
            require(sender_balance>0 and foreign_balance>0,'genesis accounts not funded')
            private_balance = 0
            if args.fund_private:
                # These are exclusively the freshly created synthetic accounts, and
                # the pinned official CLI has no other network in the isolated config.
                require(sender_balance > 100000000, "insufficient synthetic genesis balance")
                def check_local():
                    fx.require(rpc("getZoneId",[]) == ident["zoneId"] and
                        rpc("getChannelId",[]) == ident["channelId"] and
                        fx.genesis_hash(rpc("getBlock",[1])) == ident["genesisHash"], "loopback identity changed")
                    scan=fl.run(["lsof","-nP","-a","-p",str(seq.pid),"-i","-Fn"],check=False,timeout=5)
                    addresses=[line[1:] for line in scan.stdout.splitlines() if line.startswith("n")]
                    require(all(re.fullmatch(r"127\.0\.0\.1:\d+(?:->127\.0\.0\.1:\d+)?",a) for a in addresses),"non-loopback sequencer socket")
                for dest,amt in ((owned_pub,1),(owned_priv,30000000)):
                    check_local()
                    receipt=w("auth-transfer","send","--from",sender,"--to",dest,"--amount",str(amt))
                    require(bool(fl.TX.findall(receipt)),"synthetic fixture funding did not return a tx hash")
                    if dest == owned_priv:
                        w("account","sync-private","--yes")
                    require(balance(w,dest)==amt,"synthetic funding exact balance mismatch")
                private_balance=balance(w,owned_priv)
                sender_balance=balance(w,sender)
            # The official Field devnet preflight expects these exact names.
            (root/'wallet_config.json').rename(root/'config.json')
            (root/'password').write_text(password)
            (root/fx.MARKER_FILE).write_bytes(fx.MARKER_TEXT)
            manifest=dict(network=fx.NETWORK,coreRev=fx.CORE_PIN,lezRev=fx.LEZ_PIN,sequencer=origin,**ident,
                senderId=lifecycle.b58_hex(sender.split('/')[1]),recipientId=lifecycle.b58_hex(foreign.split('/')[1]))
            (root/'fixture.json').write_text(json.dumps(manifest,indent=2))
            _, verified=fx.load_fixture(root); fx.observe(verified)
            # Record evidence, never print a password, mnemonic, or storage.
            readiness=dict(result='verified',evidence='disposable loopback sequencer, RISC0_DEV_MODE; synthetic funding only' if args.fund_private else 'disposable loopback sequencer, RISC0_DEV_MODE; no transactions submitted',
                fixture=str(root),sequencer=origin,**ident,accounts=dict(sender=sender,ownedPublic=owned_pub,ownedPrivate=owned_priv,ownedPrivateOther=owned_priv_other,foreignPublic=foreign,foreignPrivate=foreign_priv),
                senderBalance=sender_balance,foreignBalance=foreign_balance,privateBalance=private_balance,
                environment=dict(FIELD_WALLET_V04_DISPOSABLE_ROOT=str(root),FIELD_WALLET_DEVNET_SEQUENCER=origin,
                    FIELD_WALLET_DEVNET_CHANNEL_ID=ident['channelId'],FIELD_WALLET_DEVNET_GENESIS_HASH=ident['genesisHash'],RISC0_DEV_MODE='1',RISC0_SERVER_PATH=str(r0vm)))
            (out/'readiness.json').write_text(json.dumps(readiness,indent=2))
            print("PASS: loopback listener + chain identity + owner-only fixture + "+ ("synthetic funding balances" if args.fund_private else "genesis balances") + " verified",flush=True)
            print('Fixture:',root,flush=True)
            if args.hold:
                print('Sequencer retained until Ctrl-C. UI suite is a separate action.',flush=True)
                while seq.poll() is None: time.sleep(1)
                raise fl.Stop('sequencer exited')
        finally:
            if seq.poll() is None:
                os.killpg(seq.pid,signal.SIGTERM)
                try: seq.wait(timeout=10)
                except subprocess.TimeoutExpired:
                    os.killpg(seq.pid,signal.SIGKILL); seq.wait()
            print('Sequencer stopped; fixture retained (disposable only)',flush=True)

if __name__=='__main__':
    try: main()
    except KeyboardInterrupt: pass

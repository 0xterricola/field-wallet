#!/usr/bin/env python3
"""Offline relocation of existing encrypted LEZ Core wallets to Field.
Default is a read-only plan. Apply/resume are manual, require explicit consent,
quit every Basecamp/LEZ writer first, and retain a verified local encrypted-vault
backup. No signing, network, key export, or external upload.
"""
import argparse, contextlib, fcntl, hashlib, importlib.util, json, os, pathlib, re, stat, subprocess, tarfile
P=pathlib.Path
spec=importlib.util.spec_from_file_location('migration_core',P(__file__).resolve().with_name('migrate-field-storage-synthetic.py'))
m=importlib.util.module_from_spec(spec);spec.loader.exec_module(m)

def canonical(path):
    raw=path.absolute();real=raw.resolve(strict=True)
    if raw!=real:raise ValueError('symlink or noncanonical path refused')
    return real

def assert_offline():
    result=subprocess.run(['ps','-ax','-o','comm='],capture_output=True,text=True,check=True).stdout
    blocked={'logosbasecamp','logos_host','ui-host','field-wallet-cli','field-wallet-cli-wrapped','.field-wallet-cli-wrapped','lezreg','lee-wallet','wallet-ffi','wallet'}
    if any(P(line.strip()).name.lower() in blocked for line in result.splitlines()):raise ValueError('Stop every Basecamp, wallet CLI and LEZ host before migration')

@contextlib.contextmanager
def hold_metadata_locks(*folders):
    fds=[]
    try:
        for folder in folders:
            if not folder.is_dir():continue
            path=folder/'.field-wallet-instance.lock'
            fd=os.open(path,os.O_CREAT|os.O_RDWR|os.O_NOFOLLOW,0o600);fds.append(fd)
            st=os.fstat(fd)
            if not stat.S_ISREG(st.st_mode) or st.st_uid!=os.getuid() or st.st_mode&0o077 or st.st_nlink!=1:raise ValueError('unsafe Field metadata lock')
            fcntl.flock(fd,fcntl.LOCK_EX|fcntl.LOCK_NB)
        yield
    finally:
        for fd in fds:os.close(fd)

@contextlib.contextmanager
def hold_wallet_locks(root, create=False):
    # Cooperative Field writers are locked per actual vault. This cannot
    # prevent an unrelated official CLI opening a vault without this protocol;
    # explicit shutdown and no other wallet writer remain prerequisites.
    m.checked_tree(root)
    fds=[]
    try:
        wallets=list(root.rglob('storage.json'))
        if not wallets:raise ValueError('No encrypted wallet storage found')
        for storage in sorted(wallets):
            fd=os.open(storage.parent/'.field-wallet-in-use.lock',os.O_RDWR|os.O_NOFOLLOW|(os.O_CREAT if create else 0),0o600);fds.append(fd)
            st=os.fstat(fd)
            if not stat.S_ISREG(st.st_mode) or st.st_uid!=os.getuid() or st.st_mode&0o077 or st.st_nlink!=1:raise ValueError('unsafe wallet lock')
            fcntl.flock(fd,fcntl.LOCK_EX|fcntl.LOCK_NB)
        yield
    finally:
        for fd in fds:os.close(fd)

def verify_backup_record(record):
    if not isinstance(record,dict) or not {'path','sha256','walletFiles','metadataFiles'}<=record.keys():raise ValueError('invalid backup record')
    p=canonical(P(record['path']))
    st=p.lstat()
    if not stat.S_ISREG(st.st_mode) or st.st_uid!=os.getuid() or st.st_mode&0o077 or st.st_nlink!=1 or m.digest_file(p)!=record['sha256']:
        raise ValueError('verified backup no longer available')

def encrypted_wallets(root):
    m.checked_tree(root)
    for p in root.rglob('*'):
        if p.is_file() and ('mnemonic' in p.name.lower() or 'password' in p.name.lower() or 'seed' in p.name.lower()):raise ValueError('unexpected plaintext recovery/password artifact in wallet root')
    wallets=list(root.rglob('storage.json'))
    if not wallets:raise ValueError('No encrypted wallet storage found')
    for p in wallets:
        # Parse only the encrypted envelope structure. No decryption or content output.
        v=json.loads(p.read_text());
        if not isinstance(v,dict) or set(v)!= {'version','kdf','nonce','ciphertext'} or not v.get('ciphertext'):raise ValueError('Only official encrypted storage envelopes can be migrated')
    return wallets

def verified_backup(src,field,target):
    m.checked_tree(src);m.checked_tree(field,metadata=True)
    # Not a second managed wallet: owner-only tar archive outside the Basecamp
    # user directory. Its contents are encrypted vaults and private metadata.
    if target.exists():raise ValueError('backup path already exists; choose a new file')
    if not target.parent.is_dir() or target.parent.resolve()!=target.parent:raise ValueError('backup parent must be canonical')
    fd=os.open(target,os.O_CREAT|os.O_EXCL|os.O_WRONLY,0o600)
    expected={}
    with os.fdopen(fd,'wb') as file:
        with tarfile.open(fileobj=file,mode='w:gz') as tf:
            for label,base in [('wallet',src),('field-metadata',field)]:
                for p in base.rglob('*'):
                    if p.is_file():
                        name=label+'/'+str(p.relative_to(base));expected[name]=m.digest_file(p);tf.add(p,arcname=name,recursive=False)
        file.flush();os.fsync(file.fileno())
    actual={}
    with tarfile.open(target,'r:gz') as tf:
        for item in tf:
            if not item.isfile() or item.name in actual:raise ValueError('backup member verification failed')
            h=hashlib.sha256()
            with tf.extractfile(item) as f:
                for b in iter(lambda:f.read(65536),b''):h.update(b)
            actual[item.name]=h.hexdigest()
    if actual!=expected:raise ValueError('backup verification mismatch; nothing moved')
    m.sync_dir(target.parent)
    return {'path':str(target),'sha256':m.digest_file(target),
            'walletFiles':{k[len('wallet/'):]:v for k,v in expected.items() if k.startswith('wallet/')},
            'metadataFiles':{k[len('field-metadata/'):]:v for k,v in expected.items() if k.startswith('field-metadata/')}}

def resolve(args):
    u=canonical(args.user_dir);module=u/'module_data'
    for value in (args.legacy_instance,args.field_instance):
        if not re.fullmatch(r'[A-Za-z0-9_-]{1,64}',value):raise ValueError('invalid instance name')
    src=module/'lez_core'/args.legacy_instance/'wallet';field=module/'field_wallet'/args.field_instance
    parent=canonical(field.parent);legacy_parent=canonical(src.parent)
    assert parent==field.parent and legacy_parent==src.parent
    if src.exists():canonical(src)
    if field.exists():canonical(field)
    # A newly allocated Field instance must not silently omit the old
    # transaction journal. The ordinary path is one known existing instance;
    # explicitly stop if another instance carries prior state. Never guess
    # whether another instance's unknown records belong to these wallets.
    for candidate in parent.iterdir():
        if candidate==field or candidate.name.startswith('.'):
            continue
        if candidate.is_symlink() or not candidate.is_dir():
            raise ValueError('unsafe sibling Field instance entry')
        if any((candidate/name).exists() for name in ('transactions.json','transactions.quarantine.json','permissions.json','display-metadata.ini','wallet')):
            raise ValueError('multiple Field instances carry state; select and reconcile the prior journal before migration')
    stage=parent/('.'+field.name+'.migration-stage');backup=parent/('.'+field.name+'.pre-adapter-metadata');pending=parent/'.field-migration-pending'
    return u,src,field,stage,backup,pending

def main():
    p=argparse.ArgumentParser(description=__doc__);p.add_argument('--user-dir',required=True,type=P);p.add_argument('--legacy-instance',required=True);p.add_argument('--field-instance',required=True);p.add_argument('--backup',type=P);action=p.add_mutually_exclusive_group();action.add_argument('--apply',action='store_true');action.add_argument('--resume',action='store_true');a=p.parse_args();os.umask(0o077)
    u,src,field,stage,backup,pending=resolve(a)
    if a.resume:
        assert_offline();canonical(pending)
        marker=json.loads(pending.read_text());record=marker.get('backupRecord');verify_backup_record(record)
        if record['walletFiles']!=marker.get('walletFiles') or record['metadataFiles']!=marker.get('oldMetadata'):raise ValueError('backup does not bind migration marker')
        if input('Type RESUME FIELD MIGRATION to finish the interrupted move: ')!='RESUME FIELD MIGRATION':raise ValueError('migration not authorized')
        assert_offline()
        vault=src if src.exists() else field/'wallet'
        with hold_metadata_locks(field,backup),hold_wallet_locks(vault):
            verify_backup_record(record);m.resume_paths(src,field,stage,backup,pending)
        print('PASS: interrupted migration completed; unlock in Field after restarting Basecamp');return
    encrypted_wallets(src);plan=m.migrate_paths(src,field,stage,backup,pending,plan_only=True)
    print(f"Plan: {plan['wallets']} encrypted wallets, {plan['files']} files. Pending fee reviews cleared; old app grants revoked; history and display names retained.")
    print(f"Preserving {plan['unresolved']} previously submitted/unknown native records without permitting retries.")
    if not a.apply:print('Read-only plan; nothing moved.');return
    if not a.backup:raise ValueError('--backup is required for apply')
    target=a.backup.absolute()
    if u==target or u in target.parents:raise ValueError('backup must be outside the Basecamp user directory')
    assert_offline()
    if input('Type MIGRATE FIELD WALLETS to back up and move the encrypted storage: ')!='MIGRATE FIELD WALLETS':raise ValueError('migration not authorized')
    # Revalidate after the user makes the decision. The original runtime must
    # remain stopped; do not start it while the marker exists.
    assert_offline();encrypted_wallets(src);m.migrate_paths(src,field,stage,backup,pending,plan_only=True)
    with hold_metadata_locks(field),hold_wallet_locks(src,create=True):
        record=verified_backup(src,field,target);verify_backup_record(record);assert_offline()
        m.migrate_paths(src,field,stage,backup,pending,backup_record=record)
    print('PASS: one wallet directory relocated; verified backup retained. Restart Basecamp, unlock Field, and reauthorize apps.')

if __name__=='__main__':
    try:main()
    except Exception as e:raise SystemExit(f'STOP: {e}')

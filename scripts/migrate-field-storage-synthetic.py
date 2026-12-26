#!/usr/bin/env python3
"""Prototype offline transition for disposable fixtures only.
Never run against existing Basecamp data. Production requires explicit user
approval, verified backup and proof every Basecamp/LEZ writer is offline.
"""
import argparse, hashlib, json, os, pathlib, re, shutil, stat
P=pathlib.Path
# Preserve unresolved native requests unchanged: they remain duplicate barriers.
# An executing record requires old-runtime recovery before relocation; generic
# approvals bind the previous storage-path hash and must never be rewritten.
BLOCKING={'executing'}
TERMINAL={'included','rejected','execution_failed'}
POSSIBLY_SENT={'indeterminate','succeeded'}

def checked_tree(root, metadata=False):
    for x in [root,*root.rglob('*')]:
        st=x.lstat()
        # Basecamp may create metadata directories 0755. Their files must
        # still be private, and directories must not permit foreign writes.
        forbidden=0o022 if metadata and stat.S_ISDIR(st.st_mode) else 0o077
        if st.st_uid!=os.getuid() or st.st_mode&forbidden or (not stat.S_ISDIR(st.st_mode) and not stat.S_ISREG(st.st_mode)):
            raise ValueError('unsafe entry or permissions')
        if stat.S_ISREG(st.st_mode) and st.st_nlink!=1:raise ValueError('hard linked file')

def digest_file(p):
    h=hashlib.sha256()
    with p.open('rb') as f:
        for block in iter(lambda:f.read(65536),b''):h.update(block)
    return h.hexdigest()

def digest_tree(root):
    return {str(p.relative_to(root)):digest_file(p) for p in root.rglob('*') if p.is_file()}

def sync_dir(path):
    fd=os.open(path,os.O_RDONLY|os.O_DIRECTORY)
    try:os.fsync(fd)
    finally:os.close(fd)

def write_sync(path,obj):
    fd=os.open(path,os.O_WRONLY|os.O_CREAT|os.O_EXCL,0o600)
    with os.fdopen(fd,'w') as f:json.dump(obj,f,separators=(',',':'));f.flush();os.fsync(f.fileno())
    sync_dir(path.parent)

def replace_json(path,obj):
    temp=path.with_name(path.name+'.migration.tmp');write_sync(temp,obj);os.replace(temp,path);sync_dir(path.parent)

def load_optional(path,default):
    return json.loads(path.read_text()) if path.exists() else default

def migrate(root,fail_after=None):
    root=root.resolve(strict=True)
    marker=root/'.field-disposable-migration'
    if not marker.is_file() or marker.read_text()!='DISPOSABLE_ONLY\n':raise ValueError('not a disposable migration root')
    checked_tree(root)
    return migrate_paths(root/'legacy-wallet',root/'field-state',root/'staged-field',root/'previous-field-metadata',root/'.field-migration-pending',fail_after)

def migrated_display(display,scopes):
    if not display.exists():return None
    mapping={hashlib.sha256(old.encode()).hexdigest():hashlib.sha256(new.encode()).hexdigest() for old,new in scopes.items()}
    new_keys=set(mapping.values());section='';seen=set();updated=[]
    for line in display.read_text().splitlines(keepends=True):
        if line.startswith('['):section=line.strip()
        if section=='[onboarding]' and line.startswith('preferredWalletKey='):
            key,value=line.split('=',1);old=value.strip()
            if old in new_keys:raise ValueError('destination scope already has preferred-wallet metadata')
            new=mapping.get(old)
            if new:line=key+'='+new+'\n'
        if section=='[walletDisplay]' and '=' in line and not line.startswith((';','#')):
            key,value=line.split('=',1);prefix,sep,tail=key.partition('\\')
            if sep and prefix in new_keys:raise ValueError('destination scope already has display metadata')
            if sep and prefix in mapping:key=mapping[prefix]+sep+tail
            if key in seen:raise ValueError('duplicate migrated display metadata')
            seen.add(key);line=key+'='+value
        updated.append(line)
    return updated

def migrate_paths(src,field,stage,backup,pending,fail_after=None,backup_record=None,plan_only=False):
    # The production wrapper validates user approval/offline state and supplies
    # exact canonical paths. This core operation does not locate any wallet.
    dst=field/'wallet'
    if any(p.exists() for p in (stage,backup,pending)) or (dst.exists() and (not dst.is_dir() or any(dst.iterdir()))):raise ValueError('destination or pending migration exists')
    if not src.is_dir() or not field.is_dir() or src.stat().st_dev!=field.stat().st_dev:raise ValueError('same-volume directory move required')
    checked_tree(src);checked_tree(field, metadata=True)
    wallets=[p.parent for p in src.rglob('storage.json')]
    if not wallets or any(not (p/'config.json').is_file() for p in wallets):raise ValueError('incomplete wallet pair')
    # Refuse orphan configs/storage, unsupported nesting, or custom roots.
    for w in wallets:
        rel=w.relative_to(src).parts
        if rel and (len(rel)!=2 or rel[0]!='wallets' or not re.fullmatch(r'[A-Za-z0-9_-]{1,48}',rel[1]) or rel[1]=='default'):
            raise ValueError('unsupported wallet layout')
    if set(p.parent for p in src.rglob('config.json'))!=set(wallets):
        raise ValueError('incomplete wallet pair')
    if any(p.name in {'.restore-pending','.sync-incomplete'} or 'restore-pending' in p.name or 'sync-incomplete' in p.name for p in src.rglob('*')):raise ValueError('unresolved recovery or sync')
    scopes={str(p/'storage.json'):str(dst/p.relative_to(src)/'storage.json') for p in wallets}
    old_hashes=digest_tree(src)
    journal=load_optional(field/'transactions.json',{'version':8,'requests':[]})
    if journal.get('version')!=8 or not isinstance(journal.get('requests'),list):raise ValueError('unsupported transaction journal')
    quarantine=load_optional(field/'transactions.quarantine.json',[])
    if not isinstance(quarantine,list) or quarantine:raise ValueError('unresolved or malformed quarantine')
    grants=load_optional(field/'permissions.json',{'schemaVersion':3,'grants':[]})
    if grants.get('schemaVersion')!=3 or not isinstance(grants.get('grants'),list):raise ValueError('unsupported permission store')
    ids=set();target_scopes=set(scopes.values())
    for r in journal['requests']:
        if not isinstance(r,dict) or type(r.get('id')) is not int or r['id']<=0 or r['id'] in ids:
            raise ValueError('malformed or duplicate journal record')
        ids.add(r['id'])
        scope=r.get('walletStoragePath')
        if isinstance(scope,str) and scope in target_scopes:
            raise ValueError('destination scope already has journal history')
        if not isinstance(scope,str) or not scope or scope not in scopes:
            # All wallets move here. An unscoped/unknown pending or possibly
            # sent record could become a hidden duplicate barrier afterward.
            if r.get('status') in BLOCKING|POSSIBLY_SENT|{'pending'}:
                raise ValueError('unresolved record has unknown wallet scope')
            continue
        if r.get('status') in BLOCKING or r.get('status') not in TERMINAL|POSSIBLY_SENT|{'pending'} or r.get('programApproval') or r.get('programApprovalDigest'):
            raise ValueError('executing, unsupported or already generic-bound journal record')
        r['walletStoragePath']=scopes[r['walletStoragePath']]
        if r['status']=='pending':
            r['feeReview']=None;r['userMaximumReview']=None
    # No active destination wallet exists before migration. Revoke ALL grants
    # here, including stale grants already naming a destination path; otherwise
    # a new vault at that path could inherit an old app's authority.
    grants['grants']=[]
    sync=load_optional(field/'private_sync_freshness.json',{'version':1,'entries':[]})
    if sync.get('version')!=1 or not isinstance(sync.get('entries'),list):raise ValueError('unsupported freshness store')
    sync['entries']=[]
    # Preserve all mutual app-adoption links; never move one side only.
    rows={r['id']:r for r in journal['requests']}
    for r in rows.values():
        for key,reverse in [('sourceRequestId','adoptedRequestId'),('adoptedRequestId','sourceRequestId')]:
            other_id=r.get(key,0)
            if type(other_id) is not int or other_id<0:raise ValueError('malformed journal linkage')
            if other_id and (other_id not in rows or other_id==r['id'] or rows[other_id].get(reverse)!=r['id'] or rows[other_id].get('walletStoragePath')!=r.get('walletStoragePath')):
                raise ValueError('inconsistent journal linkage')
    display_lines=migrated_display(field/'display-metadata.ini',scopes)
    if plan_only:return {'wallets':len(scopes),'files':len(old_hashes),'scopes':scopes,
                         'unresolved':sum(r.get('status') in POSSIBLY_SENT for r in journal['requests'])}
    old_metadata=digest_tree(field)
    if backup_record is not None and (backup_record.get('walletFiles')!=old_hashes or backup_record.get('metadataFiles')!=old_metadata):
        raise ValueError('storage or metadata changed after verified backup')
    shutil.copytree(field,stage,symlinks=False,copy_function=shutil.copy2)
    if (stage/'wallet').is_dir(): (stage/'wallet').rmdir()
    replace_json(stage/'transactions.json',journal);replace_json(stage/'permissions.json',grants);replace_json(stage/'private_sync_freshness.json',sync)
    if display_lines is not None:
        display=stage/'display-metadata.ini'
        temp=display.with_name('display-metadata.migration.tmp');fd=os.open(temp,os.O_WRONLY|os.O_CREAT|os.O_EXCL,0o600)
        with os.fdopen(fd,'w') as f:f.writelines(display_lines);f.flush();os.fsync(f.fileno())
        os.replace(temp,display);sync_dir(stage)

    for p in stage.rglob('*'):
        if p.is_file():
            fd=os.open(p,os.O_RDONLY);os.fsync(fd);os.close(fd)
    for p in sorted((p for p in stage.rglob('*') if p.is_dir()),key=lambda p:len(p.parts),reverse=True):sync_dir(p)
    sync_dir(stage)
    write_sync(pending,{'format':1,'source':str(src),'destination':str(dst),'metadataBackup':str(backup),'walletFiles':old_hashes,'oldMetadata':old_metadata,'stagedMetadata':digest_tree(stage),'backupRecord':backup_record})
    def fault(step):
        if fail_after==step:raise RuntimeError('simulated interruption')
    fault('marker');os.rename(field,backup);sync_dir(field.parent);fault('old-metadata')
    os.rename(stage,field);sync_dir(field.parent);fault('new-metadata')
    os.rename(src,dst);sync_dir(src.parent);sync_dir(field);fault('wallet-move')
    if src.exists() or digest_tree(dst)!=old_hashes or digest_tree(backup)!=old_metadata:raise ValueError('wallet movement verification failed')
    pending.unlink();sync_dir(pending.parent)
    return scopes

def resume(root):
    root=root.resolve(strict=True)
    if (root/'.field-disposable-migration').read_text()!='DISPOSABLE_ONLY\n':raise ValueError('not a disposable migration root')
    checked_tree(root)
    return resume_paths(root/'legacy-wallet',root/'field-state',root/'staged-field',root/'previous-field-metadata',root/'.field-migration-pending')

def resume_paths(src,field,stage,backup,pending):
    dst=field/'wallet'
    for p in (src,field,stage,backup):
        if p.exists():checked_tree(p, metadata=p!=src)
    marker_stat=pending.lstat()
    if not stat.S_ISREG(marker_stat.st_mode) or marker_stat.st_uid!=os.getuid() or marker_stat.st_mode&0o077 or marker_stat.st_nlink!=1:
        raise ValueError('unsafe migration marker')
    m=json.loads(pending.read_text())
    if m.get('format')!=1 or m.get('source')!=str(src) or m.get('destination')!=str(dst) or m.get('metadataBackup')!=str(backup):raise ValueError('invalid migration marker')
    old=m['walletFiles'];new=m['stagedMetadata'];old_metadata=m['oldMetadata']
    locations=[p for p in [src,dst] if p.exists()]
    # Before the metadata swap, an existing empty destination directory is
    # only a placeholder, not a second vault. Its metadata hash is verified.
    if stage.exists() and src.exists() and dst.is_dir() and not any(dst.iterdir()) and field.exists() and not backup.exists():
        locations=[src]
    if len(locations)!=1 or digest_tree(locations[0])!=old:raise ValueError('wallet changed or duplicated')
    checked_tree(locations[0])
    if stage.exists():
        if digest_tree(stage)!=new or (dst.exists() and not (locations==[src] and dst.is_dir() and not any(dst.iterdir()) and not backup.exists())):raise ValueError('staged metadata changed')
        if field.exists() and not backup.exists():
            if digest_tree(field)!=old_metadata:raise ValueError('prior metadata changed')
            os.rename(field,backup);sync_dir(field.parent)
        if backup.exists() and not field.exists():os.rename(stage,field);sync_dir(field.parent)
    if not backup.is_dir() or not field.is_dir() or stage.exists():raise ValueError('unrecognized migration state')
    if digest_tree(backup)!=old_metadata:raise ValueError('metadata backup changed')
    metadata={k:v for k,v in digest_tree(field).items() if not k.startswith('wallet/')}
    if metadata!=new:raise ValueError('migrated metadata changed')
    if src.exists() and not dst.exists():os.rename(src,dst);sync_dir(src.parent);sync_dir(field)
    if src.exists() or not dst.exists() or digest_tree(dst)!=old:raise ValueError('wallet movement verification failed')
    pending.unlink();sync_dir(pending.parent)

if __name__=='__main__':
    ap=argparse.ArgumentParser();ap.add_argument('root',type=P);ap.add_argument('--resume',action='store_true');args=ap.parse_args();resume(args.root) if args.resume else migrate(args.root)
    print('PASS: single encrypted vault location; old scopes rebound; migrated grants revoked; metadata backup retained')

#!/usr/bin/env python3
"""Move only the named Development vault between marked disposable Basecamp
sandboxes. Preserve all its existing journal statuses, including unknown
outcomes; clear pending quotes, revoke old grants, and require no live writer.
Default is a read-only plan. No password, key export, transaction, or network.
"""
import argparse, hashlib, importlib.util, json, os, pathlib, re, stat, sys
P=pathlib.Path
spec=importlib.util.spec_from_file_location("field_migration",P(__file__).resolve().with_name("migrate-field-storage.py"))
migration=importlib.util.module_from_spec(spec);spec.loader.exec_module(migration)
m=migration.m

def fail(reason): raise ValueError(reason)
def marked(path):
    p=migration.canonical(path)
    st=p.lstat()
    if st.st_uid!=os.getuid() or st.st_mode&0o077:fail("sandbox root must be owner-only")
    if p==P.home() or not (p/".field-basecamp-sandbox").is_file():
        fail("only marked disposable sandbox directories are permitted")
    if (p/".field-basecamp-sandbox").read_text()!="field-basecamp-sandbox\n":
        fail("invalid sandbox marker")
    return p

def sole_instance(root, name):
    p=root/"profile/module_data"/name
    choices=[x for x in p.iterdir() if x.is_dir() and not x.is_symlink()]
    if len(choices)!=1: fail("expected one "+name+" instance")
    return migration.canonical(choices[0])

def target_state(old,new):
    old_core=sole_instance(old,"lez_core")
    old_field=sole_instance(old,"field_wallet")
    new_field=sole_instance(new,"field_wallet")
    src=old_core/"wallet/wallets/development"
    dst=new_field/"wallet/wallets/development"
    if (new/"profile/modules/lez_core").exists(): fail("competing LEZ Core present")
    if src.parent.stat().st_dev!=new_field.stat().st_dev: fail("same-volume move required")
    if new==old or old in new.parents or new in old.parents: fail("sandboxes must be separate")
    return old_field,new_field,src,dst

def checked_metadata(root):
    # Basecamp creates instance directories 0755 under its owner-only sandbox.
    # Private data files must be 0600; reject any foreign writer or linked file.
    for p in [root,*root.rglob("*")]:
        st=p.lstat()
        if st.st_uid!=os.getuid() or not (stat.S_ISDIR(st.st_mode) or stat.S_ISREG(st.st_mode)):
            fail("unsafe metadata entry")
        if stat.S_ISDIR(st.st_mode):
            if st.st_mode&0o022:fail("externally writable metadata folder")
        elif st.st_mode&0o077 or st.st_nlink!=1:fail("unsafe metadata file")
def plan(old_field,new_field,src,dst):
    if dst.exists(): fail("destination Development already exists")
    if (new_field/"wallet").exists() and any((new_field/"wallet").rglob("storage.json")):
        fail("destination already has wallet data")
    migration.encrypted_wallets(src)
    checked_metadata(old_field);checked_metadata(new_field)
    if any("restore-pending" in p.name or "sync-incomplete" in p.name for p in src.rglob("*")):
        fail("unresolved wallet recovery marker")
    if (old_field/"transactions.quarantine.json").exists() or (new_field/"transactions.quarantine.json").exists():
        fail("quarantine exists")
    if (new_field.parent/".field-migration-pending").exists(): fail("destination migration already pending")
    j=json.loads((old_field/"transactions.json").read_text())
    if j.get("version")!=8 or not isinstance(j.get("requests"),list): fail("journal schema mismatch")
    if (new_field/"transactions.json").exists():
        n=json.loads((new_field/"transactions.json").read_text())
        if n.get("version")!=8 or n.get("requests")!=[]: fail("destination journal isn't empty")
    rows=[r for r in j["requests"] if r.get("walletStoragePath")==str(src/"storage.json")]
    acceptable={"pending","rejected","included","succeeded","indeterminate","execution_failed"}
    known_ids={r.get("id") for r in rows}
    for r in rows:
        if r.get("status") not in acceptable or r.get("programApproval") or r.get("programApprovalDigest"):
            fail("unsupported, executing, or already generic-bound record")
        if any(r.get(k) not in (None,0) and r[k] not in known_ids for k in ("sourceRequestId","adoptedRequestId")):
            fail("cross-wallet journal relationship")
        r["walletStoragePath"]=str(dst/"storage.json")
        if r["status"]=="pending":
            r["feeReview"]=None;r["userMaximumReview"]=None
    j={"version":8,"requests":rows}
    # Select only Development's display keys; never copy Main labels.
    old_hash=hashlib.sha256(str(src/"storage.json").encode()).hexdigest()
    new_hash=hashlib.sha256(str(dst/"storage.json").encode()).hexdigest()
    display=[]
    d=old_field/"display-metadata.ini"
    if d.exists():
        section=""
        for line in d.read_text().splitlines(keepends=True):
            if line.startswith("["):section=line.strip()
            if section=="[walletDisplay]" and line.startswith(old_hash+"\\"):
                display.append(new_hash+line[len(old_hash):])
    return j,display,m.digest_tree(src)

def sync_file(path,content):
    fd=os.open(path,os.O_WRONLY|os.O_CREAT|os.O_EXCL|os.O_NOFOLLOW,0o600)
    with os.fdopen(fd,"wb") as f:f.write(content);f.flush();os.fsync(f.fileno())
    m.sync_dir(path.parent)

def validate_marker(marker,old_field,new_field,src,dst):
    record=json.loads(marker.read_text())
    if record.get("source")!=str(src) or record.get("destination")!=str(dst):
        fail("migration marker scope mismatch")
    archive=P(record["backup"]["path"])
    if m.digest_file(archive)!=record["backup"]["sha256"]: fail("backup verification failed")
    if src.exists()==dst.exists(): fail("ambiguous vault locations")
    vault=src if src.exists() else dst
    if m.digest_tree(vault)!=record["walletFiles"]: fail("vault contents changed")
    for name,sha in record["metadata"].items():
        if m.digest_file(new_field/name)!=sha: fail("destination metadata changed")
    return record

def finish(marker,old_field,new_field,src,dst):
    record=validate_marker(marker,old_field,new_field,src,dst)
    if src.exists():
        os.rename(src,dst);m.sync_dir(src.parent);m.sync_dir(dst.parent)
    if src.exists() or not dst.is_dir() or m.digest_tree(dst)!=record["walletFiles"]:
        fail("vault relocation verification failed")
    marker.unlink();m.sync_dir(marker.parent)
    print("PASS: Development encrypted vault moved once; original Main untouched.")
    print("PASS: all Development journal records preserved; fresh grants and quotes required.")

def main():
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--old",type=P,required=True);parser.add_argument("--new",type=P,required=True)
    parser.add_argument("--backup",type=P)
    g=parser.add_mutually_exclusive_group();g.add_argument("--apply",action="store_true");g.add_argument("--resume",action="store_true")
    args=parser.parse_args();os.umask(0o077)
    old,new=marked(args.old),marked(args.new)
    old_field,new_field,src,dst=target_state(old,new)
    marker=new_field.parent/".field-migration-pending"
    if args.resume:
        migration.assert_offline()
        if input("Type RESUME DEVELOPMENT MOVE: ")!="RESUME DEVELOPMENT MOVE":fail("not authorized")
        with migration.hold_metadata_locks(old_field,new_field):
            finish(marker,old_field,new_field,src,dst)
        return
    journal,display,hashes=plan(old_field,new_field,src,dst)
    from collections import Counter
    print("Development journal:",dict(Counter(r["status"] for r in journal["requests"])))
    print("Encrypted Development files:",len(hashes))
    print("Main: not selected. Old grants are not copied.")
    if not args.apply:
        print("READ ONLY: no wallet or metadata written.");return
    if not args.backup: fail("--backup required")
    backup=args.backup.absolute()
    if any(p==backup or p in backup.parents for p in (old,new)):fail("backup must be outside both sandboxes")
    migration.assert_offline()
    if input("Type MOVE DEVELOPMENT to back up and relocate the existing disposable Development vault: ")!="MOVE DEVELOPMENT":
        fail("not authorized")
    # No Basecamp or competing LEZ writer may run during this operation.
    migration.assert_offline()
    with migration.hold_metadata_locks(old_field,new_field):
        import fcntl
        lockfd=os.open(src/".field-wallet-in-use.lock",os.O_RDWR|os.O_NOFOLLOW)
        try:
            fcntl.flock(lockfd,fcntl.LOCK_EX|fcntl.LOCK_NB)
            journal,display,hashes=plan(old_field,new_field,src,dst)
            # Verified local encrypted vault + original journal backup. No wallet copies in either profile.
            record=migration.verified_backup(src,old_field,backup)
            migration.assert_offline()
            dst.parent.mkdir(mode=0o700,parents=True,exist_ok=True)
            data={
              "transactions.json":json.dumps(journal,separators=(",",":")).encode(),
              "permissions.json":b'{"schemaVersion":3,"grants":[]}',
              "private_sync_freshness.json":b'{"version":1,"entries":[]}'
            }
            if display:data["display-metadata.ini"]=("[walletDisplay]\n"+"".join(display)).encode()
            # Fail closed before writing the migrated journal. Metadata is fresh
            # and the only wallet remains in the original sandbox until verified.
            # On interruption while staging, stop; do not launch new sandbox.
            marker_record={"source":str(src),"destination":str(dst),"backup":record,
                           "walletFiles":hashes,"metadata":{k:hashlib.sha256(v).hexdigest() for k,v in data.items()}}
            m.write_sync(marker,marker_record)
            for name,content in data.items():
                path=new_field/name
                tmp=new_field/(name+".development-move.tmp")
                sync_file(tmp,content);os.replace(tmp,path);m.sync_dir(new_field)
            finish(marker,old_field,new_field,src,dst)
        finally:os.close(lockfd)

if __name__=="__main__":
    try:main()
    except Exception as exc:sys.exit("STOP: "+str(exc))

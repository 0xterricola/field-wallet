"""Offline migration regression against synthetic, private temporary roots only."""
import contextlib
import hashlib
import importlib.util
import io
import json
import os
import subprocess
from pathlib import Path
import tempfile
import unittest
from unittest.mock import patch

SPEC=importlib.util.spec_from_file_location('migration',Path(__file__).resolve().parents[1]/'migrate-field-storage.py')
M=importlib.util.module_from_spec(SPEC)
SPEC.loader.exec_module(M)
CORE=M.m

def put(path, data):
    path.parent.mkdir(mode=0o700,parents=True,exist_ok=True)
    path.write_text(data if isinstance(data,str) else json.dumps(data))
    path.chmod(0o600)

def hashpath(path):
    return hashlib.sha256(str(path).encode()).hexdigest()

class Migration(unittest.TestCase):
    def setUp(self):
        self.temp=tempfile.TemporaryDirectory(prefix='field-migration-test-')
        self.addCleanup(self.temp.cleanup)
        old=os.umask(0o077)
        self.addCleanup(os.umask,old)
        self.root=Path(self.temp.name).resolve()
        self.user=self.root/'profile'
        self.src=self.user/'module_data/lez_core/old/wallet'
        self.field=self.user/'module_data/field_wallet/field'
        self.dst=self.field/'wallet'
        self.stage=self.field.parent/'.field.migration-stage'
        self.meta=self.field.parent/'.field.pre-adapter-metadata'
        self.marker=self.field.parent/'.field-migration-pending'
        self.archive=self.root/'backup.tar.gz'
        self.dev=self.src/'wallets/development'
        self.main=self.src
        for w in (self.dev,self.main):
            put(w/'storage.json',{'version':1,'kdf':{},'nonce':'synthetic nonce','ciphertext':'synthetic encrypted bytes'})
            put(w/'config.json',{'synthetic':True})
            put(w/'storage.nullifiers','synthetic nullifier cache\n')
        self.field.mkdir(mode=0o700,parents=True)
        self.field.chmod(0o755)  # normal Basecamp metadata directory
        self.records=[
            {'id':1,'status':'succeeded','walletStoragePath':str(self.dev/'storage.json'),'result':'{"tx_hash":"'+'a'*64+'"}'},
            {'id':2,'status':'indeterminate','walletStoragePath':str(self.dev/'storage.json'),'result':'{"error":"unknown"}'},
            {'id':3,'status':'pending','walletStoragePath':str(self.main/'storage.json'),'feeReview':{'old':True},'userMaximumReview':{'old':True}},
            {'id':4,'status':'included','walletStoragePath':str(self.main/'storage.json'),'result':'{"tx_hash":"'+'b'*64+'"}', 'sourceRequestId':5},
            {'id':5,'status':'rejected','walletStoragePath':str(self.main/'storage.json'),'adoptedRequestId':4},
        ]
        self.journal()
        put(self.field/'permissions.json',{'schemaVersion':3,'grants':[{'walletStoragePath':str(self.dev/'storage.json')},{'walletStoragePath':str(self.main/'storage.json')}]})
        put(self.field/'private_sync_freshness.json',{'version':1,'entries':[{'wallet':str(self.dev/'storage.json')}]})
        oldhash=hashpath(self.dev/'storage.json')
        put(self.field/'display-metadata.ini',f'[onboarding]\npreferredWalletKey={oldhash}\nversion=1\n[walletDisplay]\n{oldhash}\\displayName=Dev\n')
    def journal(self):put(self.field/'transactions.json',{'version':8,'requests':self.records})
    def core(self,**kw):return CORE.migrate_paths(self.src,self.field,self.stage,self.meta,self.marker,**kw)
    def resume(self):return CORE.resume_paths(self.src,self.field,self.stage,self.meta,self.marker)
    def expect_transferred(self, hashes):
        self.assertFalse(self.src.exists())
        self.assertEqual(CORE.digest_tree(self.dst),hashes)
        self.assertFalse(self.marker.exists())
        self.assertTrue(self.meta.is_dir())
        records=json.loads((self.field/'transactions.json').read_text())['requests']
        self.assertEqual(len(records),len(self.records))
        for actual,before in zip(records,self.records):
            expected=dict(before)
            expected['walletStoragePath']=str(self.dst/Path(before['walletStoragePath']).relative_to(self.src))
            if expected['status']=='pending':expected.update(feeReview=None,userMaximumReview=None)
            self.assertEqual(actual,expected)
        self.assertEqual(json.loads((self.field/'permissions.json').read_text())['grants'],[])
        self.assertEqual(json.loads((self.field/'private_sync_freshness.json').read_text())['entries'],[])
        display=(self.field/'display-metadata.ini').read_text()
        self.assertIn('preferredWalletKey='+hashpath(self.dst/'wallets/development/storage.json'),display)
        self.assertNotIn(hashpath(self.dev/'storage.json'),display)
    def test_plan_and_apply_real_wrapper_entry_point(self):
        args=['migrate-field-storage.py','--user-dir',str(self.user),'--legacy-instance','old','--field-instance','field']
        before=CORE.digest_tree(self.root)
        with patch('sys.argv',args),contextlib.redirect_stdout(io.StringIO()) as out:M.main()
        self.assertIn('Preserving 2 previously submitted/unknown',out.getvalue())
        self.assertEqual(CORE.digest_tree(self.root),before)
        with patch('sys.argv',args+['--apply','--backup',str(self.archive)]),patch.object(M,'assert_offline'),patch('builtins.input',return_value='MIGRATE FIELD WALLETS'),contextlib.redirect_stdout(io.StringIO()):
            M.main()
        self.assertTrue(self.archive.is_file())
        self.assertEqual(self.archive.stat().st_mode&0o777,0o600)
        expected={str(p.relative_to(self.dst)):CORE.digest_file(p) for p in self.dst.rglob('.field-wallet-in-use.lock')}
        expected.update({k[len(str(self.src.relative_to(self.root)))+1:]:v for k,v in before.items() if k.startswith(str(self.src.relative_to(self.root))+'/')})
        self.expect_transferred(expected)
    def test_apply_refusal_is_read_only(self):
        args=['migrate-field-storage.py','--user-dir',str(self.user),'--legacy-instance','old','--field-instance','field','--apply','--backup',str(self.archive)]
        before=CORE.digest_tree(self.root)
        with patch('sys.argv',args),patch.object(M,'assert_offline'),patch('builtins.input',return_value='NO'),contextlib.redirect_stdout(io.StringIO()),self.assertRaisesRegex(ValueError,'not authorized'):M.main()
        self.assertEqual(CORE.digest_tree(self.root),before)
    def test_process_offline_refusal(self):
        with patch('subprocess.run') as mock:
            mock.return_value.stdout='/Applications/LogosBasecamp.app/Contents/MacOS/LogosBasecamp\n'
            with self.assertRaisesRegex(ValueError,'Stop every Basecamp'):M.assert_offline()
    def test_resume_marker(self):self.fault('marker')
    def test_resume_old_metadata(self):self.fault('old-metadata')
    def test_resume_new_metadata(self):self.fault('new-metadata')
    def test_resume_wallet_move(self):self.fault('wallet-move')
    def fault(self,step):
        hashes=CORE.digest_tree(self.src)
        self.dst.mkdir(mode=0o700) # previously-created empty destination
        with self.assertRaisesRegex(RuntimeError,'simulated interruption'):self.core(fail_after=step)
        self.assertTrue(self.marker.is_file())
        self.resume()
        self.expect_transferred(hashes)
    def test_resume_refuses_wallet_tamper(self):
        with self.assertRaises(RuntimeError):self.core(fail_after='wallet-move')
        put(self.dst/'config.json','tampered')
        with self.assertRaisesRegex(ValueError,'wallet changed'):self.resume()
        self.assertTrue(self.marker.exists())
    def test_resume_refuses_metadata_tamper(self):
        with self.assertRaises(RuntimeError):self.core(fail_after='old-metadata')
        put(self.meta/'permissions.json','{}')
        with self.assertRaisesRegex(ValueError,'metadata backup changed'):self.resume()
        self.assertTrue(self.marker.exists())
    def test_preserves_generic_binding_by_refusing_migration(self):
        self.records[0]['programApproval']={'bound':True}
        self.journal()
        with self.assertRaisesRegex(ValueError,'generic-bound'):self.core(plan_only=True)
    def test_executing_requires_recovery(self):
        self.records[0]['status']='executing';self.journal()
        with self.assertRaisesRegex(ValueError,'executing'):self.core(plan_only=True)
    def test_unscoped_unknown_refused(self):
        self.records[1]['walletStoragePath']='';self.journal()
        with self.assertRaisesRegex(ValueError,'unknown wallet scope'):self.core(plan_only=True)
    def test_invalid_link_refused(self):
        self.records[3]['sourceRequestId']=1; self.journal()
        with self.assertRaisesRegex(ValueError,'linkage'):self.core(plan_only=True)
    def test_quarantine_refused(self):
        put(self.field/'transactions.quarantine.json',[{'id':2}])
        with self.assertRaisesRegex(ValueError,'quarantine'):self.core(plan_only=True)
    def test_incomplete_pair_refused(self):
        put(self.src/'wallets/incomplete/config.json',{})
        with self.assertRaisesRegex(ValueError,'incomplete wallet pair'):self.core(plan_only=True)
    def test_hardlink_refused(self):
        os.link(self.dev/'storage.json',self.dev/'extra')
        with self.assertRaisesRegex(ValueError,'hard linked'):self.core(plan_only=True)
    def test_symlink_refused(self):
        (self.dev/'unsafe').symlink_to(self.dev/'storage.json')
        with self.assertRaisesRegex(ValueError,'unsafe entry'):self.core(plan_only=True)
    def test_active_wallet_lock_refused(self):
        with M.hold_wallet_locks(self.src,create=True):
            with self.assertRaises(BlockingIOError):
                with M.hold_wallet_locks(self.src):pass
    def test_changed_after_backup_refused(self):
        record=M.verified_backup(self.src,self.field,self.archive)
        M.verify_backup_record(record)
        put(self.dev/'storage.nullifiers','changed')
        with self.assertRaisesRegex(ValueError,'changed after verified backup'):self.core(backup_record=record)
        self.assertFalse(self.marker.exists())
    @unittest.skipUnless(os.environ.get('FIELD_MIGRATION_JOURNAL_HARNESS'),'native synthetic journal harness not supplied')
    def test_real_field_journal_round_trip_preserves_duplicate_barriers(self):
        harness=os.environ['FIELD_MIGRATION_JOURNAL_HARNESS']
        (self.field/'transactions.json').unlink()
        subprocess.run([harness,'generate',str(self.field),str(self.dev/'storage.json')],check=True)
        self.core()
        subprocess.run([harness,'verify',str(self.field),str(self.dst/'wallets/development/storage.json')],check=True)

    def test_stale_destination_grants_and_sync_are_revoked(self):
        put(self.field/'permissions.json',{'schemaVersion':3,'grants':[{'walletStoragePath':str(self.dst/'wallets/development/storage.json')}]})
        put(self.field/'private_sync_freshness.json',{'version':1,'entries':[{'wallet':str(self.dst/'wallets/development/storage.json')}]})
        hashes=CORE.digest_tree(self.src)
        self.core();self.expect_transferred(hashes)
    def test_stale_destination_journal_refused(self):
        self.records[0]['walletStoragePath']=str(self.dst/'storage.json');self.records[0]['status']='included';self.journal()
        with self.assertRaisesRegex(ValueError,'destination scope already has journal'):self.core(plan_only=True)
    def test_stale_destination_display_refused_during_plan(self):
        put(self.field/'display-metadata.ini','[onboarding]\npreferredWalletKey='+hashpath(self.dst/'storage.json')+'\n')
        with self.assertRaisesRegex(ValueError,'destination scope already has preferred'):self.core(plan_only=True)
    def test_unselected_field_instance_with_journal_refused(self):
        put(self.field.parent/'prior'/'transactions.json',{'version':8,'requests':[]})
        args=['migrate-field-storage.py','--user-dir',str(self.user),'--legacy-instance','old','--field-instance','field']
        with patch('sys.argv',args),self.assertRaisesRegex(ValueError,'multiple Field instances'):M.main()

    def test_backup_tamper_refused(self):
        record=M.verified_backup(self.src,self.field,self.archive)
        with self.archive.open('ab') as f:f.write(b'changed')
        with self.assertRaisesRegex(ValueError,'backup no longer available'):M.verify_backup_record(record)

if __name__=='__main__':unittest.main()

// SPDX-License-Identifier: MIT OR Apache-2.0
use std::{
    fs::{self, File, OpenOptions}, io, path::{Path, PathBuf},
    os::unix::fs::{MetadataExt, OpenOptionsExt},
    sync::{Mutex, atomic::{AtomicBool, Ordering}},
};
use bip39::Mnemonic;
use lee_core::{Commitment, CommitmentPosition, program::MessageBody};
use lee::AccountId;
use sequencer_service_rpc::SequencerClient;
use wallet::{WalletCore, storage::WrongPassword};
use zeroize::Zeroizing;
use crate::exact_claim::{self, ReviewedMessage, ResultKind};

const LOCK: &str = ".field-wallet-in-use.lock";
static PROCESS_OWNER: AtomicBool = AtomicBool::new(false);
// The pinned wallet has tracing events containing claim positions/amounts.
// Silence only this session's call scope and its own runtime threads. No
// global logger changes or process-wide stderr/stdout redirection.
thread_local! {
    static QUIET_RUNTIME_TRACE:std::cell::RefCell<Option<tracing::dispatcher::DefaultGuard>> =
        const {std::cell::RefCell::new(None)};
}
fn quiet<T>(f:impl FnOnce()->T)->T{
    tracing::dispatcher::with_default(&tracing::Dispatch::none(),f)
}


#[derive(Debug, Clone, Copy, PartialEq, Eq)]
pub(crate) enum SessionError { Busy, UnsafePath, Storage, WrongPassword, Restore, Network, Poisoned, Closed, AccountNotFound, KeyNotFound, Serialization, Sync, HistoryPending, NoCompatibleHistory, HeadAdvanced, MissingHistory }

struct ProcessLease;
impl ProcessLease {
    fn acquire() -> Result<Self, SessionError> {
        PROCESS_OWNER.compare_exchange(false,true,Ordering::AcqRel,Ordering::Acquire)
            .map_err(|_| SessionError::Busy)?;
        Ok(Self)
    }
}
impl Drop for ProcessLease { fn drop(&mut self) { PROCESS_OWNER.store(false,Ordering::Release); } }

fn owner_private(m: &fs::Metadata) -> bool {
    // SAFETY: no pointers, pure system UID lookup.
    m.uid() == unsafe { libc::geteuid() } && m.mode() & 0o077 == 0
}
fn regular_private(m: &fs::Metadata) -> bool {
    m.file_type().is_file() && owner_private(m) && m.nlink() == 1
}
fn check_paths(config: &Path, storage: &Path, creating: bool) -> Result<PathBuf, SessionError> {
    let dir = storage.parent().ok_or(SessionError::UnsafePath)?;
    if !config.is_absolute() || !storage.is_absolute() || config == storage
        || config.parent() != Some(dir) || fs::canonicalize(dir).ok().as_deref() != Some(dir) {
        return Err(SessionError::UnsafePath);
    }
    let meta = fs::symlink_metadata(dir).map_err(|_| SessionError::UnsafePath)?;
    if !meta.is_dir() || !owner_private(&meta) { return Err(SessionError::UnsafePath); }
    let cm = fs::symlink_metadata(config).map_err(|_| SessionError::UnsafePath)?;
    if !regular_private(&cm) { return Err(SessionError::UnsafePath); }
    match fs::symlink_metadata(storage) {
        Err(e) if creating && e.kind() == io::ErrorKind::NotFound => (),
        Ok(m) if !creating && regular_private(&m) => (),
        _ => return Err(SessionError::UnsafePath),
    }
    // Same sidecar paths as upstream WalletCore, and no symlinks or hard links.
    // Missing .nullifiers is valid (upstream will create it).
    let nullifiers = storage.with_extension("nullifiers");
    if nullifiers == storage || nullifiers == config { return Err(SessionError::UnsafePath); }
    match fs::symlink_metadata(&nullifiers) {
        Err(e) if e.kind() == io::ErrorKind::NotFound => (),
        // Stock LEZ creates this cache with default umask; owner-only vault dir
        // is the privacy boundary, allow existing owner-owned read-only-to-group
        // mode while rejecting any shared write, symlink or hard link.
        Ok(m) if !creating && m.is_file() && m.uid() == unsafe { libc::geteuid() }
            && m.mode() & 0o022 == 0 && m.nlink() == 1 => (),
        _ => return Err(SessionError::UnsafePath),
    }
    Ok(dir.to_owned())
}

struct VaultLease { file: File, path: PathBuf, _process: ProcessLease }
impl VaultLease {
    fn acquire(dir: &Path) -> Result<Self, SessionError> {
        let process = ProcessLease::acquire()?;
        let path = dir.join(LOCK);
        let file = OpenOptions::new().read(true).write(true).create(true).mode(0o600)
            .custom_flags(libc::O_NOFOLLOW | libc::O_CLOEXEC | libc::O_NONBLOCK)
            .open(&path).map_err(|_| SessionError::UnsafePath)?;
        let fm = file.metadata().map_err(|_| SessionError::UnsafePath)?;
        if !regular_private(&fm) { return Err(SessionError::UnsafePath); }
        // File::try_lock uses flock on Unix and interoperates with Field's C++
        // ExclusiveLock. This Rust owner replaces (not duplicates) that claim.
        file.try_lock().map_err(|_| SessionError::Busy)?;
        let lease = Self { file, path, _process: process };
        lease.still_held()?;
        Ok(lease)
    }
    fn still_held(&self) -> Result<(), SessionError> {
        let f = self.file.metadata().map_err(|_| SessionError::UnsafePath)?;
        let p = fs::symlink_metadata(&self.path).map_err(|_| SessionError::UnsafePath)?;
        if !regular_private(&f) || !regular_private(&p) || f.ino()!=p.ino() || f.dev()!=p.dev() {
            return Err(SessionError::UnsafePath);
        }
        Ok(())
    }
}

// No raw WalletCore pointer or public borrow escapes. All session methods hold
// the same mutex across RPC calls and storage updates. Runtime owns one client.
struct State { core: Option<WalletCore<SequencerClient>>, restore_allowed: bool, poisoned: bool }
pub(crate) struct FieldSession {
    state: Mutex<State>, pub(crate) runtime: tokio::runtime::Runtime,
    pub(crate) receive_history: crate::token_receive::VerificationCache,
    lease: VaultLease, config: PathBuf, storage: PathBuf,
}

#[derive(PartialEq, Eq)]
pub(crate) struct PendingRecord {
    pub(crate) position: CommitmentPosition,
    pub(crate) commitment: Commitment,
    pub(crate) body: MessageBody,
    pub(crate) recipient: AccountId,
    pub(crate) receipt_nullifier_hash:[u8;32],
}
impl FieldSession {
    fn runtime() -> Result<tokio::runtime::Runtime,SessionError> {
        tokio::runtime::Builder::new_multi_thread().enable_all()
            .on_thread_start(|| QUIET_RUNTIME_TRACE.with(|slot| {
                *slot.borrow_mut()=Some(tracing::dispatcher::set_default(&tracing::Dispatch::none()));
            }))
            .on_thread_stop(|| QUIET_RUNTIME_TRACE.with(|slot| {slot.borrow_mut().take();}))
            .build().map_err(|_| SessionError::Storage)
    }
    pub(crate) fn open(config: PathBuf, storage: PathBuf, password: Zeroizing<String>) -> Result<Self,SessionError> {
        let dir = check_paths(&config,&storage,false)?;
        let lease = VaultLease::acquire(&dir)?;
        check_paths(&config,&storage,false)?;
        let runtime = Self::runtime()?;
        let core = {
            let _enter = runtime.enter();
            WalletCore::<SequencerClient>::new_update_chain(config.clone(),storage.clone(),None,&password)
                .map_err(|e| if e.is::<WrongPassword>() {SessionError::WrongPassword} else {SessionError::Storage})?
        };
        Ok(Self {state:Mutex::new(State {core:Some(core),restore_allowed:false,poisoned:false}),runtime,receive_history:Default::default(),lease,config,storage})
    }
    pub(crate) fn create(config: PathBuf, storage: PathBuf, password: Zeroizing<String>, restore: bool)
        -> Result<(Self,Zeroizing<String>),SessionError> {
        Self::create_inner(config,storage,password,restore,true)
    }
    fn create_inner(config: PathBuf, storage: PathBuf, password: Zeroizing<String>, restore: bool, start_tip: bool)
        -> Result<(Self,Zeroizing<String>),SessionError> {
        let dir = check_paths(&config,&storage,true)?;
        let lease = VaultLease::acquire(&dir)?;
        check_paths(&config,&storage,true)?;
        let runtime = Self::runtime()?;
        let (mut core, mnemonic) = {
            let _enter = runtime.enter();
            WalletCore::<SequencerClient>::new_init_storage(config.clone(),storage.clone(),None,&password)
                .map_err(|_| SessionError::Storage)?
        };
        if start_tip {
            // Same stock create behavior: when unavailable, cursor remains at genesis.
            // Never claim a successful sync based on this result.
            let _ = quiet(||runtime.block_on(core.start_at_chain_tip()));
        }
        let phrase = Zeroizing::new(mnemonic.to_string());
        Ok((Self {state:Mutex::new(State {core:Some(core),restore_allowed:restore,poisoned:false}),
            runtime,receive_history:Default::default(),lease,config,storage},phrase))
    }
    pub(crate) fn use_core<T>(&self,f: impl FnOnce(&mut WalletCore<SequencerClient>)->Result<T,SessionError>)
        -> Result<T,SessionError> {
        self.lease.still_held()?;
        let mut s = self.state.lock().map_err(|_| SessionError::Poisoned)?;
        if s.poisoned || s.restore_allowed { return Err(SessionError::Poisoned); }
        let core = s.core.as_mut().ok_or(SessionError::Closed)?;
        // Caller must hold existing Field approval/journal barrier for writes.
        quiet(||f(core))
    }
    pub(crate) fn open_state(&self) -> Result<(bool,bool),SessionError> {
        self.lease.still_held()?;
        let s=self.state.lock().map_err(|_|SessionError::Poisoned)?;
        Ok((s.core.is_some(),s.core.is_some()&&!s.poisoned&&!s.restore_allowed))
    }
    pub(crate) fn save(&self) -> Result<(),SessionError> {
        self.use_core(|core| core.store_persistent_data().map_err(|_| SessionError::Storage))
    }
    pub(crate) fn restore_new(&self, phrase: Zeroizing<String>, depth: u32) -> Result<(),SessionError> {
        self.lease.still_held()?;
        let mut s = self.state.lock().map_err(|_| SessionError::Poisoned)?;
        if s.poisoned || !s.restore_allowed || depth == 0 { return Err(SessionError::Restore); }
        // One-shot, including invalid mnemonic/refused restoration (same outer C++ policy).
        s.restore_allowed=false;
        s.poisoned=true;
        let mnemonic = phrase.parse::<Mnemonic>().map_err(|_| SessionError::Restore)?;
        let core = s.core.as_mut().ok_or(SessionError::Closed)?;
        core.restore_storage(&mnemonic);
        quiet(||self.runtime.block_on(core.restore_keys(depth))).map_err(|_| SessionError::Restore)?;
        s.poisoned=false;
        Ok(())
    }
    pub(crate) fn close(&self) -> Result<(),SessionError> {
        self.lease.still_held()?;
        let mut s = self.state.lock().map_err(|_| SessionError::Poisoned)?;
        if s.poisoned || s.restore_allowed { return Err(SessionError::Poisoned); }
        let core = s.core.as_mut().ok_or(SessionError::Closed)?;
        quiet(||core.store_persistent_data()).map_err(|_| SessionError::Storage)?;
        // Failure retains the owner and lease. Destroy only after successful save;
        // caller releases this object (and lease) once C++ journal permits close.
        s.core=None;
        Ok(())
    }
    pub(crate) fn pending(&self) -> Result<Vec<PendingRecord>,SessionError> {
        self.use_core(|core| {
            let pending=self.runtime.block_on(core.owned_pending_messages()).map_err(|_|SessionError::Network)?;
            let mut seen=std::collections::BTreeSet::new();
            let mut records=Vec::with_capacity(pending.len());
            for p in pending {
                if !seen.insert(p.position) { return Err(SessionError::Network); }
                records.push(PendingRecord {position:p.position,commitment:p.publication.commitment(),
                    body:p.body,recipient:p.recipient.account_id(),receipt_nullifier_hash:crate::exact_claim::receipt_hash(&p.receipt)});
            }
            // Only authenticated public-facing record fields; no rho, opening,
            // nullifier, or secret bytes. Trusted C++ policy filters typed routes.
            Ok(records)
        })
    }
    pub(crate) fn exact_claim(&self, expected:&ReviewedMessage, packed_program:Vec<u8>, dry_run:bool)
        -> Result<ResultKind,SessionError> {
        // Internal-only. No product entrypoint until journal/approval binding.
        self.use_core(|core| Ok(self.runtime.block_on(exact_claim::exact_claim(core,expected,packed_program,dry_run))))
    }
}

#[cfg(test)]
mod tests {
    use super::*;
    use std::{io::Write, os::fd::AsRawFd, os::unix::fs::PermissionsExt};

    // No RPC call. The test constructs its own new synthetic encrypted wallet;
    // all paths in TempDir and loopback config, no external persisted material.
    #[test]
    fn storage_lifecycle_and_cpp_flock_interoperability() {
        let td = tempfile::tempdir().unwrap();
        fs::set_permissions(td.path(),fs::Permissions::from_mode(0o700)).unwrap();
        let dir=fs::canonicalize(td.path()).unwrap();
        let config=dir.join("config.json");
        let storage=dir.join("wallet.json");
        let mut c=wallet::config::WalletConfig::default();
        c.sequencer.sequencer_addr="http://127.0.0.1:1".parse().unwrap();
        let mut f=OpenOptions::new().create_new(true).write(true).mode(0o600).open(&config).unwrap();
        f.write_all(&serde_json::to_vec(&c).unwrap()).unwrap(); drop(f);
        let (session,_synthetic_phrase)=FieldSession::create_inner(config.clone(),storage.clone(),
            Zeroizing::new("fixture-only".to_owned()),false,false).unwrap();
        // Local account creation and key-only query parity; no network.
        let public=session.create_account(true).unwrap();
        let private=session.create_account(false).unwrap();
        let accounts=session.accounts().unwrap();
        assert!(accounts.contains(&wallet::account::AccountIdWithPrivacy::Public(public)));
        assert!(accounts.contains(&wallet::account::AccountIdWithPrivacy::Private(private)));
        assert_ne!(public,private);
        let initial=session.initial_public_key(public).unwrap();
        assert_eq!(initial.len(),33);
        let (npk,vpk)=session.private_receive_keys(private).unwrap();
        assert_eq!(npk.len(),32);assert_eq!(vpk.len(),1184);
        assert_eq!(session.balance(private,false),Ok(0));
        assert!(session.account(private,false).is_ok());
        assert_eq!(session.height(true),Ok(0));
        assert!(session.sequencer().unwrap().starts_with("http://127.0.0.1:1"));
        assert_eq!(session.initial_public_key(private),Err(SessionError::KeyNotFound));
        assert!(matches!(session.account(public,false),Err(SessionError::AccountNotFound)));
        assert_eq!(session.private_receive_keys(public),Err(SessionError::AccountNotFound));
        session.set_options(wallet::FeeParams::default(),true,false).unwrap();
        session.set_options(wallet::FeeParams::default(),false,false).unwrap();
        // Calls forbidden by review semantics must fail before any RPC.
        use crate::send::{Recipient,SendOutcome};
        assert!(matches!(session.native_transfer(public,true,Recipient::Public(public),1,wallet::FeeParams::default(),true),Ok(SendOutcome::Refused(3))));
        assert!(matches!(session.native_transfer(public,true,Recipient::OwnedPrivate(private),1,wallet::FeeParams::default(),true),Ok(SendOutcome::Refused(3))));
        assert!(matches!(session.native_transfer(lee::AccountId::new([0;32]),true,Recipient::Public(public),1,wallet::FeeParams::default(),false),Ok(SendOutcome::Refused(11))));
        assert!(matches!(session.generic_public(vec![],0,vec![1],None,wallet::FeeParams::default(),true),Ok(SendOutcome::Refused(3))));
        // Actual stock-format saved vault, and no ability to reopen simultaneously.
        session.save().unwrap();
        assert!(wallet::storage::Storage::is_encrypted(&storage).unwrap());
        assert!(matches!(FieldSession::open(config.clone(),storage.clone(),Zeroizing::new("fixture-only".to_owned())),Err(SessionError::Busy)));
        let lockfile=OpenOptions::new().read(true).write(true).open(dir.join(LOCK)).unwrap();
        // SAFETY: valid open fd, nonblocking. Independent open-file description.
        assert_ne!(unsafe {libc::flock(lockfile.as_raw_fd(),libc::LOCK_EX|libc::LOCK_NB)},0);
        session.close().unwrap();
        assert_eq!(session.save(),Err(SessionError::Closed));
        drop(session);
        assert_eq!(unsafe {libc::flock(lockfile.as_raw_fd(),libc::LOCK_EX|libc::LOCK_NB)},0);
        assert!(matches!(FieldSession::open(config.clone(),storage.clone(),Zeroizing::new("fixture-only".to_owned())),Err(SessionError::Busy)));
        assert_eq!(unsafe {libc::flock(lockfile.as_raw_fd(),libc::LOCK_UN)},0);
        drop(lockfile);
        assert!(matches!(FieldSession::open(config.clone(),storage.clone(),Zeroizing::new("incorrect".to_owned())),Err(SessionError::WrongPassword)));
        let reopened=FieldSession::open(config.clone(),storage.clone(),Zeroizing::new("fixture-only".to_owned())).unwrap();
        assert!(reopened.accounts().unwrap().contains(&wallet::account::AccountIdWithPrivacy::Public(public)));
        assert_eq!(reopened.initial_public_key(public).unwrap(),initial);
        assert_eq!(reopened.private_receive_keys(private).unwrap(),(npk,vpk));
        reopened.close().unwrap(); drop(reopened);
        assert!(matches!(FieldSession::create_inner(config.clone(),storage.clone(),Zeroizing::new("fixture-only".to_owned()),false,false),Err(SessionError::UnsafePath)));
        // Exercise Field-owned C ABI against the same fixture, with no stock handle.
        use crate::abi::{self,Status};
        use std::ffi::CString;
        let cp=CString::new(config.to_str().unwrap()).unwrap();
        let sp=CString::new(storage.to_str().unwrap()).unwrap();
        let pw=CString::new("fixture-only").unwrap();
        let mut handle=std::ptr::null_mut();
        unsafe {
            assert!(abi::field_session_open(cp.as_ptr(),sp.as_ptr(),pw.as_ptr(),&mut handle)==Status::Success);
            assert!(!handle.is_null());
            let mut pkey=[0u8;33];
            assert!(crate::query_abi::field_session_initial_key(handle,public.value(),&mut pkey)==Status::Success);
            assert_eq!(pkey,initial);
            let mut amount=[0u8;16];
            assert!(crate::query_abi::field_session_balance(handle,private.value(),false,&mut amount)==Status::Success);
            assert_eq!(u128::from_le_bytes(amount),0);
            assert!(abi::field_session_save(handle)==Status::Success);
            assert!(abi::field_session_close(handle)==Status::Success);
            assert!(abi::field_session_save(handle)==Status::Closed);
            abi::field_session_destroy(handle);
        }
        // Existing cache created by stock default 0644 mode is compatible under 0700 vault dir.
        let cache=storage.with_extension("nullifiers");
        File::create(&cache).unwrap();
        fs::set_permissions(&cache,fs::Permissions::from_mode(0o644)).unwrap();
        let reopened=FieldSession::open(config.clone(),storage.clone(),Zeroizing::new("fixture-only".to_owned())).unwrap();
        reopened.close().unwrap(); drop(reopened);
        // Unsafe cache replacement refused before stock Rust opens it.
        fs::remove_file(&cache).unwrap();
        std::os::unix::fs::symlink(&storage,&cache).unwrap();
        assert!(matches!(FieldSession::open(config.clone(),storage.clone(),Zeroizing::new("fixture-only".to_owned())),Err(SessionError::UnsafePath)));
    }
}

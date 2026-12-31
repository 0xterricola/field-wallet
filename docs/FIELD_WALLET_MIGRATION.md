# Moving an existing encrypted LEZ wallet into Field

Use this procedure only to move existing encrypted LEZ wallet files into
Field. For a normal update, a new wallet or recovery from words, follow
[Getting started](GETTING_STARTED.md#create-or-open-a-wallet). The migration
script requires a matching source checkout and runs outside Basecamp.

The Field-owned adapter does not open another application's vault in place. It
holds an official LEZ 0.4.1 wallet handle exclusively within Field's own
profile storage. The same legacy vault may not remain writable in two places.
Fresh Field wallets need no migration. This is an offline move of the existing
vault, not key export, recovery, a transaction, or a new wallet.

**Before applying:** keep a separate recovery backup; quit Basecamp and every
LEZ/Field CLI/host; verify the active Basecamp user directory and the source and
destination instance names. Never launch another wallet process until the
move finishes. Advisory file locks coordinate Field processes, but an
uncooperative CLI can ignore them. Do not import the same seed into a second
active wallet concurrently.

1. Run a read-only plan from the matching Field source checkout (Python 3).
   Substitute the *actual absolute* profile path and instance directory names:

   ```sh
   python3 scripts/migrate-field-storage.py \
       --user-dir "$BASECAMP_USER_DIR" \
       --legacy-instance "$LEGACY_INSTANCE" \
       --field-instance "$FIELD_INSTANCE"
   ```

   The plan shows the proposed move from `module_data/lez_core/<legacy-instance>/wallet`
   to `module_data/field_wallet/<field-instance>/wallet`, including
   all default/named vaults and nullifier caches. It refuses noncanonical,
   unsafe or incomplete files, a nonempty destination, another filesystem,
   unencrypted storage, or unresolved recovery/quarantine. **Do not point it
   at an unrelated profile or assume only one named vault will move.** If more
   than one Field instance has stored state, the move refuses; reconcile the
   prior journal and destination instance before proceeding. Never choose an
   empty newly allocated instance and abandon the original journal.

2. If this is the desired move and all writers are stopped, repeat with
   `--apply --backup "$BACKUP_ARCHIVE"`, where `BACKUP_ARCHIVE` is a new
   absolute path outside the Basecamp user directory. Read the plan and type
   `MIGRATE FIELD WALLETS` only if you agree. It keeps an owner-only archive
   of the encrypted vaults and private metadata, hashes every member, and
   verifies that source and metadata still match before moving. Keep this
   private archive; do not upload it or unpack a second active copy.

3. Restart Basecamp after the PASS message. Unlock the moved wallet with its
   existing password and reauthorize applications. Compare public identities
   and balances to your prior records. Sync private accounts again. Old
   permission grants (including stale destination grants) are revoked and
   pending fee quotes are cleared. Native
   submitted/unknown outcomes and their receipt/hash evidence are retained as
   duplicate barriers; never resend an uncertain transaction simply because
   it moved. Executing records, bound generic approvals and quarantined
   records require reconciliation before migration. They are never rewritten
   to look safely unsent.

4. If interrupted after the durable migration marker appears, do not start
   either runtime. Repeat the same three selectors with `--resume`, not
   `--apply`. Resume checks the original backup archive and exact vault and
   metadata hashes before completing the same move. A changed or duplicate
   vault, changed backup, or unrecognized marker is a hard stop. Seek help
   rather than deleting the marker. If staging was interrupted before any
   marker, the original vault remains untouched; do not remove partial files
   unless their state is independently verified.

Validation is synthetic and separately performed on an encrypted disposable
vault. This guide does not authorize an assistant or script to migrate a
person's real wallets automatically. Never run it on a client's vault while
Basecamp is open.

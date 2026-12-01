# Testnet v0.4 migration checkpoint

Reviewed 2026-12-01 against the upstream `lez_core` module at
[`bffb708`](https://github.com/logos-blockchain/logos-execution-zone-module/commit/bffb7082b15a942055e7f0e0f4f847baa3d37396)
(module version `0.8.0`, pinning LEZ `v0.4.1`). Field's existing Keycard-enabled
module pins `b89e5d24` and LEZ `411adc8f` from the 0.3 line. The release-set
number, LEZ version, and `lez_core` package version are independent.

This is an interface inventory, not a claim that Field builds or operates on
testnet v0.4. Do not update the Nix pins alone. Do not open or rewrite an
existing wallet with the new runtime until a copy and recovery path have been
validated using disposable wallet data.

| Boundary | Current Field call or assumption | Upstream `lez_core` 0.8.0 | Required change |
| --- | --- | --- | --- |
| Create | `create_new(config, storage, password)` | Adds `force_rpc: bool` | Choose and document RPC policy; test the returned mnemonic and storage behavior. |
| Open/switch | `open(config, storage)` with no unlock prompt | `open(config, storage, password, force_rpc)` | Add password entry and an explicit unlock/switch flow. Never persist or log the password. Handle incorrect password and an already-open wallet without losing the current wallet. |
| Storage | Field previously passed a password to LEZ but did not encrypt storage itself | LEZ 0.4 encrypts storage using a password; empty password may leave it unencrypted | Test migration of disposable 0.3 wallets and fresh encrypted wallets, including save/restart/recovery. Never perform an automatic in-place conversion of user data. |
| Transfers | `transfer_public`, `transfer_deshielded`, `transfer_shielded_owned`, `transfer_private_owned` with three arguments | Each adds `fee_params_json` and `dry_run` | Carry fee policy and a dry-run result into the approval review. Revalidate before submission; report reserve, charge/refund, and execution outcome accurately. |
| Keycard | Field calls `wallet_ffi_keycard_*` and patches `transfer_public_keycard` into the old `lez_core` | The current module depends on `core_ffi`, not the old `wallet_ffi`; its public API has no `transfer_public_keycard` | Port signer support against the new FFI and transaction format as a separate workstream. Keep the persisted signer boundary; fail closed until the hardware path is validated. |
| Programs and token codec | Token codec is based on LEZ `v0.2.5-rc2`; Field has no connected token UI | Transaction, fee, actor, and image-ID formats changed in LEZ 0.4 | Reinspect official program ABI and regenerate fixtures before enabling tokens or generic calls. |
| Network identity | A selected sequencer URL is treated as enough context | LEZ `v0.4.1` binds signatures to a zone ID; earlier-chain transactions are refused | Prove target zone identity and wallet sync on the current testnet. Do not replay or reuse pending requests from an old chain. |

The current `fix/keycard-signing-authority` worktree also contains uncommitted
wallet-owned send preparation, restart recovery, and cancellation. Preserve that
state when porting. Submission is disabled in QML. The provider approval
execution path is distinct from the new wallet-origin execution path, and the
UI backend does not yet call the latter.

## Safe implementation order

1. Preserve the 0.3 Keycard baseline and the uncommitted send work. Pin a
   specific upstream 0.4.1 module revision and inspect its generated interface
   with a clean, disposable build environment.
2. Port create/open/switch and password handling. Validate fresh wallet and
   copied 0.3 wallet migration without touching the original wallet files.
3. Port software native transfers with fee estimation and dry-run review, then
   wire wallet-origin execute/status handling with restart and uncertain-outcome
   tests. Treat old pending requests as incompatible until proven otherwise.
4. Port the Keycard FFI and signing path against the new transaction format,
   verifying account identity and no software fallback. Keep it unavailable
   until physical-card and restart tests pass.
5. Test public/private account persistence, all four native transfer routes,
   fee reporting, sequencer interruption, and program/token compatibility on a
   disposable 0.4.1 testnet wallet. Update the README after evidence exists.

Sources: [LEZ v0.4.0 release notes](https://github.com/logos-blockchain/logos-execution-zone/releases/tag/v0.4.0),
[LEZ v0.4.1 release notes](https://github.com/logos-blockchain/logos-execution-zone/releases/tag/v0.4.1),
[storage encryption change](https://github.com/logos-blockchain/logos-execution-zone/pull/987),
and the upstream module header at the reviewed commit.

# Field-owned LEZ adapter (pre-release; ordinary-package Testimonial publication passed)

## Why

Official LEZ Core 0.8.1 at `6f12c2528ac9c113fbc40853dcde10f4eb12dbb2` drops the authorization flag in its generic public transaction module interface. The native wallet remains compatible with public testnet's LEZ `347821138182b9daf09b5a8472ef003d959f51b2`. Core 0.8.2 uses a newer private proof circuit and is not an equivalent replacement until the live chain and official release agree. Do not modify or fork either official implementation. Use the official pinned LEZ C ABI and measured unsigned public simulation. Keep the adapter replaceable; retire it when the compatible official module provides the needed capabilities, after rerunning the full matrix.

## Security contract

- Field holds one non-copyable session and exclusive wallet storage lock. No second LEZ Core wallet module in a fixture profile. Do not open the same vault in an external CLI while Field is open. This protects cooperative clients; operating-system account compromise is outside the app threat model.
- No keys, passwords, mnemonic, proof witnesses, transaction secrets or signing API are exposed to apps. Apps propose, Field reviews and the user confirms. Apps cannot choose or approve fees.
- Generic initial scope: exactly one existing owned public Schnorr signer/root, exact immutable program image, fresh registry entry with a matching canonical IDL, reviewed message bytes, no extra actors, no native-token actor authority, no system-loader/upgrader program, no tips/reverts/co-signers/private call. Fee payer is the same signer, without granting native actor authority. A registry match is not a code audit or an execution proof.
- Quote engine reads only bounded public state/program bytes and fee state. It reconstructs the protocol's fixed kernel plus immutable on-chain user ELF, recomputes image, simulates with no witnesses, sizes the wire and calculates fees in integer base units. The helper receives a minimal environment, closes unrelated descriptors, no shell or app-provided executable path. Output/timeout bounded; alternate source paths are forbidden in a release.
- Explicit review digest includes request, app/session, wallet/zone, nonce, root state hash, immutable image, IDL hash, exact instruction, wire/gas, fee maximum and zero tip. This is a canonical reviewed intent digest, not a serialized signed-transaction digest. The official ABI constructs the transaction internally. Any context/repricing beyond approved terms refuses before signing. Cancel/edit/revocation invalidates the quote.
- The durable journal records exact intent and digest before the single FFI submission. Executing recovered after restart becomes indeterminate; no automatic retry. Unknown/quarantine blocks an equivalent signer+zone+program call across apps. Native execution path cannot accept program requests. A lost result retains a known hash without promising success. The public maximum is enforced on chain; private native fees retain their original reserve semantics.
- Inclusion alone is not proof of a program effect. The adapter supports
  verified execution receipts and actual receipt gas when available for known
  local transactions; the signed UI displays Gas used, Estimated gas and Gas
  limit separately. Fresh Testimonial receipt and fee reconciliation passed; final gas-display smoke remains separate. The stock Core interface's lack of
  a remote receipt lookup does not remove this Field capability. App status exposes only the authorized request's bounded public root actor readback. Testimonial compares exact canonical V2 record bytes, zone, program and signer before displaying Published. The wallet remains app-neutral.

## Offline migration (manual; no automatic moves)

Do not silently copy a real Core wallet into another writable location. The
adapter confines public-testnet wallet open/create to its own canonical default
or named storage root; legacy external vaults must be relocated offline. Stop
all writers, explicitly confirm the move, verify a private encrypted backup and
require a same-volume owner-only root. Preserve submitted/indeterminate native
records and their exact evidence as duplicate barriers, clear pending reviews,
revoke relocated grants, preserve display names/selection and exact encrypted
vault bytes. Executing requests, generic approvals binding an old storage
scope, quarantine, malformed records, incomplete recovery and unsafe links
are refused rather than erased or resigned. A durable marker blocks startup
through interrupted relocation. See [the manual migration guide](FIELD_WALLET_MIGRATION.md).
Twenty-five synthetic migration tests passed, including verified backup, mutual
journal links, four interruption points, tamper and cooperative lock refusals.
An earlier actual encrypted disposable reopen also verified unchanged public
identities. Actual non-disposable user migration remains explicit and manual.

The host-authenticated caller kind/name and separate Field handle protect
ordinary API calls, not arbitrary same-UID native code or another copy of the
same key. [Basecamp security](BASECAMP_SECURITY.md) explains this distinction
and the limitations of signed-package versus runtime identity and launch-only
policies.

## Evidence status (2026-12-29)

Guarded/monitored acceptance below is historical evidence only. It is not a
user workflow and must not be presented as required activation: ordinary
packages install and run in stock Basecamp with no activation monitor,
operator service, environment opt-in or special launch flag (see
[USER_RELEASE_CONTRACT.md](USER_RELEASE_CONTRACT.md)). Ordinary scoped public connection approval has been observed. Fresh ordinary-package Testimonial publication passed on 2026-12-29 at signed checkpoint `cc9a7e3`: exact decoded review, one submission in Pending Activity, successful independently checked sequencer receipt at block 34289, and verified app readback of the approved entry. Estimated and charged network fee were both 0.000095256 TestToken, below the reviewed maximum of 0.000154819. This is developer acceptance, not independent adoption or independent consensus finality. Disposable DEV MODE evidence is labelled as such
and is not live proof.

- All seven native routes pass full Field CLI lifecycle on a fresh disposable sequencer in DEV MODE (proof skipped); exact recipients and duplicate approvals tested, foreign-private receipts independently received. Not public-testnet proof.
- Generic root-only intent barrier executed the canonical Testimonial V2 image once on a disposable chain; stale, duplicate and unpersisted approvals refused. Actual charge 96,760 base units for that synthetic vector, cap 178,670, root state exact.
- Journal cross-app blocking, tampered digest, restart and native route isolation passed. SDK suite 12/12, including exact versus mismatched Testimonial readback. Quote process yields identical unsigned vector when rebuilt from pinned official LEZ source with local execution (no separate r0vm).
- Official registry deployed and self-registered on a disposable chain, then Testimonial V2 registered and its canonical 808-byte IDL verified. The first app proposal reached Field; the incorrect pretty-printed IDL was refused. After correction and restart the same pending request recovered. The actual Basecamp fee check/confirmation submitted once and the journal persisted the exact terms. The independently obtained sequencer receipt succeeded: nonce 1, exact 93-byte public record, 100,576 base units estimated and paid, approved maximum 163,460, and 48,024 unused reserve refunded. After reopening Basecamp, Testimonial recovered the same request and displayed Published; no enabled new proposal control. Headless fixture and sequencer stopped; initial isolation snapshot check passed. This is disposable loopback in DEV MODE, not public-testnet acceptance.
- Theme changes: stronger dark navy borders and restrained hover/focus accent halo, no bright default styling.

## Release gates that are still open

1. The connected actual Basecamp journey passed on official testnet with the portable helper; complete proof-enabled native routes and repeat final ordinary-package runtime acceptance.
2. Ordinary flake outputs now select the pinned source-built quote helper without devnet defaults; explicit acceptance/fixture outputs stay separate and nonrelease-marked. Mac and Linux derivation evaluations passed. Build and verify both native package closures and the helper's clean-environment vector from extracted archives, refresh third-party notices including the shipped adapter/runtime/helper dependencies, and validate the actual catalog inputs. The ordinary package now builds for user-product acceptance without an activation monitor. Publish only after these release gates pass; see [User product contract](USER_RELEASE_CONTRACT.md).
3. The explicit offline relocation interface, encrypted disposable reopen and synthetic migration matrix passed. Reconcile executing/generic-bound old records rather than bypass limits. Do not automatically touch the user's wallets.
4. Re-run existing Field/Core/UI/SDK/app tests and Basecamp journeys on the final stack. Complete ordinary-package negative caller/operator and same-vault ownership checks, and retain honest installed-package identity limitations.
5. Preserve single Field integration PR, then catalog reproducibility/signing/publisher attestations per existing release policy. No Keycard or Core 0.8.2 scope.

### Acceptance packaging checkpoint (Dec 24)
- Two independent source builds of the unsigned quote engine were byte-identical. The guarded macOS acceptance archive includes the source-built executable, whose dynamic dependencies are system libraries only. The extracted executable, run with an empty environment apart from HOME and RUST_LOG, reproduced the pinned public quote vector (11,543 cycles, 17,315 gas limit, 552 bytes, 96,760 fee, 142,936 reserve).
- Adapter-only sandbox activation has an explicit mode, disallows a second LEZ Core module, requires Field and Testimonial package pairs, restricts callers, retains listener/operator/foreign-holder checks and authorization expiry, and chooses the Field instance wallet directory, not the legacy Core wallet directory. Forty monitor regression tests and the exact dependency allowlist adversarial test passed. A later real monitored Basecamp acceptance on official v0.4.1 testnet verified Testimonial V2 publication: a successful receipt, exact 63-byte state readback, charged and estimated fee both 94,992 base units, approved maximum 175,600, app Published status, all 268 isolation checks passed, activation revoked on shutdown and normal wallet data unchanged. This is verified on-chain publication from the guarded acceptance build, not distribution acceptance.
- The offline migration wrapper was exercised exclusively on disposable encrypted storage; an encrypted backup was verified and the synthetic vault was relocated. Actual user wallet migration requires a separate explicit offline approval and verified backup.

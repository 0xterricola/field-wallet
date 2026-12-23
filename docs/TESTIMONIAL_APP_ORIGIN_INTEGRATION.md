> Historical implementation record. The registry cleanup supersedes the built-in decoder, artifact match and wallet-side composer. See `PROVIDER.md` for the current generic review contract.

# Testimonial app-origin integration

Base: `e451d2bd85687ce927d7ce1bd1823dff3d3295a4` (main after PR #18). This branch keeps the official Core 0.8.1 pin at `6f12c2528ac9c113fbc40853dcde10f4eb12dbb2` and pinned LEZ `3478211`. It does not enable Testimonial publication.

## Implemented

- The separate Testimonial module and QML view use generated Field bindings through the typed provider SDK. It requests `account.identity.read` and `public_program.propose`, shows only granted public accounts, encodes the Testimonial v1 instruction itself (`testimonial_encoding.hpp`) and proposes it through the app-neutral `provider_propose_program_call`. The app does not sign, set a fee, or submit.

- Field has no Testimonial-specific endpoint. It validates the generic program call (zone named by the app equals the verified zone, zone-bound `public_program.propose` grant, 64-hex program ID, instruction 1 to 2048 bytes, not a trusted token deployment) and durably records a pending review request before returning its ID. The journal (v8; v7 Testimonial records migrate losslessly) binds caller, wallet, account, zone, program and exact instruction. A second pending request from the same app for the same program in the same wallet is refused. After reconnecting, the app recovers its pending request ID with `provider_get_my_pending_program_call` without resubmitting.

- The review shows the raw instruction; the `testimonial_v1_reference` adapter, bound to the testnet zone and program, decodes the post and username. Undecodable bytes are shown raw. Bytecode, registry and recorded source-rebuild evidence stay separate (`approval_verify_program_source`).

- Review remains read-only. Source and review endpoints require the trusted approval caller. The publish control is disabled and no Testimonial signing or submission call is exposed. A fee estimate is unavailable because stock Core's quote path signs a transaction. The read-only review API reports the unavailable estimate and publication blocker.

## Stock Core gate

Official Core 0.8.1's generic transaction adapter drops explicit actor authorization. A prior disposable local proof used upstream correction `c4a403de` with pinned LEZ `3478211` and matched the applied receipt, post, submission ID, and approved fee. That correction is not in released Core or Field's pins. The proof did not exercise Basecamp. Publication must remain disabled until a fixed official Core package is integrated and Field's approval, exact maximum fee, submission, and effect verification route is separately reviewed and accepted. An estimate or reserve is not an enforceable maximum.

## Validation boundaries

Offline Core tests cover grant narrowing and zone scope, journal restart and duplicate refusal, malformed instruction and wrong-zone rejection, and source mismatch. SDK tests cover strict decoding, busy status reconciliation, and app restart recovery. Backend and QML tests cover Requests rendering, account selection, source result correlation, and disabled execution. A generated-binding compilation of the separate app checks ABI compatibility. These tests do not prove a live Basecamp flow or publication on released Core.

After an official Core fix is released, use one disposable Basecamp session to connect the separate app, grant one public account, submit one SDK proposal, inspect app origin and exact content in Field, establish source identity and an enforceable fee maximum, prove no signing or submission before explicit approval, approve once, then independently match the applied receipt, post state, fixture zone, submission ID, and charged fee. Inclusion alone is insufficient. Treat any CLI-host shutdown timeout as a separate runtime issue.

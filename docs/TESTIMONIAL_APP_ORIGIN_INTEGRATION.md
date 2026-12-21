# Testimonial app-origin integration

Base: `e451d2bd85687ce927d7ce1bd1823dff3d3295a4` (main after PR #18). This branch keeps the official Core 0.8.1 pin at `6f12c2528ac9c113fbc40853dcde10f4eb12dbb2` and pinned LEZ `3478211`. It does not enable Testimonial publication.

## Implemented

- The separate Testimonial module and QML view use generated Field bindings through the typed provider SDK. It requests `account.identity.read` and `public_program.propose`, shows only granted public accounts, and sends text and optional username to Field. The app does not construct instructions, sign, set a fee, or submit.
- Field authenticates the app caller, records a session-bound connection request, and lets the trusted Field UI approve exactly one wallet-owned software public account. The selected account and capabilities are persisted with the wallet and verified zone. Reapproval durably narrows earlier grants for that caller and wallet. Wallet, zone, and session changes invalidate pending connection requests.
- Field constructs the Testimonial v1 instruction, validates text limits, and durably records a pending review request before returning its ID. The journal binds caller, wallet, account, zone, program, and exact instruction. A second pending request from the same app in the same wallet is refused, even after regranting a different account. A restarted Field instance restores the request. After reconnecting to the same account, the separate app can recover and refresh its own pending request ID without resubmitting.
- Field Requests shows the app, selected account, exact post, optional username, and independently recomputed source identity. The registry and embedded reference identify a reviewed official testnet deployment. Verification checks the pinned zone, program, loader, ordered segments, bytecode, and immutable flag against chain reads. Artifact identity does not establish independent reproducibility, contract safety, finality, or execution authority.
- Review remains read-only. Source and review endpoints require the trusted approval caller. The publish control is disabled and no Testimonial signing or submission call is exposed. A fee estimate is unavailable because stock Core's quote path signs a transaction. The read-only review API reports the unavailable estimate and publication blocker.

## Stock Core gate

Official Core 0.8.1's generic transaction adapter drops explicit actor authorization. A prior disposable local proof used upstream correction `c4a403de` with pinned LEZ `3478211` and matched the applied receipt, post, submission ID, and approved fee. That correction is not in released Core or Field's pins. The proof did not exercise Basecamp. Publication must remain disabled until a fixed official Core package is integrated and Field's approval, exact maximum fee, submission, and effect verification route is separately reviewed and accepted. An estimate or reserve is not an enforceable maximum.

## Validation boundaries

Offline Core tests cover grant narrowing and zone scope, journal restart and duplicate refusal, malformed instruction and wrong-zone rejection, and source mismatch. SDK tests cover strict decoding, busy status reconciliation, and app restart recovery. Backend and QML tests cover Requests rendering, account selection, source result correlation, and disabled execution. A generated-binding compilation of the separate app checks ABI compatibility. These tests do not prove a live Basecamp flow or publication on released Core.

After an official Core fix is released, use one disposable Basecamp session to connect the separate app, grant one public account, submit one SDK proposal, inspect app origin and exact content in Field, establish source identity and an enforceable fee maximum, prove no signing or submission before explicit approval, approve once, then independently match the applied receipt, post state, fixture zone, submission ID, and charged fee. Inclusion alone is insufficient. Treat any CLI-host shutdown timeout as a separate runtime issue.

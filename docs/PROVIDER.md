# Field Wallet provider

A Basecamp app uses its own authenticated Logos module identity to request access to Field Wallet 0.2.0 on LEZ Testnet. Field owns the wallet session, permission store, fee review, signatures and submission. Keep wallet controls in Field. Never proxy multiple apps through a shared caller or expose wallet management methods to an agent.

Start with the [C++ SDK](../sdk/cpp/README.md) for installation, routes and token methods. The [agent prompt and publishing checklist](AI_GUIDE.md#build-an-independent-app) cover a complete Basecamp app.

## Connection scopes

| Capability | What the app can request |
| --- | --- |
| `account.identity.read` | List granted account identities. Required on every connection. |
| `account.balance.read` | Read a granted native balance or supported public token balances. |
| `transaction.propose` | Propose native or private-source token transfers. Also required on an owned private token destination. |
| `public_program.propose` | Propose a public program call or a typed public-source token operation. |
| `account.private.access` | Request one private account separately. Incompatible with `public_program.propose`. |

1. Call `requestConnection` for identity and only the public scopes needed. Save the request ID. In Field the user opens **Connected apps → Review request** and chooses one owned, software-signed public account. Keycard accounts are excluded.
2. Poll `getConnectionStatus` with that ID. Wait on `Pending` and stop on `Rejected` or `Expired`. On `Approved`, call `getAccounts`. Approval records a past decision. Only current grants authorize reads and proposals.
3. For private access, explain the disclosure first. Request identity and private access separately after public approval. Add balance or transfer permission only when needed. Each approval adds or replaces one private account’s scopes while preserving the public grant and other private grants. An owned private-to-private transfer needs two separately approved accounts.
4. A new public approval replaces **all** the app’s grants in that wallet. **Disconnect application** revokes the app’s grants in the active wallet and zone. Apps cannot disconnect themselves. Discard cached account data on context changes or permission loss. Revocation cannot undo a submitted transaction.

Field binds permissions to caller, wallet, account and verified zone. A pending zone rebind requires reopening the wallet. See [grant persistence](../modules/field_wallet/src/provider_state.h) for replacement and revocation rules.

## Wallet review

**Native transfers.** The user opens **Requests → Review in Send**. Field adopts the exact proposal into Send and checks permissions again before submission. The user reviews recipient, amount, fee payer and either a public maximum or private reserve. An unresolved equivalent transfer can block adoption.

**Public programs.** The app encodes `ProgramIntent{selectedAccount, zoneId, programId, instructionHex}` with at most 2,048 instruction bytes. Queue once with `requestProgramCall`. Attach the exact registered IDL bytes with `attachProgramIdl` (up to 120 KiB). Field compares size and SHA-256 against a fresh registry entry. A match identifies a schema and says nothing about publisher identity or reproducibility. Attachment is idempotent and grants no approval.

Generic execution requires one owned public signer, an immutable registered program, a matching IDL, unsigned simulation and explicit approval of the reviewed call and fee maximum in **Requests**. Field uses its own adapter over LEZ WalletCore. Typed token operations have [separate trust checks](TOKENS.md). Never encode them as arbitrary generic calls.

## Recovery and evidence

Persist the request ID locally as soon as the wallet acknowledges a proposal. Read `getTransactionStatus(requestId)`. Treat an ambiguous response or `ErrorKind::UnknownOutcome` as unresolved. **Never automatically resubmit.** After restart, `getPendingProgramCall(programId)` can recover this caller’s pending program request. An empty result cannot rule out prior submission. There is no equivalent native lookup by intent. If an ID is missing, ask the user to inspect Field’s Requests and Activity.

| SDK status | What to show |
| --- | --- |
| `Pending`, `InWalletReview` | Waiting for a wallet decision. |
| `Executing` | Wallet processing in progress. |
| `Submitted` | Submitted. Show `txHash` when available. |
| `Included` | Seen on chain. Execution and the intended effect still need verification. |
| `Succeeded` | SDK success state. Verify the application-specific effect before reporting it. |
| `Rejected`, `ExecutionFailed` | Report rejection or failure. Preserve the request for inspection. |
| `Indeterminate` | Outcome unknown. Offer a read-only status check. |

Use verified execution receipts for actual gas and execution evidence. For example, [Testimonial](../sdk/cpp/examples/testimonial-demo/README.md) requires matching program state before showing **Published**. Sender status cannot establish that another wallet received or claimed a private payment.

## Generated interface

The [module header](../modules/field_wallet/src/field_wallet_module.h) defines the calls. The [transport](../sdk/cpp/include/field/provider/logos_transport.hpp) uses the generated `field_wallet` dependency with a trailing `CallError*`. The [interface mirror](../sdk/cpp/cmake/FieldInterfaceMirror.cmake) extracts only `provider_*` declarations for offline checks.

| SDK operation | Generated method |
| --- | --- |
| `requestConnection`, `getConnectionStatus` | `provider_request_connection`, `provider_get_connection_status` |
| `getAccounts`, `getBalance` | `provider_get_accounts`, `provider_get_balance` |
| `getPublicTokenBalance`, `getPublicTokenHoldings` | `provider_get_public_token_balance`, `provider_get_public_token_holdings` |
| `requestTransfer` | `provider_propose_public_transfer`, `provider_propose_public_to_private_transfer`, `provider_propose_private_to_private_transfer`, `provider_propose_private_to_public_transfer`, `provider_propose_foreign_private_transfer` |
| `requestProgramCall` and typed token proposals | `provider_propose_program_call` |
| `attachProgramIdl`, `getPendingProgramCall` | `provider_attach_program_idl`, `provider_get_my_pending_program_call` |
| `getTransactionStatus` | `provider_get_transaction_status` |
| `requestCapability` (retired) | `provider_request_capability` returns `connection_required`. Use `requestConnection`. |

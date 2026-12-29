# Field Provider SDK for C++

Header-only C++20 client for native Logos module calls to Field.
It decodes responses strictly and never holds keys, signs, submits, retries an
ambiguous proposal, or grants itself permission. Install with CMake's
`Field::Provider` target; `nlohmann_json` 3.11 or newer is required.

```sh
cmake -S sdk/cpp -B /tmp/field-provider-sdk -DBUILD_TESTING=ON
cmake --build /tmp/field-provider-sdk
ctest --test-dir /tmp/field-provider-sdk --output-on-failure
```

An application uses `field::provider::Client<Transport>` with
`LogosTransport<LogosModules, logos::CallError>` from its authenticated Logos
module context. Do not expose provider calls through a shared bridge identity
or make synchronous calls on the UI thread.

## Main-branch integration boundary

The SDK contract is Field's provider interface and nothing more: scoped,
zone-bound connection (least-privilege scopes, below) and its status,
authorized account discovery and balances, native transfer proposals, generic
public program proposals with pending-request recovery, and read-only request
status. It names no application: an app owns its own instruction encoding
(the Testimonial and poll-vote examples each do). Field decodes a program call
only with that program's registered IDL: the app may attach the IDL bytes, and
Field keeps them only if they hash to the IDL reference of the program's fresh
LEZ Program Registry entry. A decoded call is still only a proposal until the user approves it in Field.
It has no disconnect, public actor reads or source verification, because Field
does not offer those to apps; source review happens in Field's own approval
view. Two checks hold the SDK to Field's real interface: `test_field_interface`
compiles every transport member against a mirror generated from
`field_wallet_module.h` and decodes Field-shaped replies, and the Testimonial
example instantiates the whole transport against the bindings generated from
Field.

## Calls and the Field endpoints they use

| `Client` method | Field endpoint | What Field does on official Core 0.8.1 |
|---|---|---|
| `requestConnection` | `provider_request_connection` | Queues a session-bound connection request for identity, plus balance reads, transfer proposals and/or program proposals only if asked ([Connection scopes](#connection-scopes)). The user approves it in Field's **Connected apps**, with one public account, in the wallet's verified zone. |
| `getConnectionStatus` | `provider_get_connection_status` | Read-only. |
| `getAccounts` | `provider_get_accounts` | Returns only the accounts Field granted to this app in the verified zone. |
| `getBalance` | `provider_get_balance` | Read-only, for a granted account. |
| `requestTransfer` | `provider_propose_public_transfer`, `provider_propose_public_to_private_transfer`, `provider_propose_private_to_private_transfer`, `provider_propose_private_to_public_transfer`, `provider_propose_foreign_private_transfer` | Queues a proposal bound to the app, wallet, account and the zone the app names (`NativeTransferIntent::zoneId`, which must be the wallet's verified zone), for any supported native route ([Native routes](#native-routes)). The user opens it in Field with **Review in Send**; Field adopts the exact proposal into a wallet Send, the user reviews the route's fee and approves; Field signs and submits. The app never signs or executes. |
| `requestProgramCall` | `provider_propose_program_call` | Queues an app-encoded public program call (`ProgramIntent`: account, zone, program ID, instruction hex up to 2048 bytes) for review. After the user's explicit approval in Field, a supported call executes through Field's adapter over the unchanged official LEZ 0.4.1 WalletCore APIs (see Execution boundary); the standalone Core 0.8.1 generic interface is not used. |
| `attachProgramIdl` | `provider_attach_program_idl` | Attaches the program's registered IDL (its exact canonical bytes, up to 120 KiB) to this app's pending program-call review. Field reads the program's registry entry and keeps the bytes only when the entry is fresh and their SHA-256 and size equal its IDL reference (`registry_not_fresh`, `program_idl_mismatch` otherwise). Idempotent; never an approval. The review then shows the decoded fields beside the exact bytes. |
| `getPendingProgramCall` | `provider_get_my_pending_program_call` | Recovers this app's pending program-call request ID after a restart. |
| `getTransactionStatus` | `provider_get_transaction_status` | Read-only. For an adopted transfer it follows the wallet Send: `InWalletReview`, `Executing`, `Submitted` (a hash is known; not inclusion), `Included` (seen on chain; not proof of successful execution), `Rejected`, `ExecutionFailed`, `Indeterminate` (unknown; never resent), with the transaction hash when known. |
| `requestCapability` | `provider_request_capability` | Retired. Field always answers `connection_required`; use `requestConnection`. |

Capability names are `account.identity.read`, `account.balance.read`,
`transaction.propose`, `public_program.propose` and `account.private.access`.
A public connection always carries the first, plus any of the next three, and
is approved for one public account. Private accounts need a separate request
([Private accounts](#private-accounts)). Every grant is bound to the wallet's
verified zone; grants from older Field versions that had no zone are revoked
when Field opens and never authorize anything. Apps can't disconnect themselves; the user disconnects them
under **Connected apps** in Field, which also closes the app's pending
proposals (a transfer already submitted is not undone).

A proposal acknowledgment means queued. A missing or ambiguous proposal
response is reported as an unknown outcome and must not cause an automatic
retry; recover with `getPendingProgramCall` or `getTransactionStatus`.

The SDK and example tests run without a live Field module (mock transport).
They are not evidence of a live Basecamp connection or of on-chain execution. The steps a user follows are in
[docs/GETTING_STARTED.md](../../docs/GETTING_STARTED.md).

The separate [Testimonial app](examples/testimonial-demo/README.md) writes
text in its own app, encodes the Testimonial V2 instruction itself
(`testimonial_encoding.hpp`), asks Field to review it as a generic program
call and attaches the program's registered IDL (`testimonial_idl.hpp`). [examples/poll-vote](examples/poll-vote/poll_vote_flow.hpp) is a second,
unrelated consumer of the same API.

## Connection scopes

`requestConnection` takes identity alone, or identity with any of
`AccountBalanceRead`, `TransactionPropose` and `PublicProgramPropose`. The SDK
refuses any other set locally with `unsupported_connection_scopes` before
calling Field; `connectionScopesSupported` makes the same check. An app that
only shows an address and balance asks for:

```cpp
using field::provider::Capability;
auto ack = client.requestConnection({Capability::AccountIdentityRead,
                                     Capability::AccountBalanceRead});
// Pending until the user approves in Field's Connected apps; then
// getAccounts() lists the one public account they chose, and
// getBalance(id) reads it. Transfer and program proposals are refused.
```

See [examples/balance-reader](examples/balance-reader/README.md) for a
complete third-party module flow.

## Native routes

[examples/native-routes](examples/native-routes/README.md) is the worked
example for every route below, including the separate private-account
request, Review in Send and status handling.

| `TransferRoute` | Recipient | Needs |
| --- | --- | --- |
| `PublicToPublic` | public account ID | `transaction.propose` on the public sender |
| `PublicToPrivate` | one of the wallet's private accounts approved for the app | plus `account.private.access` on that recipient |
| `PublicToForeignPrivate` | another user's `RecipientKeys` (public keys only) | `transaction.propose` on the public sender |
| `PrivateToPrivate` | another of the wallet's private accounts approved for the app | `transaction.propose` + `account.private.access` on the private sender; `account.private.access` on the recipient |
| `PrivateToPublic` | the wallet's own public account, or another user's public account that already exists on chain | `transaction.propose` + `account.private.access` on the private sender |
| `PrivateToForeignPrivate` | another user's `RecipientKeys` | as `PrivateToPublic` |

For the two foreign private routes set `recipient` to empty and
`recipientKeys` to the recipient's nullifier public key (64 hex) and ML-KEM-768
viewing public key (2368 hex); the SDK refuses incomplete or malformed keys
locally (`invalid_recipient_keys`) and Field checks them again. Field never
asks an app for, or gives it, a viewing secret. The recipient's wallet must
receive a foreign private payment; `getTransactionStatus` reports the sender's
side (submitted, included, unknown), never that the recipient received it.

## Private accounts

An app connected with a public account may ask separately for one private
account:

```cpp
auto ack = client.requestConnection({Capability::AccountIdentityRead,
                                     Capability::PrivateAccountAccess,
                                     Capability::AccountBalanceRead,
                                     Capability::TransactionPropose});
```

The user approves it in **Connected apps** for exactly one private account,
with an explicit disclosure; the app's public connection is untouched.
`getAccounts` then lists that private account, `getBalance` reads it only from
synchronized private state (`private_sync_stale` otherwise), and transfer
proposals from or to it become possible. It never combines with program
proposals. Disconnecting, or approving a new public connection, revokes it.

## Execution boundary

Native transfers proposed by an app, on every route, are sent only through
Field's own reviewed Send, after the user's approval, and only while the app
still holds its grants for the accounts involved in the same wallet and zone
(Field checks again just before submitting). An equivalent transfer that is
executing, submitted with an unknown outcome or quarantined blocks adoption.

Program calls execute only after explicit user approval in Field, and only
through Field's adapter over the unchanged official LEZ 0.4.1 WalletCore APIs. The stock
official Core 0.8.1 generic interface does not preserve the explicit actor
authorization these programs need (`c4a403de` is not in 0.8.1), so Field does
not use it for this path and does not change its Core or LEZ dependency pins.
Supported calls are constrained to one owned public signer, an immutable
registered program, a fresh registry entry with matching IDL, unsigned
simulation and an approved fee maximum; mutable/unregistered programs and
unsupported actor shapes cannot execute. Live Testimonial publication through
this path passed in guarded acceptance and ordinary packages on 2026-12-29, including the signed compact review UI and verified app readback.
Typed token proposals use `requestPublicTokenInitialization`, `requestPublicTokenTransfer`, `requestPublicTokenTransferToOwnedPrivate`, `requestPrivateTokenTransferToPublic` and `requestPrivateTokenTransferToOwnedPrivate`. These queue requests only; the wallet validates permissions, trust, fees and explicit approval before any execution. Private initialization is wallet-only. The [token trust policy](../../docs/TOKENS.md) and final ordinary-package live acceptance apply.

Transaction inclusion alone is not proof of successful execution or the
on-chain effect. Field's adapter supports verified execution receipts and
actual receipt gas when available, and the signed UI displays Gas used,
Estimated gas and Gas limit separately; fresh Testimonial receipt and exact fee reconciliation passed live. Final gas-display smoke remains separate. The examples' status text preserves this distinction.

### Public direct and associated token holdings

A public account can hold the same fungible token directly **and** through an
associated token holding. These are separate on-chain holdings, not two names
for one balance. The existing `PublicToken`, `getPublicTokenBalance`,
`requestPublicTokenInitialization` and `requestPublicTokenTransfer` APIs still
refer to the direct holding.

For the canonical LEZ Testnet token program, use `getPublicTokenHoldings(asset)`
to read both holding identities and their separately verified raw balances.
Each entry reports its `kind`, `holdingAccountId` and `status`:
`initialized`, `not_initialized`, `unable_to_verify` or `conflicting_token`.
Only `initialized` includes `rawUnits`; a missing balance is not zero.
`associatedProgramVerified` states whether Field verified the pinned associated
program deployment. Discovery uses the public owner's existing balance-read grant.

To create an associated holding or propose a transfer:

```cpp
// asset is the selected, authorized public owner's PublicToken.
auto holdings = client.getPublicTokenHoldings(asset);
auto init = client.requestAssociatedTokenInitialization(asset);
auto transfer = client.requestPublicTokenHoldingTransfer(
    asset, PublicTokenHoldingKind::Associated,
    PublicTokenRecipientKind::AssociatedOwner, recipientPublicAccountId, "100");
```

Choose the source holding explicitly (`Direct` or `Associated`). Choose the
recipient semantics explicitly: `DirectOwner` targets a public account's direct
holding, `AssociatedOwner` derives the recipient's associated holding from the
public account and selected definition, and `RawHolding` targets an exact
already-initialized public holding ID without derivation. Never pass an
associated holding ID as an owner for `AssociatedOwner`, which would derive a
different address. The wallet independently verifies ordinary public owner
authority before any owner-derived transfer. If authority is not verified,
use the receiver’s actual initialized holding ID with `RawHolding`. Transfer
quantities are positive exact integer base units.

The app proposes from the authorized public **owner**, not the associated
holding (a PDA, not a wallet signer). Initialization and transfer require the
existing public program proposal grant and wallet review; the wallet chooses
and displays the fee, independently validates both program deployments and
actor states and requires fresh, explicit approval before a single submission.
The app acquires no new ability to sign, spend, execute, or override fees, and a
successful proposal only means the request was queued. Existing private-token
APIs and their separate permission checks are unchanged: an already initialized
raw public holding can be the public recipient of a private-source proposal.
To propose a transfer from an associated public holding to a genuinely
private direct holding, use `requestAssociatedTokenTransferToOwnedPrivate`
with the explicitly authorized private recipient, or
`requestAssociatedTokenTransferToForeignPrivate` with the token-specific
receive request. Both queue only, using the public owner's proposal grant,
never a PDA signer. Private-source transfers may target an exact initialized
public associated holding through the existing private-to-public proposal.
No automatic migration, public fallback for private assets, or recipient
claim permission is granted. Public-source transfer messages disclose the
recipient and amount; the recipient private balance is still private. The
foreign-private recipient separately reviews and claims the pending delivery.

Both the canonical token and associated programs currently use mutable
official-testnet deployments. Field binds the reviewed image, deployed artifact
and registry observation, and discloses upgrade risk before approval. Exact ATA
deployed bytecode/image are verified; an independent clean rebuild from the
published ATA source matched the exact deployed ELF hash and image. This does not prove immutable settlement, nor does the disposable
DEV MODE acceptance establish proof-enabled official-testnet publication.
Do not retry after an unknown proposal or transaction outcome; use request
status and verified receipt evidence.

### External private fungible-token proposals (runtime-dependent)

The typed `requestPublicTokenTransferToForeignPrivate` and
`requestPrivateTokenTransferToForeignPrivate` methods queue exactly one
proposal for Field's wallet-owned review. They require the exact canonical
fungible-token program on official LEZ Testnet and a token-specific
`field-token-receive:v1:` receive request (2018 ASCII characters), not a
regular private address or generic private receive keys. The SDK checks
envelope syntax and exact raw integer amount; the wallet verifies the full
request, scope, source permission, recipient initialization evidence, and
current program. Neither method signs, submits, or claims a payment.
No permission to sign, access foreign holdings, or claim Inbox receipts
is granted. The private-source proposal requires a separately authorized
private source. The public-source proposal requires the authorized public
program source. Permission is scoped by wallet, application, zone and source; each
proposal binds its exact program and definition. Runtime availability must be determined by Field;
a successful SDK API build, or queued request, is not evidence of execution.

The receive request links the recipient's private holding to its historical
initialization transaction and public fee payer. It does not attest current
private state. Public-source delivery publishes a clear message, whereas
private-source delivery is encrypted. The recipient must separately review
and claim with a public native-fee payer in Field. If a holding changes or
the program is upgraded, funds may remain unclaimable without an automatic
refund. The wallet presents these risks and binds acceptance to the specific
review before submission. Do not retry an unknown proposal outcome.

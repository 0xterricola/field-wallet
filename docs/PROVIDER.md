# Field Provider

The Field Provider is the application-facing interface between third-party
Logos applications and Field Wallet.

The provider never exposes unrestricted wallet access.

## Principles

- Applications request access; they do not choose wallet accounts silently.
- The user explicitly selects which account an application may use.
- Permissions are scoped per application and account.
- Private account information is not exposed without explicit permission.
- Connection approval and transaction approval are separate decisions.
- Connecting an account never grants permission to sign future transactions.
- Transactions are proposals until the user explicitly approves them.
- Signing and submission remain under Field's control.
- Provider grants are for software-signed accounts in this release.
  Hardware-signer (Keycard) accounts cannot be chosen for a connection.

## Initial flow

### Connection approval

    dApp
      |
      | connect
      v
    Field Provider
      |
      | show requesting application
      | show requested permissions
      | user chooses account(s)
      | user approves or rejects
      v
    Session / Permission Grant

The resulting grant controls only the capabilities explicitly approved by the
user.

Connection approval does not authorize transaction signing.

### Transaction approval

    dApp
      |
      | requestTransaction(...)
      v
    Field Provider
      |
      | validate existing permission grant
      v
    Field Approval
      |
      | show requesting application
      | show selected account
      | show human-readable effects
      | show destination
      | show amount/assets
      | show program verification status
      v
    User approves or rejects
      |
      | approve
      v
    LEZ Core

Every transaction proposal requires its own approval unless a future,
explicitly designed permission model safely defines otherwise.

## Provider responsibilities

The provider should support, at minimum:

### Connection

- Request wallet connection
- Identify the requesting application
- Let the user select an account
- Grant or reject access
- Query current connection state
- Disconnect / revoke access

### Accounts

- Return only accounts granted to the requesting application
- Identify whether an account is public or private
- Never expose private signing material

### State

- Read balances/state only when permitted
- Require explicit permission before exposing private/shielded account state

### Transactions

A dApp may propose a transaction.

A proposal must not itself cause signing or submission.

Field must:

1. identify the requesting application
2. identify the selected account
3. decode the requested operation
4. present human-readable effects
5. show program verification status
6. ask the user to approve or reject
7. only then call LEZ Core

## Implemented provider surface

The implemented surface is the scoped connection and proposal API documented
under [Connection scopes](#connection-scopes) below and in the
[C++ SDK](../sdk/cpp/README.md): `provider_request_connection`,
`provider_get_connection_status`, `provider_get_accounts`,
`provider_get_balance`, the native-route proposal endpoints,
`provider_propose_program_call`, `provider_attach_program_idl`,
`provider_get_my_pending_program_call` and
`provider_get_transaction_status`. There is no app-side disconnect call: the
user disconnects an app in Field under **Connected apps**, which durably
revokes its grants and closes its open proposals. Apps never sign, submit or
set fees.

## Transaction request

A transaction request should contain enough information for Field to build a
safe approval view without trusting display text supplied by the dApp.

Conceptually:

    TransactionRequest
      requesting_app
      account
      program
      instruction
      accounts
      value/assets
      metadata

Field derives the human-readable effect summary itself.

The dApp must not be able to provide arbitrary text such as "safe transfer"
and have Field display it as authoritative.

## Sessions

A connection should create a permission grant scoped to:

    application
      -> account(s)
      -> capabilities

### Connection scopes (implemented)

An app asks for a connection with `provider_request_connection` (SDK:
`Client::requestConnection`). It chooses its scopes, which must be one of:

| Scopes requested | What the app can do after approval |
|---|---|
| `account.identity.read` | Learn the one public account the user chose (`getAccounts`) |
| `account.identity.read`, `account.balance.read` | As above, plus read that account's native balance (`getBalance`) |
| `account.identity.read`, `transaction.propose` | As in the first row, plus propose native transfers from that account for the user to review and send in Field |
| `account.identity.read`, `public_program.propose` | As in the first row, plus queue app-encoded public program calls for review and, after explicit approval, adapter execution in Field |
| identity plus any combination of the three | Each of the above |

Rules:

- Identity is always required, because the other scopes name the account it
  identifies.
- No app is forced to ask for proposals.
- A balance read, transfer proposals and program proposals each need their own
  explicitly requested and approved scope; one never implies another.
  Anything else is refused with `invalid_capability`.
- Every grant is bound to the wallet's verified zone. While the zone binding
  awaits reopen, no grant authorizes anything. Grants without a zone, written
  by older Field versions through the retired `approval_grant_request`, are
  revoked durably when Field opens (Field stays closed to apps if that cannot
  be saved) and never authorize identity, balance or proposals.
  `provider_request_capability` is retired and answers `connection_required`.

The user reviews the request in **Connected apps**:

- Field lists each requested scope.
- The user chooses one wallet-owned, software-signed public account, then
  approves the whole request or rejects it.
- Private and Keycard accounts can't be chosen.

What a grant is bound to:

- The grant is exactly the approved scopes, bound to the app's caller
  identity, the wallet, the account and the verified zone.
- A re-approval replaces the app's earlier grants in that wallet.
- **Disconnect** or a per-account revocation removes every scope at once,
  durably.

What a connection never allows:

- reading private accounts (that needs the separate private-access request);
- signing;
- generic execution;
- automatic approval.

### App transfers (every native route)

An app with `transaction.propose` calls `provider_propose_public_transfer`
with the zone it built the request for; Field records the app, wallet,
account, zone, recipient and amount. The proposal does nothing by itself.

1. The user switches to the requested account, opens its **Requests**, and chooses **Review in Send**. A wallet-wide badge alerts to other-account requests; switching accounts never opens or approves a proposal automatically. Field calls `approval_adopt_provider_transfer` with the
   exact terms shown, and Field Core refuses any other terms; the proposal is
   linked to one new wallet Send and can never be adopted again.
2. The Send is reviewed like any Send: for a public-funded route the user
   approves an enforceable maximum fee and sees the maximum debit; for a
   private-funded route the user approves a reviewed reserve, which is not
   an enforceable maximum and may be repriced at submission. Then the user
   approves.
3. Just before submitting, Field checks again, with no network call, that the
   proposal is still open and unchanged, that the wallet is the same and still
   bound to the proposal's zone, and that the app still holds the transfer
   grant for that account. Otherwise nothing is sent and the Send is closed.
4. Field signs and submits once. A missing answer is recorded as unknown and
   never resent. The app reads the outcome with `provider_get_transaction_status`:
   `in_wallet_review`, `submitting`, `submitted` (hash known, not inclusion),
   `included` (seen on chain, not proof of the effect), `rejected`, `failed`
   or `unknown`.

Disconnecting the app closes its open proposals and any adopted Send that has
not started; a submission already made is not undone. Apps never execute,
sign or submit.

The other routes work the same way: `provider_propose_public_to_private_transfer`,
`provider_propose_private_to_public_transfer`,
`provider_propose_private_to_private_transfer` and
`provider_propose_foreign_private_transfer` (the recipient's two public receive
keys instead of an account). A private sender, or an owned private recipient,
needs the app's separate `account.private.access` approval for that account.
Adoption uses the wallet's own route decision and the route's fee review. For
a foreign private payment, `submitted`/`included` never means the recipient
received it. Worked example: `sdk/cpp/examples/native-routes`.

### Program calls

App program calls are generic: the app encodes the instruction; Field shows
the exact raw bytes, live registry freshness and the author's source/build claim.
No app-specific decoder or embedded reference artifact is shipped.

Field decodes a call only with the program's registered IDL, using the LEZ
Program Registry to bind the descriptor bytes to the live program image.
This checks the descriptor's integrity, not the semantics of its labels:

1. The app attaches the IDL bytes to its pending request with
   `provider_attach_program_idl(request_id, idl_hex)`. Field resolves the program's
   deployer entry (pinned registry identity, checked around the read) and keeps
   the bytes only when the entry is fresh (its claimed image is the live image)
   and their SHA-256 and size equal the entry's IDL reference. They are stored
   content-addressed and hashed again at every review.
2. In review, Field decodes the exact instruction by the IDL's own field list
   (SPEL v2 `messages` with a one-byte tag, or SPEL v1 instructions with a
   one-byte discriminator; Borsh primitives, strings, options, vectors, arrays,
   structs and enums, the registry codec's rules). Text that is invisible or
   reorders other text is shown escaped.
3. Anything else is shown raw with its reason: no fresh entry, no attached IDL,
   a hash or size mismatch, an IDL over 120 KiB, malformed or unsupported IDLs,
   an unknown message tag, truncated or trailing bytes, or more than 128
   decoded values. Nothing undecodable is presented as verified.

A hash-verified IDL describes the declared inputs, not the resulting asset
movements, allowances or recipients. Registry freshness does not prove a
source rebuild, and a publisher display label does not prove identity.
Field reports these separately and does not claim a local source rebuild.

The Field-owned adapter supports reviewed public program calls with one
owned public Schnorr actor, a distinct immutable registered program and
a matching decoded instruction. An unsigned simulation of the exact bytes
and immutable image must succeed in the current session before fee review.
The simulation and submitted authority are restricted to the signer's
record in that program. Native asset movement is not authorized; the signer
pays the network fee. A program's opaque state may still represent balances
or unlimited permissions. Field cannot infer or verify these program-specific
effects solely from arbitrary IDL field labels. The approval screen explains
this uncertainty; the user must verify the behavior, or reject the call.

Mutable or unregistered code, missing or stale registry identity or IDL,
unsupported actor shape, unavailable unsigned simulation, and invalid
account or permission context cannot execute through this path. The current
generic path does not authorize private or multiple-actor execution. Typed
fungible-token writes require their own verified review/execution path; they
are not disguised as generic calls. The standalone Core 0.8.1 authorization
defect remains upstream; the adapter does not alter that interface.

Original design list of capabilities:

    account.identity.read
    account.balance.read
    transaction.propose

For private accounts, Field must be able to distinguish identity access from
private state access. A connection may therefore expose an account identity
without automatically exposing its private balance or state.

Permission grants must be least-privilege and must never expand silently.

## Signer abstraction

Provider behavior must be independent of signer implementation.

    Provider
       |
       v
    Wallet Core
       |
       +-- Software signer
       |
       +-- Keycard signer

A connected application should not need different code when the user changes
the signer backing an account.

## Security boundary

Third-party applications must never:

- access raw private keys
- bypass Field approval
- submit transactions directly through Field without approval
- enumerate unauthorized private accounts
- read unauthorized private balances
- silently expand their permissions

Field enforces these rules for requests that reach it. Field's adapter owns
its own private wallet session and declares no `lez_core` dependency; a
separate `lez_core` module has no reference to Field's wallet handle. That
does not protect against malicious native code running as the user's OS
account. See [Basecamp security boundaries](BASECAMP_SECURITY.md) for the
caller-identity limits, operator/module paths and the JSON-RPC Bridge rule.

## Status notes

- Transport is authenticated Logos module calls from the app's module
  context; provider calls must not be exposed through a shared bridge
  identity.
- Public balance reads need the explicitly approved
  `account.balance.read` scope; identity alone does not imply it.
- Program-call review decodes only with the program's registered,
  hash-checked IDL. Registry freshness, IDL integrity, recorded rebuild
  evidence and publisher identity are separate checks and are labelled
  separately; none of them is an execution approval.
- Reviewed generic public calls execute through Field's adapter over the
  unchanged official LEZ 0.4.1 WalletCore APIs, not through the standalone official
  Core 0.8.1 generic interface, which drops actor authorization. Ordinary
  user-package manual acceptance of that path, including the signed compact
  review UI, is pending.
- Typed token proposals support public initialization and all seven user journeys from public or private sources to public, owned-private and token-specific external private holdings. Public associated holding reads use the public owner’s existing balance grant; typed associated proposals use the authorized public owner, not the derived holding as signer. Private balance and owned-private recipient access remain separately approved. Private/link initialization and Inbox claims are wallet-only. Field requires exact reviewed terms, destination access where applicable, and the separate [token trust policy](TOKENS.md). Final live acceptance is pending.

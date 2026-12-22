# Field Provider SDK for C++

Experimental, header-only C++20 client for native Logos module calls to Field.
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

The SDK contract is Field's provider interface and nothing more: scoped
connection (least-privilege scopes, below) and its status, the legacy
capability request, authorized account discovery and balances, Testimonial proposals and pending-request recovery,
native transfer proposals and read-only request status. It has no disconnect,
public actor reads, source verification or generic program proposals,
because Field does not offer those to apps; source review happens in Field's
own approval view. Two checks hold the SDK to Field's real interface:
`test_field_interface` compiles every transport member against a mirror
generated from `field_wallet_module.h` and decodes Field-shaped replies, and
the Testimonial example instantiates the whole transport against the
bindings generated from Field.

## Calls and the Field endpoints they use

| `Client` method | Field endpoint | What Field does on official Core 0.8.1 |
|---|---|---|
| `requestCapability` | `provider_request_capability` | Legacy capability request. |
| `requestConnection` | `provider_request_connection` | Queues a session-bound connection request for identity, plus balance reads and/or program proposals only if asked ([Connection scopes](#connection-scopes)). The user approves it in Field's **Connected apps**, with one public account. |
| `getConnectionStatus` | `provider_get_connection_status` | Read-only. |
| `getAccounts` | `provider_get_accounts` | Returns only the accounts Field granted to this app. |
| `getBalance` | `provider_get_balance` | Read-only, for a granted account. |
| `requestTestimonial` | `provider_propose_testimonial` | Field composes the Testimonial v1 instruction and queues it for review. The acknowledgment means queued. Publication is disabled (see below). |
| `getPendingTestimonial` | `provider_get_my_pending_testimonial` | Recovers this app's pending request ID after a restart. |
| `requestTransfer` | `provider_propose_public_transfer`, `provider_propose_public_to_private_transfer`, `provider_propose_private_to_public_transfer`, `provider_propose_private_to_private_transfer` | You can review and reject the proposal in Field, but Field does not send app transfers in this release: official Core has no way to review them at a user-chosen maximum fee without signing. |
| `getTransactionStatus` | `provider_get_transaction_status` | Read-only request status. |

Capability names are `account.identity.read`, `account.balance.read`, `transaction.propose`
and `public_program.propose`. A connection may carry only the first, plus either or both of
`account.balance.read` and `public_program.propose`; `transaction.propose` is not a
connection scope. Connections are limited to public accounts. Apps can't disconnect
themselves; the user disconnects them under **Connected apps** in Field.

The SDK and example tests run without a live Field module. They are not evidence of a live
Basecamp connection. The steps a user follows are in
[docs/GETTING_STARTED.md](../../docs/GETTING_STARTED.md).

The separate [Testimonial example](examples/testimonial-demo/README.md) writes
text in its own app and asks Field to review it. The app never constructs the
program instruction or chooses a fee. Its proposal acknowledgment means
queued, not approved or published. An `operation_in_progress` status refusal
keeps the same request for later read-only reconciliation. A missing or
ambiguous proposal response must not cause an automatic retry.

## Connection scopes

`requestConnection` takes identity alone, or identity with
`AccountBalanceRead` and/or `PublicProgramPropose`. The SDK refuses any other
set locally with `unsupported_connection_scopes` before calling Field;
`connectionScopesSupported` makes the same check. An app that only shows an
address and balance asks for:

```cpp
using field::provider::Capability;
auto ack = client.requestConnection({Capability::AccountIdentityRead,
                                     Capability::AccountBalanceRead});
// Pending until the user approves in Field's Connected apps; then
// getAccounts() lists the one public account they chose, and
// getBalance(id) reads it. A Testimonial proposal from this app is refused.
```

See [examples/balance-reader](examples/balance-reader/README.md) for a
complete third-party module flow.

## Publication boundary

The stock official Core 0.8.1 generic adapter does not preserve the explicit
actor authorization needed by this Testimonial program. Publication through
Field remains disabled on this base. A local fixture proved the path with the
exact upstream correction `c4a403de` over pinned LEZ `3478211`; this branch
does not change Field's Core or LEZ dependency pins. A fixed official Core
package, integration of Field's source verification and Requests approval
machinery, and separate Basecamp acceptance are still required.

Transaction inclusion is not proof of successful execution or the on-chain
effect. The example's status text preserves this distinction.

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
connection and its status, the legacy capability request, authorized account
discovery and balances, Testimonial proposals and pending-request recovery,
native transfer proposals and read-only request status. It has no disconnect,
public actor reads, source verification or generic program proposals,
because Field does not offer those to apps; source review happens in Field's
own approval view. Two checks hold the SDK to Field's real interface:
`test_field_interface` compiles every transport member against a mirror
generated from `field_wallet_module.h` and decodes Field-shaped replies, and
the Testimonial example instantiates the whole transport against the
bindings generated from Field.

The current Field main base does not yet implement
the connection-session or Testimonial endpoints. The standalone SDK tests and
example tests can pass without those endpoints; they are not evidence that
the example can connect to a main-branch Field package.

The separate [Testimonial example](examples/testimonial-demo/README.md) writes
text in its own app and asks Field to review it. The app never constructs the
program instruction or chooses a fee. Its proposal acknowledgment means
queued, not approved or published. An `operation_in_progress` status refusal
keeps the same request for later read-only reconciliation. A missing or
ambiguous proposal response must not cause an automatic retry.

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

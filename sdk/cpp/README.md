# Field Provider SDK for C++

Use this header-only client from a Basecamp core module to read authorized accounts or propose operations for the user to review in Field. Start with the [balance reader](examples/balance-reader/README.md) for a read-only flow or [Testimonial](examples/testimonial-demo/README.md) for a packaged core and UI. See the [provider contract](../../docs/PROVIDER.md) for approval, recovery and generated method names.

## Setup

Pin the Field Wallet **0.2.0** source at `9d05c3139cb1731c495afa55bf9bd60a797c811a`. Its [CMake project](CMakeLists.txt) is **FieldProvider 0.1.0**. Use CMake 3.16+, C++20 and `nlohmann_json` 3.11+ with a CMake package config. From that source root, install the headers in a local prefix and optionally run offline tests.

```sh
cmake -S sdk/cpp -B build/provider -DBUILD_TESTING=ON \
  -DCMAKE_INSTALL_PREFIX="$PWD/build/provider-prefix"
cmake --build build/provider
(cd build/provider && ctest --output-on-failure)
cmake --install build/provider
```

Add the absolute install prefix to your app’s `CMAKE_PREFIX_PATH`. For an existing target named `my_app` use

```cmake
find_package(FieldProvider 0.1.0 EXACT CONFIG REQUIRED)
target_link_libraries(my_app PRIVATE Field::Provider)
```

Declare `"dependencies": ["field_wallet"]` in the core module’s [metadata](examples/testimonial-demo/metadata.json). Supply the matching Field module interface to the Logos builder for code generation. [Testimonial’s flake](examples/testimonial-demo/flake.nix) uses the SDK include directory directly. Its [UI](examples/testimonial-demo/ui/metadata.json) depends on that app’s core. At runtime install Field Wallet Core and its review UI. Field’s [lockfile](../../modules/field_wallet/flake.lock) pins LEZ 0.4.1 (`3478211`) and the Core 0.8.1 source (`6f12c25`). No standalone `lez_core` installation is required.

## Connection scopes

In the module’s authenticated context, keep the transport and client alive across callbacks. Run synchronous calls off the UI thread.

```cpp
#include <field/provider/client.hpp>
#include <field/provider/logos_transport.hpp>

using namespace field::provider;
LogosTransport<LogosModules, logos::CallError> transport(modules);
Client client(transport);
auto result = client.requestConnection({Capability::AccountIdentityRead,
                                        Capability::AccountBalanceRead});
```

`Result<T>` is `std::variant<Error, T>`. Check `std::get_if<Error>(&result)` before extracting the acknowledgement. Save its `requestId` and poll `getConnectionStatus`. After approval, use `getAccounts()` and call `getBalance(accountId)` only for a returned account. Display `NativeBalance::amountBaseUnits` exactly. Omit `AccountBalanceRead` for identity alone. Add `TransactionPropose` for native sends or `PublicProgramPropose` for public program and public-source token proposals.

## Private accounts

After public approval, request one private account per explicit opt-in. For a private sender use

```cpp
auto access = client.requestConnection({Capability::AccountIdentityRead,
                                        Capability::PrivateAccountAccess,
                                        Capability::TransactionPropose});
```

Add `AccountBalanceRead` only for balance reads. Handle `private_sync_stale` as unavailable. Omit `TransactionPropose` for a [native receive-only account](../../modules/field_wallet/src/app_transfer_authority.h). Never combine private access with `PublicProgramPropose`. Refresh the account list after each approval. See [grant replacement rules](../../docs/PROVIDER.md#connection-scopes).

## Native routes

Call `requestTransfer` with a [NativeTransferIntent](include/field/provider/contract.hpp). Use positive integer base units as a string, the expected verified zone ID (64 lowercase hex digits) and a sender with `transaction.propose`. Every owned private endpoint needs separate access.

| `TransferRoute` | Sender | Recipient |
| --- | --- | --- |
| `PublicToPublic` | Public | Public account ID |
| `PublicToPrivate` | Public | Approved owned private ID |
| `PublicToForeignPrivate` | Public | Public receive keys |
| `PrivateToPrivate` | Private | Another approved owned private ID |
| `PrivateToPublic` | Private | Own public ID or another user’s existing public ID |
| `PrivateToForeignPrivate` | Private | Public receive keys |

Field cannot make a first credit to another user’s unadmitted public account. For either foreign private route leave `recipient` empty and set `recipientKeys` to `RecipientKeys{nullifierPublicKey, viewingPublicKey}` (64 and 2,368 lowercase hex digits respectively). Never collect secrets. See the [native flow](examples/native-routes/README.md) for wallet review and status.

## Programs and tokens

Use `requestProgramCall` for an app-encoded public instruction. [Testimonial](examples/testimonial-demo/README.md) demonstrates IDL attachment and exact readback. For fungible tokens use these typed [client methods](include/field/provider/client.hpp) and [Field’s token policy](../../docs/TOKENS.md).

| Operation | Direct public source | Associated public source | Private source |
| --- | --- | --- | --- |
| Initialize | `requestPublicTokenInitialization` | `requestAssociatedTokenInitialization` | Wallet only |
| To public | `requestPublicTokenTransfer` or `requestPublicTokenHoldingTransfer` | `requestPublicTokenHoldingTransfer` | `requestPrivateTokenTransferToPublic` |
| To owned private | `requestPublicTokenTransferToOwnedPrivate` | `requestAssociatedTokenTransferToOwnedPrivate` | `requestPrivateTokenTransferToOwnedPrivate` |
| To foreign private | `requestPublicTokenTransferToForeignPrivate` | `requestAssociatedTokenTransferToForeignPrivate` | `requestPrivateTokenTransferToForeignPrivate` |

- `getPublicTokenBalance` reads the direct holding. `getPublicTokenHoldings` separates direct and associated holdings for the canonical testnet program. Only `initialized` provides `rawUnits`. Missing data is never zero. There is no private-token balance method.
- Specify `PublicTokenHoldingKind::Direct` or `Associated` and choose `DirectOwner`, `AssociatedOwner` or `RawHolding` from `PublicTokenRecipientKind`. Owner modes require a verified public owner ID. Raw mode takes the exact initialized holding ID. A private source can target an initialized associated holding by its exact ID. The public owner signs for an associated source.
- Use positive integer base units. Public sources require public program permission. Private sources require private access and transfer permission. An [owned private token recipient](../../modules/field_wallet/src/provider_access.h) also requires `TransactionPropose` on its separate private grant, even when receiving. Explain that scope before requesting it. Each private account can initialize one permanent token definition.
- Associated and foreign-private operations require the canonical LEZ Testnet deployments. Field checks deployment and registry evidence and discloses mutable program risk. A foreign private destination requires a token-specific `field-token-receive:v1:` request (2,018 ASCII characters). It links historical initialization and the public payer without proving current state. Public-source messages expose recipient and amount. Private-source delivery is encrypted. The recipient reviews and claims in Field with a public fee payer. A changed holding or upgrade can prevent a claim without automatic refund.

**A proposal acknowledgement means queued.** Follow [status and recovery](../../docs/PROVIDER.md#recovery-and-evidence) and never retry an unknown outcome. Offline tests exercise the contract and mocks. They cannot verify installation, wallet approval or chain effects.

# Balance reader: a third-party app with least-privilege scopes

A minimal app flow on the Field Provider SDK that needs no Testimonial or
program access. It asks Field for exactly two scopes:

- `account.identity.read`
- `account.balance.read`

The user approves them in Field, and the app then shows one public account's
address and native balance.

`balance_reader_flow.hpp` is header-only and doesn't depend on Qt or the Logos
runtime. `tests/test_balance_reader_flow.cpp` runs it through the real SDK
decoding against replies shaped like Field's.

## In a Basecamp module

```cpp
#include <field/provider/client.hpp>
#include <field/provider/logos_transport.hpp>
#include "balance_reader_flow.hpp"

// In your module, with the authenticated Logos module context (never a shared
// bridge identity, never on the UI thread):
field::provider::LogosTransport<LogosModules, logos::CallError> transport(modules);
field::provider::Client client(transport);
field::balance_reader::BalanceReaderFlow flow(client);

flow.connect();              // pending: Field shows the request in Connected apps
// ... the user opens Field → Connected apps → Review request:
//     Field lists "Read this account's address" and "Read this account's balance".
//     The user chooses one public account and approves (or rejects).
flow.refreshConnection();    // read-only; Connected once approved
flow.readBalance(flow.accounts().front());
```

Declare `field_wallet` as a dependency in your module's `metadata.json`.
Link `Field::Provider` (CMake) and `nlohmann_json` 3.11 or newer.

## What Field enforces

- **Scopes:** identity is required. Balance reads and public program proposals
  are optional and independent, and transfers are not a connection scope. The
  SDK refuses other sets locally (`unsupported_connection_scopes`); Field
  refuses them with `invalid_capability`.
- **Accounts:** the grant covers one wallet-owned, software-signed public
  account. Private and Keycard accounts can't be chosen.
- **Binding:** the grant is bound to your module's caller identity, the wallet,
  the account and the verified zone. If the user switches any of these,
  `getBalance` answers `permission_denied`.
- **Revocation:** the user can disconnect your app under **Connected apps**
  (all scopes at once). The flow then resets, and a new connection needs a new
  approval.
- **What this app cannot do:** a Testimonial proposal from it is refused
  (`permission_denied`), and it can't sign or execute anything.

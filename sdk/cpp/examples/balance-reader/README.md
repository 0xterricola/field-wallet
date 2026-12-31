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

// On Connect, once per user action
if (!flow.connect()) return;  // display flow.lastError() locally

// In a later refresh callback on the same flow
if (!flow.refreshConnection() ||
    flow.stage() != field::balance_reader::Stage::Connected ||
    flow.accounts().empty()) return;
if (!flow.readBalance(flow.accounts().front())) return;
// Render flow.balance() as an exact base-unit string.
```

A successful refresh can still be pending. Refresh only while awaiting
approval. Hide stale data on errors and check `lastError()` before offering
a new connection. The flow resets on a denied balance read or an empty
public account list. It cannot detect disconnection until you query Field.

See [SDK setup](../../README.md#setup) for module dependencies and
[connection scopes](../../../../docs/PROVIDER.md#connection-scopes) for
permission changes. This header is a worked example. Add your own
[Basecamp UI](../../../../docs/AI_GUIDE.md#build-an-independent-app) to ship an app.

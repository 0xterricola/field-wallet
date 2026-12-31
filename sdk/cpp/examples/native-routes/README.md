# Native Routes: reference app for every native transfer route

`native_routes_flow.hpp` is a compact, app-neutral reference. An app can use it
as-is in its Basecamp module, or copy it. It covers:

- **Connecting:** asks for identity and transfer proposals. You approve the
  request in Field's **Connected apps** for one public account.
- **Requesting private access separately:** an app can't get private access
  through a public grant. It must send its own request
  (`account.private.access`), and you approve it for one private account, with
  an explicit disclosure. Repeat the request for a second private account.
- **Proposing every route:** public → public, public → own private, public →
  another user's private (by public receive keys), own private → own private,
  own private → own or another user's existing public account, and own
  private → another user's private.
- **Status:** reports the sender side only. For a payment to another user's
  private account, submitted or included is never the recipient's receipt.

## Wiring it into a Basecamp module

```cpp
#include "native_routes_flow.hpp"
#include <field/provider/logos_transport.hpp>

using Transport = field::provider::LogosTransport<LogosModules, logos::CallError>;
Transport transport(logosModules);            // your module's authenticated context
field::provider::Client<Transport> client(transport);
field::native_routes::NativeRoutesFlow flow(client, zoneId /* the wallet's verified zone */);

if (!flow.connect()) return;                               // the user approves in Connected apps
// ... later, on a timer or a button, never on the UI thread:
if (!flow.refresh() || flow.stage() != field::native_routes::Stage::Connected) return;
// On an explicit request for private access
if (!flow.requestPrivateAccess()) return;
// On a later refresh after the user reviews the private request
if (!flow.refresh() || flow.stage() != field::native_routes::Stage::Connected ||
    flow.privateAccounts().empty()) return;
const auto privateAccount = flow.privateAccounts().front();
// On a separate user action with an existing recipient

auto id = flow.propose(field::provider::TransferRoute::PrivateToPublic,
                       privateAccount, recipientPublicAccount, std::nullopt, "1000");
// The user opens Field -> Requests -> Review in Send, reviews the fee, approves.
if (id) { auto state = flow.refreshStatus(*id); /* check state before display */ }
```

- **Foreign private routes:** set the recipient to `""` and pass
  `field::provider::RecipientKeys{nullifierPublicKey, viewingPublicKey}`.
  See [key formats](../../README.md#native-routes). They are public keys only, and the SDK checks them locally.
- **Unclear reply:** a missing or ambiguous reply locks the flow (`locked()`).
  Never resend; recover from Field's Requests instead.

## What Field does with a proposal

Field adopts the exact proposal into a wallet Send. The wallet's own inventory
decides whether a private → public recipient is yours or another user's, and
the route's fee review and your approval apply as for any Send. Field checks
the app's grants again, including the private approval of an owned private
recipient, just before it submits.

An equivalent transfer that is still unresolved blocks adoption. An unknown
outcome is never resent.

## Installable probe

[native-routes-probe](../native-routes-probe/README.md) packages this flow as a
minimal Basecamp app (core + UI) for disposable acceptance runs. It is never
catalogued.

## Tests

`sdk/cpp/tests/test_native_routes_flow.cpp` runs this flow through the real SDK
client and transport against a recording Field. It is mock evidence. The
disposable-chain lifecycle of the same routes through Field is
`scripts/e2e/field-devnet-all-routes.py`.

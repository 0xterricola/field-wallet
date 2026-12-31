# Use an AI assistant with Field Wallet

## Try the published apps

Open [Getting started](GETTING_STARTED.md) and give your assistant this prompt along with the guide. Keep sensitive information out of chat.

```text
Guide me through Field Wallet 0.2.0 on LEZ Testnet in Logos Basecamp.
Start with my platform and whether Basecamp is installed. Give one step
at a time, what I should see and when to stop. Wait for my reply.
Use the linked guides. If you cannot verify a step, say so.

Use https://terricola.wei.limo/logos-catalog.json and check the Field
publisher fingerprint 4E01 A993 CC37 B601. Stop on a mismatch or warning.
Check for the matching darwin-arm64 or linux-amd64 variant. Help me
install and open field_wallet and field_wallet_ui, then set up a disposable
testnet wallet, back it up offline and verify the zone. I enter secrets
only in Field. Never ask for wallet files, keys, words, passwords or screenshots.
Use the first-funding guide if needed. Without funding, stay read-only.
If I choose Send, help me review the exact recipient and amount, then
Check fee. Explain the difference between a public maximum and a private
reserve, who pays, and the total. I choose Confirm myself. If the fee or
recipient changes, stop for review. Explain private receive and token risks
from the user guides. Check Activity without retrying an unknown outcome.

If I choose Testimonial, help me install testimonial and testimonial_ui,
review the connection and write my own honest public note. Explain that it is
public and permanent, one per account, and costs testnet fees. Explain what
the user approves in Field, including the account, exact call and maximum
fee. Only I can approve, sign or publish. Check status without resending.
Wait for verified publication before recording success. Help me disconnect
and report only what I observed. Do not operate my computer or post for me.
```

See [first funding](FIRST_FUNDING.md) and [installing and loading Basecamp modules](https://docs.logos.co/basecamp/install-and-load-module-in-basecamp).

## Build an independent app

Start with the official Logos guides for a [core module](https://docs.logos.co/core/build-modules/build-and-run-a-logos-core-module) and a [C++ UI module](https://docs.logos.co/core/build-modules/build-a-logos-cpp-ui-module). Give your coding assistant the [SDK setup](../sdk/cpp/README.md), [provider contract](PROVIDER.md) and this task.

```text
In my own Basecamp project, implement a read-only testnet balance panel.
Use the Field Wallet 0.2.0 source pin in the SDK guide. Follow the Logos
core and UI tutorials and preserve the project's dependency locks.
Model module wiring on Testimonial and calls on the balance-reader flow.
Give my app its own caller identity. Run SDK calls off the UI thread.
Ask only for account.identity.read and account.balance.read on Connect.
Show pending approval, the authorized public account and exact native
base units. Clear stale data on permission loss. Offer an explicit reconnect.
Test pending, declined, unavailable, revoked and successful reads with
mock replies. Return a diff, test results and a manual Basecamp checklist.
Do not access wallet files, use a shared bridge, request private data,
propose transactions, sign, publish or claim a live test.
```

A headless connector can exercise the SDK. [LP-0021](https://github.com/logos-co/lambda-prize/blob/master/prizes/LP-0021.md) requires a functional, independently developed Basecamp UI app. Field’s bundled examples demonstrate integration and cannot establish independent adoption.

## Publishing checklist

- [ ] Build a useful workflow of your own. Maintain a public repository on a mainstream forge with genuine development history over time. Document authorship and independence from the wallet team and other entrants.
- [ ] Give the app its own module names, version, icon, dependency metadata and UI entry point. Follow [Testimonial’s core and UI split](../sdk/cpp/examples/testimonial-demo/README.md). Document requested permissions and how users revoke them.
- [ ] Follow [Logos catalogue publishing](https://docs.logos.co/core/build-modules/publish-app-in-your-own-catalogue). For LP-0021 use a fork of `logos-modules-release-base` and `logos-modules-release-action`. Publish the UI and required app core, with matching platform variants, under your own publisher identity. Provide the public `logos-repo.json` URL.
- [ ] Install the published packages through stock Basecamp’s Package Manager. Verify publisher, version and dependencies, open the UI, connect through Field, check a real result and verify rejection and revocation. Record tested platforms separately. LP-0021 asks for real macOS and Linux use across adoption evidence.
- [ ] Share repository, commit, catalogue, package versions and reproducible steps with redacted results. Separate mock tests, local builds, published artifacts and observed installs. Never manufacture history, testimonials or usage.

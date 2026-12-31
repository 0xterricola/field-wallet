# Field Wallet 0.2.0 FURPS self-assessment

Read alongside the [release and adoption evidence](LP-0021_ALIGNMENT.md). **Live** means earlier ordinary Basecamp use on [canonical testnet 0.4](https://testnet.lez.logos.co). **Standalone** runs a local sequencer with proofs skipped. **Mock** uses a recording service. **Source** identifies implemented behavior. None establishes clean installation of the published packages.

## Functionality

| LP-0021 outcome | Evidence and limits |
| --- | --- |
| Own, send and receive native assets across public and private accounts | [Sending](RELEASE_CAPABILITIES.md#sending) covers seven routes in standalone CI. Earlier live shielding and [private receipt](PRIVATE_RECEIVE.md) cover part of the flow. Retest exact native claims. External public destinations require prior admission. |
| Own and transfer fungible tokens from both account types | [Seven live journeys](RELEASE_CAPABILITIES.md#fungible-token-acceptance-official-testnet-ordinary-basecamp) include both external private sends and exact claims across earlier builds. See [holdings and initialization](TOKENS.md). |
| Create, manage and switch multiple public and private accounts | [Wallet lifecycle](RELEASE_CAPABILITIES.md#wallet-lifecycle) and [account state](RELEASE_CAPABILITIES.md#accounts-and-balances) have earlier live evidence. Check switching and GUI restore on released bytes. |
| Documented SDK for access, state, balances and proposals | [C++ SDK](../sdk/cpp/README.md) and [provider contract](PROVIDER.md) cover scoped grants, native proposals and restricted public calls. [Native example](../sdk/cpp/examples/native-routes/README.md) uses mock tests. |
| Select account and approve before signing or submission | [App route tests](../modules/field_wallet/tests/test_app_native_routes.cpp) exercise adoption into Send. Users select the connection account and review requests in that account. Apps cannot directly execute transfers. Verify the bound account and rejection path for each transaction prompt. |
| On-chain Testimonial mini-app | [SDK application](../sdk/cpp/examples/testimonial-demo/README.md), [standard program](../programs/testimonial-v2/field_testimonial_v2.rs) and [record format](../programs/testimonial-v2/protocol.rs) implement custom text, optional username and submission ID. Earlier live publication and readback at block 34289 demonstrate the reference flow. |
| End-to-end canonical zone | [Recorded acceptance](RELEASE_CAPABILITIES.md) covers selected flows on official LEZ 0.4.1. Full published-package coverage remains open. |

## Usability

| LP-0021 outcome | Evidence and limits |
| --- | --- |
| Other modules and dApps can request access, balances, transfers and contract interactions | [Provider](PROVIDER.md) supports native proposals and simulated, registered, immutable single-public-actor calls. Generic private and multi-actor execution are unavailable. |
| Loadable Basecamp GUI and local build | [Build script](../scripts/release/build-packages.sh), [setup](GETTING_STARTED.md) and [catalog evidence](LP-0021_ALIGNMENT.md#publishing). Verify fresh launch on both targets. |
| Requester, account, asset, amount and destination | [Approval UI](../modules/field_wallet_ui/src/qml/FieldWalletView.qml) and [Send flow](PROVIDER.md) expose request and payment terms. Check readability under ordinary use, including pending and failed requests. |
| Human-readable contract effects including allowances | **Partial.** [Typed reviews](../modules/field_wallet_ui/src/qml/FieldWalletView.qml#L16320-L16472) describe specific token operations. Generic calls warn of possible unlimited rights. Actual program-specific movements, recipients and grants cannot reliably be inferred from inputs. This leaves a functional gap for opaque calls. |
| Program source status | [Registry evidence](../modules/field_wallet/src/program_registry_evidence.h) and [prompt](../modules/field_wallet_ui/src/qml/FieldWalletView.qml#L16550-L16580) separate source status from author claims. Check the reviewed image and unverified cases. A fresh IDL alone proves no rebuild. [LP-0023](https://github.com/logos-co/lambda-prize/blob/master/prizes/LP-0023.md) is a reference for suitable registries. |
| Non-expert UX | Earlier compact reviews passed. Evaluators still need to judge navigation, previews, pending states and recovery in ordinary use. |
| Estimated and used gas when available | [Activity](RELEASE_CAPABILITIES.md#activity-and-status) distinguishes estimate, limit and receipt usage. Verify both displays on published packages. A matching fee alone cannot establish gas display. |

## Reliability

| LP-0021 outcome | Evidence and limits |
| --- | --- |
| State survives restart and network loss | [Recovery tests](../modules/field_wallet/tests/test_recovery_backup.cpp) and [receipt reconciliation](RECEIPT_RECONCILIATION.md) cover local recovery and uncertain outcomes. Verify key/account continuity after an interrupted send and restart without replay. |
| Explicit per-account approval for signing, submission and private balance disclosure | [Permission tests](../modules/field_wallet/tests/test_provider_permissions.cpp) and [provider scopes](PROVIDER.md) separate private access from transaction consent. Confirm denial, wrong-account refusal and revoked access. [Host trust limits](BASECAMP_SECURITY.md) apply to native modules. |
| No mandatory third-party services or unconsented disclosure | [Privacy design](../README.md#security-and-privacy) excludes analytics and price feeds. Diagnostics default off. Verify normal operation with only the configured sequencer and node reachable and check outbound traffic for addresses, balances and transaction contents. A full traffic audit is unrecorded. Any optional service must be disclosed and disableable without degradation. Analytics and sensitive sharing require explicit opt-in. |
| Remote persistence | No remote backup documented. If needed, use Logos Storage and encrypt before upload. The local upstream nullifier cache remains plaintext. |

## Performance

Responsiveness is judged in use. No release timings or resource benchmarks are claimed. [Restore](RELEASE_CAPABILITIES.md#wallet-lifecycle) uses ten-block batches. Check interaction during restore, private sync, fee calculation and receipt polling. Recording elapsed time and resource use would help explain bottlenecks. The prize specifies no numerical threshold.

## Supportability

| LP-0021 outcome | Evidence and limits |
| --- | --- |
| Deployment and test on 0.4 | Earlier live Testimonial deployment, readback and transfer evidence above. Repeat clean installation checks using the [walkthrough](EVALUATOR_DEMO.md). |
| logos-module-builder | [Field](../modules/field_wallet/flake.nix) and [Testimonial](../sdk/cpp/examples/testimonial-demo/flake.nix) call `mkLogosModule`. [Field UI](../modules/field_wallet_ui/flake.nix) and [Testimonial UI](../sdk/cpp/examples/testimonial-demo/ui/flake.nix) use the builder’s [QML helper](https://github.com/logos-co/logos-module-builder/blob/5f74cdb3cecacde054c68d72fcc0d2cfe2195900/lib/mkLogosQmlModule.nix). |
| Platform coverage | Linux amd64 and macOS arm64 published. Real use of both is mandatory for adoption. Wider platform support including Windows and Android is recommended. |
| Real standalone E2E and green default branch | [Workflow](../.github/workflows/field-linux-all-routes-e2e.yml) and [successful main run](https://github.com/0xterricola/field-wallet/actions/runs/52636684998) at the frozen commit cover native R1–R7 on Linux. This was the only Actions run returned for that revision. Recheck the submission head. |
| README setup, accounts and steps for CLI and Basecamp | [README](../README.md) points to [CLI](CLI.md) and [Basecamp](GETTING_STARTED.md). The documentation refresh includes current installation, account and payment steps and a CLI quickstart in README, with the detailed manuals linked. The CLI remains a development tool with documented limitations. |
| SDK worked example | [Testimonial walkthrough](../sdk/cpp/examples/testimonial-demo/README.md) and [integration record](TESTIMONIAL_APP_ORIGIN_INTEGRATION.md) cover connect, choice, review and transaction. Independent adoption remains unproven. |

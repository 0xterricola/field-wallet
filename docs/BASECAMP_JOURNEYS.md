# Real Basecamp UI journeys (development-only)

Field uses Alisher Sherali's [basecamp-headless-kit](https://github.com/xAlisher/basecamp-headless-kit), MIT, pinned to `78e593254146c81efcecd1a4f4b9fe7789a96d58`. The kit is an external test tool: not vendored, bundled in Field, or used by the signed release workflow. Do not enable the inspector in a distributed Basecamp build.

## Package-only smoke suite (Apple silicon)

Build Field and Testimonial's four release LGX packages normally, retaining their `SHA256SUMS`. Obtain an inspector-only Basecamp development bundle and its matching `logos-qt-mcp` framework. The historical development bundle was built from Basecamp `2f6d7fef8a97e684d0d759f55b7f734acb8bb10d` (`#bin-bundle-dir-inspector` and `#logos-qt-mcp`). Supply a trusted, already verified official LEZ Core **module directory** at version 0.8.1, not a whole Basecamp profile. The runner validates the expected identity/version but does not independently authenticate that Core package or the inspector binary. Verify their source and signatures before use.

```bash
bash scripts/journeys/run-macos.sh \
  /path/to/basecamp-headless-kit \
  /path/to/inspector-bundle/bin/LogosBasecamp \
  /path/to/result-mcp/test-framework/framework.mjs \
  /path/to/official/lez_core \
  /path/to/final/packages \
  /path/to/new-output-directory
```

Requirements: macOS arm64, Python 3, Node, local loopback networking, Xcode developer tools (kit preference-isolation shim), no hardened runtime on the inspector app. The output path must not exist. `JOURNEY_PORT` defaults to 3941. The runner checks the fixed kit commit, archive checksums, safe extraction, module identity, loopback-only inspector, QML runtime errors, absence of wallet storage and the kit's macOS isolation snapshot before/after each run. No existing user profile, user wallet, or prior test wallet is copied. It runs only the two reviewed journeys, without `eval`, backend mutation, wallet creation, connection/proposal, signing or submission. The inspector and all artifacts are local; the kit can write only its own namespaced test preferences. Output logs and screenshots are for the new test sessions, not real wallet data. Do not supply untrusted kit, inspector, module or package binaries.

The macOS kit uses Qt's offscreen platform. Icons that rely on the design system compositor may draw blank, so this suite is behavioral, not proof of actual icon rendering. For visual inspection on macOS use a separately isolated normal window. Linux supports a true headless compositor; the Field runner here is macOS-only.

| Journey | Actual actions and assertions |
|---|---|
| `onboarding` | Open installed Field, recommended Create action, inspect Shared and Separate paths, blank-password creation buttons disabled, Advanced options reveal sequencer field, return without creating |
| `testimonial-disconnected` | Open installed app, Connect visible without proposal, synthetic composer text/byte count, clear composer; never connect or publish |

The initial runner was exercised against signed Field revision `2d9143c57e095b5fb75d7412d0ac3e64df4c453f` (tree `57fb34e382042dd3d9f8320e43438b0dcf1ff060`), using the four verified macOS LGX packages, prebuilt inspector and official Core 0.8.1 module. Both journeys passed; isolation checks passed. This is actual installed-module UI smoke evidence, not a public-testnet acceptance or proof of all account flows.

## Next wallet-backed journeys

Historical local Field T32/T34 journeys included wallet selection, transaction review, recovery and Activity; they predate the current Send and account UI. Do not replay those older files verbatim: they may reference old wallet paths, secret input, obsolete selectors or write operations. Port only reviewed intentions into fresh fixtures. The package-only suite deliberately does not provision an account or run a chain. A separately verified [loopback fixture provisioning helper](BASECAMP_LOOPBACK_FIXTURE.md) now creates a fresh synthetic wallet and loopback sequencer; its inspector staging remains unrun. Wallet-backed journeys require that isolated fixture, with no real keys, existing profile copies or public-network submission, and explicit development-only execution gates. Keep fixture provisioning and receipts separate from ordinary release packages.

Extend the suite to cover:

- Open and switch synthetic public/private accounts; Receive and clipboard labels; privacy state; selected vs all recorded Activity; Refresh vs Sync; disabled Bridge, Stake, EmPoWer, Zones and private-only Inbox.
- Empty Drafts and Requests, local draft create/save/cancel/resume, owned recipient selection and fee quote review; never submit in the UI smoke suite. Explicitly test fresh-sync and unknown-outcome messages.
- Public, shield and deshield review with disposable balances; distinguish public approved maximum from private estimated reserve, with no private cap claim. Check that changing terms invalidates approval.
- A scoped disposable Testimonial connection, Fields decoded only after verified IDL attachment, no direct publishing. App proposal review and rejection are separate from transaction submission.
- Compact viewport layout checks, actual icon rendering in a suitable compositor, and registry/transport refusal paths.

`scripts/journeys/dashboard-readonly.journey` is an unrun optional starting point for a verified, newly generated synthetic-only loopback wallet (no public-network funds), open on a public account with zero pending app requests and drafts. Only after independently establishing those preconditions in a fresh isolated inspector session, use `node /path/to/basecamp-headless-kit/scripts/journey.mjs scripts/journeys/dashboard-readonly.journey --out /path/to/new-test-evidence --run YOUR_ISOLATED_RUN` with its matching loopback inspector environment. Never point it at a real wallet or existing profile. The default runner intentionally never invokes this file. Two exploratory local-only fixture attempts could not establish an open wallet through the inspector and stopped without any wallet storage or recovery material output; no successful fixture/dashboard run is claimed. The separately provisioned loopback fixture is the next step; do not bypass wallet backup or inject fake UI state.

These additional paths are **not tested by the package-only suite**. Existing QML, Core, SDK, CLI and disposable native-route chain suites continue to establish their own evidence. They do not substitute for full Basecamp or public-testnet acceptance.

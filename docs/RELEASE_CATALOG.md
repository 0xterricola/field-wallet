# Catalog and release verification

The [Terricola module catalog](https://github.com/0xterricola/terricola-modules)
is the publication route for Field Wallet and Testimonial. This repository
contains the source, SDK, tests and local development tools. It does not
publish the catalog packages itself.

## Install v0.2.0

Follow the [user guide](GETTING_STARTED.md). Add this descriptor in Basecamp
Settings → Package Repositories:

```text
https://terricola.wei.limo/logos-catalog.json
```

The `terricola.wei` name in [Wei Name Service (WNS)](https://github.com/z0r0z/wei-names), an alternative Ethereum naming namespace, resolves through the gateway to an IPFS-hosted descriptor with the rolling index
[on GitHub](https://github.com/0xterricola/terricola-modules/releases/download/index/index.json).
The [direct descriptor](https://raw.githubusercontent.com/0xterricola/terricola-modules/refs/heads/main/logos-repo.json)
is an alternative, not a second catalog to add. Field uses one WalletCore
session, with no separate catalog `lez_core` dependency.

All four packages were published and independently checked on December 30,
2026. Expected signing fingerprint: `4E01 A993 CC37 B601`. Verify the exact
public DID against the descriptor and the signed package, not a display name.

| Package | Version | Signed release |
| --- | --- | --- |
| `field_wallet` | 0.2.0 | [Field Core](https://github.com/0xterricola/terricola-modules/releases/tag/field_wallet-v0.2.0) |
| `field_wallet_ui` | 0.2.0 | [Field UI](https://github.com/0xterricola/terricola-modules/releases/tag/field_wallet_ui-v0.2.0) |
| `testimonial` | 0.2.0 | [Testimonial Core](https://github.com/0xterricola/terricola-modules/releases/tag/testimonial-v0.2.0) |
| `testimonial_ui` | 0.2.0 | [Testimonial UI](https://github.com/0xterricola/terricola-modules/releases/tag/testimonial_ui-v0.2.0) |

Each signed LGX contains both `darwin-arm64` and `linux-amd64`. The published
bytes, manifest coverage, signature, size, SHA-256, catalog index and frozen
source binding were verified. Basecamp installation and live runtime
qualification are separate evidence. Use [the capability matrix](RELEASE_CAPABILITIES.md)
for current coverage and limitations.

- Field source: [9d05c31](https://github.com/0xterricola/field-wallet/tree/9d05c3139cb1731c495afa55bf9bd60a797c811a)
- Catalog source: [ddbfb6a](https://github.com/0xterricola/terricola-modules/tree/ddbfb6a25665f76fc91a1eaf47ff8226cfc79734)
- Release workflow: [strict action fe08bad](https://github.com/0xterricola/logos-modules-release-action/tree/fe08bad8e66f229707bd0e67083cf526843188b5);
  upstream [PR #38](https://github.com/logos-co/logos-modules-release-action/pull/38).

## Maintainer release process

The [canonical catalog guide](https://github.com/0xterricola/terricola-modules/blob/main/CATALOG.md)
owns release instructions. The active workflow builds both requested platforms
for an independently selected module, signs the complete result only after
protected approval and publishes it with the index. Failed or cancelled platform
jobs do not authorize signing. Retry failed jobs without replacing successful
releases; there are no redundant build-only A/B sets or offline signed-set imports.

Before any new release, qualify the new source, record its exact tree,
preserve historical version and source bindings, and review the license
inventory and notices against the new artifacts. Do not rebuild the already
published 0.2.0 packages to update documentation. Documentation can advance
without changing a released source binding.

## Publisher identity and licensing

Package signatures authenticate the package signing identity, not the
runtime authorization of an application or independent verification of its
source. [Publisher identity](PUBLISHER_IDENTITY.md) documents the separate LNS
and registry checks, including current runtime limitations.

[Third-party notices](../THIRD_PARTY_NOTICES.md) document included components
and unresolved licensing questions; signatures and builds do not establish
redistribution rights. Recheck applicable notices, grants and obligations
before any new distribution.

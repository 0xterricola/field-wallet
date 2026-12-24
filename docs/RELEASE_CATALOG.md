# Field Wallet catalog and publication

The [Terricola catalog](https://github.com/0xterricola/terricola-modules) is the sole publication route for Field Wallet and Testimonial. This source repository provides the modules, SDK, tests and local acceptance tools; it does not assemble or publish catalog releases.

## Catalog installation

Once the release is published, enable the official Logos catalog for `lez_core` 0.8.1 and add Terricola in Basecamp's package manager:

    https://raw.githubusercontent.com/0xterricola/terricola-modules/main/logos-repo.json

Trust the reviewed Field Wallet Release signer in Basecamp. The catalog initially contains four packages: `field_wallet`, `field_wallet_ui`, `testimonial` and `testimonial_ui`. Native Routes probes and the CLI are not catalog modules.

## Maintainer release process

Follow the [canonical catalog guide](https://github.com/0xterricola/terricola-modules/blob/main/CATALOG.md). In order:

1. Complete source acceptance and merge the reviewed Field revision; [rebind the catalog](RELEASE_REBIND.md) to that exact source revision and tree.
2. In the catalog's **Field release (official action)** workflow, run `build-only` for each of the four modules independently. Collect two fresh matching manifest sets with the catalog's reviewed-set tool.
3. Verify the exact unsigned package contents and applicable notices; sign the reviewed set offline with the existing release identity. Record the signed set using the catalog's prescribed handoff.
4. Only after the publication gates and maintainer approval, run the catalog's protected `publish` mode. It verifies the signed set against the rebuilt packages and updates the index through the official action.
5. Complete [publisher identity and LNS attestations](PUBLISHER_IDENTITY.md) against the exact signed packages and published catalog.
6. Verify a fresh Basecamp installation of all four modules from the catalog. Do not confuse local installation from LGX files with a published catalog release.

The Field source repository's local package build and release-candidate checks remain useful for development and acceptance, not as an alternate publication route. No manual GitHub release assembly is required.

## Licensing

[THIRD_PARTY_NOTICES.md](../THIRD_PARTY_NOTICES.md) is the single license inventory. The catalog references it at the released source revision. Re-check the inventory and included notices against the exact final artifacts before signing; unresolved licensing questions remain explicitly documented and are not cleared by a build or signature.

# Field Wallet catalog and publication

The [Terricola catalog](https://github.com/0xterricola/terricola-modules) is the sole publication route for Field Wallet and Testimonial. This source repository provides the modules, SDK, tests and local acceptance tools; it does not assemble or publish catalog releases.

## Catalog installation

Once the release is published, add Terricola in Basecamp's package manager. Field owns one Rust WalletCore session; it does not require a separate catalog `lez_core` module:

    https://raw.githubusercontent.com/0xterricola/terricola-modules/main/logos-repo.json

Trust the reviewed Field Wallet Release signer in Basecamp. The catalog initially contains four packages: `field_wallet`, `field_wallet_ui`, `testimonial` and `testimonial_ui`. Native Routes probes and the CLI are not catalog modules.

## Maintainer release process

Follow the [canonical catalog guide](https://github.com/0xterricola/terricola-modules/blob/main/CATALOG.md). In order:

1. Complete source acceptance and merge the reviewed Field revision; [rebind the catalog](RELEASE_REBIND.md) to that exact source revision and tree. Update all four catalogued versions to the matching source metadata (currently all four are `0.2.0`), and request both `darwin-arm64,linux-amd64`. The earlier public binding and macOS-only variant are not the final release.
2. In the catalog's **Field release (official action)** workflow, run
   `build-only` separately for each of the four modules, then repeat
   independently (eight fresh successful attempt-one runs, one catalog commit).
   Collect two matching manifest sets with the existing reviewed-set tool.
   Require both named platform jobs in every run and both actual platform
   variants in each verified merged package. The official action can silently
   filter a requested unsupported system or merge only successful jobs; the
   requested variants and an empty `missingVariants` list alone prove nothing.
   Before signing the merged unsigned packages, check:

   ```bash
   lgx verify "$package"
   lgx manifest "$package" --json | jq -e '
     ((.main | keys | sort) == ["darwin-arm64","linux-amd64"])
     and (.hashes["variants/darwin-arm64"] | type == "string")
     and (.hashes["variants/linux-amd64"] | type == "string")'
   ```

   Refuse a filtered or failed Linux variant even if the workflow appears
   successful. Verify complete matching manifests in sets A/B; the publish
   build must match again.
3. Verify the exact unsigned package contents and applicable notices; sign the reviewed set offline with the existing release identity. Record the signed set using the catalog's prescribed handoff.
4. Only after the publication gates and maintainer approval, run the catalog's protected `publish` mode. It verifies the signed set against the rebuilt packages and updates the index through the official action.
5. Complete [publisher identity and LNS attestations](PUBLISHER_IDENTITY.md) against the exact signed packages and published catalog.
6. Check catalog completeness (four exact signed releases, their sidecars and fresh index); require both variants in each actual package and sidecar `builtVariants`, not just `missingVariants`. Verify fresh ordinary Basecamp installations of the four modules on macOS arm64 and Linux amd64. Do not confuse local installation from LGX files with a published catalog release.

The Field source repository's local package build and release-candidate checks remain useful for development and acceptance, not as an alternate publication route. No manual GitHub release assembly is required.

## Licensing

[THIRD_PARTY_NOTICES.md](../THIRD_PARTY_NOTICES.md) is the single license inventory. The catalog references it at the released source revision. Re-check the inventory and included notices against the exact final artifacts before signing; unresolved licensing questions remain explicitly documented and are not cleared by a build or signature.

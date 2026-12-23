# Rebinding a release to the merged revision

After the release change is merged, use the [Terricola catalog](https://github.com/0xterricola/terricola-modules) as the only publication route. Signing, workflow dispatch and publication require maintainer approval.

1. Record Field's merged revision and tree (`git rev-parse origin/main` and `git rev-parse 'origin/main^{tree}'`). Confirm the reviewed integration head is an ancestor.
2. Confirm the official LEZ/Core pins, release flags, and required checks at that exact revision. The local package build (`scripts/release/build-packages.sh`) and disposable-chain and Basecamp acceptance workflows are source validation, not catalog publication.
3. In the catalog repository, update the Field submodule and `field-release.json` source binding together, verify with `scripts/check-source-binding.sh` and `scripts/check-release-routes.sh`, then merge the reviewed source-only change.
4. Follow the [canonical catalog guide](https://github.com/0xterricola/terricola-modules/blob/main/CATALOG.md): independent official build-only runs, matching reviewed sets, offline signing and protected publication. Verify the effective license inventory and package notices against the final artifacts first. The catalog links to [THIRD_PARTY_NOTICES.md](../THIRD_PARTY_NOTICES.md) at the released revision rather than duplicating it.
5. Verify a fresh Basecamp sandbox install from the catalog and the expected release signer and packages.

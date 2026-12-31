# Source binding and future releases

Field Wallet v0.2.0 is published. Its catalog release records bind the exact
signed [Field source revision 9d05c31](https://github.com/0xterricola/field-wallet/tree/9d05c3139cb1731c495afa55bf9bd60a797c811a)
and [catalog revision ddbfb6a](https://github.com/0xterricola/terricola-modules/tree/ddbfb6a25665f76fc91a1eaf47ff8226cfc79734).

A documentation-only revision on Field main does not change the released
source tree, package versions, hashes or catalog binding. Never replace an
existing release to reflect a README update.

For a future product release:

1. Merge and qualify the intended source revision, checking the exact tree,
   official LEZ and Core pins, source rights, release flags and required tests.
2. Review which modules actually changed, their version and dependency
   compatibility. Preserve each unchanged published module's original
   version, signature and immutable provenance. Update the catalog's source
   and version binding only for the intended new releases, after qualifying
   the historical binding checks for mixed-version catalogs.
3. Run the catalog's source and release-route checks, then follow
   [the canonical catalog guide](https://github.com/0xterricola/terricola-modules/blob/main/CATALOG.md)
   using the independent, strict two-platform workflow.
4. Verify the exact signed published bytes, index, sidecars, variant coverage
   and source binding. Test ordinary Basecamp installations and the relevant
   user journeys. Record what was tested and what remains unverified.

Signing and publication require owner approval. Local packages and test-only
builds are not alternate catalog publication routes.

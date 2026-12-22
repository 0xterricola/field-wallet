# Field Wallet catalog and publication (human approval required)

Everything on this page is prepared, not done. Nothing has been signed,
pushed, tagged, uploaded or published.

## What a fresh install needs

1. **The official Logos catalog, enabled.** It provides `lez_core` 0.8.1,
   which `field_wallet` depends on.
2. **Field's catalog.** It is a repository holding:
   - `logos-repo.json` at the repository root (schema 1). Its
     `trustedSigners` field names Field's release DID.
   - one GitHub release per package, named `<name>-v<version>`. Each release
     holds the signed `.lgx` and a `sidecar.json`.
   - a rolling `index` release whose `index.json` is rebuilt from those
     releases.

   This is the same layout the official `logos-modules-release` uses.
3. **The user trusts "Field Wallet Release"** when Basecamp asks.

Only `field_wallet` and `field_wallet_ui` are cataloged. SDK examples are
not.

## Steps, each approved by a maintainer

1. **Commit the release pass** (go-ahead required).
2. **Build and check the packages on macOS:**
   `scripts/release/build-packages.sh OUT [--with-testimonial] [--with-cli]`. It
   requires a clean checkout and the official Core and LEZ pins and reviewed
   icons, builds the release pair through `scripts/basecamp/package.sh` and the
   separate Testimonial app (`--with-testimonial`) and CLI (`--with-cli`) from the
   same commit, and runs `lgx verify` and `check-lgx.sh` (including the
   local-devnet exclusion) on every package. The Testimonial app is installed
   from files; only the release pair is catalogued.
3. **Sign.** Run the protected workflow **Field Wallet Signed Release
   Candidates** on `main` and approve it in the `field-release` environment
   ([RELEASE_SIGNING.md](RELEASE_SIGNING.md)). It produces
   `field-signed-candidates`, which holds the two signed packages and
   `catalog-hashes.json`.
4. **Prepare the catalog** from the signed artifact:
   ```sh
   FIELD_RELEASE_DID='did:jwk:…' FIELD_REPOSITORY='<owner>/<repo>' \
     scripts/release/prepare-catalog.sh field-signed-candidates catalog-out
   ```
   Before writing anything, the script re-runs
   `scripts/release/verify-signed-lgx.sh` on both packages (signer, trust,
   name, version, variants, key-file names) and requires the fresh hashes to
   equal `catalog-hashes.json`. It also refuses a local-devnet Field Core.
   It then writes:
   - `logos-repo.json`, from `catalog/logos-repo.template.json`;
   - one folder per release, holding the signed `.lgx` and a `sidecar.json`
     in the official format;
   - `PUBLISH.md`, with the exact `gh release create` commands.

   It runs none of those commands. If any check fails, the output directory
   stays empty.
5. **Publish** (a person runs `PUBLISH.md`):
   - commit `logos-repo.json`;
   - enable `catalog/rebuild-index.workflow.yml` as
     `.github/workflows/rebuild-index.yml`, after pinning its reusable
     workflow to a reviewed commit;
   - create the two releases;
   - rebuild the index.
6. **Check a fresh install:**
   1. Create a new Basecamp profile.
   2. Add the raw URL of `logos-repo.json` as a repository.
   3. Trust "Field Wallet Release" and install Field Wallet.
   4. Run the release checklist for the version being published.

**Open before step 5:** `trustedSigners` uses the entry shape the signing
job already enforces (`{ "name": "Field Wallet Release", "did": … }`). The
earlier candidate template listed the bare DID string instead. Confirm the
shape against the official Logos catalog's `logos-repo.json` before
publishing; if Basecamp reads a different shape, change the template, the
signing job's check and `prepare-catalog.sh` together.

Once `logos-repo.json` lists the DID, the signing job refuses to sign if
`FIELD_RELEASE_DID` differs from it ([RELEASE_SIGNING.md](RELEASE_SIGNING.md#3-catalog-later-p13)).

The offline checks for this page run without Nix, a key or a network:
`bash scripts/release/tests/test_prepare_catalog.sh` and
`bash scripts/release/tests/test_build_packages.sh`.

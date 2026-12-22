# Rebinding a release to the merged revision

For maintainers, after this branch is merged. Every step that signs,
dispatches a workflow, tags or publishes needs a person's explicit approval,
and **licensing clearance is a gate before any of them**.

1. **Record the merged revision.** `M=$(git rev-parse origin/main)`. Check
   `git merge-base --is-ancestor <integration head> "$M"`.
2. **Check the pins at M.** Official `lez_core` `6f12c2528ac9c113fbc40853dcde10f4eb12dbb2`
   (0.8.1) and LEZ `347821138182b9daf09b5a8472ef003d959f51b2` in the module
   flakes and lock files; `kReleaseWalletTestimonial = false`; no
   local-devnet marker in release targets (`scripts/basecamp/check-lgx.sh`
   enforces it).
3. **Build twice from clean checkouts of M** and compare:

   ```bash
   scripts/release/build-packages.sh /tmp/field-pkg-a --with-cli
   scripts/release/build-packages.sh /tmp/field-pkg-b --with-cli   # second clean clone
   diff /tmp/field-pkg-a/SHA256SUMS /tmp/field-pkg-b/SHA256SUMS
   ```

   Both runs must exit 0 and the SHA256SUMS must match.
4. **Disposable-chain acceptance at M:** the Linux all-routes job green on M,
   and the macOS acceptance command passing on M.
5. **Signing (human):** dispatch `.github/workflows/field-release-candidates.yml`
   for M only after licensing clearance.
6. **Catalog (human):** `scripts/release/prepare-catalog.sh` on the signed
   artifact, then update the catalog repository (terricola-modules, currently
   `9c636628aa8c080679327c30b930b190b03853e4`) to the new package hashes and
   source revision M. No catalog redesign; publication stays held until
   licensing clearance.
7. **Verify an install:** a fresh Basecamp sandbox install from the catalog,
   checking the release DID and that `lgx verify` passes for each package.

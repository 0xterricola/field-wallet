# Signing Field Wallet's Basecamp packages

> **Historical record (December 5–6, 2026).** The signed-candidate workflow below and its earlier release identity are not the v0.2.0 publication route. For the current dedicated catalog signer and protected single-pass build/sign/publish workflow, follow [Catalog and release verification](RELEASE_CATALOG.md) and the [Terricola catalog guide](https://github.com/0xterricola/terricola-modules/blob/main/CATALOG.md). Do not generate a replacement key or dispatch a legacy candidate workflow to publish an update.

Status: **B5 complete for signed candidate validation (2026-12-06).**
Field has its own release identity. Both signed macOS arm64 packages
were produced by protected CI, verified locally and installed in an
isolated Basecamp profile. Catalog publication remains pending.

## What signing does and does not give

A signed `.lgx` lets Basecamp show who published it and warn when an update
is signed by a different publisher. It does not decide which module may call
which at runtime: the runtime identifies modules by package name. See
[BASECAMP_SECURITY.md](BASECAMP_SECURITY.md#signed-packages-and-runtime-identity).

## Pieces

| Piece | Path | Role |
|---|---|---|
| Workflow | `.github/workflows/field-release-candidates.yml` | Build both portable packages on macOS, check them; on manual dispatch from `main`, after approval, sign and verify them |
| Verification | `scripts/release/verify-signed-lgx.sh` | Signer, trust, name, version, variants, a scan for key-file names; writes catalog hashes. Used by the workflow and for local checks |
| Packaging | `scripts/basecamp/package.sh` | Unchanged build and checks; `LGX_REF` pins the `lgx` tool it verifies with |

The flow follows Observer's protected signing job, adapted for Field:
- a key held only as a protected environment secret;
- `lgx sign` with the key;
- verification against the published DID;
- a check that each package names that DID.

Four differences from Observer:
- **Field's own identity.** Field signs with "Field Wallet Release", never
  with Observer's key.
- **Trust is checked explicitly.** `lgx verify --keyring-dir` exits 0 even
  when the signer is not in the keyring; it only prints a notice. So the
  script compares the signature's DID with the expected one, and also
  requires the "Signer is trusted" result from a keyring holding only that
  DID.
- **The key never reaches another program.** `lgx` is built in a separate
  step that receives no secret, and its path is passed on. The signing step
  first writes the key to its own file using shell built-ins only, unsets the
  variable, and only then runs anything else. The key goes to `lgx sign` as
  a file path, with no keys folder.
- **Actions and tools are pinned; runner images are not.** Actions are
  pinned by commit SHA and the `lgx` tool to logos-package
  `4bdd9041ebfbd06c2b22134afdcd27fce8a43f3c`. The jobs run on the versioned
  runner labels `macos-15` and `ubuntu-24.04`. A label fixes the operating
  system release, not the image: GitHub updates the preinstalled software
  on these images regularly, so two runs can use different image builds.
  The image version each run used is recorded in its job log ("Runner
  Image").

The workflow publishes nothing. Releases and the catalog index (P1.3) are
separate, separately authorized steps.

## Required identity and configuration

### 1. Create Field's release key (maintainer, once, offline)

Use the pinned `lgx` on a trusted machine, into a folder that is not synced
or backed up in plain text:

```sh
LGX="$(nix build --no-link --print-out-paths \
  github:logos-co/logos-package/4bdd9041ebfbd06c2b22134afdcd27fce8a43f3c#lgx)/bin/lgx"
"$LGX" keygen --name field-release --output-dir /path/to/private/folder
```

This writes `field-release.jwk` (the private key), `field-release.pub` and
`field-release.did`, and prints the DID. Keep an encrypted offline backup of
the `.jwk` file. Never commit it, attach it to an issue, or paste it into
logs.

### 2. GitHub configuration (repository settings)

Create the environment **`field-release`** with:
- required reviewers: the maintainer(s) allowed to approve a signing run;
- deployment branches: `main` only;
- secret **`FIELD_RELEASE_JWK`**: the full contents of `field-release.jwk`;
- variable **`FIELD_RELEASE_DID`**: the `did:jwk:…` string from
  `field-release.did` (public).

Nothing else is needed: the signing job only reads repository contents and
the job's own artifacts.

### 3. Catalog (later, P1.3)

When the catalog file `logos-repo.json` is added, list the same DID:

```json
"trustedSigners": [
  { "name": "Field Wallet Release", "did": "did:jwk:…" }
]
```

From then on the signing job refuses to sign if that entry differs from
`FIELD_RELEASE_DID`.

### Rotation or compromise

1. Create a new key.
2. Replace the secret and the variable.
3. Update `trustedSigners`.
4. Announce the change: Basecamp flags packages from a new signer as a
   publisher change, which is the intended warning.

## Running a signing build

1. Actions → **Field Wallet Signed Release Candidates** → Run workflow, on
   `main`.
2. **Build** (macOS) runs `package.sh` and checks that each package is
   complete, carries `darwin-arm64`, and is unsigned.
3. **Protected Field release signing** waits for approval in
   `field-release`, then:
   - signs each package;
   - checks that signing did not change its content root hash;
   - runs `verify-signed-lgx.sh` with `FIELD_RELEASE_DID`.
4. The artifact **`field-signed-candidates`** holds `field_wallet.lgx`,
   `field_wallet_ui.lgx` and `catalog-hashes.json`.

`catalog-hashes.json` records, for each package: file, name, version,
SHA-256 and size of the signed file, manifest root hash, signer DID and
variants. Use these values for the catalog. Signing adds `manifest.sig`,
which changes the file's SHA-256 but not the root hash, so hashes taken
before signing are wrong for the catalog.

Unsigned means what the pinned `lgx signature` reports: no output and exit
status 0. An unreadable package makes it exit 1. The workflow assigns the
output before testing it, so a failure stops the run instead of passing as
"unsigned".

The step fails, and nothing is uploaded, if any of these happen:
- the secret is missing;
- the DID variable is not a `did:jwk` DID;
- the catalog's signer differs;
- an input was already signed;
- signing fails or changes content;
- the key does not match the DID;
- any verification check fails.

### Credential handling

- **Scope:** the secret is mapped only into the signing step, not into the
  step that builds `lgx`. GitHub masks its value in logs. Nothing in the job
  echoes it, and `set -x` is not used.
- **First action:** before the step runs any external program, the shell
  writes the key with its built-in `printf`, under `umask 077` and
  `noclobber`, to one new file under `RUNNER_TEMP`
  (`field-release-<run id>-<attempt>.jwk`), outside the workspace and every
  artifact path. It then unsets the variable, so no program the step starts
  inherits it.
- **Cleanup:** the file is removed after signing, and on any exit after it
  was created. If it cannot be created (for example, a file of that name
  already exists), the variable is unset first and the step stops without
  touching the existing file.
- **Key-file name scan:** the verification script refuses packages with an
  archive entry named like a key file (`*.jwk`, `*.pem`, `*.key`, or a
  `keys/` directory). This checks names only; it cannot detect key material
  embedded inside other files.

## Verifying signed packages locally

From a checkout of the matching commit, with the downloaded artifact
unpacked into `signed/` (needs Nix and `jq`):

```sh
DID='did:jwk:…'   # Field Wallet Release, from the catalog or FIELD_RELEASE_DID
bash scripts/release/verify-signed-lgx.sh --did "$DID" --hashes-out signed/check-hashes.json \
  signed/field_wallet.lgx=modules/field_wallet/metadata.json \
  signed/field_wallet_ui.lgx=modules/field_wallet_ui/metadata.json
```

It exits non-zero on any mismatch, and its hashes should equal the
artifact's `catalog-hashes.json`.

## Platforms

The workflow builds and requires `darwin-arm64` only, the one platform Field
has validated. Adding `linux-amd64` means building it on Linux and merging
the variants before signing (`lgx merge`, as Observer does). Then pass
`--variants darwin-arm64,linux-amd64` once Linux has been validated.

## Validation done (2026-12-05)

Run locally:
- **`lgx` built from source** at the pinned commit.
- **The workflow's two signing-job steps** ("Build pinned lgx", then "Sign
  and verify both packages"), extracted from the YAML and run on copies of
  the current packages with a throwaway key. Wrapper scripts stood in for
  every external command the step runs, and recorded any that inherited
  `KEY_JWK`. Results:
  - **configured:** both packages signed and verified, root hashes
    unchanged, file hashes changed, catalog hashes written, key file removed;
  - **stopped, each with no key file left:**
    - missing secret;
    - malformed DID;
    - key not matching the DID;
    - catalog signer mismatch;
    - input already signed;
    - `lgx signature` failing (stopped before signing anything, rather than
      reading the failure as "unsigned");
    - `lgx` path not resolved;
    - a key file of that name already existing (left untouched);
  - **no external program received `KEY_JWK` in any case,** and the private
    key value appears in no file of the workspace, the temporary folder or
    the signed packages.

  This run found and fixed one leak: an earlier version could pass the
  secret to the exit trap's `rm` when the key file could not be created.
- **`verify-signed-lgx.sh`:** accepted the signed packages and refused:
  - a wrong expected DID;
  - an unsigned package;
  - a package signed by another key;
  - a metadata mismatch;
  - a missing variant;
  - a malformed DID argument;
  - tampered content;
  - a validly signed package containing a `.pem` entry;
  - an unreadable file.
- **Lint:** `actionlint` 1.7.12 (with `shellcheck`) on the workflow, and
  `shellcheck` at style level on the script.

## Production signing validation (2026-12-05/06)

- Dedicated Field Wallet Release identity generated with pinned lgx.
- Encrypted backup verified byte-for-byte; offline storage unconfirmed.
- Protected GitHub signing succeeded at main revision `5ef3ae1`.
- Both signed packages verified locally against the expected DID.
- Local catalog hashes exactly matched the CI artifact.

| Package | Version | Signed SHA-256 |
|---|---|---|
| field_wallet.lgx | 0.1.0 | caf23f6a0be1837fcbc284cf755868d443e8f468936108095c997796b1439f45 |
| field_wallet_ui.lgx | 0.1.1 | cba07b06ea9620451a2cdd283a34ac5dc9b93fad11390b4db7cdb6edab587e9b |

Native installation used Basecamp 0.4.0 and LEZ Core 0.8.0.

- First sandbox `20261206-021745`: unsigned warnings and inspector
  process-visibility failures. Exact installer inputs were not established.
  Original evidence retained.
- Retry `20261206-022232`: signed publisher recognized, publisher trust
  retained, both modules loaded, backend status succeeded, all 164
  inspector checks passed and personal wallet data remained unchanged.
- The retry's original overall FAIL is retained. Its sole failed check
  was an AppKit Go To Folder window geometry preference.
- Commit `5c22028` narrowly allowlists that preference in the Basecamp
  domain. The focused regression test and offline replay of the original
  preference snapshots passed. No runtime rerun was performed.
- Evidence: `.basecamp-out/b5-signed-5ef3ae1/` and the two B5 sandboxes.

**Acceptance:** B5 signed candidate validation complete on existing
evidence. This is not a claim that the original sandbox report passed.

Remaining: catalog discovery, dependency resolution, catalog installation,
publication authorization and any outstanding P1.2 acceptance criteria.
Transaction submission remains disabled.

# Third-party notices and excluded files

Field Wallet's original code is licensed `MIT OR Apache-2.0` (see `README.md`). The items below are
**not** covered by that grant, or their rights are not yet confirmed.

- **Verified** means checked against the named upstream source.
- **Open** means waiting for the maintainer's review.

Nothing here asserts ownership of an open item.

## Outstanding redistribution questions (not settled)

These questions are **open**. Nothing in this file, this release or its packaging settles them.
Until the maintainer resolves each one, the item stays outside the `MIT OR Apache-2.0` grant and
any redistribution of it rests on the upstream terms named in its section.

1. **lez-core-keycard patch (§1):** the logos-execution-zone-module license is not yet confirmed
   at the pinned `6f12c25`.
2. **`keycard.rs` (§2):** whether any of it is copied or adapted from LEZ is not established.
3. **Compiled Testimonial bytes (§3c):** two things are not inventoried: the licenses and
   required notices of every crate compiled into the ELF (RISC Zero runtime and others), and the
   rights in the locally extended builder image layer.
4. **Images (§4):** the authorship and rights of the six images are not recorded.
5. **Mirrors (§5):** the Logos SDK test stubs, the Basecamp-derived color fallbacks, and the
   catalog workflow. The release-base repository it follows has no license file.
6. **Bundled dependencies (§6):** there is no per-package notice list for the distributed `.lgx`
   packages and CLI yet. In particular, Qt's LGPL obligations for the bundled Qt libraries are
   unresolved.
7. **Attribution string:** the Testimonial modules' `metadata.json` say `"author": "Terricola"`,
   while the project attribution is `0xterricola`. Testimonial is unchanged in this release; the
   maintainer should decide whether to align it.

The release candidate's PR description repeats this list. Signing or publishing a package does not
answer any of these questions.

## 1. Upstream source patches (derivative of upstream files)

| Path | Upstream | Upstream license (verified) | Status |
|---|---|---|---|
| `modules/field_wallet/nix/logos-execution-zone-keycard/keycard-detection-debug.patch` | logos-blockchain/logos-execution-zone (`lez/keycard_wallet/src/lib.rs`) | MIT, "Copyright (c) 2025 Vac" (`LICENSE` at `347821138182b9daf09b5a8472ef003d959f51b2`) | Legacy Keycard work; not used by the official Core 0.8.1 build. Distributed under the upstream license. |
| `modules/field_wallet/nix/logos-execution-zone-keycard/wallet-keycard-explicit-pin.patch` | same (`lez/wallet/src/account_manager.rs`) | same | as above |
| `modules/field_wallet/nix/lez-core-keycard/lez-core-keycard.patch` | logos-blockchain/logos-execution-zone-module (`src/lez_core_module.*`) | `LICENSE-MIT` ("Copyright © 2025-2026 Logos") and `LICENSE-APACHE-v2` seen in a local copy. **Open:** not yet confirmed at the pinned revision `6f12c2528ac9c113fbc40853dcde10f4eb12dbb2`. | as above |

The MIT notice of logos-execution-zone (from its `LICENSE` at `3478211`):

```
MIT License

Copyright (c) 2025 Vac

Permission is hereby granted, free of charge, to any person obtaining a copy
of this software and associated documentation files (the "Software"), to deal
in the Software without restriction, including without limitation the rights
to use, copy, modify, merge, publish, distribute, sublicense, and/or sell
copies of the Software, and to permit persons to whom the Software is
furnished to do so, subject to the following conditions:

The above copyright notice and this permission notice shall be included in all
copies or substantial portions of the Software.

THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR
IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY,
FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE
AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER
LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM,
OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE
SOFTWARE.
```

## 2. Keycard FFI helper (open)

`modules/field_wallet/nix/logos-execution-zone-keycard/keycard.rs` describes itself as Field's
helper, and it calls LEZ wallet and Keycard APIs. Whether any of it was copied or adapted from LEZ
sources is not established. Until the maintainer confirms, it is outside the blanket grant (it is
legacy and not used by the official Core 0.8.1 build).

## 3. Testimonial program: source, deployment record and compiled bytes

### 3a. Guest source and build recipe (`programs/testimonial/`), covered by the grant

These files were restored unchanged from Field revision `54e970a33b323b7266d00c1c36382c785b9a93e4`
("implement authorized on-chain publication guest"):

| File | License marker |
|---|---|
| `field_testimonial.rs` | `SPDX-License-Identifier: MIT OR Apache-2.0` |
| `protocol.rs` | `SPDX-License-Identifier: MIT OR Apache-2.0` |
| `build-guest.sh` (pinned recipe: LEZ `v0.4.1` at `3478211`, `cargo risczero build`) | `SPDX-License-Identifier: MIT OR Apache-2.0` |
| `configure-fetch.py` | no marker |
| `README.md` | no marker |

All five are Field's own work and covered by the grant. Two files lack a marker; the README grant
applies to them.

### 3b. Deployment record (`programs/testimonial/deployments/lez-testnet-v1/`)

Copied from the accepted deployment record, public data only:

- **Record files:** `manifest.json` (SHA256
  `745faa25fbef586836a8de2588e7df0ac949460cd1606fdd6305c93d8635373b`, which Field pins in
  `builtin_program_artifacts.h`), `SHA256SUMS`, `README.md` and `evidence/*-receipt.json` (public
  transaction receipts). These are records produced by Field's deployment and covered by the grant.
- **Build environment files:** `artifacts/upstream-revision.txt`, `artifacts/builder-provenance.txt`
  and `artifacts/cargo-build-config.toml` describe the build environment, and are covered by the
  grant.
- **`artifacts/upstream-Cargo.lock` is third-party.** It is the unmodified `Cargo.lock` of
  logos-execution-zone at `347821138182b9daf09b5a8472ef003d959f51b2` (byte-identical, SHA256
  `9433401bed159cb0b273156b0d0effdd8b33853a26c87c02439b4363ebfd4986`), under LEZ's MIT license
  (§1). It is not covered by the grant.

The build binaries (`.elf`, `.bin`, segments) and the duplicate guest sources listed in
`SHA256SUMS` are intentionally left out. No wallet files, credentials or keys are included.

### 3c. Compiled bytes (`modules/field_wallet/src/testimonial_reference_bytes.inc`), excluded

This is a byte array of the accepted Testimonial user ELF:
- program `9B9sGMaPD1TRye4GDAMVNTrw3BjFBRbc8qfJTKasYRJg`;
- zone `52a0e23142834d7fd34215a14622015982d3c0b2e5c0252a74addf9bb6671bcb`;
- image ID `f33b1a7b43aeeb6bb4d6c79adcf2decb79d0e4204d42ca8c5e23c0c2cdff40e9`.

The binary combines the Field guest (3a) with LEZ guest crates (MIT, Vac), RISC Zero guest runtime
crates and Rust `core`/`alloc`, so it is **excluded from the blanket grant**.

**Verified, without rebuilding** (`scripts/release/tests/test_testimonial_provenance.py`):
- **ELF:** the embedded bytes are the recorded user ELF (SHA256
  `dde98ef035715fb1c54f7fd812ba2c9ea7a0af6a4ba66903ac0e33e185c55a7a`, 215,668 bytes).
- **Segments:** split in order, they give the three recorded segment hashes.
- **Field's pin:** Field records the same zone, program, loader, image, ELF, segment accounts and
  manifest hash.
- **Sources and lock:** the tracked guest sources and the Cargo.lock match the manifest.
- **Builder** (recorded, not re-run):
  - base image `risczero/risc0-guest-builder:r0.1.97.0@sha256:7ae0a27f…`, locally extended with
    `git` and `ca-certificates` as `r0.1.97.0-field-git` (image `sha256:73cdefe7…`);
  - rustc `1.97.0-dev (e638c6cfe 2026-07-15)`.

This shows the pinned bytecode matches the record.

**Recorded source rebuild (2026-12-21):**
`programs/testimonial/deployments/lez-testnet-v1/reproduction/2026-12-21-nocache/` records a
Docker `--no-cache` rebuild of the guest sources in a fresh LEZ `3478211` clone, with the recorded
Cargo.lock and build config. Its outputs equal the deployment's:
- R0BF `971fb44a…`;
- user ELF `dde98ef0…`;
- kernel ELF `7ffd942e…`;
- image `f33b1a7b…`.

The receipt is pinned in `builtin_program_artifacts.h`, and the provenance test checks it.
`build.log` is the run's log, with only the home-directory prefix and colour codes removed. The
rebuild used the same locally extended builder image as the deployment, so it is not a third-party
reproduction. The deployment manifest, which is pinned by hash, is unchanged and still states
`independent_reproduction: false`. The UI keeps "Pinned bytecode matches" for the live check, and
shows this rebuild separately as "Recorded source rebuild". That line is distinct from any program
registry claim and from a rebuild on the user's device (Field does none).

**Open:**
- the licenses and required notices of every crate from that `Cargo.lock` that is compiled into the
  ELF (RISC Zero runtime and others);
- the rights in the locally extended builder image layer (the base image's license, and the
  packages added);
- a third-party reproduction on a builder image that is not locally extended.

## 4. Images (open provenance)

These files are preserved unchanged:

- `modules/field_wallet_ui/src/icons/field_wallet.png`
- `modules/field_wallet_ui/src/qml/assets/branding/field-hero.png`
- `modules/field_wallet_ui/src/qml/assets/branding/field-hero-alt.png`
- `modules/field_wallet_ui/src/qml/assets/branding/field-hero-secondary.png`
- `docs/branding/field-brand-board.png`
- `sdk/cpp/examples/testimonial-demo/ui/icon.png`

Their authorship and rights (made by the maintainer, commissioned, generated, or derived from
third-party material) are not recorded in this repository. They are outside the blanket grant until
the maintainer confirms. The release packaging pins two of them by hash (`build-packages.sh`); that
says nothing about rights.

## 5. Mirrors of upstream interfaces and design values

These are expected to be original, but they reproduce upstream names or values. The maintainer
should confirm before they count as covered:

- **Test stubs:** `modules/field_wallet_ui/tests/account_backend/stubs/logos_{api,sdk}.h` and
  `sdk/cpp/examples/testimonial-demo/ui/tests/backend/stubs/logos_{api,sdk}.h` declare Logos SDK
  interfaces for offline tests.
- **Color fallbacks:** the fallback color tokens in `modules/field_wallet_ui/src/qml/FieldWalletView.qml`
  and `sdk/cpp/examples/testimonial-demo/ui/src/qml/TestimonialView.qml` are noted in the code as
  "derived from the Basecamp" palette.
- **Catalog workflow:** `catalog/rebuild-index.workflow.yml` mirrors the official
  logos-modules-release workflow. The release-base repository it follows has no license file in the
  local clone at `11382460`.

- **Program registry schema:** `decodeRegistryEntryV1` in
  `modules/field_wallet/src/program_source_identity.h` is written independently. It follows the
  record layout and write rules of
  [lez-program-registry](https://github.com/jefdiesel/lez-program-registry) at
  `094d1f293861254552f0c20f894bf8f7fa0ca13e` (Apache-2.0); no code is copied. The test fixtures in
  `modules/field_wallet/tests/test_program_registry.cpp` come from that project:
  - four entries are Borsh bytes generated with its `lezreg-types` crate;
  - `kUpstreamDecodeOnlyVector` is copied from its `sdk/js/vectors.json`.

  These are test data from an Apache-2.0 project. At `094d1f2` the repository has an Apache-2.0
  `LICENSE` and no `NOTICE` file. Keep this attribution if they are redistributed.

## 6. Dependencies and binary packages

Nothing from these is vendored in this repository. Nix fetches them at build time through the
`flake.lock` files, and the `.lgx` packages and the CLI **bundle** some of them, for example:

- Qt 6;
- the Logos SDKs and runtime (liblogos, logos-cpp-sdk, the view-module runtime);
- `lez_core` and LEZ;
- `nlohmann_json`;
- RISC Zero components.

Their licenses apply to those binaries. Two have been checked locally:
- logos-module-builder `4b79982`: MIT and Apache-2.0, "Copyright © 2025-2026 Logos".
- LEZ: as above.

**Open:** a per-package notice list for the distributed binaries (in particular Qt's LGPL
obligations for bundled Qt libraries), produced from the built packages before publication.

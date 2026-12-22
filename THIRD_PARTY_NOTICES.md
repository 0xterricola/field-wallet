# Third-party notices and excluded files

Field Wallet's original code is licensed `MIT OR Apache-2.0` (see `README.md`). The items below are
**not** covered by that grant, or their rights are not yet confirmed.

- **Verified** means checked against the named upstream source.
- **Open** means waiting for the maintainer's review.

Nothing here asserts ownership of an open item.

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

## 3. Compiled Testimonial program: `modules/field_wallet/src/testimonial_reference_bytes.inc`

This is a byte array of the accepted Testimonial user ELF:
- SHA256 `dde98ef035715fb1c54f7fd812ba2c9ea7a0af6a4ba66903ac0e33e185c55a7a`;
- program `9B9sGMaPD1TRye4GDAMVNTrw3BjFBRbc8qfJTKasYRJg` on zone
  `52a0e23142834d7fd34215a14622015982d3c0b2e5c0252a74addf9bb6671bcb`;
- image ID `f33b1a7b43aeeb6bb4d6c79adcf2decb79d0e4204d42ca8c5e23c0c2cdff40e9`.

Field compares on-chain bytes against it. It is **excluded from the blanket grant**, because the
binary combines Field code with third-party code.

**What is verified** (from the deployment record, without rebuilding):
- **Field guest sources:** `programs/testimonial/field_testimonial.rs` (SHA256 `8de4b97b…`) and
  `programs/testimonial/protocol.rs` (SHA256 `fceaed81…`), both marked
  `SPDX-License-Identifier: MIT OR Apache-2.0`.
  - They are committed at Field revision `54e970a33b323b7266d00c1c36382c785b9a93e4` ("implement
    authorized on-chain publication guest").
  - That commit is on the Dec 20 candidate history, **not on `main`**.
  - `programs/testimonial/build-guest.sh` there is the build recipe.
- **Build context:** official logos-execution-zone `v0.4.1` (`3478211`), example crate
  `examples/program_deployment/methods/guest`, with the guest sources copied in.
  - Its `Cargo.lock` (SHA256 `9433401b…`) is byte-identical to the official `Cargo.lock` at
    `3478211`.
  - The ELF therefore also contains LEZ guest crates (MIT, Vac, as above) and RISC Zero guest
    runtime crates and Rust `core`/`alloc`.
- **Builder:** `risczero/risc0-guest-builder:r0.1.97.0@sha256:7ae0a27f…`, locally extended with
  `git` and `ca-certificates` as `r0.1.97.0-field-git` (image `sha256:73cdefe7…`); rustc
  `1.97.0-dev (e638c6cfe 2026-07-15)`.
- **Deployment manifest:** SHA256 `745faa25fbef586836a8de2588e7df0ac949460cd1606fdd6305c93d8635373b`.
  It records the hashes above, the segments and the deployment receipts.

**Open:**
- the licenses of every crate in that `Cargo.lock` that ends up in the ELF (RISC Zero crates and
  any others), and their required notices;
- whether to restore `programs/testimonial/` from `54e970a` to `main`, so the corresponding source
  ships with the bytes;
- independent third-party reproduction of the ELF.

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

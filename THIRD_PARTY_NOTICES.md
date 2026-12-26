# Third-party notices and excluded files

Field Wallet's original code is licensed `MIT OR Apache-2.0` (see `README.md`). The items below are
**not** covered by that grant, or their rights are not yet confirmed.

- **Verified** means a license was checked against the named upstream source or revision.
- **Declared** means upstream names the license but does not supply the complete license notice.
- **License not documented** means no declaration or standard license file was found at the reviewed revision; no license is inferred.
- **Open** means a specific provenance, notice, or redistribution question remains unresolved.

Nothing here asserts ownership of an open item.

This file is the **single canonical dependency and license inventory** for Field Wallet, its
packages, the CLI, the SDK examples and the Terricola catalog. Release notes, the catalog and
other docs link here instead of restating license status.

## Outstanding redistribution questions (not settled)

These questions are **open**. Nothing in this file, this release or its packaging settles them.
Until the maintainer resolves each one, the item stays outside the `MIT OR Apache-2.0` grant and
any redistribution of it rests on the upstream terms named in its section.

1. **Logos SDK and catalog dependencies (§6a):** six reviewed upstream repositories have no
   documented license; `logos-modules-release-action` declares MIT in its README with no
   standalone license file. Five of them (logos-plugin-qt, logos-protocol, logos-qt-sdk,
   logos-view-module, logos-lidl) are compiled into, or generate part of, every package (§6b).
   The other two are catalog CI only. No license is inferred for any of them.
2. **`keycard.rs` (§2):** whether any of it is copied or adapted from LEZ is not established.
3. **Testimonial V2 program (§3):** deployed and registered; the repository ships no compiled
   guest bytes. The declared licenses of all 239 crates in its `Cargo.lock` are listed
   (Appendix A). Which of them are compiled into the deployed program, the notices it would
   require, and the rights in the locally extended builder image layer still need an
   artifact-specific review.
4. **Images (§4):** the authorship and rights of the six images are not recorded. Five of them
   ship inside packages.
5. **Mirrors (§5):** the Logos SDK test stubs, the Basecamp-derived color fallbacks, and the
   catalog workflow. The release-base repository it follows has no license file.
6. **Package notices (§6):** the bundled third-party libraries are inventoried from the latest
   darwin-arm64 package set, and their license texts are below (§6g). The release builds now
   install this file, `LICENSE-MIT` and `LICENSE-APACHE` into the packages:
   - the four catalog modules (`field_wallet`, `field_wallet_ui`, `testimonial`,
     `testimonial_ui`): `variants/<platform>/notices/`;
   - the CLI: `share/doc/field-wallet-cli/`.

   The release checks refuse a package without them (`scripts/release/release-notices.nix`,
   `scripts/release/check-notices.sh`). Still open:
   - none of this is verified on a built artifact yet; the next release build is the first;
   - the inventory was taken from a pre-merge candidate and must be re-checked on the final
     merged revision;
   - other platforms are not built;
   - the CLI's full Nix runtime closure (including Qt) is not enumerated, and Qt's obligations
     for a redistributed CLI are not assessed;
   - the Native Routes probe packages are not catalogued and do not carry the notices.

The release candidate's PR description repeats this list. Signing or publishing a package does not
answer any of these questions.

## 1. Upstream source patches (derivative of upstream files)

| Path | Upstream | Upstream license (verified) | Status |
|---|---|---|---|
| `modules/field_wallet/nix/logos-execution-zone-keycard/keycard-detection-debug.patch` | logos-blockchain/logos-execution-zone (`lez/keycard_wallet/src/lib.rs`) | MIT, "Copyright (c) 2025 Vac" (`LICENSE` at `347821138182b9daf09b5a8472ef003d959f51b2`) | Legacy Keycard work; not used by the official Core 0.8.1 build. Distributed under the upstream license. |
| `modules/field_wallet/nix/logos-execution-zone-keycard/wallet-keycard-explicit-pin.patch` | same (`lez/wallet/src/account_manager.rs`) | same | as above |
| `modules/field_wallet/nix/lez-core-keycard/lez-core-keycard.patch` | logos-blockchain/logos-execution-zone-module (`src/lez_core_module.*`) | [MIT](https://github.com/logos-blockchain/logos-execution-zone-module/blob/6f12c2528ac9c113fbc40853dcde10f4eb12dbb2/LICENSE-MIT) ("Copyright © 2025-2026 Logos") and [Apache-2.0](https://github.com/logos-blockchain/logos-execution-zone-module/blob/6f12c2528ac9c113fbc40853dcde10f4eb12dbb2/LICENSE-APACHE-v2); both license files verified at the pinned revision `6f12c2528ac9c113fbc40853dcde10f4eb12dbb2`. | as above |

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

## 3. Testimonial V2 program (`programs/testimonial-v2/`): deployed and registered

The Testimonial V2 guest is deployed, immutable, on the official LEZ testnet as program
`6styXkgQQfpLAMsdXUheLntaMGvmbMRSjVv7SmLB5d23` (image
`31d20c271b8328c6b22b59932c7ef2a1e1157e273a71d834e8764b0e2a2ad6c5`), with a deployer entry in the
LEZ Program Registry at revision 2 that pins source commit
`55c1042514e3f89b76aebdd8a760368fd24259d3` and the IDL `5900a0d8…71eb` (808 bytes)
([deployment receipt](programs/testimonial-v2/deployments/lez-testnet/RECEIPT.json)). The
repository ships the source, the IDL and the receipts; no compiled guest bytes.

- **Sources:** `field_testimonial_v2.rs`, `protocol.rs`, `idl.json`, `lezreg.toml`,
  `check-registry-codec.py`, `README.md`, `BUILD_RECEIPT.json` and `deployments/` are Field's own
  work. `Cargo.toml` declares `license = "MIT OR Apache-2.0"`, so they are covered by the grant.
  The Testimonial app's copy of the IDL (`sdk/cpp/examples/testimonial-demo/src/testimonial_idl.hpp`)
  is the same Field-authored document.
- **Dependencies:** `Cargo.toml` pins `lee_core` (LEZ `347821138182b9daf09b5a8472ef003d959f51b2`,
  MIT, §1), `risc0-zkvm = 3.1.0` and `borsh = 1.5.7`. Its `Cargo.lock` resolves 241 packages:
  - the guest itself;
  - `lee_core` from the pinned LEZ git revision;
  - 239 crates from crates.io. Each crate's checksum in the lockfile equals the checksum
    crates.io publishes for that version (checked 2026-12-23).
- **Declared licenses:** Appendix A lists the license each crate **declares** in its published
  crates.io metadata. That is a declaration, not a verified license file. All are permissive or
  offer a permissive choice:
  - 48 have no MIT/Apache-2.0 choice and need their own notice if compiled in: 34 MIT-only, 12
    Apache-2.0-only (the RISC Zero crates, `borsh-derive` and `rrs-lib`) and `subtle`
    (BSD-3-Clause). `unicode-ident` adds `Unicode-3.0` to `MIT OR Apache-2.0`.
  - Two crates also offer `LGPL-2.1-or-later` as one of three choices.
- **Unverified:** the lockfile also covers build scripts, proc-macros and host-only crates, so the
  set compiled into the deployed guest is smaller and not yet known. Also unverified: whether any
  Apache-2.0 crate ships a `NOTICE` file that the deployed program would have to carry. The
  artifact-specific notice review of the deployed bytes remains open.
- **Builder:** the registry entry names the official `risczero/risc0-guest-builder:r0.1.97.0`
  (digest `7ae0a27f…`). The deployed build used a locally extended image (`73cdefe7…`,
  [BUILD_RECEIPT.json](programs/testimonial-v2/BUILD_RECEIPT.json)); a canonical reproduction on
  the official builder has not succeeded, so equivalence is not established. The builder is a
  build tool, not shipped.

## 4. Images (open provenance)

These files are preserved unchanged. Where they ship was checked against the latest extracted
darwin-arm64 packages: each shipped copy is byte-identical to the repository file.

| File | SHA-256 (prefix) | Shipped in |
|---|---|---|
| `modules/field_wallet_ui/src/icons/field_wallet.png` | `f88924fdc77fd12c` | `field_wallet_ui.lgx` (twice: `assets/icon.png`, `src/icons/`) |
| `modules/field_wallet_ui/src/qml/assets/branding/field-hero.png` | `0594c87d52e99a8c` | `field_wallet_ui.lgx` |
| `modules/field_wallet_ui/src/qml/assets/branding/field-hero-alt.png` | `96be481fb8c48406` | `field_wallet_ui.lgx` |
| `modules/field_wallet_ui/src/qml/assets/branding/field-hero-secondary.png` | `c086eb4b4d0693a8` | `field_wallet_ui.lgx` |
| `sdk/cpp/examples/testimonial-demo/ui/icon.png` | `aa4b7d3382adba85` | `testimonial_ui.lgx`; the same bytes as `sdk/cpp/examples/native-routes-probe/ui/icon.png`, shipped in `native_routes_probe_ui.lgx` |
| `docs/branding/field-brand-board.png` | `db8a8cabe186fbf1` | not shipped (repository documentation only) |

Their authorship and rights (made by the maintainer, commissioned, generated, or derived from
third-party material) are not recorded in this repository. They are outside the blanket grant
until the maintainer confirms. The release packaging pins the two Field icons by hash
(`build-packages.sh`); that says nothing about rights.

## 5. Mirrors of upstream interfaces and design values

These are expected to be original, but they reproduce upstream names or values. The maintainer
should confirm before they count as covered:

- **Test stubs:** `modules/field_wallet_ui/tests/account_backend/stubs/logos_{api,sdk}.h` and
  `sdk/cpp/examples/testimonial-demo/ui/tests/backend/stubs/logos_{api,sdk}.h` declare Logos SDK
  interfaces for offline tests.
- **Color fallbacks:** the fallback color tokens in `modules/field_wallet_ui/src/qml/FieldWalletView.qml`
  and `sdk/cpp/examples/testimonial-demo/ui/src/qml/TestimonialView.qml` are noted in the code as
  "derived from the Basecamp" palette.
- **Catalog workflow:** the separate [Terricola catalog](https://github.com/0xterricola/terricola-modules) is a fork of `logos-modules-release-base` at `11382460`. The template's license remains undocumented (§6a). Legacy Field-side catalog assembly has been removed.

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

## 6. Dependency license inventory and package scope

This is the maintained license-status inventory for Field and the Terricola catalog. License files
remain authoritative for their corresponding projects; this table records evidence and scope, not a
new grant of rights. Reviewed 2026-12-23. The revisions below are the specific pins reviewed;
other transitive revisions in the Nix lock graphs have not all been individually audited. A missing
license declaration is recorded explicitly rather than assigned MIT or Apache-2.0 by assumption.

### 6a. Logos repositories with missing or incomplete license documentation

| Repository | Reviewed revision | License status | Use / distribution scope |
|---|---|---|---|
| [logos-plugin-qt](https://github.com/logos-co/logos-plugin-qt/tree/3a471be14af66d099827ee712ec8c40ead701340) | `3a471be14af66d099827ee712ec8c40ead701340` | **License not documented** | Build and plugin glue; generated/compiled output requires review |
| [logos-protocol](https://github.com/logos-co/logos-protocol/tree/8bbc027c99505c3c2f043265f8c1ae8ff899bdff) | `8bbc027c99505c3c2f043265f8c1ae8ff899bdff` | **License not documented** | SDK/protocol source and generated/compiled output |
| [logos-qt-sdk](https://github.com/logos-co/logos-qt-sdk/tree/03e489b16f9401526e52c0fdbc1e72cbf9fb1144) | `03e489b16f9401526e52c0fdbc1e72cbf9fb1144` | **License not documented** | Qt SDK headers and generated/compiled output |
| [logos-view-module](https://github.com/logos-co/logos-view-module/tree/d6c8885494524504cc5ea9dcfdad54a98ed26ea4) | `d6c8885494524504cc5ea9dcfdad54a98ed26ea4` | **License not documented** | View module SDK and plugin glue |
| [logos-lidl](https://github.com/logos-co/logos-lidl/tree/9df8e00372a07e073a17096fd92a62d69c5a21cd) | `9df8e00372a07e073a17096fd92a62d69c5a21cd` | **License not documented** | IDL/code generation; generated-output terms need confirmation |
| [logos-modules-release-base](https://github.com/logos-co/logos-modules-release-base/tree/11382460ada6051f81473a8ef7c84abfa11bbebe) | `11382460ada6051f81473a8ef7c84abfa11bbebe` | **License not documented** | Catalog template; not an LGX runtime library |
| [logos-modules-release-action](https://github.com/logos-co/logos-modules-release-action/blob/2f90c4e2c5fe9299eea50928058ab993e0c3502a/README.md#license) | `2f90c4e2c5fe9299eea50928058ab993e0c3502a` | **MIT declared**; standalone license file absent | CI reusable workflow; not an LGX runtime library |

Standard license-file clarification was requested upstream on 2026-12-22. No repository-specific
clarification was recorded for the six undocumented repositories as of the review date. Using a
build tool is not the same as redistributing its source or generated output; the table distinguishes
these scopes and does not claim every repository is shipped in its entirety.

### 6b. Shipped code: what the packages contain

Evidence: the latest darwin-arm64 package set
(`field-v1-followup-prep/lp21-integration-final/packages-20261223T052429Z`, source revision
`6b5992573d00d64c1bd15c39b97369c93ae284e6`, a pre-merge acceptance candidate). The evidence
is:
- the extracted package listings;
- the Mach-O load commands of every shipped binary;
- the version strings in the bundled libraries;
- the store paths in the recorded build logs.

Nothing was rebuilt for this inventory.

**Bundled third-party libraries.** Every package (`field_wallet`, `field_wallet_ui`,
`testimonial`, `testimonial_ui`, `native_routes_probe`, `native_routes_probe_ui`) carries the same
three files, byte-identical across all six. They are loaded through `@loader_path`:

| File | Component | Version evidence | License | Notice |
|---|---|---|---|---|
| `libssl.3.dylib`, `libcrypto.3.dylib` | OpenSSL | `OpenSSL 3.5.1 1 Jul 2025` in the binary; nixpkgs `openssl-3.5.1` | `Apache-2.0`, verified at tag `openssl-3.5.1` | §6g |
| `libboost_system.dylib` | Boost.System (Boost) | nixpkgs `boost-1.87.0` | `BSL-1.0`, verified at tag `boost-1.87.0` | §6g |

**Compiled into Field's own plugin binaries** (as headers, generated code or linked sources; from
the recorded build inputs, not a per-symbol audit):

| Component | Revision used | License status |
|---|---|---|
| nlohmann/json | nixpkgs `nlohmann_json-3.11.3` | MIT, verified at tag `v3.11.3`; notice §6g |
| logos-cpp-sdk | `3f34c0b216c8fbdbf2093056b9f0fc53d89f05a1` | `LICENSE-MIT` and `LICENSE-APACHE-v2` present at this revision (MIT text §6g; Apache text equals [LICENSE-APACHE](LICENSE-APACHE)); copyright © 2025-2026 Logos |
| logos-module | `9812dc8c69cfbfed3eea06510a5c1ff33c1fcf7f` | same two files present; copyright © 2025-2026 Logos |
| logos-qt-sdk, logos-protocol, logos-plugin-qt, logos-view-module, logos-lidl (generated code) | revisions in §6a | **License not documented** (§6a) |
| Field's own sources | this repository | `MIT OR Apache-2.0` |

These revisions are the ones the root `logos-module-builder`
(`4b7998272c5ec014bcac4bf1c7dbe7602c63a3c1`, MIT and Apache-2.0 files verified, copyright ©
2025–2026 Logos) pins directly in both module lock files. Other revisions of these repositories appear elsewhere in
the lock graphs (other inputs such as test and host tooling). They were not reviewed, and
nothing here says whether they reach a package.

**Also inside the packages:**
- Field's QML, `metadata.json` and `manifest.json`;
- LIDL interface descriptions generated with `logos-lidl`: `field_wallet.lidl`,
  `testimonial.lidl` and `native_routes_probe.lidl` describe Field's own modules;
  `lez_core.lidl` describes the interface of Core 0.8.1 (logos-execution-zone-module, §1);
- the images in §4;
- the four catalog modules only (from this revision on): this file, `LICENSE-MIT` and
  `LICENSE-APACHE` in `variants/<platform>/notices/` (`scripts/release/release-notices.nix`).

### 6c. Host dependencies (not bundled)

The plugins link these at run time from Basecamp, the Logos Qt host or macOS. They are not
inside any package, and their licensing is the host's to carry:
- Qt 6.9.2: `QtCore`, `QtNetwork`, `QtRemoteObjects`, and `QtQml` in the replica factories, via
  `@rpath`;
- `libintl.8.dylib`, via `@rpath`;
- `libc++.1.dylib` and `libSystem.B.dylib`;
- the macOS frameworks IOKit, DiskArbitration and UniformTypeIdentifiers.

The former separate `lez_core` 0.8.1 module (logos-execution-zone-module `6f12c25`, MIT and
Apache-2.0 files verified, §1) is not a dependency of the Field-owned adapter. The new guarded
acceptance artifact includes `libcore_ffi` from the unchanged official LEZ `3478211` (MIT §1),
Boost.System, OpenSSL 3 libraries and Field's source-built `field-unsigned-quote` executable
using that pinned LEZ workspace. These are now shipped payloads rather than merely external
host components. This acceptance-artifact inventory is not the final dependency-license audit:
before distribution, refresh the macOS and Linux exact dynamic-library and Rust transitive
closure inventories, include the corresponding license/copyright notices, and resolve any
redistribution clearance gaps. The ordinary adapter release remains blocked.

### 6d. CLI (`field-wallet-cli`)

The CLI is a Nix output (`/nix/store/…-field-wallet-cli/bin/field-wallet-cli` in the same
package run), not an `.lgx`. Its recorded build inputs are the same ones listed in §6b, plus the
following (revisions as pinned by the root builder's lock):
- the Logos Qt host (`logos-qt-host`);
- `liblogos`: logos-liblogos `c5ae8ecda886d31ee73d78469c43099791ba6640`, `LICENSE-MIT` and
  `LICENSE-APACHE-v2` present;
- logos-standalone-app `fdc5ff120a7e493749d7969af6b9f8cd137a0f71`, same two files present;
- logos-view-module-runtime `42d9140811088f6ac0fcc3ccfc26d647afef1c35`, same two files present;
- Qt 6.9.2 from nixpkgs.

It carries the release notices in `share/doc/field-wallet-cli/` and in its bundled Core
(`share/modules/field_wallet/notices/`). Its runtime closure was not enumerated from the
artifact. A CLI handed to anyone outside Nix would carry Qt and other libraries whose notices are
not yet listed here (outstanding item 6).

### 6e. Build tools (not shipped)

- Nix and nixpkgs, CMake 3.31.7 and clang 19.1.7;
- logos-module-builder (§6b);
- nix-bundle-lgx: `6ff94dba57e584b77a25c980ea0fb8a08ee3a7f2`, `LICENSE-MIT` and
  `LICENSE-APACHE-v2` present;
- logos-lidl's generator;
- the RISC Zero guest builder images (§3);
- `logos-modules-release-base` and `logos-modules-release-action` (catalog CI, §6a).

Their code is not redistributed, except where it generates output that ships. That case is
covered above under the generator's status.

### 6f. Test fixtures (not shipped)

These are repository test data and are never packaged:
- the lez-program-registry vectors (§5, Apache-2.0);
- the offline Logos SDK test stubs (§5).

### 6g. Upstream license texts and copyright notices

These texts are part of this file, which the release packages carry (outstanding item 6).

**OpenSSL 3.5.1.**
- Copyright: "Copyright (c) 1998-2025 The OpenSSL Project Authors" and "Copyright (c) 1995-1998
  Eric A. Young, Tim J. Hudson" (upstream `README.md` at `openssl-3.5.1`).
- License: the Apache License, Version 2.0 (`LICENSE.txt` at `openssl-3.5.1`, SHA256
  `7d5450cb2d142651b8afa315b5f238efc805dad827d91ba367d8516bc9d49e7a`). Its terms are word for
  word sections 1–9 of [LICENSE-APACHE](LICENSE-APACHE); OpenSSL's copy omits the appendix.

**Boost 1.87.0 (Boost.System).**
- Copyright: "Copyright Beman Dawes 2006, 2007", "Copyright Christoper Kohlhoff 2007" and
  "Copyright Peter Dimov 2017, 2018" (`boost/system/error_code.hpp` at `boost-1.87.0`).
- License:

```
Boost Software License - Version 1.0 - August 17th, 2003

Permission is hereby granted, free of charge, to any person or organization
obtaining a copy of the software and accompanying documentation covered by
this license (the "Software") to use, reproduce, display, distribute,
execute, and transmit the Software, and to prepare derivative works of the
Software, and to permit third-parties to whom the Software is furnished to
do so, all subject to the following:

The copyright notices in the Software and this entire statement, including
the above license grant, this restriction and the following disclaimer,
must be included in all copies of the Software, in whole or in part, and
all derivative works of the Software, unless such copies or derivative
works are solely in the form of machine-executable object code generated by
a source language processor.

THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR
IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY,
FITNESS FOR A PARTICULAR PURPOSE, TITLE AND NON-INFRINGEMENT. IN NO EVENT
SHALL THE COPYRIGHT HOLDERS OR ANYONE DISTRIBUTING THE SOFTWARE BE LIABLE
FOR ANY DAMAGES OR OTHER LIABILITY, WHETHER IN CONTRACT, TORT OR OTHERWISE,
ARISING FROM, OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER
DEALINGS IN THE SOFTWARE.
```

**nlohmann/json 3.11.3:**

```
MIT License

Copyright (c) 2013-2022 Niels Lohmann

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

**Logos (logos-cpp-sdk, logos-module, logos-liblogos, logos-standalone-app,
logos-view-module-runtime, logos-module-builder, nix-bundle-lgx).** Each offers MIT or Apache-2.0.
Its `LICENSE-APACHE-v2` matches [LICENSE-APACHE](LICENSE-APACHE), and its `LICENSE-MIT` is
identical across these repositories (SHA256 prefix `8e7652002027`):

```
The MIT License (MIT)

Copyright © 2025-2026 Logos

Permission is hereby granted, free of charge, to any person obtaining a copy
of this software and associated documentation files (the “Software”), to deal
in the Software without restriction, including without limitation the rights
to use, copy, modify, merge, publish, distribute, sublicense, and/or sell
copies of the Software, and to permit persons to whom the Software is
furnished to do so, subject to the following conditions:

The above copyright notice and this permission notice shall be included in
all copies or substantial portions of the Software.

THE SOFTWARE IS PROVIDED “AS IS”, WITHOUT WARRANTY OF ANY KIND, EXPRESS OR
IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY,
FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE
AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER
LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM,
OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN
THE SOFTWARE.
```

LEZ's MIT notice ("Copyright (c) 2025 Vac") is in §1.

### Scope of this inventory

Documented status, notice completeness and permission to redistribute are separate facts. Nothing
unresolved is represented as cleared because the software builds, is signed or is catalogued.
The catalog (terricola-modules) links to this file at the released revision instead of
duplicating it.

## Appendix A. Testimonial v2 `Cargo.lock`: declared crate licenses

From `programs/testimonial-v2/Cargo.lock`: 239 crates.io packages, with their declared licenses
taken from crates.io metadata on 2026-12-23. This is not proof that a crate is compiled into a
deployed V2 program (§3).

| Declared license (crates.io, as published) | Crates | Packages |
|---|---|---|
| `MIT OR Apache-2.0` | 125 | `ahash` 0.8.17, `allocator-api2` 0.2.22, `android_system_properties` 0.1.7, `anyhow` 1.0.105, `ark-bn254` 0.5.0, `ark-ec` 0.5.0, `ark-ff-asm` 0.5.0, `ark-ff-macros` 0.5.0, `ark-ff` 0.5.0, `ark-poly` 0.5.0, `ark-serialize-derive` 0.5.0, `ark-serialize` 0.5.0, `arrayvec` 0.7.9, `base64` 0.23.1, `bitflags` 2.13.2, `blake2` 0.10.6, `block-buffer` 0.10.4, `block-buffer` 0.12.3, `borsh` 1.5.7, `bumpalo` 3.20.4, `cc` 1.15.0, `cfg-if` 1.0.5, `chacha20` 0.10.2, `chrono` 0.4.46, `cipher` 0.5.3, `cobs` 0.3.0, `core-foundation-sys` 0.8.7, `core-foundation` 0.9.4, `core-graphics-types` 0.1.3, `cpufeatures` 0.2.17, `cpufeatures` 0.3.2, `crypto-common` 0.1.7, `crypto-common` 0.2.2, `deranged` 0.5.9, `digest` 0.10.7, `digest` 0.11.3, `dyn-clone` 1.0.20, `either` 1.19.0, `embedded-io` 0.4.0, `embedded-io` 0.6.1, `find-msvc-tools` 0.1.18, `futures-core` 0.3.34, `futures-task` 0.3.34, `futures-util` 0.3.34, `getrandom` 0.2.17, `getrandom` 0.3.4, `getrandom` 0.4.4, `hashbrown` 0.12.3, `hashbrown` 0.15.5, `hashbrown` 0.17.2, `hex-literal` 0.4.1, `hex` 0.4.3, `hybrid-array` 0.4.16, `iana-time-zone-haiku` 0.1.2, `iana-time-zone` 0.1.65, `inout` 0.2.6, `itertools` 0.13.0, `itoa` 1.0.19, `js-sys` 0.3.107, `lazy_static` 1.5.1, `libc` 0.2.192, `log` 0.4.35, `metal` 0.29.0, `num-bigint` 0.4.8, `num-conv` 0.2.2, `num-integer` 0.1.47, `num-traits` 0.2.19, `once_cell` 1.21.4, `paste` 1.0.15, `postcard` 1.2.0, `powerfmt` 0.2.1, `ppv-lite86` 0.2.21, `proc-macro-crate` 3.5.0, `proc-macro2` 1.0.107, `proptest` 1.12.0, `quote` 1.0.47, `rand_chacha` 0.3.1, `rand_core` 0.10.1, `rand_core` 0.6.4, `rand_core` 0.9.5, `rand_xorshift` 0.5.0, `rand` 0.10.5, `rand` 0.8.8, `rand` 0.9.5, `ref-cast-impl` 1.0.27, `ref-cast` 1.0.27, `rustc_version` 0.4.1, `rustversion` 1.0.23, `semver` 1.0.28, `serde_core` 1.0.230, `serde_derive` 1.0.230, `serde_json` 1.0.157, `serde_with_macros` 3.25.0, `serde_with` 3.25.0, `serde` 1.0.230, `sha2` 0.10.9, `sha3` 0.12.0, `shake` 0.1.0, `shlex` 2.0.1, `sponge-cursor` 0.1.0, `syn` 1.0.109, `syn` 2.0.119, `syn` 3.0.10, `thiserror-impl` 2.0.22, `thiserror` 2.0.22, `time-core` 0.1.9, `time-macros` 0.2.32, `time` 0.3.55, `toml_datetime` 1.1.3+spec-1.1.0, `toml_edit` 0.25.22+spec-1.1.0, `toml_parser` 1.1.7+spec-1.1.0, `typenum` 1.20.1, `unarray` 0.1.4, `unicode-segmentation` 1.14.0, `unicode-xid` 0.2.6, `wasm-bindgen-macro-support` 0.2.130, `wasm-bindgen-macro` 0.2.130, `wasm-bindgen-shared` 0.2.130, `wasm-bindgen` 0.2.130, `windows-core` 0.62.2, `windows-implement` 0.60.2, `windows-interface` 0.59.3, `windows-link` 0.2.1, `windows-result` 0.4.1, `windows-strings` 0.5.1 |
| `MIT` | 34 | `base58` 0.2.0, `block` 0.1.6, `cfg_aliases` 0.2.2, `convert_case` 0.10.0, `darling_core` 0.24.1, `darling_macro` 0.24.1, `darling` 0.24.1, `derive_more-impl` 2.1.1, `derive_more` 2.1.1, `educe` 0.6.0, `enum-ordinalize-derive` 4.4.2, `enum-ordinalize` 4.4.2, `generic-array` 0.14.7, `include_bytes_aligned` 0.1.4, `libm` 0.2.16, `malloc_buf` 0.0.6, `merlin` 3.0.0, `no_std_strings` 0.1.3, `objc` 0.2.7, `ruint-macro` 1.2.1, `ruint` 1.21.1, `schemars` 0.9.0, `schemars` 1.2.3, `slab` 0.4.12, `spin` 0.9.9, `stability` 0.2.1, `strsim` 0.11.1, `tracing-attributes` 0.1.32, `tracing-core` 0.1.37, `tracing-subscriber` 0.2.25, `tracing` 0.1.45, `valuable` 0.1.1, `winnow` 1.0.5, `zmij` 1.0.23 |
| `Apache-2.0 OR MIT` | 23 | `autocfg` 1.5.2, `base64ct` 1.8.3, `bit-vec` 0.8.0, `cmov` 0.5.4, `const-oid` 0.10.3, `const-oid` 0.9.6, `ctutils` 0.4.9, `der` 0.8.3, `equivalent` 1.0.3, `indexmap` 1.9.3, `indexmap` 2.15.0, `keccak` 0.1.6, `keccak` 0.2.4, `kem` 0.3.0, `ml-kem` 0.3.8, `module-lattice` 0.2.7, `pin-project-lite` 0.2.19, `pkcs8` 0.11.0, `portable-atomic-util` 0.2.8, `portable-atomic` 1.15.0, `spki` 0.8.1, `zeroize_derive` 1.5.0, `zeroize` 1.9.2 |
| `MIT/Apache-2.0` | 18 | `ark-crypto-primitives-macros` 0.5.0, `ark-crypto-primitives` 0.5.1, `ark-groth16` 0.5.0, `ark-r1cs-std` 0.5.0, `ark-relations` 0.5.1, `ark-snark` 0.5.1, `ark-std` 0.5.0, `bitflags` 1.3.2, `bs58` 0.5.1, `core_detect` 1.0.0, `derivative` 2.2.0, `downcast-rs` 1.2.1, `elf` 0.7.4, `foreign-types-macros` 0.2.4, `foreign-types-shared` 0.3.1, `foreign-types` 0.5.0, `ident_case` 1.0.1, `version_check` 0.9.5 |
| `Apache-2.0` | 12 | `borsh-derive` 1.5.7, `risc0-binfmt` 3.0.6, `risc0-circuit-keccak` 4.2.0, `risc0-circuit-recursion` 4.2.0, `risc0-circuit-rv32im` 4.2.0, `risc0-core` 3.0.2, `risc0-groth16` 3.0.7, `risc0-zkos-v1compat` 2.2.3, `risc0-zkp` 3.0.6, `risc0-zkvm-platform` 2.2.3, `risc0-zkvm` 3.1.0, `rrs-lib` 0.1.0 |
| `Unlicense OR MIT` | 12 | `byteorder` 1.5.1, `jiff-core` 0.1.8, `jiff-core` 1.1.1, `jiff-static` 0.2.46, `jiff-static` 1.1.1, `jiff-tzdb-platform` 0.1.3, `jiff-tzdb-platform` 1.0.0, `jiff-tzdb` 0.1.10, `jiff-tzdb` 1.0.0, `jiff` 0.2.46, `jiff` 1.1.1, `memchr` 2.8.4 |
| `Zlib OR Apache-2.0 OR MIT` | 3 | `bytemuck_derive` 1.12.1, `bytemuck` 1.25.2, `tinyvec` 1.13.3 |
| `Apache-2.0 WITH LLVM-exception OR Apache-2.0 OR MIT` | 3 | `wasi` 0.11.1+wasi-snapshot-preview1, `wasip2` 1.0.4+wasi-0.2.12, `wit-bindgen` 0.57.1 |
| `BSD-3-Clause OR MIT OR Apache-2.0` | 2 | `num_enum_derive` 0.7.6, `num_enum` 0.7.6 |
| `MIT OR Apache-2.0 OR LGPL-2.1-or-later` | 2 | `r-efi` 5.3.0, `r-efi` 7.2.0 |
| `BSD-2-Clause OR Apache-2.0 OR MIT` | 2 | `zerocopy-derive` 0.8.66, `zerocopy` 0.8.66 |
| `Apache-2.0 / MIT` | 1 | `fnv` 1.0.7 |
| `BSD-3-Clause` | 1 | `subtle` 2.6.1 |
| `(MIT OR Apache-2.0) AND Unicode-3.0` | 1 | `unicode-ident` 1.0.27 |

Not in the table:
- `lee_core` 0.1.0, from logos-execution-zone at `3478211` (MIT, §1);
- `field_testimonial_v2` 2.0.0 (this repository, `MIT OR Apache-2.0`).

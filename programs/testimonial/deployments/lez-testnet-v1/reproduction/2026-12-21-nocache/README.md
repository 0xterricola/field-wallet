# Testimonial v1: recorded no-cache source rebuild (2026-12-21)

A fresh rebuild of the Testimonial guest from source, with Docker `--no-cache`, produced
exactly the deployed program. `receipt.json` records it. `build.log` is the run's log,
sanitized only by replacing the home-directory prefix with `~` and removing colour codes.

| Output | sha256 | Deployment |
|---|---|---|
| R0BF `field_testimonial.bin` (248,092 bytes) | `971fb44a…7bfb` | equal |
| user ELF (215,668 bytes, offset 32) | `dde98ef0…5a7a` | equal |
| kernel ELF (32,392 bytes, offset 215,700) | `7ffd942e…d921` | equal |
| image ID | `f33b1a7b…40e9` | equal |

**Inputs:**
- the guest sources in `programs/testimonial/` (same sha256);
- LEZ `347821138182b9daf09b5a8472ef003d959f51b2`, fresh clone;
- its `Cargo.lock` (`9433401b…`), with `--locked`;
- `cargo-build-config.toml` (`817c1139…`);
- builder `r0.1.97.0-field-git` (image `sha256:73cdefe7…`, extending base `r0.1.97.0@sha256:7ae0a27f…`).

**What this is:** recorded evidence that this source and toolchain rebuild the deployed
bytes. Field shows it as "Recorded source rebuild" in the approval dialog. That line is
separate from two other checks:
- the live bytecode match, which Field checks itself on every approval;
- any program registry claim.

**What it is not:**
- a rebuild on the user's device;
- a third-party reproduction (it used the same locally extended builder image as the
  deployment);
- a contract-safety attestation or an execution authorization.

**To reproduce:** run the guest build of `programs/testimonial/build-guest.sh` with the
inputs above, adding Docker `--no-cache` to its `cargo risczero build` step. Then compare the
outputs against `receipt.json`. The run recorded here used a local wrapper that forced
`--no-cache` ("INFO: forcing Docker --no-cache" in `build.log`). That wrapper is not part of
this record, and the committed `build-guest.sh` has no such switch.

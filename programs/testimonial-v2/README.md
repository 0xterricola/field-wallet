# Field Testimonial V2 (deployed and registered)

The Testimonial program: a standard Borsh guest with one authorized root call per receiver,
write-once records, the exact LP-0021 submission identifier and a one-hour validity window. Message
tag 2; strings use u32 little-endian lengths. `idl.json` (SPEL v2) describes the `publish` message
and the stored record.

**Deployed** immutable on the official LEZ testnet and **registered** in the LEZ Program Registry
in the same transaction (`DeployAndRegister`, tx `c3d169f6…e5f4`, block 28064):

- program `6styXkgQQfpLAMsdXUheLntaMGvmbMRSjVv7SmLB5d23`, image
  `31d20c271b8328c6b22b59932c7ef2a1e1157e273a71d834e8764b0e2a2ad6c5`;
- registry `6yM4pBfzJfKFXGzrnUF4GPurGfCnVDYRJfdnCqDLGiCP`: deployer entry `field_testimonial`
  2.0.0, revision 2, fresh, publisher label `lns:terricola`;
- IDL CID `zDvZRwzm75VqgGGEYM6irAn37xkaj37iUHzrJ4SkrujeMoKzhtLu`, sha256
  `5900a0d8d26da5fa0df757cbcef70489dc273fe8e70de3fed5236d2ab8d271eb`, 808 bytes (the canonical
  form of `idl.json`);
- source: this directory at `55c1042514e3f89b76aebdd8a760368fd24259d3`.

[deployments/lez-testnet/RECEIPT.json](deployments/lez-testnet/RECEIPT.json) records these facts and
the evidence as it stands:

| Evidence | Status |
|---|---|
| Registry readback (lezreg 0.2.1 `show`) | Fresh deployer entry, revision 2, no third-party entries |
| IDL via the registry's Git fallback | OK: resolved from the pinned commit, hash matched |
| IDL via direct Logos Storage retrieval | Verified: direct CID download from the publisher Storage node, matching 808 bytes and SHA-256; independent remote-peer retrieval not tested |
| IDL compatibility | Verified offline: canonical bytes and hash; lezreg codec, the app encoder and this guest agree (`check-registry-codec.py`) |
| Recorded local build vs deployed image | Equal (`BUILD_RECEIPT.json`); the build used a locally extended builder image |
| Canonical reproduction on the official builder | **Match** (2026-12-23; rebuilt, registered and live image IDs identical; rebuilt user ELF hash equals the original) |

The local build is recorded in [BUILD_RECEIPT.json](BUILD_RECEIPT.json). The subsequent independent canonical rebuild is recorded in [CANONICAL_VERIFICATION.json](deployments/lez-testnet/CANONICAL_VERIFICATION.json). It used the unchanged official builder digest and recorded source with a network-disabled compilation after fetching locked dependencies; the fully offline verifier path remains blocked by Git-source vendor configuration. No new image was deployed. The Testimonial app
(`sdk/cpp/examples/testimonial-demo`) binds this program; Field reviews its calls generically from
the registry and, after explicit user approval, executes them through its adapter over the
unchanged official LEZ 0.4.1 ABI (not the standalone Core 0.8.1 generic interface, which
drops actor authorization). Fresh ordinary-package publication and verified app readback passed on 2026-12-29.

## Read-only verification

None of these sign or send anything. Use the checksummed lezreg 0.2.1 release, with a throwaway
home folder and no wallet:

    export LEE_WALLET_HOME_DIR="$(mktemp -d)"
    unset LEE_WALLET_PASSWORD RISC0_DEV_MODE
    # The pinned builder is amd64-only; on Apple Silicon use a compatible Docker VM.
    export DOCKER_DEFAULT_PLATFORM=linux/amd64
    P=6styXkgQQfpLAMsdXUheLntaMGvmbMRSjVv7SmLB5d23
    lezreg --json show "$P" --network testnet              # readback: fresh, revision 2
    # Point LEZREG_STORAGE_API at an existing reachable Logos Storage node.
    lezreg --json idl get "$P" --network testnet --no-git -o idl.from-storage.json
    lezreg --json verify "$P" --network testnet             # canonical rebuild (Docker, buildx)

`idl get --no-git` succeeds only if Logos Storage itself serves the IDL; lezreg then checks its
sha256 and size against the chain, and the saved bytes must equal the canonical `idl.json`.
`verify` rebuilds the recorded source on the official builder. Do not claim a Match unless
`verify` reports `Match`.

Licensing: these sources are `MIT OR Apache-2.0`. The declared licenses of the `Cargo.lock` crates,
and the remaining artifact-specific notice checks, are in
[THIRD_PARTY_NOTICES.md](../../THIRD_PARTY_NOTICES.md) §3 and Appendix A.

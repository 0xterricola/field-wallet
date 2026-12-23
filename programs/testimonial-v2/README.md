# Field Testimonial v2 (not deployed)

Fresh standard Borsh-compatible guest, to register with Jef's LEZ Program Registry before the first public Field release. v1 is immutable historical evidence, not overwritten. The program has the same single-authorized-root-call and write-once safeguards, exact LP-0021 submission identifier and one-hour validity window. Message tag 2 differentiates v2; strings use u32 little-endian lengths rather than the v1 custom u16 lengths. See `idl.json` for instruction fields.

The local guest build succeeded on 2026-12-23 with the pinned, locally extended V1 builder and Rosetta. See [BUILD_RECEIPT.json](BUILD_RECEIPT.json) for the exact source and artifact hashes, image ID and build configuration. The canonical registry builder has not independently reproduced these bytes. No program account or public transaction exists yet. Review the exact artifact, choose a funded LEZ CLI wallet and author account, review deployment and registration fees, and explicitly approve the signed write. Only then bind the Testimonial UI to the verified v2 deployment and add real registry CID/hash evidence.

Licensing: these sources are `MIT OR Apache-2.0`. The declared licenses of its `Cargo.lock`
crates, and the remaining artifact-specific notice checks, are in
[THIRD_PARTY_NOTICES.md](../../THIRD_PARTY_NOTICES.md) §3d and Appendix A.

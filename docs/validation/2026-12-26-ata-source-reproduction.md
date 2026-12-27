# Official testnet ATA source reproduction

Field read the deployed ATA artifact at coherent official testnet block 31469. Header mutable and no deployer registry entry observed. Program `CvZx4rWpfZ4hFsoUxsDNzH7ZN9R4xX8hgzdyegMoGMeQ`; image `0506eb887d8a4c2bc137ab322e98b7f5c03f24a0582ea4de62b88fc099004465`.

Independent Claude build of `logos-blockchain/lez-programs` commit `1a549ea9ef0044ca08f8b4926b85b28bdaf93010` twice (second build empty target directory) reported identical 194,760-byte ELF, SHA-256 `f31e06c9318a556c91ab21e72bc8f38c8047001d60d2c2843af75d68f12247d9` and the recorded loader image. Field compared its locally downloaded live ELF hash and both segment hashes to the independent report; all matched exactly.

- Segment 1 (98,304 B): `1152f5649080ba3e8b5f6c9261f5f5db94b97922f32df2c022f2e243cd1346cf`
- Segment 2 (96,456 B): `8ceec06834659f949d86915be081c28579a93bae6fe5fb3c1ea873ed16594897`
- Compiler: RISC Zero guest Rust r0.1.91.1 (`30e2186d0`), riscv32im-risc0-zkvm-elf, Cargo 1.100.1 release `--locked`. ATA Cargo.lock SHA-256 `1a543fcd03e996ab150bcdf3e00478af6ce8932aa277ff6b725b5755d62a5dc6`.
- Loader image computed with risc0-binfmt 3.0.6 and risc0-zkos-v1compat 2.2.3, returning the published canonical token image as a control. Host Linux x86_64, upstream Dockerfile arguments applied directly because Docker was unavailable. No additional proof or live mutation performed.

The independent build was not a code audit or a new chain read. The exact source/artifact match does not verify publisher identity, remove the mutable deployer upgrade risk, or establish Field's proof-enabled official-testnet acceptance.

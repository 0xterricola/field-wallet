# December 23 native Send disposable-chain run

**Result: PASS, all seven routes.** Real execution on a disposable loopback-only standalone sequencer, RISC0_DEV_MODE (proofs skipped). Not public testnet, not a GUI/SDK acceptance run, and not a production proof. No real wallet was used.

- Official Core: `6f12c2528ac9c113fbc40853dcde10f4eb12dbb2`.
- Pinned LEZ: `347821138182b9daf09b5a8472ef003d959f51b2`.
- Run source tree: `7c3b1e1fada6fc09a0b9824deed89d84526cdf53` (unsigned Send + Shield ceiling and loopback listener fixes).
- Signed integration tree: `5fdbdba3b687345f86a1ac096a50495df026c2df` (adds the subsequently tested CLI receipt-height and argument validation correction; no Core/GUI changes).
- The harness verified loopback RPC and metrics listeners before provisioning synthetic fixture wallets. It checked exact recipient credit, single approvals, fee accounting, refusal of incomplete receive keys, and duplicate receipt protection.

All values below are base units; fee charged is inferred independently from sender debit minus transferred amount. A private route’s reviewed network estimate is not the final debit or maximum.

| Route | Amount | Reviewed network fee | Public approved cap | Actual fee debit | Recipient credit |
| --- | ---: | ---: | ---: | ---: | ---: |
| R1 public->public | 4000 | 4432 | 4876 | 4432 | 4000 |
| R2 public->owned-private | 150002800 | 5163400 | 5679740 | 5163400 | 150002800 |
| R3 private->owned-private | 1500 | 5176528 | Not a cap | 8411858 | 1500 |
| R4 private->owned-public | 700 | 5178320 | Not a cap | 5179440 | 700 |
| R5 private->foreign-public | 600 | 5178320 | Not a cap | 5178320 | 600 |
| R6 public->foreign-private | 1100 | 5172128 | 5689341 | 5172128 | 1100 |
| R7 private->foreign-private | 800 | 5189656 | Not a cap | 8433191 | 800 |

R6 and R7 showed no credit before the official LEZ CLI received the pending payment; recipient credit was exact afterwards, and duplicate receipt was refused. Receipt fees were paid by a separate disposable recipient account.

Focused checks for this work: 149 QML, 169 backend, 22 CLI (including final parser correction), 57 Core, 21 demo, 18 simulated harness and 9 Rust wire-size vector checks passed. The local Qwen review findings were adjudicated; this is not a comprehensive audit.

Remaining: final ordinary-release packages, manual Basecamp GUI/SDK acceptance, Linux CI for final integrated source, and public-testnet native Send acceptance. Catalog signing/publication and publisher package attestations remain separate.

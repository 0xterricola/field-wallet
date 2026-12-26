# First and repeat public-funded private payments

Pinned official LEZ 3478211 with standalone loopback development execution (RISC0 dev mode, proofs skipped). The fixture and CLI were isolated from the user's wallets; both endpoints of every socket were verified literal IPv4 loopback before provisioning. Both transactions were approved once through Field. Independent recipient CLI observed one new pending message per route, and neither was credited before receipt. Duplicate approvals were refused.

| Payment | Amount (base units) | Gas | Estimate | Maximum (10% buffer) | Actual fee |
|---|---:|---:|---:|---:|---:|
| First, nonce zero | 1100 | 409764 | 5172392 | 5689632 | 5172392 |
| Repeat, binding present | 1300 | 0 | 3912 | 4304 | 3912 |

Both were included on the disposable chain. This is not a live official-testnet execution test of the new candidate or a verified recipient claim. The earlier two real testnet recipient claims are separate evidence. The synthetic unsigned pinned-library serialization vectors cover nonce zero and subsequent nonces for both route shapes. The journal's public-funded approval remains a maximum, never a fixed charge.

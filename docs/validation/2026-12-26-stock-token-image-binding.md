# Stock LEZ proof-enabled token image-binding qualification

Date: 2026-12-26. Independent Claude test harness against unmodified official LEZ `347821138182b9daf09b5a8472ef003d959f51b2` stock Rust FFI, standalone sequencer and wallet CLI. Linux x86_64, fresh loopback chains with synthetic keys. The supplied report and run logs were reviewed; these are stock-runtime tests, not Field package or official-testnet acceptance.

- Public-source to owned private with a real proof, header changed after preparation: returned submission hash but no receipt or state/fee changes. Same bytes settled after original header returned while the nonce remained unused. Never automatically retry or infer failure from a missing receipt.
- Unchanged-header proof-enabled control: exact debit and private credit of 20 units; actual native fee 5,276,592 base units; strict proof verification with DEV MODE off. Original token definition unchanged.
- DEV MODE also covered same-block update race, used-nonce refusal, and unbound public transfer contrast. Public transfer did not carry a settlement image claim. Do not extrapolate real-proof acceptance to all other routes.
- Wire: exactly public source token signer and nonauthorizing source native actor, one canonical token image claim. The public transfer message discloses recipient ID and token amount; private balance itself remains private. The private initialization transaction settled with a real proof but its image-claim bytes were not decoded.
- Neither official testnet nor Field runtime nor ARM64 packages were tested in this independent harness. The supplied aggregate build script was not rerun end-to-end.

Evidence retained separately, not redistributed in the wallet packages: independent `README.md` SHA-256 `fdb93f8960583ba54d83613a72f35404f86eb40709e658ed03c12991beab2085`, `ffi-image-binding.zip` SHA-256 `f9c75f66f9231630793f52eb9995b0cbc7688228ac06f6a7cd74cd206f6c37d9`. Archive contains test programs and logs; no archive executable was run during review.

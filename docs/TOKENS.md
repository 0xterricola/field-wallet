# Fungible tokens

Field tracks public and synchronized private fungible-token holdings, and
uses typed, wallet-reviewed operations over the unchanged official LEZ 0.4.1
ABI (`3478211`). These are distinct from native TestToken payments.

## Using tokens

1. Select an owned account in Assets and choose **Add token**. Enter the token
   definition address; Field reads the definition, program and account holding
   in the verified zone. Tracked tokens are scoped to wallet, account and zone.
2. When no holding exists, initialize it through explicit wallet review.
   Initialization creates an empty holding, not a mint or a transfer.
3. For initialized holdings, select Send and choose a public recipient or
   another owned private account. The candidate implements public-to-public,
   public-to-owned-private, private-to-public and private-to-owned-private
   routes. The destination must be an initialized holding for the same token.
   Foreign-private fungible-token delivery is not qualified.
4. Review the exact asset, raw units, destination, fee payer and program
   evidence before approving. Native TestToken pays network fees, not the
   fungible token. Public fees have an approved maximum; private fees use a
   reserve, not an enforceable maximum. Approved private execution may claim pending
   native fee credits in a bounded batch; review discloses this effect.
   Gas details are secondary to the fee. No signing before approval and no
   automatic resubmission.

Private holdings require synchronized state checked before and after the read.
An initialized, verified zero is different from a missing or unverifiable
holding. A failed or stale read must not become a displayed zero.

## Testnet program trust and upgrade risk

For the canonical official testnet deployment, Field pins the exact zone,
program, loader header, image, program segments, ELF digest and reference
IDL. The program from `logos-blockchain/lez-programs` was independently
rebuilt from `1a549ea9` byte for byte (225,476 bytes; SHA-256
`543b39e2c967ba5b92356933c9e9864e4315e4f19fb177b72491e2d2a597d313`).
The live program was read-only checked at block 31317; its header was mutable
and no deployer registry entry was present. Known examples are TKNA and TKNB;
their raw units must not be interpreted using native TestToken precision.

For this exact deployment on the official testnet only, the normal review
discloses the mutable, unregistered program and requires explicit user
acknowledgment of upgrade risk. Source matching is not publisher verification.
A direct public transaction is not settlement-bound to the observed program
image: a deployer can replace the code after review, before settlement. A
pre-dispatch recheck narrows but cannot eliminate that race. Private-side
transfers carry an image claim, which settlement verifies; this distinction
has disposable-chain evidence, not final proof-enabled acceptance.
Unexpected zone, header, image, artifact or IDL changes refuse the known
program path rather than silently trusting a new deployment.

This exception does not enable arbitrary mutable programs, generic mutable
calls or mainnet mutable execution. The alternate typed immutable path
requires a fresh registered program and the compatible known artifact.
Other explicitly configured headers may be used for read-only discovery;
they do not by themselves authorize code execution.

## SDK and evidence

Apps can propose typed token transfers through the SDK and submit them to
ordinary Field review. Private account access and proposal scopes remain
explicit. Apps never sign or dispatch; private holding initialization is
wallet-only. See [Provider](PROVIDER.md) and [C++ SDK](../sdk/cpp/README.md).

Submitted means the sequencer accepted the hash; included does not mean
successful execution. A verified receipt establishes the execution outcome
and actual fee/gas where available; read back token balances to verify exact
debits and credits. Unknown outcomes are never resent automatically.

All four route implementations have automated and disposable-chain evidence;
DEV MODE skips proofs and is not official-testnet release acceptance. The
private initialization path has automated Session/state coverage. Final
ordinary-package proof-enabled acceptance for initialization and transfers,
including exact fees and balances, is still required. The standalone Core
0.8.1 generic authorization limitation remains upstream; Field's adapter
does not modify Core or LEZ. See [release capabilities](RELEASE_CAPABILITIES.md).


### Durable attempt records

Public-source admission nonces and private-source request attempts are reserved in
owner-only append-only records before dispatch. A malformed, oversized,
incomplete or unreadable marker or hash hint fails closed; neither recovery
nor a new review deletes a marker or assumes no transaction was sent. A hash
is a reconciliation hint, not evidence of application. This barrier addresses
concurrent accidental resubmission and crash recovery; it does not protect
against malicious processes with the same effective user ID, deletion,
filesystem rollback or restoring an older wallet snapshot.

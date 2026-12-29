# Fungible tokens

Field tracks public and synchronized private fungible-token holdings, and
uses typed, wallet-reviewed operations in a single Field-owned Rust session
using unchanged official LEZ 0.4.1 WalletCore (`3478211`). These are distinct from native TestToken payments.

## Using tokens

1. Select an owned account using the account-name dropdown above the
   dashboard. In the **Assets** panel choose **+ Add token**. Paste the token
   definition address (Base58 or 64 hexadecimal characters), then **Inspect**.
   Field reads the definition, program and relevant holdings in the verified
   zone. Tracking an initialized holding is local and has no network fee.
2. When no holding exists, initialize it through explicit wallet review.
   Initialization creates an empty holding, not a mint or a transfer. Public
   accounts use a token-specific associated holding; private accounts use a
   direct private holding. A private account can initialize only one token
   definition permanently, even if its balance later becomes zero. Create a
   separate private account to hold another token privately. Declining before
   submission does not bind the account.
3. For initialized holdings, select Send and choose a public or private
   recipient. The user-facing flow covers seven journeys, independent of the public holding type:
   public→public, public→owned-private, private→owned-private, private→owned-public,
   private→foreign-public, public→foreign-private and private→foreign-private.
   Public and owned-private destinations require an initialized matching holding;
   an external private destination needs the token-specific receive request below.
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

## Public multi-token holdings

The official associated token account (ATA) program derives a separate public
holding for each `(token program, public owner, token definition)` tuple.
Existing direct public holdings remain accessible without migration or a
signature from a derived holding. New public token holdings are initialized
through the ATA program and explicitly approved by the public owner/fee payer.
Holding creation is not funding. A verified initialized zero is different
from an unavailable holding. Inspection and tracking do not initialize one.

Use the same Send and Receive flow as for direct holdings. The recipient can
provide the actual public token holding address; another wallet can pay into
that address using the ordinary token program. If a public owner address is
provided, Field can resolve the token-specific associated holding only after
verifying ordinary public signing authority for that owner (wallet-owned
initial key or protected authenticated signing history on the configured
chain). If owner authority cannot be established, ask the recipient to share
the actual initialized holding address instead. Field never derives a nested
holding from an already supplied exact holding address. Owner and recipient
holding are distinguished in review. An
existing direct holding is not automatically moved, merged or replaced. When
more than one holding is available, choose the relevant one in Send; exact
holding addresses and amounts remain available in Advanced details. Receive
copies the actual chosen holding address for the token rather than an address
that could receive the wrong definition. Both owner and derived holding can
be public; ATA is not used for genuinely private holdings.

Both the canonical token and ATA programs are mutable on official Testnet.
The ATA program is the deployed `CvZx4rWpfZ4hFsoUxsDNzH7ZN9R4xX8hgzdyegMoGMeQ`
with image `0506eb887d8a4c2bc137ab322e98b7f5c03f24a0582ea4de62b88fc099004465`.
The exact deployed artifact was read and matched to the recorded image at
block 31469. Independent builds from `1a549ea9` reproduced the exact live
ELF (194,760 bytes, SHA-256
`f31e06c9318a556c91ab21e72bc8f38c8047001d60d2c2843af75d68f12247d9`) and
image; a clean second build was byte-identical. Source matching is not
publisher registration or a code audit. Mutable code may change after review. For ATA-funded private
proof operations only the token image can be settlement-bound; the public
ATA root is not. Foreign-private receipt delivery remains asynchronous and
may become unclaimable after an upgrade. Explicit review of the relevant risk
and actual holding, amount and fee is required. No automatic resubmission or
mainnet mutable exception. Six of seven user-facing journeys passed in ordinary testnet packages, including public-to-foreign-private and exact Inbox claim; private-to-foreign-private sender/claim and final packaged acceptance remain pending. See the [canonical acceptance matrix](RELEASE_CAPABILITIES.md#fungible-token-acceptance-official-testnet-ordinary-basecamp).

## Receiving fungible tokens in another private wallet

For the exact canonical testnet token deployment, a regular private account
can prepare a token-specific receive request by initializing a fresh empty
holding for the selected token with an explicitly reviewed owned public
native fee payer. This legacy receive-evidence path requires an unused
private account whose synchronized actor list is empty and nonce is zero;
a funded or spent account is not eligible even if its balance is zero.
The existing private-funded initialization for owned transfers remains
available on such an account. The receive-link setup names the public
fee payer's saved draft. The user can choose Continue to switch to that
public account through the ordinary account picker transition and open
the exact verified draft, or Close and open its Drafts manually. The
review names the private holding owner separately from the public fee
payer (fee only); nothing is approved or submitted by this continuation.
Initialization writes an empty holding, not a mint.
After exact successful receipt and synchronized state verification, Field can
store and share the versioned request through normal Receive. For an existing holding without captured metadata, Field may recover only exact compatible initialization evidence from verified history. If that evidence cannot be established, a new eligible private holding is required; a current balance alone never substitutes for historical proof.

The request contains public receive keys and historical initialization
evidence, not secret keys or the current balance. Public-source token transfer
messages disclose the recipient account ID and amount on-chain, including an
owned-private recipient; the private balance itself is not exposed. Sharing it links the
recipient account to its initialization commitment, transaction and public
fee payer. Share only with the intended payer; it is not an anonymous invoice.
The sender verifies the zone/program/image/definition, exact key-derived
account, committed zero-token initialization, receipt, coherent block history
and current header before review and dispatch. A historical commitment proves
initialization, not that its note is currently unspent. The program's
unchanged holding-definition invariant and verified history are the basis
for this narrow readiness check. The configured sequencer is trusted: the
pinned LEZ block header does not expose an authenticated commitment root
or independent finality proof. Field verifies exact initialization transaction
and receipt, contiguous observed history and the current same-head state;
it does not claim trustless membership. Long checks are bounded per call
and resume from a revalidated, wallet-session-scoped checkpoint. A partial
check never authorizes a send.

Public-source delivery is clear; private-source delivery is sealed and binds
the disclosed program image during sender settlement. Both are asynchronous:
the sender may debit before the recipient claims. The mutable deployer could
change code after sending but before claiming, stranding tokens without an
automatic refund. The user acknowledges this risk explicitly for this exact
testnet deployment. There is no generic mutable or mainnet exception.

The receiving wallet reviews and claims an exact authenticated pending
publication in Inbox using an owned public native fee payer and a fresh cap.
The exact Rust PendingMessage object and its commitment are bound to the
proof; mutable or replaced positions cannot silently substitute another
program or receipt. A second claim is refused; an uncertain status must
be checked, never resent. Sender receipt success is distinct from a verified
recipient credit. Public-to-foreign-private delivery and exact recipient claim passed ordinary-package proof-enabled live acceptance; private-to-foreign-private delivery and claim remain pending.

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

The typed public/owned-private routes and both external-private sender/independent recipient loops have disposable-chain evidence. DEV MODE skips proofs and is not official-testnet release acceptance. Earlier ordinary testnet packages also passed six of seven transfer journeys, with supporting holding initialization and receive-link preparation evidence. The token-specific request and exact
receipt model have focused adversarial tests. Final ordinary-package proof-enabled acceptance is still required, including private-to-foreign-private token send and exact claim, with exact fee and balance evidence. The standalone Core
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

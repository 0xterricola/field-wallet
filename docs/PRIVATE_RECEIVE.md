# Private Receive

Status: live-accepted in ordinary Basecamp packages on the official testnet
(2026-12-25, both native foreign-private routes, earlier receipt implementation).
The current exact-message adapter has since passed a live public-to-foreign-private fungible-token claim. Exact-message native retest and private-to-foreign-private fungible-token claim remain pending. Disposable DEV MODE
evidence below is labelled separately and is not live proof.

Field's ordinary Basecamp release candidate uses the same Field-owned wallet
session and unchanged official LEZ 0.4.1 dependency (3478211) as its Send
routes. The standalone LEZ Core wrapper PR #101 and experimental LEZ Code
format are not prerequisites; the standalone Core 0.8.1 wrapper simply has no
pending-receive call, so Field uses its own Rust session over the unchanged pinned LEZ APIs.

## User flow

1. Select your private account and open **Receive**. Copy the receive-key pair
   together. Both are public keys: a 32-byte nullifier public key and a
   1184-byte ML-KEM viewing public key, in the existing two-line LEZ share format.
   The private account ID alone is not a receive identifier for another wallet.
2. The sender chooses **Private → Another wallet** for the destination and
   pastes the entire pair. Sending and receiving are distinct transactions.
3. On the receiving account, open **Inbox**. Recognized native credits are
   pending until you claim them. Select the entry, choose an admitted,
   funded public account in your wallet as the receipt fee payer, and check
   the fee. The approved maximum includes an adjustable buffer (10% by default). The public fee payer
   is visible; the payment is received privately. A claim can cost more than
   a small incoming payment; decide whether to leave it pending.
4. Confirm the claim once. The wallet proves and submits the receipt. If the
   outcome is uncertain, use **Check status**, never approve it again.
5. Field verifies positive sequencer receipt evidence, synchronizes and persists
   the private state before reporting applied. Check the resulting balance.

## Boundaries

- An opened, verified, synchronized wallet and official zone are required.
- This document's historical live evidence covers native credits. Current Field also implements a narrowly typed exact fungible-token Inbox claim on the canonical testnet token program, not arbitrary deferred programs. Public-to-foreign-private token send and exact claim passed live; private-to-foreign-private token send/claim remains pending; see [Fungible tokens](TOKENS.md).
- Listing is read-only. Quotes use the pinned unsigned public-funded receipt
  path; only explicit approval permits a submission. The receipt maximum,
  public payer, exact credit, publication commitment, position, wallet and zone remain bound.
- The private payer route is not offered: pinned private-fee execution can
  automatically sweep related credits, which would exceed one-message approval.
- A durable per-wallet position barrier survives restarts, prevents automatic
  resends and retains unknown attempts. Evidence of inclusion is not a
  balance credit until successful synchronization. A reverted receipt is not
  a credit.
- The two public receive keys can be shared intentionally; no private keys,
  secret viewing keys, recovery phrases or pending message bytes are exported.
  Apps cannot receive funds or approve claims through the provider SDK.

## Disposable-chain evidence (DEV MODE, not live proof)

Source implementation and focused UI/model regression are distinct from
end-to-end acceptance. On 2026-12-25, a fresh isolated pinned-ABI synthetic
loopback chain accepted a public-funded foreign-private send and receipt:
1,100 base units exact recipient credit, 5,161,392 base units public fee below
the 5,677,532 maximum. The unsigned quote changed neither balance, a mismatched
credit was refused, and duplicate claim was refused before FFI dispatch.
A subsequent independent private-source send on the same isolated fixture
credited exactly 800 units (total 1,900), charged 5,161,128 to the public payer
under the 5,677,241 cap, and refused a duplicate without changing either balance.
Both ran in RISC0 DEV MODE (proofs skipped), not production proof acceptance.
The ordinary-package official-testnet acceptance recorded below supersedes
this as live evidence; do not cite the DEV MODE runs as live proof, and do
not publish solely on a mock, package build, or sender inclusion.

The reproducible synthetic harness is `scripts/e2e/run-private-receipt-pair.py`.
It takes the repo root, clean pinned LEZ checkout, trusted built FFI library,
R0VM, nlohmann include path and a new output directory (see `--help`).
It uses two fresh synthetic wallets and a disposable loopback sequencer,
never a user's wallet, and asserts exact receipt credit, fee cap and
duplicate refusal. The combined fresh runner is provided for repeatability;
the validation recorded above used a retained verified synthetic fixture
after the first send. No real chain submission is made by this harness.

## Official testnet acceptance — 2026-12-25 (live evidence)

Ordinary Basecamp packages, pinned LEZ 3478211, proof-enabled. Two independent
wallets shared the recipient's public receive keys. The public-funded foreign
private payment (1,000,000 base units) and private-funded foreign private
payment (800,000 base units) both applied; the recipient discovered both in
Inbox and claimed them independently. The private balance increased from zero
to exactly 1,800,000 units. Actual public claim fees were 6,102,636 and
5,161,128 units, below their approved caps of 7,334,074 and 6,745,632.
Completed records persisted after restart in Activity for the recipient and
the public payer; pending Inbox cleared and its indicator disappeared.
Live duplicate submission was not attempted; the disposable fixture verifies
duplicate refusal. Automated post-sync reconciliation was not separately
exercised with a fresh live claim.

Private fee refunds are pending native credits from the pinned, restricted
fee inbox system account, not incoming payments. Field identifies that source
by its pinned PDA identity (never by matching an amount). LEZ may collect
them on a subsequent private spend; an explicit claim incurs its own fee.

## Receipt identity and finality

The earlier December 25 live implementation used the pinned wallet FFI's
position-only interface: it re-listed and compared the credit before dispatch,
but the FFI independently fetched the position. That test did not establish
atomic binding to the reviewed publication across a reorganization.

The current Field-owned Rust session instead matches the exact publication
commitment, authenticated message body and nullifier hash in the same pending
message, then passes that message to the unchanged pinned WalletCore
`receive_pending_message_with` API. The reviewed credit, actor, program/image
where applicable, and public payer/fee remain bound; no arbitrary message
execution or silent sweep is offered. Exact selection is not proof of finality:
successful execution receipt and synchronized balance remain required. The public-to-foreign-private token journey passed live with this exact-message path; historical native live acceptance alone does not prove the current native claim path. Private-to-foreign-private token claim and exact-message native retest remain pending. No modified
upstream dependency is used.

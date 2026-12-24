# Release notes: LP-0021 integration (unreleased)

Not a release. Built on official `lez_core` 0.8.1 (`6f12c25`) and LEZ
3478211. Nothing is signed, tagged or published; the catalog stays held
until feature completion and licensing clearance.

## New

- **Send:** one design for every route. Choose Public or Private, then My
  account or Another wallet. The dialog names the route (Public send, Shield,
  Private transfer, Private payment, Deshield) and never changes it silently.
  Requests lists saved and app requests; Cancel request is durable.
- **Payments to another wallet's private account** by its two public receive
  keys, from public or private accounts. Shown as waiting for the recipient's
  wallet, never as received.
- **Apps:** proposals on all seven native routes; a separate private-account
  approval with its own disclosure; every proposal is reviewed in Send and
  approved once; apps never sign or submit.
- **SDK:** `PrivateAccountAccess`, foreign private routes with
  `RecipientKeys`, and the Native Routes worked example. Fixed: the SDK now
  accepts Field's acknowledgement of a private-access request (it was
  rejected as an unknown outcome).
- **CLI:** reviewed sends on every route (`--to-keys`,
  `--accept-max-charge`, `--accept-reserve`).
- **Tokens:** transfer effect preview (asset, amount, recipient, program and
  whether it is verified); writes stay off.
- **Readiness for upstream:** private-payment inbox and receipt state
  machine for the exact LEZ module PR #101 contract (unavailable on 0.8.1);
  generic program execution behind a capability gate that stays closed on
  0.8.1.
- **CI:** an automatic Linux job runs every native route through Field on a
  disposable standalone sequencer.

## Final correction

- **Private balances:** Assets shows when private state was last synced successfully (never,
  syncing, synced, out of date, failed), persisted per wallet and zone; only a verified sync moves
  it. Field syncs in the background in bounded, serialized steps that back off on failure.
- **Activity:** scoped to the selected account (with Show all accounts); Copy hash, and Copy
  explorer link for the verified official testnet zone only.
- **Restore:** new restores scan in 10-block batches against the 10 MiB response limit.
  The pinned LEZ CLI read-only testnet restore succeeded with 10 blocks; Field GUI acceptance remains pending.
- **Docs:** sending to another wallet's private account works on stock 0.8.1; only receiving and
  receive-key export wait for #101.

## Unchanged limits

- No fee estimate where official Core can only quote by signing: your
  maximum (public) or a reviewed reserve (private) is shown instead.
- Receiving private payments, token and Testimonial writes, first credit to
  an unadmitted external account, execution receipts and resumable restore
  need upstream Core changes (`docs/OFFICIAL_CORE_BLOCKERS.md`).

## Correction

Earlier notes listed three `test_testnet_release` failures. They came from a
local harness that compiled the test with the wrong define; with the CMake
define (`FIELD_WALLET_TESTNET_RELEASE_BUILD=1`) the test passes 5/5. No code
was changed.

## Post-integration cleanup

Field does not include a Testimonial composer, program identifier, decoder or ELF. Program reviews are generic, read-only and show exact instructions and registry claims; decoded fields come only from a program's registered IDL, hash-checked against its fresh LEZ Program Registry entry. Preview journal v7 is unsupported and must be preserved without rewrite when refused. Testimonial stays a separate app, bound to the Testimonial V2 program deployed and registered on the LEZ testnet (`6styXkgQQfpLAMsdXUheLntaMGvmbMRSjVv7SmLB5d23`, [receipt](../programs/testimonial-v2/deployments/lez-testnet/RECEIPT.json)).

# Fungible tokens

Field shows fungible-token balances for public accounts and, from verified
synchronized private state, for private accounts. It does not sign or submit
token transactions in this release.

## What works

- **Add token.** From Assets, enter a token definition address. The core
  reads the definition, its program and the account's holding from the
  verified zone (`wallet_discover_token`). It accepts only the selected
  account of this wallet.
- **Private holdings.** For a private account the holding is read with
  LEZ Core `get_account_private` only while the private state is synchronized
  (no incomplete sync, within 2 blocks of the tip), checked before and after
  the read; otherwise the core refuses with `private_sync_stale` and no
  number is shown. Results carry `accountKind` and `holdingSource`
  (`private_state_synced` or `public_state`); the interface labels a private
  holding as read from synchronized private state, and the backend refuses a
  reply whose source does not match the account kind. A private holding is
  read-only: the transfer preflight refuses any account that is not public.
- **Tracked tokens.** Tracked tokens are saved per wallet and per account.
  Each entry records the zone it was found in, and is shown only while the
  core reports that same verified zone.
- **Balances.** A number appears only for a trusted token program and an
  initialized holding, so `0` means a verified zero. Every other case shows a
  reason instead of a number:
  - no holding for this account;
  - the account holds a different token;
  - the holding could not be verified;
  - untrusted program;
  - unavailable (a failed or inconsistent read).
- **Offline planning.** The holding initialization and transfer plans, the
  transfer preflight (`wallet_preflight_token_transfer`) and their codecs are
  covered by tests. They never reach the journal, signing or submission:
  `previewSupported` and `executionSupported` are always `false`, and there is
  no token transaction kind.

## Trusted token programs

A program is trusted only when `token-programs.json` lists it. That file sits
in the module's instance directory. It must be a regular file owned by the
current user, with mode `0600` or stricter. Its format:

```json
{"version": 1, "deployments": [
  {"zoneId": "<64 hex>", "programId": "<64 hex>",
   "loaderHeader": "<132 hex>", "abi": "actor_v04"}]}
```

If the file is missing or malformed, no program is trusted. Balances from an
untrusted program are never displayed.

## Why sends stay disabled

There are two separate blockers. Neither one makes the path impossible; the
path is untested on official Core.

- **Token program provenance (needs live read-only verification).** LEZ
  `3478211` builds in no fungible-token program; its built-in programs are
  bridge, clock, fee, sequencer_stake and system_upgrader. The token program
  from `logos-blockchain/lez-programs` `1a549ea9` is merged and deployed on
  LEZ v0.4.1. Its program loader header is mutable, so the live deployment
  must be checked read-only before Field records it.
- **Core authorization (official Core 0.8.1).** The API is there:
  `send_generic_public_transaction` and `send_program_deployment_transaction`.
  But 0.8.1 builds account mentions without the `authorizes` flag, so the
  wallet strips the holder's authorization and signature. A token transfer
  needs the holder's authorization, so it would revert in simulation. Upstream
  fixed this in `logos-execution-zone-module` `c4a403de` (PR #90), which is
  not in 0.8.1. The current testnet needs an official, compatible backport on
  Core 0.8.1 / LEZ `3478211`; Core 0.8.2 has no signed catalog package and
  pins LEZ `149cb75`, which breaks key derivation, proofs and storage.

The candidate's live transfer acceptance ran on a non-official Core build.
Sends need two things: the deployed program verified read-only on the live
zone and recorded for it; and an official Core 0.8.1-compatible build with
the authorization fix. Then the transfer path must be proven end to end: explicit
approval, an applied transfer, and a matching sender debit, recipient credit
and fee.

See [OFFICIAL_CORE_BLOCKERS.md](OFFICIAL_CORE_BLOCKERS.md).

## Transfer preview and receipts

A token Send review shows the effect in plain terms: asset name and
definition ID, the raw amount, the recipient, the program ID and whether that
program is verified for the zone. It also says token writes are unavailable
on official Core 0.8.1. A preview is not a transaction.

Receipt semantics shared by native and token transfers: **submitted** means
the sequencer accepted the transaction hash; **included** means it was seen
in a block, not that its effect succeeded. Inclusion alone establishes
neither gas used nor the actual fee; a verified execution receipt through
Field's adapter, when available, is the evidence, and the signed UI displays
Gas used separately from Estimated gas and Gas limit. For a payment to another wallet's private account,
neither means the recipient received it: the recipient must claim it in
Field's Inbox (see [Private Receive](PRIVATE_RECEIVE.md)); the standalone
Core 0.8.1 wrapper has no pending-receive call, so Field uses its adapter.
Token sends themselves remain unfinished and disabled, from both public and
private accounts.

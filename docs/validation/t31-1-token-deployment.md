# T31.1: Custom token deployment validation

Validated December 13, 2026, against live testnet state at block 16606.

## Scope

Establish whether a published custom token deployment on the LEZ testnet
matches its deployment record closely enough to be trusted locally by Field
for wallet-originated, software-signed public holding initialization
previews (T31.2).

Token transfers, faucet claims, minting, private token routes and token
submission remain outside this scope.

## Network

| Item | Value |
|---|---|
| Network | lez-testnet |
| Sequencer | https://testnet.lez.logos.co |
| Channel | 0404040404040404040404040404040404040404040404040404040404040404 |
| Zone | 52a0e23142834d7fd34215a14622015982d3c0b2e5c0252a74addf9bb6671bcb |

The zone is Field's reviewed pin (`zone_binding.h`, `kZonePins`): it was
verified from the L1 inscription of genesis block 1 and is recomputed as
SHA-256("/LEZ/v0.4/GenesisZone" || channel || genesis hash). The sequencer's
`getZoneId` answer can only refuse that pin, never establish it.

## Reference sources

| Item | Source |
|---|---|
| LEZ Core | 691c504d2d148b5759030aaf6c4b225725a64f8f |
| LEZ FFI | 54e5ce95be4845068a22d6fdeeaf1701cd45ae9b (LEZ v0.4.1 plus one core FFI commit) |
| Token implementation | logos-blockchain/lez-programs 1a549ea9, branch `refactor/lez-v0.4.x` (unmerged) |
| Deployment record | logos-blockchain/lez-programs c4a66918, `DEPLOYMENTS.md`, "Testnet (LEZ v0.4.1)" |

The pinned LEZ revisions contain no fungible token program. The token ABI
used by Field (`actor_v04`) comes from the unmerged lez-programs branch,
which targets LEZ v0.4.1. Its Borsh encodings match Field's codecs:

| Item | Encoding |
|---|---|
| Definition state | tag 0, name (u32 length + UTF-8), u128 supply, optional authority |
| Holding state | tag 1, definition id, u128 balance (49 bytes) |
| `InitializeHolding` | tag 1, definition id (33 bytes) |
| `Transfer` | tag 2, recipient id, u128 amount (49 bytes) |

Holding initialization is sent to the holder's token actor (signed, root
mention 0) and declares the definition actor (unsigned). Only the public
network fee is charged, in native TestToken, by the holder.

## Deployment

| Item | Value |
|---|---|
| Token program | FWX7CEBW3fkYDYgrJUVvuhDgEP1XEk7QmnVkAjAbaK2Y |
| Token program (hex) | d7938095a321baf0b3acfd5837434c0694e32afeb3a948f1725fe3215997d6c9 |
| Image ID | f55beffbaebed497c90ad487eab990d9d975987f37e215ec42418aa096536170 |
| Segments | JCeHghkjzg1r6kPVysQQPJiDedGUufyiD9WySsHhMWCi (98304), GaApAW1NFtHgVBWHskUhEny78shGhsmzbDy7msJtd1sk (98304), BijgzJKTq6hEaoEpzXVqr2DkKCfvpjZEa9iNeXwHFUef (28868) |
| Code size | 225476 bytes |
| Immutable | No |
| Token A definition | HmECYnR1VwgxM61FcoFPvx2JCF9MDx9jmYKapVx1VGb |
| Token A definition (hex) | 044b4d1cae0af8fc3ab2adf709be6159f40e01bd2ebb04ffd6befb509fc537a8 |
| Mint authority | Bm6y9B5wB1XR7wvEDWNTrqJDqyJexBQ2pmWsrekHzFPZ (faucet PDA) |

Loader header (LoaderEntry::Header: tag, image ID, first segment, immutable):

```
00f55beffbaebed497c90ad487eab990d9d975987f37e215ec42418aa096536170ff923a5a8db08c7fb2cfaa992708681aac22c719286f10a7a79bf213795ca85b00
```

## Live verification

A read-only script queried the sequencer with the pinned JSON-RPC contract
(`checkHealth`, `getSequencerStatus`, `getChannelId`, `getZoneId`,
`getLastBlockId`, `getAccount`; Base58 account ids; actor states as byte
arrays). At block 16606:

- the live channel and zone matched Field's pin;
- the program account's complete 66-byte loader header matched the
  published record byte for byte;
- the segment chain consisted of exactly the three published segments,
  with the published sizes and total code size;
- exactly one actor state on the Token A definition decoded as a token
  definition, under the published token program;
- the definition's name and mint authority matched the record;
- the published initial holding held Token A under the same program.

No wallet, key, transaction or registry write was involved.

## Local trust

Field marks a token program verified only when the triple
(zone, program, complete loader header) appears in `token-programs.json`
in its instance directory: a regular file, owned by the user, mode 0600,
at most 64 KiB, with exactly this schema:

```json
{
  "version": 1,
  "deployments": [
    {
      "zoneId": "52a0e23142834d7fd34215a14622015982d3c0b2e5c0252a74addf9bb6671bcb",
      "programId": "d7938095a321baf0b3acfd5837434c0694e32afeb3a948f1725fe3215997d6c9",
      "loaderHeader": "00f55beffbaebed497c90ad487eab990d9d975987f37e215ec42418aa096536170ff923a5a8db08c7fb2cfaa992708681aac22c719286f10a7a79bf213795ca85b00",
      "abi": "actor_v04"
    }
  ]
}
```

This entry was provisioned only in the disposable sandbox. It is not part
of the repository and is not shipped. With it, discovery reports "Program
matches trusted deployment registry."

## Evidence classification

| Evidence | Class |
|---|---|
| Zone pin | Verified independently of the sequencer (L1 inscription) |
| Loader header, segments, definition state | Sequencer-reported state, matched to the published record |
| Deployment record and token source | Published by a third party on an unmerged branch |
| Registry entry | Local trust configuration |
| Token name and supply | Unverified token metadata |

## Limitations

- Local registry trust is not cryptographic deployment verification. It
  records that the operator accepted this deployment after the checks
  above.
- The image ID has not been independently reproduced from source
  (a risc0 build of lez-programs 1a549ea9 or `spel program-info --verify`).
  The match shows that live state agrees with the published record, not
  that the deployed code is the published source.
- The deployment is mutable. The holder of its header key can replace the
  program. Field pins the complete header, so an upgrade fails closed at
  Field's checks, but an upgrade between Field's final check and inclusion
  would run the new code.
- Account reads come from the sequencer's RPC and carry no proof.
- The token ABI is outside the pinned LEZ revisions and comes from an
  unmerged branch.
- Definitions carry no decimals or symbol on chain. Field shows the
  definition's name as unverified metadata.

## T31.2 outcome

Holding initialization preview is enabled for trusted deployments
(`kTokenInitializationPreviewEnabled`); submission stays closed
(`kTokenInitializationSubmissionEnabled`).

- Preparation and fee review run independently of submission
  authorization. Review is a dry run behind the durable barrier; nothing is
  signed for submission or broadcast.
- Trusted deployment, owned public holder, uninitialized holding, zone,
  software signing and duplicate-request checks are preserved; review now
  rechecks the software signer.
- Generic transaction results must carry an empty `secrets` array. Any
  other value is redacted before the reply is classified, journaled or
  logged, and the review is refused. The UI receives only allowlisted fee
  fields.
- The preview requires a native public fee paid by the holder, with zero
  tip; no native amount is moved.
- No submission fee ceiling is approved for token initialization. The
  public-transfer ceiling (20000 base units) does not apply to it; previews
  are not bounded by any ceiling, so the live fee can be measured.
- The confirmation view shows the complete fee review in TestToken, marks
  it as a preview, and keeps confirmation unavailable.

The published initialization fee is about 0.000339720 TestToken. A
token-specific submission ceiling will be proposed only after the live fee
is measured with this preview.

## T31.2 live preview result

Native acceptance (December 13, 2026): Token A discovery and trusted
registry validation succeeded and `prepare_token_initialization` returned
`ok`, but `review_transfer` was refused with `fee_review_would_revert`.
Nothing was executed and wallet storage was unchanged.

Mechanism, from the pinned sources:

1. LEZ Core 691c504 `send_generic_public_transaction` builds each
   `FfiAccountMention` value-initialized and sets only `identity` and
   `program_account_id` (`src/lez_core_module.cpp`, `buildAccountMentions`).
   The pinned FFI's mention also has `bool authorizes`
   (`lez/core_ffi/core_ffi.h`, `FfiAccountMention`), which therefore is
   always `false`. LEZ Core never sets it, and its tests never check it.
2. The FFI converts a mention with `authorizes == false` through
   `without_authorization()` (`lez/core_ffi/src/wallet/types.rs:302-319`).
3. The wallet grants `Authority::Signer` only when the mention authorizes
   and the wallet holds the key (`lez/wallet/src/account_manager.rs:621-641`),
   so the holder's token actor receives no grant.
4. The token program's `initialize_holding` first asserts
   `input.is_authorized()` ("holding account must authorize its
   initialization"; lez-programs 1a549ea9 `programs/token/src/initialize_holding.rs`),
   and `is_authorized()` is `grants.contains(&receiver)`
   (`lee/state_machine/core/src/program/mod.rs:450`). The simulated run
   reverts.
5. The dry run reports the reason in `dry_run.revert_reason`
   (`lez/wallet/src/lib.rs`, `send_public`), and Field classifies any such
   reason as `fee_review_would_revert` (`fee_review.h`). The classification
   was correct; the reason was not surfaced.

Field's plan matches the upstream example (`docs/testnet-runbook.md`,
lez-programs `refactor/lez-v0.4.x`): root mention 0 is the holder's token
actor, signed; the definition's token actor is declared unsigned; the
message is `InitializeHolding { definition }` (tag 1 and 32 bytes, Borsh).
The upstream example pays the fee from a separate payer; Field pays it
from the holder, which the pinned wallet supports (`send_public`: a payer
that is one of the signing accounts).

This cannot be resolved in Field under the pinned dependencies. It needs a
LEZ Core change that sets `authorizes` for signing mentions, followed by a
reviewed pin update. Every holder-signed generic call, including token
transfers, is affected; native transfers are not.

Field changes made in response:

- The sanitized revert reason (printable ASCII, 64+ hex digit runs
  replaced, at most 200 characters) is returned with the refusal and
  shown in the token dialog.
- A refused token review releases its review context, so the same pending
  request can be reviewed again or cancelled without preparing another.

## Consent-based fees and token initialization submission

Field's fee policy no longer uses fee ceilings (see `docs/BASECAMP_SECURITY.md`,
"Transaction fees"). Holding initialization is eligible for execution through
the same master switch and isolated testnet submission authorization as
every other route (`kTokenInitializationSubmissionEnabled = true`), with no
token-specific fee ceiling. Token transfers stay closed.

Live preview evidence with the patched LEZ Core actor authorization (upstream
PR #90, commit `c4a403de2e8a9eb5b02e51890090b636740956d3`), which resolved
the simulated revert above:

| Figure | Value |
|---|---|
| Estimated fee | 337168 base units (0.000337168 TestToken) |
| Reviewed maximum fee | 683124 base units (0.000683124 TestToken) |
| Fee-state block | 16861 |

With these figures the holder needs a public balance of at least 683124 base
units (the maximum fee; no amount is moved). The pinned LEZ Core `691c504`
still has the authorization defect, so with the current dependency pins a
preview or submission reverts in simulation and is refused before anything
is sent; nothing in Field bypasses that simulation or sets `allow_revert`.

Execution re-verifies the trusted program, the uninitialized holding, the
zone, the software signer (never the Keycard account) and the empty
`secrets` of the generic result after the final dry run, and refuses on any
change. This build was not submitted live.

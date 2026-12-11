# LEZ Code: Experimental Reference Implementation v0

Status: independently reviewed research implementation.
Not an adopted protocol standard or production release.

## Proposal

https://github.com/logos-blockchain/logos-execution-zone/issues/1197

## Reference revisions

| Repository | Branch | Revision |
|---|---|---|
| logos-execution-zone | feat/lez-code | f94ca232c |
| logos-execution-zone-module | feat/lez-code-module | 55f19a5 |
| logos-execution-zone | compat/field-lez-code | dfb93c802 |
| logos-execution-zone-module | compat/field-lez-code-module | 780633d |
| field-wallet | research/lez-code-receive | 2bc2f05 |

The standalone codec specification is located at
lez/receive_codec/README.md in the Rust reference branch.

## Design

- Bech32m with explicit mainnet and testnet HRPs.
- Version 0, Schnorr key type 0, 32-byte commitment.
- Deterministic account identity from the initial key.
- Canonical 33-byte initial-key representation at the module boundary.
- Optional conversion to existing key-based bridge recipient metadata.
- No intended consensus changes.

## Validation

- 20 targeted Rust tests passed.
- External C consumer and native-library checks passed.
- Standalone Core: 82 unit tests passed.
- Compatibility Core: 89 unit tests passed.
- Cross-adapter regression vectors matched.
- Field backend and QML regression suites passed.
- Experimental Receive demonstrated in Basecamp.
- Independent Daybreak review completed.
- Both identified findings remediated and independently closed.

The final closure review was source-only.
Native FFI integration was not rerun after remediation.

## Open protocol questions

1. Identifier stability after admission and key rotation.
2. Bridge interoperability and explicit network context.
3. Network discrimination versus execution-zone binding.
4. Upstream crate ownership.
5. Independent wire representation versus upstream serialization.

The reference implementation favors explicit, versioned wire fields.
A full 32-byte zone identifier exceeds the conventional
90-character Bech32m limit.

## Limitations

- Field integration supports experimental testnet Receive only.
- LEZ Code Send is not implemented.
- The identifier does not authenticate its source.
- The identifier does not carry an execution-zone ID.
- Post-rotation runtime validation remains outstanding.
- Integration builds require explicit experimental dependency overrides.
- Hardened Receive has passed backend tests but has not been
  repackaged and demonstrated again in Basecamp.

## Independent review

Publication verdict: READY as an experimental reference implementation.

Closed findings:

- Medium: inconsistent initial-key representation across Core adapters.
  Corrective revision: 55f19a5.
- Low: insufficient Receive identifier integrity verification.
  Corrective revision: 2bc2f05.

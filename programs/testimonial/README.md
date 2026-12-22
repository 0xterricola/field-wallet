# Field Testimonial v1

A reference LEZ guest for LP-0021. The submission identifier is SHA-256 of
`LP-0021:github.com/0xterricola/field-wallet` (UTF-8, no newline). Each receiving
account can publish one immutable record per deployed instance. Only the
receiver's authorized root call is accepted. There are no outgoing calls,
asset movements or grants; the transaction still costs network fees.

The app uses a single selected public account as signer, payer and receiving
actor. The guest cannot distinguish public and private execution; only public
records on the canonical zone and designated deployment qualify as evidence.
One account is not proof of one person; independence and eligibility are
separate evaluation requirements.

## Wire format

Raw message and persisted actor state use identical bytes, in order:

| Field | Encoding |
| --- | --- |
| Version | u8 = 1 |
| Submission ID | 32 bytes, fixed |
| Publication timestamp | u64 little endian, Unix milliseconds |
| Text | u16 little endian length, 1–512 UTF-8 bytes |
| Username option | u8 0 (absent), or 1 followed by u16 length and 1–64 UTF-8 bytes |

Whitespace-only strings, control characters, bidi override/isolate characters,
invalid UTF-8, trailing bytes, unknown versions and IDs are rejected. Text is
not required to contain an English phrase; adoption evaluation still requires
that it identify Field Wallet. All text is public and immutable for this
program. UI must render it as plain text, never rich text.

The timestamp must be nonzero and allows inclusion only in the half-open
interval `[timestamp_ms, timestamp_ms + 3600000)`, enforced by the LEZ validity
window. The actual successful inclusion block timestamp, not the supplied
lower bound, is authoritative for monthly adoption evidence. The expiry
must be shown in review. Do not silently renew an expired signed intent.

## Build-only checkpoint

`bash programs/testimonial/build-guest.sh /absolute/new/output` runs the pure
Rust tests, clones official LEZ v0.4.1 into a disposable directory, inserts the
original guest into its example workspace, uses the upstream documented
RISC Zero Docker build, and records artifacts and SHA-256 digests. It does not
load a wallet, deploy or submit. Requires Rust, cargo-risczero and Docker.
The upstream lockfile must be unchanged. This is a first build, not yet
reproducibility evidence. A second independent build, image ID computation,
real sequencer acceptance, immutable deployment verification, approval effect
binding and the Basecamp SDK reference application are still required.

For an interrupted pre-artifact build, use `build-guest.sh OUTPUT --resume`.
This reuses the pinned checkout and checks guest sources and the upstream
lockfile. The disposable checkout's Cargo configuration enables Git CLI
fetching, single-threaded pack processing and two Cargo build jobs to reduce
peak memory use. The exact config is included in the artifact checksum list.
These settings do not change dependency versions. Python 3.11+ is required.

# Terricola publisher identity

Terricola uses the registered LNS name `terricola` on the official LEZ testnet.
The 2026-12-23 readback confirmed the public account
`CWTKd6J6w6ktmKAqFrcmPWqJgDtkt99f3gKnN4pfPsRt`, matching the Testimonial V2
registry author. The observed name expiry is 2027-12-23 23:33:05 UTC.
Reconfirm the name and owner at each release; testnet state can change.

Each catalog module declares `"author": "lns:terricola"` in its source metadata.
This is a claim, not proof. The dedicated v0.2.0 catalog release signing identity is distinct from the LNS name and earlier preview signing keys; its public fingerprint is `4E01 A993 CC37 B601`. LNS verification adds a separate named-publisher check. Follow
[the pinned registry app specification](https://github.com/jefdiesel/lez-program-registry/blob/v0.2.1/docs/APPS.md).

## Program provenance

Testimonial V2 is already deployed and registered at
`6styXkgQQfpLAMsdXUheLntaMGvmbMRSjVv7SmLB5d23`. Its program image is
`31d20c271b8328c6b22b59932c7ef2a1e1157e273a71d834e8764b0e2a2ad6c5`.
Its registered source remains commit `55c1042514e3f89b76aebdd8a760368fd24259d3`.
On 2026-12-23, the existing entry was updated to revision 2 with label
`lns:terricola` in block 28338. The immutable image, registered source and IDL
were unchanged. The label remains unproven by the registry itself; the LNS
owner was independently matched to the program author. Do not redeploy or
repeat the update. A
registry label is still a claim unless independently bound to the proven author;
the live IDL, locally reproduced image and publisher verification are different
checks. No new source verification is implied by identity registration.

## Package attestation sequence

The current catalog workflow signs each complete two-platform package in a protected publish job. All four v0.2.0 packages are already published. Use exactly those signed LGX files, not a local acceptance build. This section is a separate attestation procedure, not evidence that each package currently has a verified LNS record.
Confirm that all four manifests name `lns:terricola`, and compare the exact catalog reference used for any existing attestation.
The current user-facing descriptor is
`https://terricola.wei.limo/logos-catalog.json`; the direct GitHub descriptor
remains available. Do not silently change the bound catalog reference or
repeat existing confirmed records.

Run the pinned read-only package recorder (no wallet access or upload needed):

```sh
CATALOG=https://raw.githubusercontent.com/0xterricola/terricola-modules/main/logos-repo.json
PROGRAM=6styXkgQQfpLAMsdXUheLntaMGvmbMRSjVv7SmLB5d23
lezreg --network testnet app record /reviewed/field_wallet.lgx --catalog "$CATALOG"
lezreg --network testnet app record /reviewed/field_wallet_ui.lgx --catalog "$CATALOG"
lezreg --network testnet app record /reviewed/testimonial.lgx --catalog "$CATALOG" --program "$PROGRAM"
lezreg --network testnet app record /reviewed/testimonial_ui.lgx --catalog "$CATALOG" --program "$PROGRAM"
```

These are four separate records: `app.field_wallet`, `app.field_wallet_ui`,
`app.testimonial`, `app.testimonial_ui`. Review the generated name, module,
version, root, file digest and manifest digest against the signed package set.
The recorder refuses a package that doesn't satisfy the canonical LGX layout;
do not bypass its rejection or repack a release after attestation.

The name holder must separately authorize the generated `names set-text`
operations on the correct testnet, using the existing name-owner wallet and
reviewing fees. No CI job or offline signing script holds the name's wallet
credentials. Do not rerun a timed-out write until chain readback settles it.
Do not advertise an app record as available until the catalog contains the
exact named package. Storage download CIDs can be added if an exact package is
already stored; no upload is required for the catalog route.

## Verification and discovery

After publication, fetch the catalog's exact release files and run
`lezreg --network testnet app verify <file.lgx>` on each. Repeat for the
actual installed module directories in a safe Basecamp profile. Only a
`verified` verdict is full publisher verification. `files_verified` is
partial and must not be presented as verified. Confirm that
`lezreg --network testnet app show terricola` lists the four expected records
and the Testimonial program link. If a unified registry listing is wanted,
review the pinned `lezreg add` dry-run for the Field Wallet app-only listing
using the actual final package, catalog and commit. Do not create another
Testimonial program registration; discovery listing is separate from attestations.

A registry match, a verified LNS package publisher, source reproduction, and
permission to execute a transaction are independent. Field's generic review
must bind verification to the host-reported installed caller and the verified
package, not a self-reported author or module string. When evidence is absent,
stale, mismatched or unavailable, display that state instead of a badge.
Never infer execution authorization from this publisher identity.

## Runtime availability in Field 0.2.0

The permission screen identifies the requesting module/instance from Logos's
authenticated caller context. It does **not** authenticate the installed
package's publisher. Field's connection and transaction review, including
transfers adopted into Send, therefore show `Publisher verification:
unavailable`. An app's own author, display name or verification claims,
a program registration, and a matching IDL cannot change that status. App
permissions and execution gates are independent and unchanged.

Do not enable a verified badge via the v0.2.1 module alone:

- [The pinned module's `verify_app`](https://github.com/jefdiesel/lez-program-registry/blob/v0.2.1/module/rust-lib/src/lib.rs#L1523-L1529)
  uses a configured or default Basecamp data directory and a module name.
  [Its lookup](https://github.com/jefdiesel/lez-program-registry/blob/v0.2.1/module/rust-lib/src/lib.rs#L1386-L1411)
  selects the first matching `modules/` or `plugins/` directory, not a
  package root authenticated by the host for this live caller. A non-default
  Basecamp profile, duplicate install, embedded module, or reload can make
  that distinction relevant. `verify_package` is restricted to the registry
  browser or host and a caller-supplied path is not evidence of origin.
- [The v0.2.1 cache](https://github.com/jefdiesel/lez-program-registry/blob/v0.2.1/module/rust-lib/src/lib.rs#L1160-L1186)
  is indexed by module name and recomputed file root for five minutes. The
  manifest digest and version are not in the key, and cache lookup precedes
  the root consistency check. Because the manifest is not root-covered,
  a manifest-only change can reuse an earlier verdict that ought not apply.
- The installed official Basecamp 0.4.2 has no `program_registry` module,
  and the installed Names 0.24.3 interface does not expose this verifier.
  The v0.2.1 integration docs list a Linux-only release of the current
  testnet-capable registry module. Field must not add a mandatory
  separately catalogued wallet or unofficial plugin as a silent dependency.

A subsequent supported runtime must expose an authenticated live-caller
package identity (module, instance/generation, resolved installed path or
digest), bind it to the same current installation/zone, and verify its actual
files, manifest digest/version and current LNS record on the official pinned
testnet. Verification must refuse ambiguity, missing evidence, changed
installation, changed network or expired name and must never treat a
files-only match as full verification. The verifier's cache must bind the full
package identity and LNS/network/trust context, or be disabled for approval
review. Show the publisher only for an exact `verified` result; separate
unclaimed, mismatch, partial and unavailable statuses without passing them
off as verified. Reject late replies after wallet/zone/request changes.
These display results are not grants; request review remains necessary.

# Installed app journeys (development-only, isolated reviewer)

The app-specific journeys complement the package smoke suite and loopback fixture
procedures in [BASECAMP_JOURNEYS.md](BASECAMP_JOURNEYS.md) and
[BASECAMP_LOOPBACK_FIXTURE.md](BASECAMP_LOOPBACK_FIXTURE.md). Keep each run in a
new owner-only directory, with a unique inspector port and HOME/profile. Do not
run with a real wallet or signed release workflow. Do not click any transaction
execution / confirm control. The fixtures contain disposable passwords; never
print these or copy them to the clipboard.

## Testimonial: official testnet review only
Testimonial's actual V2 program is bound to the official testnet zone. The
ordinary release Field and LEZ Core modules are used here, not a modified
registry, fake zone, or local devnet Core. The following helper creates a new
random, unfunded public account with the already built official pinned CLI. It
does not import, fund, sign, deploy, submit, or publish:

```
python3 scripts/journeys/prepare-testnet-review-fixture.py \
  --lez-checkout /path/to/pinned-lez --out /absolute/new/review-run
```

Stage the ordinary four release archives and official Core package with the
existing stage-profile.py into review-run/package-profile. Configure the pinned
inspector kit's HEADLESS_ROOT=review-run/headless, RUN=field-journey-UNIQUE,
PROFILE=review-run/package-profile, appropriate BIN and framework, OFFSCREEN=1,
a fresh PORT and empty config. Check the isolation snapshot and localhost-only
inspector as documented. Start, open Field, and stop; stage wallet files with:

```
python3 scripts/journeys/stage-testnet-review-wallet.py \
  --fixture-run /absolute/new/review-run --run field-journey-UNIQUE
```

Restart with FIELD_WALLET_V04_DISPOSABLE_ROOT set to the newly staged default
Core wallet directory. Click the displayed Unlock wallet action. The helper
unlock-isolated-review.mjs reads only the generated fixture password from its
owner-only file and drives the visible unlock controls (set QML_INSPECTOR_HOST
to literal 127.0.0.1 and QML_INSPECTOR_PORT to the verified local listener).
Render the fixed journey template from generated fixture metadata:

```
python3 scripts/journeys/render-app-fixture-journey.py \
  --fixture-run /absolute/new/review-run --kind testimonial \
  --out /absolute/new/review-run/testimonial-connected.journey
```

Use the kit's journey.mjs on the rendered file. All actions are local except
read-only official chain/registry lookups; they approve app permissions, inspect
a review-only proposal, check the registry, and reject it. On failure after a
proposal is made, do not rerun the proposal step; inspect the same request and
retry the IDL check or reject it through the UI. A registry failure is a failed
or incomplete decoded review, not proof that the registered IDL was attached.

An ordinary release Core opened on a disposable loopback wallet must refuse the
Testimonial connection context. testimonial-zone-refusal.journey checks this
separately; it is not a substitute for successful official testnet review.

## Native Routes probe
Build the noncatalogued probe pair from the exact source revision and verify its
archives with lgx and check-lgx.sh. Stage the four release/fixture packages
according to the loopback fixture documentation, using the explicitly nonrelease
devnet-all-routes Field Core package in place of ordinary Field Core. Then add
the two verified probe packages to the new package-only profile:

```
python3 scripts/journeys/stage-native-probe.py /path/to/probe-packages /path/to/new-profile
```

Use a fresh standalone loopback fixture with the two genesis-funded public
accounts and a separate unfunded owned private account. Stage only that fixture,
restart, verify the exact local chain and unlock, and render the fixed native
template (same renderer with --kind native). This scope exercises explicit public
permission, separate private-account consent, proposal adoption into Send,
saving a draft, and cancellation. It must not execute or fund any transfer.
The native probe is never included in a catalog release.

No evidence from the two earlier package-only smoke journeys proves these
connected flows. Keep individual actual journey result.json artifacts and close
the inspector, stop loopback supervisors and check isolation after every phase.

### Dec 24 isolated execution evidence
Source cea130b (exact signed tree 857c2977), four ordinary package checksums
verified. Fresh synthetic testnet fixture generation and actual visible
unlock controls passed. Testimonial Connect and account-specific public
permission review passed. Early test attempts exposed a transient modal
closure after switching the Field sidebar, a process disconnect, and a
fixture assumption: the wallet CLI produces a default public account plus
the specifically named account. The renderer and permission-selection
assertion now select the intended named account by its exact shortened
canonical address. Corrected run passed both connection and one synthetic V2
proposal, with Field showing the 80-byte Program request and Sending disabled.
After restart, reopening the same original program request, Check Registry,
visible decoded fields containing the exact synthetic testimonial text, and
Reject all passed in actual Basecamp (testimonial-review-existing, 3.4s;
three passing named checks). Sending remained disabled before and after
registry review. This establishes review-only registry-backed decoding, not
a verified build, publisher identity, on-chain execution, or publication.
The app's post-rejection refresh was not rerun after restart.

The Native Routes pair was separately built and passed archive/package
verification. A new verified local genesis-funded fixture was provisioned,
staged and unlocked in actual Basecamp. Public scoped permission review and
separate private-account consent assertions passed. The probe exposed one
public account and no private account before separate consent. An initial
test grant was a different owned synthetic private account: the pinned CLI
created both default and explicitly named private accounts. Independent
pinned CLI inventory confirmed the exact granted ID was owned. Corrected
same-session test explicitly verified the intended public and private
account button's shortened canonical address and observed the exact grant
IDs. It made exactly one local public transfer proposal, which reached the
Requests indicator and review. After restart, the persisted original request
was reopened, its app and amount asserted, and Review in Send adoption,
locked exact recipient and amount, Continue preparation and Save for later
passed. The actual Drafts view showed original app/request attribution and
exact amount/destination. After another restart the Drafts indicator did not
initially reflect the persisted draft; opening Drafts refreshed its
inventory. The continuation opened View Drafts, asserted exact original
attribution/recipient/amount, clicked Cancel draft / Confirm cancellation
and verified the draft card disappeared (native-cancel-refresh, 0.7s).
No transactions were executed, signed or submitted. Native loopback
supervisor and both inspector instances stopped; isolation checks passed.

The initial combined scripts failed at several expected intermediate versus
direct modal selectors; the individual named continuation checks above
establish actual outcomes. Corrected monolithic journeys have not been rerun
start to finish. The optional ordinary-release loopback Testimonial connection
refusal template was not executed. Syntax checks passed for all helpers.

Use renderer --kind native-review only for the original known pending local
synthetic request after restart, and --kind native-cancel only for the known
unsent adopted draft. testimonial-review-existing.journey likewise reopens
only the original synthetic Testimonial request. These continuations never
connect or propose again. The full journeys exercise the same phases in one
session. If the interface opens the review directly rather than the small
summary popup, continue the known original request using the corresponding
direct template (do not send a duplicate proposal).

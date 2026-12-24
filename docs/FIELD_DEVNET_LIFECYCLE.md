# Field-level foreign-recipient lifecycle on a disposable chain

This is acceptance evidence that Field itself can send to another user's private account by receive keys, and deshield to another user's public account. Everything runs on a sequencer you start on `127.0.0.1`, in a disposable Basecamp profile. It is not a release, not public-testnet evidence, and never packaged.

| Part | What it is |
| --- | --- |
| Sender | Field, with the `devnet-all-routes-lgx-portable` Core (built with `FIELD_WALLET_LOCAL_DEVNET` and `FIELD_WALLET_LOCAL_DEVNET_ALL_ROUTES`). It has every wallet-owned native route, including the shielding preparation and the unproven dry-run fee review. Wallet create, restore, switch and zone binding stay refused, and `check-lgx.sh` refuses the plugin. |
| Recipient | The official LEZ wallet CLI at `3478211`. Official Core 0.8.1 has no pending-receive call, so a Field recipient cannot receive yet. |
| Chain | A standalone sequencer in `RISC0_DEV_MODE` (proofs skipped) on `127.0.0.1`, started by `scripts/e2e/field-devnet-lifecycle.py setup`. |

## Steps

1. Run `field-devnet-lifecycle.py setup --lez-checkout <clean LEZ at 3478211>`. It prints:
   - the Basecamp environment: `FIELD_WALLET_DEVNET_SEQUENCER`, `_CHANNEL_ID`, `_GENESIS_HASH`, `FIELD_WALLET_V04_DISPOSABLE_ROOT` and `RISC0_DEV_MODE`;
   - the paths of the fixture wallet files and its disposable password file;
   - the recipient's receive-keys file (public keys only), plus an incomplete copy of it for the refusal check;
   - the foreign public recipient.
2. Launch Basecamp with that environment, using `scripts/basecamp/sandbox.sh` and a new sandbox. Install the devnet-all-routes `field_wallet` and the ordinary `field_wallet_ui` there. In Field, choose **Open wallet files**: the fixture's `config.json` and `storage.json`, plus the password from its file. Field's status must report the devnet build and a verified devnet zone. Stop on any `devnet_*` refusal.
3. In Field, run these checks:
   1. Paste the incomplete keys. They are refused at the input, and nothing is prepared.
   2. Send **Public → Private** with the full keys. Review the fee and confirm.
   3. Create a private account and shield into it. Then send **Private → Private** with the keys.
   4. From the private account, send to the foreign public recipient. This is deshielding to another user's account.
4. Run `field-devnet-lifecycle.py observe --work DIR --field-request ID:OUTCOME ...`. This step is read-only:
   - the recipient has one pending message per foreign private send;
   - its private balance is unchanged, because submission is not receipt;
   - the foreign public account is credited without any action from the recipient.
5. Run `field-devnet-lifecycle.py receive --work DIR --expect A,B`. The recipient's wallet receives each message once. The script checks that each credit is exact, and that a second receive is refused and credits nothing.
6. Run `field-devnet-lifecycle.py stop --work DIR`. This stops the sequencer; the folder is kept.

The receipts keep three kinds of evidence apart:
- the submission outcomes that Field reported;
- the recipient receipts measured with the LEZ CLI;
- the fact that proofs were skipped.

The CLI devnet package built and ran on macOS; the Basecamp profile and module-host path still require separate GUI acceptance.

## Automated: every native route through the Field CLI (CK4)

`scripts/e2e/field-devnet-all-routes.py` runs the whole lifecycle without
Basecamp. Field is the sender, through the Field CLI built against the
devnet-all-routes Core:

```sh
nix build "path:$PWD?dir=modules/field_wallet_ui#cli-devnet-all-routes" \
  --override-input field_wallet "path:$PWD?dir=modules/field_wallet" \
  --no-write-lock-file --no-update-lock-file --print-out-paths --no-link
python3 scripts/e2e/field-devnet-all-routes.py \
  --lez-checkout <clean LEZ at 3478211> --cli-devnet-all-routes <out path>
```

Funding: the genesis-funded public account P1 pays every public fee and funds the private
senders: R2 credits Q1 and a funding shield (F2) credits Q2. Each gets its routes' amounts plus
a full private reserve budget per route (`PRIVATE_RESERVE_BUDGET`, 50,000,000; R3's reviewed
reserve was 5,170,328). A surplus is never counted on. A review whose reserve exceeds the budget
stops the run before anything is approved. An earlier run stopped at R3 with
`insufficient_balance_for_fee`, because Q1 held only R2's 9,000.

The recipient's receipts (R6, R7) also pay a privacy-preserving fee. Before R6 the harness
creates an owned private fee payer in the disposable recipient wallet and shields
`2 × RECEIPT_RESERVE_BUDGET` (100,000,000) into it from the recipient's funded public account.
Both receipts then run with `wallet --fee-payer Private/<payer> pending receive`. The payer's
debit is checked separately (more than 0, at most the budget); the receiving account's credit
stays exact; a refused second receive charges nothing. Without a named payer the official CLI
chose the empty receiving account, and R6's receipt failed (reserve 5,170,328).

Each payment is identified as the single pending message its route published. The harness
compares the recipient's `pending list` (position, to, from, programs, size) before and after
the route, never by counting, because the list can also hold receipt-fee refund publications. In
this fixture only, receipts also pass `--refund-to <recipient public account>`. Pinned LEZ then
sends the fee refund publicly instead of publishing it to the payer's alias, and the refund is
checked as its own public credit (between 0 and the payer's debit). If the CLI refuses that
option with no effect, the receipt runs once without it, and the refund publication is counted
separately, never as a payment. Every R6/R7 stop prints the before, after and receipt pending
metadata. The previous run stopped before R7's receipt with "expected exactly one pending
message"; the exact count wasn't logged.

The script provisions a disposable chain and a fixture with Field accounts P1
and P2 (public) and Q1 and Q2 (private). Accounts are created with the official
LEZ CLI before Field opens the wallet. The recipient's LEZ CLI wallet holds
F_pub and F_priv. The script then runs seven routes through Field: R1
public→public, R2 public→own private, R3 own private→own private, R4 own
private→own public, R5 own private→admitted foreign public, R6
public→foreign private and R7 own private→foreign private.

Each route goes through `send`, `approve` once, and `poll` until inclusion. The
script then checks:

- the recipient's credit equals the amount exactly;
- the sender's debit is at least the amount, and at most the amount plus the
  approved maximum (public fee), or the private budget recorded by the
  fixture (not an enforceable private fee cap); the private fee may be
  repriced after review;
- a second `approve` is refused and nothing changes.

For R6 and R7 it also checks:

- one pending message arrives;
- nothing is credited before the recipient's `pending receive`;
- the credit is exact after receipt;
- a second receive is refused.

Incomplete keys must be refused before anything is prepared.

The [December 23 run record](validation/2026-12-23-native-send-loopback.md) records all seven passing on the revised unsigned-fee flow. The JSON receipt is labelled REAL EXECUTION (disposable loopback chain,
RISC0_DEV_MODE, proofs skipped; not public testnet).
`scripts/e2e/tests/test_field_devnet_all_routes.py` tests only the harness's own
checks, against a simulated ledger. That is mock evidence.

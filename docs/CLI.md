# Field Wallet CLI

The Field CLI is a development/acceptance harness, not a catalog module or
standalone consumer release. It is a headless host for the same Field Wallet UI
backend and uses its authenticated module credential and the official LEZ
0.4.1 ABI. It does not install a competing `lez_core` module. The ordinary
adapter build is still release-gated; use the [explicit loopback demo](CLI_DEVNET_DEMO.md)
for isolated development tests.
It exposes wallet status, wallet listing, accounts, balance, public receive address, request journal and zone
inspection plus approval-gated TestToken sends on every supported native route
(public, shielding, private, deshielding and foreign private by receive keys).
It does not create wallets or accounts, receive private payments, or change the
zone binding.

From the repository root, build and show help:

    nix build "path:$PWD?dir=modules/field_wallet_ui#cli" --no-update-lock-file --no-write-lock-file
    ./result/bin/field-wallet-cli --help

Use a fresh owner-only session (never an existing Basecamp profile):

    session="$(mktemp -d)"
    ./result/bin/field-wallet-cli --session "$session" status

Each command prints exactly one JSON document on stdout, so
`... status | jq .` works. Host, module and library diagnostics, including
the module processes' own output that the host relays, go to stderr. `--help`
prints its text on stdout.

For inspection of an existing disposable wallet only, use the same Field-owned
instance wallet root inside the dedicated session (the CLI's `wallets` output
provides those discovered paths). A public-testnet adapter does not open an
external legacy wallet in place. The explicit loopback fixture has its own
observed disposable-root gate. Never point either mode at an active Basecamp
vault. Place the password in a regular owner-only file and use host options
before the command:

    ./result/bin/field-wallet-cli --session "$session" \
      --wallet-config /path/to/config.json --wallet-storage /path/to/storage.json \
      --password-file /path/to/owner-only-password-file accounts

Use \`balance ACCOUNT_ID\` to select an owned account for this inspection.
\`zone\` inspects the binding and cannot change it. \`wallets\` may include local
paths and names, so do not publish its output. It lists labels only: no wallet's
account address is listed, open or locked. It also reports
\`sharedWalletState\` (\`absent\`, \`available\` or \`incomplete\`) and refuses
with \`wallet_discovery_failed\` when the inventory cannot be verified, rather
than listing nothing. Opening a wallet uses the same
backend checks and synchronization as the UI. Keep its files and password
separate from the release/test evidence.

- `receive [ACCOUNT_ID]` shows the public address of an owned public account
  (the selected account if omitted). It does not change account selection,
  expose an initial public key, or create or fund an account.
- `history` reads the open wallet's saved transaction requests without polling
  or submitting them. An empty `requests` array means the journal read
  succeeded and found no entries. An unavailable journal or timed-out read
  reports an error, not an empty history. This is Field's request journal,
  not full chain activity or proof of payment.

The focused command-layer smoke uses a stubbed Field Core behind a real Qt
Remote Objects backend; it does not open a real wallet or make a transaction.

## Public TestToken sends (testnet)

Use a dedicated owner-only CLI session and an existing disposable test wallet.
Review and approval must use the same session and wallet. Keep credentials out
of command arguments, terminal logs and shared evidence.

```text
send --from PUBLIC_ID --to PUBLIC_ID --amount BASE_UNITS [--fee-buffer PERCENT | --max-fee BASE_UNITS]
approve REQUEST_ID --accept-max-charge BASE_UNITS
poll REQUEST_ID
```

Use 64-character hexadecimal public account IDs and positive whole base-unit
amounts.

- `send` prepares the request and shows unsigned review terms. Exit 2 with
  `approval_required` is expected; nothing was submitted. The network fee
  quote requires two distinct admitted public accounts in the verified zone.
  The default buffer is 10%; choose another whole percentage or an exact
  maximum that covers the same verified reserve. Review the amount, payer,
  network reserve and maximum fee.
- `approve` requires the exact maximum shown at review. The CLI checks the saved
  request and its fee terms before dispatching once. A submitted transaction
  hash does not mean the transfer was included.
- `poll` only checks status. An unknown outcome is not permission to resend.
  Keep the session and use the original request ID to reconcile.

## Every other supported native route (CK4)

```text
send --from ACCOUNT_ID --to ACCOUNT_ID --amount BASE_UNITS
send --from ACCOUNT_ID --to-keys FILE --amount BASE_UNITS
approve REQUEST_ID --accept-max-charge BASE_UNITS   (public fee)
approve REQUEST_ID --accept-reserve BASE_UNITS      (private sender)
```

| From | To | Route | Fee you accept |
| --- | --- | --- | --- |
| public | your private account | shielding | `--accept-max-charge` (public maximum) |
| public | `--to-keys` another user's private account | foreign shielding | `--accept-max-charge` |
| your private | your private account | private transfer | `--accept-reserve` |
| your private | your or another user's admitted public account | deshielding | `--accept-reserve` |
| your private | `--to-keys` another user's private account | foreign private | `--accept-reserve` |

- These routes run an unsigned, unproven dry-run fee review and write a local
  review receipt (exit 2, `approval_required`, with `approveWith`). A public
  sender can choose a whole-number `--fee-buffer PERCENT` (default 10%).
  Private-funded routes show a reserve, not a maximum; no buffer applies.
- `--to-keys FILE`: a small regular file with the recipient's PUBLIC receive
  keys, two lines (nullifier public key, then viewing public key). Incomplete
  or malformed keys are refused (`recipient_keys_invalid`) before anything is
  prepared. The result reports `recipientReceipt: pending_recipient_receive`:
  the recipient's wallet must receive the payment; submission is not receipt.
  This CLI cannot receive private payments; receiving is a wallet-only
  Inbox claim in Basecamp (see docs/PRIVATE_RECEIVE.md). The standalone
  Core 0.8.1 wrapper has no pending-receive call; Field uses its adapter.
- `approve` takes the flag that names what you accept: a public maximum, or a
  private fee reserve (LEZ re-prices it at submission and may refund surplus
  privately; refunds are not guaranteed and the reserve is not a maximum). It must equal the recorded review. Approval
  runs a fresh dry run first; if the fee changed, nothing is sent
  (`fee_changed_review_again`) and the new terms are recorded for an explicit
  new approval. One dispatch per request: a second `approve` is refused
  (`approval_already_attempted`); an unknown outcome is never resent.
- A private sender's state must complete a verified, account- and zone-bound sync before preparation, approval and
  `balance` (which reports `privateStateSynced`). The CLI waits within its bounded command timeout, including delayed zone verification and partial history catch-up; an incomplete, failed or stale scope does not report fresh balances or proceed to review/approval.

Tokens, program calls and Testimonial are outside this CLI. Focused mock-IPC
tests cover every route; the real Field-level lifecycle of every route on a
disposable sequencer is `scripts/e2e/field-devnet-all-routes.py` with the
`cli-devnet-all-routes` package (`docs/FIELD_DEVNET_LIFECYCLE.md`).

# Field Wallet CLI

The Apple-silicon macOS CLI is a headless host for the same Field Wallet UI
backend. It uses the existing module credential and official LEZ Core pin.
It exposes wallet status, wallet listing, accounts, balance, public receive address, request journal and zone
inspection plus approval-gated public TestToken sends. It does not create
wallets or accounts or change the zone binding.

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

For inspection of an existing disposable wallet only, place the password in a
regular owner-only file and use host options before the command:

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
send --from PUBLIC_ID --to PUBLIC_ID --amount BASE_UNITS --max-fee BASE_UNITS
approve REQUEST_ID --accept-max-charge BASE_UNITS
poll REQUEST_ID
```

Use 64-character hexadecimal public account IDs and positive whole base-unit
amounts.

- `send` prepares the request and shows unsigned review terms. Exit 2 with
  `approval_required` is expected; nothing was submitted. The network fee
  estimate is unavailable. Review the amount, payer and maximum fee.
- `approve` requires the exact maximum shown at review. The CLI checks the saved
  request and its fee terms before dispatching once. A submitted transaction
  hash does not mean the transfer was included.
- `poll` only checks status. An unknown outcome is not permission to resend.
  Keep the session and use the original request ID to reconcile.

Private routes, public tokens and Testimonial are outside this CLI flow.
Focused mock-IPC tests cover the approval path. A real disposable-sequencer
acceptance run is separate.

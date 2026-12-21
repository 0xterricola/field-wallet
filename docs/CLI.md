# Field Wallet inspection CLI

The Apple-silicon macOS CLI is a headless host for the same Field Wallet UI
backend. It uses the existing module credential and official LEZ Core pin.
It exposes wallet status, wallet listing, accounts, balance and zone
inspection. It does not create wallets or accounts, prepare or sign a
transaction, approve it, bind a zone, or submit anything.

From the repository root, build and show help:

    nix build "path:$PWD?dir=modules/field_wallet_ui#cli" --no-update-lock-file --no-write-lock-file
    ./result/bin/field-wallet-cli --help

Use a fresh owner-only session (never an existing Basecamp profile):

    session="$(mktemp -d)"
    ./result/bin/field-wallet-cli --session "$session" status

For inspection of an existing disposable wallet only, place the password in a
regular owner-only file and use host options before the command:

    ./result/bin/field-wallet-cli --session "$session" \
      --wallet-config /path/to/config.json --wallet-storage /path/to/storage.json \
      --password-file /path/to/owner-only-password-file accounts

Use \`balance ACCOUNT_ID\` to select an owned account for this inspection.
\`zone\` inspects the binding and cannot change it. \`wallets\` may include local
paths and names, so do not publish its output. Opening a wallet uses the same
backend checks and synchronization as the UI. Keep its files and password
separate from the release/test evidence.

The focused command-layer smoke uses a stubbed Field Core behind a real Qt
Remote Objects backend; it does not open a real wallet or make a transaction.

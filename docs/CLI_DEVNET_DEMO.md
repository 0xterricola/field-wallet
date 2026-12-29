# Field CLI devnet demo: one Public Send on a disposable loopback chain

A reproducible demo of Field's approval-gated Public Send, from a clean
checkout, against a sequencer you run yourself on `127.0.0.1`. It is not a
release, not a hosted testnet tool, and not public-testnet evidence. Nothing
here is published or catalogued.

What it uses and what it refuses:

| | |
|---|---|
| Field Core | the separate loopback all-routes build (`devnet-all-routes-lgx-portable`), never an ordinary package |
| CLI | `field_wallet_ui#cli-devnet-all-routes` (Apple silicon), marked `share/FIELD_WALLET_LOCAL_DEVNET` with its evaluated pins |
| Official pins | LEZ Core `6f12c2528ac9c113fbc40853dcde10f4eb12dbb2`, LEZ `347821138182b9daf09b5a8472ef003d959f51b2`, unchanged |
| Route | Public Send only: unsigned review at your maximum, one explicit approval, no retry |
| Scope | This demo exercises only Public Send; the separate all-routes harness exercises the other native routes. Wallet create/restore/switch, Keycard and zone binding are not part of the demo. |

## 1. Build from a clean checkout

On an Apple silicon Mac with Nix, in a fresh clone (no local changes, lock
files untouched):

    git clone https://github.com/0xterricola/field-wallet.git field-devnet-demo
    cd field-devnet-demo
    nix build "path:$PWD?dir=modules/field_wallet_ui#cli-devnet-all-routes" \
      --override-input field_wallet "path:$PWD?dir=modules/field_wallet" \
      --no-write-lock-file --no-update-lock-file --print-build-logs \
      --print-out-paths --no-link

The output path is `CLI_DEVNET` below. Check it before use:

- `share/FIELD_WALLET_LOCAL_DEVNET` holds `devnet` and a newline, and
  `share/FIELD_WALLET_DEVNET_ALL_ROUTES` holds `all-routes` and a newline, and
  `share/FIELD_WALLET_DEVNET_PINS.json` holds exactly the two reviewed pins.
  Evaluation fails if the locked inputs differ from them.
- The ordinary `#cli`, built from the same tree, contains neither file, and
  its Field plugin contains none of the devnet markers.
- `scripts/basecamp/check-lgx.sh` refuses the devnet Field plugin whatever it
  is named; `scripts/release/verify-signed-lgx.sh` never catalogues it.

## 2. Provision a disposable fixture (outside this repository)

The CLI cannot create or fund wallets, and the devnet build refuses wallet
creation, restore and zone binding. Provision the fixture with reviewed
official tooling, separately:

1. A standalone LEZ sequencer from official LEZ at the pin above, listening
   only on `127.0.0.1`. Not a shared testnet, not a personal session.
2. A fresh folder, mode `0700`, owned by you, containing only disposable
   data, each file `0600`, owned by you, a single regular file (no symlinks,
   no hard links):
   - `.field-wallet-v04-disposable`: exactly `field-wallet-v04-disposable`,
     no newline;
   - `config.json`: a LEZ v0.4.1 wallet config with
     `sequencer.sequencer_addr` set to the exact `http://127.0.0.1:PORT` and
     `zone_id` set to the chain's zone;
   - `storage.json`: that wallet, holding two public accounts that are both
     already funded on this chain;
   - `password`: its storage password;
   - `fixture.json`: `network` (`lez-local-devnet`), `coreRev`, `lezRev`,
     `sequencer`, lowercase-hex `channelId`, `genesisHash`, `zoneId`
     (derived from the two), `senderId` and `recipientId`. No key, password
     or recovery phrase.

No first credit, private account, token or Testimonial operation is part of
this demo.

## 3. What Field checks itself

The devnet Core takes the expected chain from the driver's environment
(`FIELD_WALLET_DEVNET_SEQUENCER`, `_CHANNEL_ID`, `_GENESIS_HASH`) but treats it
only as an expectation. At wallet open and before every submission decision
(entry, durable barrier, submission) it:

- requires `FIELD_WALLET_V04_DISPOSABLE_ROOT` to be the owner-only root above,
  and both wallet files to be owner-only single regular files inside it,
  before any path reaches LEZ Core;
- reads `getChannelId`, `getBlock(1)` and `getZoneId` itself over a direct
  connection to `127.0.0.1:PORT` (no name lookup, proxy or redirect),
  recomputes block 1's hash from its bytes, and requires the channel,
  genesis, derived zone, reported zone, the wallet's `zone_id` and its
  endpoint to agree;
- requires LEZ Core's loaded endpoint to be that same origin.

Any difference refuses with a `devnet_*` code; nothing falls back to a
testnet pin or endpoint. The driver repeats the observation independently
(`scripts/demo/devnet_fixture.py`) before the first CLI call and again
immediately before the single approval.

## 4. Run once, with explicit consent

Only after the package and fixture are reviewed, and with approval for the
exact zone, amount and maximum:

    python3 scripts/demo/cli-devnet-demo.py --cli-devnet "$CLI_DEVNET" \
      --fixture "$FIXTURE" --amount "$AMOUNT" --max-fee "$MAX_FEE" \
      --confirm-disposable-send "$ZONE_ID"

The driver requests one unsigned review, checks that it binds the exact
sender, recipient, amount, maximum and payer (Core shows the payer in
Base58; it is compared as the exact 32 account bytes), dispatches one
approval, and polls a bounded number of times. Success is a correlated
inclusion plus exact recipient credit and a sender debit between the amount
and amount plus the approved maximum. Any unknown outcome stops it; it never
resends. The `demo-session` folder it creates is kept: a fixture runs once.
The CLI host's local sockets go in a separate fresh owner-only folder under
`/tmp` with a short canonical path (macOS limits a Unix socket path to 103
bytes, which a deep fixture root would exceed); it is removed when the driver
exits.

## 5. Offline checks (no CLI, wallet or network beyond an in-process loopback stand-in)

    PYTHONDONTWRITEBYTECODE=1 python3 -m unittest discover -s scripts/demo/tests -v
    bash scripts/basecamp/tests/test_check_lgx.sh
    bash scripts/release/tests/test_verify_signed_lgx.sh
    python3 scripts/basecamp/tests/test_devnet_exclusion.py

Core rules are covered by `field_wallet_tests` (`test_local_devnet.cpp`) and
`field_wallet_local_devnet_tests` (built with the devnet flag).

## 6. Linux CI (manual workflow)

`.github/workflows/field-linux-sequencer-e2e.yml` runs the same demo on
`ubuntu-24.04`, started by hand (`workflow_dispatch`):

1. It builds `field_wallet_ui#cli-devnet-all-routes` for x86_64-linux.
2. It builds LEZ's `sequencer_service` (`--features standalone`) and `wallet`
   CLI from official LEZ `3478211`, inside that commit's own core build
   environment.
3. It runs `ci/linux-sequencer-e2e.sh`.

The script enters a new network and PID namespace that has only `lo`. In it,
the script:

- starts a fresh sequencer from LEZ's `networks/local.json` on `127.0.0.1`,
  with metrics on `127.0.0.1`;
- imports the two funded test accounts named in LEZ's Justfile into a fresh
  wallet with the official wallet CLI;
- writes a disposable fixture and runs `cli-devnet-demo.py` once.

It then checks independently over RPC that:

- the transaction is in a block and its receipt shows it was applied;
- the recipient was credited exactly the amount;
- the sender was debited exactly the amount plus the receipt's
  `fee_base + tip`.

Cleanup signals only the sequencer's own process group, and the PID namespace
ends every process it started. The evidence uploaded is:

- the chain identity;
- the driver's output;
- the result;
- metrics from before and after;
- the sequencer logs.

Wallet files, the password and keys stay in a temporary folder that is
deleted.

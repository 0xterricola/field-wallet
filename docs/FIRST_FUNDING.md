# First funding on the official LEZ testnet

Field Wallet 0.2.0 uses LEZ v0.4.1 (revision `347821138182b9daf09b5a8472ef003d959f51b2`)
with official `lez_core` 0.8.1. Check the
[official Testnet endpoints](https://docs.logos.co/get-started/testnet-endpoints):
the sequencer is `https://testnet.lez.logos.co` and the current LEZ channel is
`0404040404040404040404040404040404040404040404040404040404040404`.

Use disposable testnet funds only. Do not buy tokens or use real assets. No working public
faucet for v0.4.1 is documented by Logos; the
[official program tutorial](https://docs.logos.co/lez/programs/write-and-deploy-lez-program-with-spel)
directs users to the wallet funding instructions. Older faucet apps target different versions
and are not a supported funding route for this release.

## Option 1: receive from a funded testnet sender (recommended)

1. In Field, select your new public account and open **Receive**. Copy the **address** and
   **Initial public key**. Use **Copy initial public key**, not a private key or recovery
   phrase. It is a 66-character hex string that starts with `00`, including the key type.
   If Field cannot verify the key, stop rather than guess it.
2. Give those two public values to someone who has funded LEZ testnet tokens, or use a
   funded LEZ CLI wallet you already control. There is no need to import or share the
   recipient's wallet. Do not mix network versions. The sender uses the official
   [LEZ v0.4.1 wallet CLI](https://github.com/logos-blockchain/logos-execution-zone/tree/v0.4.1/lez/wallet),
   set to the v0.4 testnet; see the
   [official CLI guide](https://docs.logos.co/lez/get-started/run-lez-wallet-via-cli#create-and-fund-the-recipient-public-account).
3. The funded sender reviews the recipient's public address and initial public key,
   amount, and fee maximum, then chooses whether to submit. The following is a sender-only
   command template, not a command for the unfunded recipient:

   ```sh
   wallet auth-transfer send \
     --from 'Public/<FUNDED_SENDER_ADDRESS>' \
     --to-initial-key '<RECIPIENT_INITIAL_PUBLIC_KEY_HEX>' \
     --amount '<AMOUNT_IN_BASE_UNITS>' \
     --max-fee '<SENDER_APPROVED_FEE_CAP_IN_BASE_UNITS>'
   ```

   Replace all placeholders locally with reviewed values; the CLI takes integer base units
   (one TestToken is 1,000,000,000 base units). The sender's available balance must cover
   the amount and approved fee maximum. This command **signs and submits**, so run it only
   if the sender approves. Do not use any automatic retry or `--allow-revert`.
   Field cannot carry initial-key evidence for a new foreign account through stock Core 0.8.1.
   The official CLI can. Do not substitute an ordinary send to the new address alone.
4. The sender keeps the transaction hash. If confirmation times out, check the recipient
   balance and transaction status rather than repeat the send. Refresh in Field and check
   that the correct public account now has the expected credit and is **Ready**.

## Option 2: obtain testnet notes yourself on Logos Blockchain (higher effort)

If you do not know a funded sender, follow the official
[Blockchain Basecamp node and mining guide](https://docs.logos.co/blockchain/get-started/run-blockchain-node-from-basecamp):
wait for the public testnet node to be online, mine and claim testnet notes into your own
Blockchain wallet, and stop mining once enough are available. This takes CPU time and
chain synchronization. It does not require buying assets.

The official [Channel Deposit wizard](https://docs.logos.co/blockchain/transfer-tokens/bridge-assets-from-logos-blockchain-to-zone-on-basecamp#submit-a-deposit-with-channel-deposit)
can fund a fresh Field public account directly. It works from an online Blockchain node and
spends entire selected notes, plus a separate network fee. Field itself does not yet provide
an L1 bridge UI. Do not use the automatic account picker unless it actually selects your
intended account. Instead, use the manual wizard and the verified deposit code below.

**Important:** LEZ v0.4.1 deposits are irreversible after inclusion, and withdrawals are
disabled. A wrong channel or metadata can lock tokens without crediting your account.

### Verify and encode the deposit code offline

This local Python 3 snippet takes only the two public values copied from Field. It checks
that the key derives the address before printing the deposit code. Replace the two quoted
placeholders; do not paste any secret. This does not access a wallet or send anything.

```sh
python3 - '<FIELD_PUBLIC_ADDRESS>' '<FIELD_INITIAL_PUBLIC_KEY_HEX>' <<'PY'
import hashlib
import re
import sys

alphabet = "123456789ABCDEFGHJKLMNPQRSTUVWXYZabcdefghijkmnopqrstuvwxyz"
def b58(data):
    n = int.from_bytes(data, "big")
    out = ""
    while n:
        n, r = divmod(n, 58)
        out = alphabet[r] + out
    return "1" * (len(data) - len(data.lstrip(b"\0"))) + out

address, key = sys.argv[1:]
if not re.fullmatch(r"00[0-9a-fA-F]{64}", key):
    raise SystemExit("STOP: expected Field's 33-byte Schnorr initial public key")
key = bytes.fromhex(key)
inner = hashlib.sha256(b"/LEE/v0.3/AccountId/Public/Schn/" + key[1:]).digest()
account = hashlib.sha256(b"/LEE/v0.3/AccountId/Public/" + b"\0" * 5 + inner).digest()
if b58(account) != address:
    raise SystemExit("STOP: initial public key does not match the Field address")
print(b58(b"\x01\x00" + key))
PY
```

Use the resulting deposit code, not the account address, in **Metadata**. In the official
Blockchain app's Wallet > Channel Deposit wizard, select the exact notes, the LEZ testnet
channel, change account, fee payer and your approved maximum network fee. Before confirming,
check all fields, the full selected value, the channel against the endpoints page and the
deposit code against the verified output above. Never send if anything differs.

Keep the deposit hash and refresh the Field account after inclusion. Credits can appear
before L1 finality; if delayed, check the existing transaction and wait for finality (which
can take hours). Do not deposit again simply because the balance has not changed yet.

## If neither funding option is available

A new wallet can be created and inspected without funds. Leave on-chain sends untested until
a supported source is available. Developers can try the
[Field disposable local-chain demo](CLI_DEVNET_DEMO.md); its funded fixtures are not the public
testnet and do not count as public testnet adoption.

## Source and verification scope

- LEZ v0.4.1 [first-credit CLI arguments](https://github.com/logos-blockchain/logos-execution-zone/blob/347821138182b9daf09b5a8472ef003d959f51b2/lez/wallet/src/cli/programs/native_token_transfer.rs)
  and [destination evidence](https://github.com/logos-blockchain/logos-execution-zone/blob/347821138182b9daf09b5a8472ef003d959f51b2/lez/wallet/src/cli/mod.rs).
- LEZ v0.4.1 [initial-key representation](https://github.com/logos-blockchain/logos-execution-zone/blob/347821138182b9daf09b5a8472ef003d959f51b2/lee/state_machine/core/src/signing_key.rs)
  and [account derivation](https://github.com/logos-blockchain/logos-execution-zone/blob/347821138182b9daf09b5a8472ef003d959f51b2/lee/state_machine/core/src/account.rs).
- LEZ v0.4.1 [deposit metadata serialization and tests](https://github.com/logos-blockchain/logos-execution-zone/blob/347821138182b9daf09b5a8472ef003d959f51b2/lez/programs/bridge/core/src/deposit.rs)
  pin the byte layout to `01 00` followed by the whole canonical initial key, including
  the Schnorr type byte. The offline script uses that exact layout.

These routes were checked against the official documentation and pinned source; the CLI syntax
was checked using the actual pinned binary, and the offline encoder checked against public
test vectors. A fresh Field account funded via either route on the public testnet is still a
manual acceptance check, not a result claimed by this guide.

# Field Wallet 0.2.0 on the LEZ testnet

Use Field Wallet in Logos Basecamp to manage accounts and review transactions.
Testimonial is a separate, optional app. You can explore Field without funds.
Use a disposable testnet wallet and test funds only.

[First funding](FIRST_FUNDING.md) · [Fee review](NATIVE_SEND_FEE_REVIEW.md) ·
[Private payments](PRIVATE_RECEIVE.md) · [Tokens](TOKENS.md) ·
[Connected apps](#connected-apps) · [Testimonial](#publish-a-testimonial) ·
[Troubleshooting](#troubleshooting)

## Install Field Wallet

Prefer screenshots? Follow the [illustrated installation guide](INSTALL.md).

1. Follow the [Basecamp installation guide](https://docs.logos.co/basecamp/install-logos-basecamp)
   and verify the download. The published packages cover Apple silicon Macs
   and x86-64 Linux.
2. In Basecamp, open **Settings → Package Repositories**. Under **Add a repository**,
   paste `https://terricola.wei.limo/logos-catalog.json` and choose **Add**.
   If you already have the same Terricola repository, choose **Refresh**.
   Add the catalog only once, even if you have another URL for it.
3. Open **Package Manager** and find **Field Wallet** from **Terricola**.
   Select the app (`field_wallet_ui`) and review the installation, including
   its core (`field_wallet`). Field UI is currently 0.2.1 and Core is 0.2.0. No separate `lez_core`
   installation is required.
4. Before trusting the publisher or installing, compare the fingerprint on
   each package with **`4E01 A993 CC37 B601`**. The catalog calls the key
   **Field Wallet Release**. Basecamp may show `publisher-5711884f54b90166`.
   Stop if the fingerprint differs or you cannot verify it. A matching name
   alone is insufficient.
5. Install the app and its core, then open **Field Wallet** from the sidebar.

**Already installed?** Refreshing the catalog updates the list of packages.
Check installed versions separately. Review any offered update and its signer
before applying it. A local build can have the same version as a published
package. If the origin is unclear, stop and verify it before replacing anything.
Keep your backup and profile intact. A routine package update requires no
wallet migration.

## Create or open a wallet

Field keeps an encrypted wallet locally. The password unlocks it on this
device. Anyone with the recovery phrase can recover the wallet. Keep the words
offline and in order. Never give passwords, recovery words, private keys or
wallet files to an app, support agent or AI assistant.

- **New wallet** — Choose **Separate Field wallet** on the setup screen. If you
  already see a list of wallets, start with **+ Create wallet**. Name it,
  set and confirm a unique password, then choose **Create wallet**. Record the
  words privately. Starting with Field UI 0.2.1, you can use **Copy recovery phrase** during this screen only
  to save a trusted offline backup; other apps and clipboard history may retain
  the phrase, so clear the clipboard afterward. Choose **I've backed it up**
  (or **I've written it down** in 0.2.0),
  enter the requested words and select **Confirm backup** before funding. Field
  discards the phrase after confirmation and cannot show it again.
- **Existing Field wallet** — Select it, enter the password and choose
  **Open wallet**. Restart Basecamp to switch wallets.
- **Lost local copy** — Use **Recover from recovery phrase** inside Field,
  set a new password and choose **Restore wallet**. Field creates a separate
  wallet and scans for accounts. Check identities and balances after sync.
  Keep your original backup. Do not assume local history or grants will return.
- **Existing encrypted LEZ files** — Stop before creating a wallet and read
  the [offline migration guide](FIELD_WALLET_MIGRATION.md). Avoid running
  two active copies of the same wallet.

If prompted, choose **Review zone**. Verify the intended testnet before
selecting **Bind wallet to this zone**. Stop on an unexpected network.

## Receive your first TestToken

1. From the account menu choose **Add public account**.
2. Select that account and open **Receive → Copy address**. A new account may
   show **Unable to verify** until its first deposit. Check connectivity and
   the zone before assuming the account is new.
3. For a first deposit, follow [First funding](FIRST_FUNDING.md). A compatible
   funded sender may also need **Copy initial public key**. Share only those
   public values with the sender. Field cannot make a first credit to another
   wallet's new public account.
4. Refresh the balance. Look for **Ready** and the expected amount. Leave
   enough TestToken for network fees.

## Send a small payment

Select the funded account. Choose **Send → Public → Another wallet** and
paste an existing public recipient's address. Public transfers are visible
on chain. Verify the full address and amount, then choose **Continue**.

Choose **Check fee** if needed. Review the source, destination, amount and
[fee terms](NATIVE_SEND_FEE_REVIEW.md). **Confirm** authorizes the transfer.
Check **Activity** and ask the recipient to verify their balance.

For your own accounts choose **My account**. For private payments, read
[Private receive](PRIVATE_RECEIVE.md) before sending. For a different asset,
start in [Assets](TOKENS.md).

## Connected apps

Open the wallet menu and choose **Connected apps → Review request**. Check
which app is asking and read **Requested permissions**. Choose an account
and select **Approve** only for access you intend to grant, or **Reject**.
Private account access requires separate consent. A connection can disclose
the selected address and, if granted, its balance. Each transaction still
requires your approval.

If controls are hidden, turn off Privacy Mode in a private setting.
Select the requested account and open **Requests**. For native transfers,
**Review in Send** opens the payment for review. Check token and program
requests in their own review screens. Reject unexpected requests.

To revoke access, open **Connected apps**, select the app and choose
**Disconnect application → Confirm disconnect**. This revokes its grants
for all accounts in the current wallet and zone. Public records remain visible.

## Publish a testimonial

**One public, permanent testimonial per account.** Posting costs TestToken.
Omit personal details and secrets. You can stop before confirming.

1. In **Package Manager**, install **Testimonial** (`testimonial_ui` and
   `testimonial`, both 0.2.0) from the same catalog. Check the
   [publisher fingerprint](#install-field-wallet) again. Open Testimonial
   separately and choose **Connect Field Wallet**.
2. In Field, follow [Connected apps](#connected-apps). Expect permission to
   read the account address and propose public program calls. Choose a funded
   public account you used with Field. Reject unexpected permissions.
3. In Testimonial, choose **Check connection** and select **Account you used**.
   Use **Refresh accounts** if needed. Write your own experience in
   **Your testimonial** (up to 512 UTF-8 bytes). The optional username is
   public too (up to 64 bytes).
4. Choose **Review in Field Wallet**. This creates a proposal. If asked,
   choose **Verify review details**. Wait for **Ready for wallet review**.
5. In Field, select the same account and open **Requests**. Check Testimonial,
   the program and registry checks, decoded text, username, submission ID,
   timestamp and exact call. Use **Review fee** if needed. Check the fee
   estimate, maximum and total debit. Read any upgrade warning and accept
   the risk only if you understand it.
   If anything is uncertain, **Reject**.
   **Confirm and send** authorizes publication.
6. In Testimonial, choose **Refresh status**. **Included** means the app still
   needs to verify the public record. Look for **Thanks for your testimonial!**
   and check the displayed record. If the outcome is unknown, check Field's
   Activity before doing anything else. Never repeat an uncertain submission.

To change accounts, disconnect Testimonial in Field and check the connection
again in Testimonial.

## Troubleshooting

| Symptom | What to do |
| --- | --- |
| App missing | Refresh **Settings → Package Repositories**. Check that Terricola is enabled and reachable, your platform is supported and both app and core are installed. |
| Pending request missing | Check **Connected apps** for connection requests, **Requests** for app proposals and **Drafts** for saved transactions. Select the correct wallet and account. |
| Balance looks stale | Refresh the account and wait for sync. **Activity → All accounts** shows recorded activity across this wallet. Incoming funds can change a balance without a local Activity entry. |
| Fee changed | Review again. If you already confirmed, check the outcome first. |
| Unknown outcome | Use **Activity → Check status** or **Refresh receipt status** in Inbox. Do not resend, reclaim or submit a second proposal. |

For help, [report an issue](https://github.com/0xterricola/field-wallet/issues)
with your platform, versions, step and redacted error. Omit wallet identifiers,
logs containing private data and screenshots of sensitive screens.

Prefer guided help? Use the [AI setup prompt](AI_GUIDE.md).

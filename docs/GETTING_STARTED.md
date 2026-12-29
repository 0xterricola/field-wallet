# Field Wallet: Getting Started and Quests

**Release draft: do not distribute yet.** These steps match the LP-0021 landing build:
Field's adapter over unchanged official LEZ v0.4.1 (`3478211`, the revision pinned by
official `lez_core` 0.8.1 `6f12c25`). Field does not depend on a catalog `lez_core`
module; the adapter owns its own wallet session. The catalog URL, configured signer and feedback destination are known. Do not install
an unpublished candidate from the catalog: the four final packages, checksums and fresh
installation must still be verified.

Prefer step-by-step help from your own AI? [Copy the AI setup prompt](AI_GUIDE.md).

**Field Wallet** is where you manage accounts and approve requests. **Testimonial** is a separate
example app that asks Field to review a post.

## What you need

- **Logos Basecamp on Apple silicon macOS or Linux x86_64.** Earlier ordinary macOS packages passed live walkthrough steps; both platform variants and clean catalog installation must be verified before advertising the release. Linux release installation is not yet validated.
- **Logos Basecamp.**
- **A new, disposable testnet wallet.** Use only testnet funds.

Never share your wallet password, recovery words or private keys, including with support or an AI.
Anything published on chain is public.

## Quest 1 · Get Basecamp running

1. Install Basecamp by following the
   [official Logos Basecamp installation guide](https://docs.logos.co/basecamp/install-logos-basecamp).
   Verify the download as that guide describes.
2. Open Basecamp. **Done when** you can open the **Package Manager**.

## Quest 2 · Install Field Wallet

1. In the Package Manager, you do not need to install a `lez_core` module for Field:
   Field's adapter owns its own wallet session and declares no `lez_core` dependency.
2. Add Field's catalog: [Terricola catalog URL](https://raw.githubusercontent.com/0xterricola/terricola-modules/main/logos-repo.json).
3. When Basecamp asks, trust **Field Wallet Release** only if its DID matches
   `did:jwk:eyJjcnYiOiJFZDI1NTE5Iiwia3R5IjoiT0tQIiwieCI6Ilg5aV9PT0JZN1F0X0RDVzlpUlhnMzRkM2pfQ1ZOR3A3QzZpSWZFOGlFcFkifQ` (configured release identity; verify against the published catalog). Stop if the signer or the DID differs.
4. Install **Field Wallet**. It brings `field_wallet` (core) and `field_wallet_ui` (view). If
   Basecamp does not load them, load **Field Wallet Core** under **Settings > Module Inspector**
   and **Field Wallet** under **Settings > Apps Inspector**.
5. **Done when** **Field Wallet** opens from the sidebar.

## Quest 3 · Create a wallet and a public account

1. In Field Wallet, choose **Create wallet**. Pick **Separate Field wallet**, enter a **Wallet name**,
   a **Wallet password** and **Confirm password**.
2. Write the recovery phrase down offline, then use **Confirm backup**. Leave any existing wallet
   untouched.
3. If Field asks, use **Review zone**, then **Bind wallet to verified zone**. Field signs and sends
   only on the reviewed testnet zone.
4. Use **Add public account**. Field labels an account **Ready** only after LEZ Core shows it on
   the verified zone. A new account shows **Unable to verify** until its first credit arrives.
   This is expected, not an error.
5. Open **Receive**. **Copy account address** copies the public address. Field also shows a
   verified initial public key (**Copy verified initial public key**) only when it has verified
   that key for this account and zone. This key is not your address, not a private key and not
   a recovery key; only some compatible tools can use it for first-time funding. Share it only
   if the funding instructions ask for it.
6. Follow [First funding on the official testnet](FIRST_FUNDING.md). There is no verified
   public faucet for this testnet release. The shortest route is a transfer from an already
   funded testnet sender using the official LEZ v0.4.1 CLI and your verified initial public key;
   you can also mine testnet notes on Logos Blockchain and bridge them. Field on Core 0.8.1
   cannot initiate that foreign first credit itself.
7. Refresh the account. **Done when** the actual testnet credit is reflected in the balance
   and Field shows **Ready**. If you cannot get funding, you can still explore the wallet
   without funds; stop before any send. A locally funded developer demo is not public testnet
   acceptance.

## Quest 4 · Send a small testnet amount

Public recipients must already exist on chain. Shielding to an owned private account or
using another wallet's complete receive keys follows the privacy routes below.

1. Open **Send**. Choose **Public** or **Private** for the recipient, then **My account** (pick one
   of your accounts from the list) or **Another wallet** (paste a public address, or, for Private,
   the recipient's two public receive keys). The dialog names the route it will use, such as
   **Public send**, **Shield**, **Private transfer**, **Private payment** or **Deshield**, and never switches it
   silently. Enter a small amount, then choose **Continue**.
2. Choose **Check fee** if a review has not already started. Nothing is signed, proved or sent
   during fee review. Public-funded routes default to a 10% buffer; you may change the whole
   percentage (including 0 or 25). Public Send also accepts an optional exact maximum that
   must cover the verified network reserve. Check the quoted network fee, approved maximum,
   maximum debit and available balance; a 10% buffer may not cover a full next-block increase.
   Private-funded routes have a read-only reserve, not an enforceable maximum. See
   [Native Send fee review](NATIVE_SEND_FEE_REVIEW.md).
3. Check the recipient, amount and fee terms, then choose the confirm button, which names the
   route (for example **Confirm public send**). If the fresh network reserve exceeds a public maximum, or a private reserve changes before
   submission, review again. Changing the amount, recipient or fee terms invalidates review.
4. Check that the recipient's balance actually changes. If the outcome is unknown, use
   **Check status** on the request in Activity. Do not send again.

Other routes use the same review-then-confirm flow: **Shield** (public to your own private
account), **Private transfer** (between your own private accounts), **Private payment** (to
another wallet's private account) and **Deshield** (private to a public account). A
private sender's fee is a reviewed **reserve**, not a maximum: LEZ re-prices it at submission and
may refund surplus privately; the final charge can differ and refunds are not guaranteed. For a payment to another wallet's private account, Activity says
the recipient's wallet must still receive it; Field never shows that as received.

**Activity** shows the selected account's requests; **Show all accounts** lists the whole
wallet. The signed UI displays **Gas used**, **Estimated gas** and **Gas limit** as
separate values: Estimated gas and Gas limit belong to review, while Gas used comes from
a verified execution receipt through Field's adapter when available. Inclusion alone does
not prove execution success or the actual gas; final manual gas/UI acceptance is pending. For a request with a transaction hash, **Copy hash** copies it, and on the official
testnet **Copy explorer link** copies its explorer address to paste into a browser (Basecamp may
not open links itself). A hash in a block is not proof the transfer took effect.

**Private balances:** Assets shows when the private state was last synced successfully. Field
syncs in the background when a private account is selected and the wallet is idle. Opening
Send, Receive, or another foreground dialog pauses new background batches. If one is already
running, Field shows a waiting message until it finishes. **Refresh assets** requests a sync
when the wallet is ready. If it says
**Sync failed** or **out of date**, the balance may be wrong; Field refuses private sends until the
private state is current.

**Save for later** keeps a reviewed request in **Drafts**. **Requests** on the dashboard shows app proposals for the selected account, with a wallet-wide notification for other accounts. Switch to the named account and open Requests there to review. **Cancel request** closes a draft durably; it is never sent afterwards.

### Fungible tokens in the same wallet

Select an account using the dropdown in the balance card at the top of the
dashboard. Under **Assets**, choose **+ Add token**, paste the definition address,
and choose **Inspect**. An existing initialized holding can be tracked locally
at no fee. A new holding requires an explicit reviewed initialization transaction.
For a public owner, associated holdings allow separate token definitions in the
same account. Existing direct holdings remain accessible. For private assets,
each private account can permanently initialize one token definition; create a
separate private account for a different private token. Use **Send** to transfer
and **Receive** for the actual holding address or private token receive request.
See [Fungible tokens](TOKENS.md) for fees, verification and receiving restrictions.
All seven transfer journeys passed in ordinary testnet packages at signed checkpoints, including both foreign-private transfers and exact Inbox claims. See the [acceptance matrix](RELEASE_CAPABILITIES.md#fungible-token-acceptance-official-testnet-ordinary-basecamp). For a foreign private token recipient, use the token-specific Receive request, not only the native payment receive keys. The recipient reviews its exact token Inbox claim separately.

## Quest 5 · Connect the Testimonial app and publish a post

The Testimonial app (`0.2.0`) targets the Testimonial V2 program, deployed and registered on the
LEZ testnet (registry entry revision 2). After catalog publication, install Testimonial from the same verified Terricola catalog. Local acceptance files are only for the unpublished candidate.
Publishing does not use the standalone official Core 0.8.1 generic interface, which drops
actor authorization; Field reviews the exact call and executes it through its adapter over
the unchanged official LEZ 0.4.1 WalletCore APIs. Live publication has passed in guarded acceptance and ordinary packages on 2026-12-29. Treat this quest as release-candidate instructions, not a published-release claim.

1. After the catalog is published and verified, install **Testimonial** through
   the same Package Manager catalog and verify the Field Wallet Release signer.
   This loads the `testimonial` Core and `testimonial_ui` view. During
   pre-release local acceptance only, install the verified ordinary
   `testimonial.lgx` and then `testimonial_ui.lgx` from the maintainer's
   exact four-package candidate. Local installation is not catalog publication.
2. In **Testimonial**, choose **Connect**.
3. In Field Wallet, open the wallet menu, choose **Connected apps**, then **Review request** for the app, and check
   **Requested permissions**:
   - `account.identity.read`
   - `public_program.propose`

   Then **Choose an account**. Only public accounts can be connected. Choose **Approve**, or
   **Reject**.
4. Back in Testimonial, choose **Check connection**, then pick the **Account** that Field
   authorized.
5. Write a short, honest note that names Field Wallet. **Username (optional)** is public if you set
   it. Choose **Propose to Field Wallet**. The app attaches the submission identifier itself; do
   not type it in. "Proposed" means the request is waiting for review, not that it was published.
   The app also hands Field the program's registered IDL so Field can decode the request; the
   app shows whether Field accepted it.
6. In Field Wallet, open **Requests** and review:
   - the requesting app and the selected account;
   - the exact instruction bytes, and the fields Field decoded from them with the registered IDL
     (submission ID, timestamp, text, username);
   - the registry check: the program is registered (revision 2), fresh (it runs the image its
     entry claims), and its IDL hash matches. Registry freshness and a matching IDL do not by
     themselves prove a source rebuild or publisher identity; Field labels those separately;
   - the fee review: estimated fee, the enforceable maximum fee and the maximum total debit
     beside the approval action. Nothing is signed or sent during fee review.

   Approve only if the app, account, text and fee terms are exactly what you intend; otherwise
   **Reject**. Approval submits once through Field's adapter path. If the outcome is unknown,
   check the request status in Activity and do not propose or approve it again.
7. In Testimonial, **Refresh status** reads the request's state. Published is shown only after
   Field verifies the exact on-chain record for this request; inclusion alone is not proof of
   publication. If a reply was lost, Testimonial locks **Propose** until a refresh shows what
   Field holds. It never resends.

To remove the app's access, open the wallet menu, choose **Connected apps**, then
**Disconnect application** and **Confirm disconnect**.

## Quest 6 · Report what happened (optional)

Report feedback at [GitHub Issues](https://github.com/0xterricola/field-wallet/issues):
- your macOS, Basecamp and Field versions;
- the quest you reached;
- what worked or got stuck.

Don't post wallet files, screenshots that show secrets, or canned endorsements.

## Receiving a private payment

See [Private Receive](PRIVATE_RECEIVE.md) for the flow, the 2026-12-25 ordinary-package
official-testnet acceptance evidence and the remaining receipt-identity constraint.
A private payment is not spendable until claimed and synchronized.

## Not available on official Core 0.8.1

Each of these is closed in Field, which says why. Details:
[OFFICIAL_CORE_BLOCKERS.md](OFFICIAL_CORE_BLOCKERS.md).

| Feature | Why it is unavailable |
|---|---|
| Publishing through the standalone Core 0.8.1 generic interface | Core 0.8.1 drops the signer's authorization on generic public transactions (`c4a403de` not included). Field's reviewed adapter path is used instead; ordinary-package Testimonial publication passed on 2026-12-29. |
| Foreign-private fungible token delivery outside the exact canonical testnet program | This scoped candidate requires token-specific receive requests and explicit initialization-link and mutable async risk disclosures. See [Tokens](TOKENS.md). |
| A first credit to a new external account | The initial-key send (LEZ PR #1199) is not exposed by the Core module. |
| Full remote account transaction discovery | Field shows its known local requests and verified receipts. A balance can reflect a remote incoming credit without a corresponding locally recorded Activity row. |

## Builder quest · Make something of your own

Read the [Field Provider SDK](../sdk/cpp/README.md) and the
[Testimonial example](../sdk/cpp/examples/testimonial-demo/README.md). Build a useful Basecamp UI
module of your own in a public repository, using only the SDK calls listed there, and publish it
through a Basecamp catalog. See the
[LP-0021 adoption rules](https://github.com/logos-co/lambda-prize/blob/master/prizes/LP-0021.md#adoption).

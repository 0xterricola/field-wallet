# Fungible tokens in Field Wallet

Use **Assets** for fungible tokens. Keep native TestToken available for
network fees. For native payments, see [Getting started](GETTING_STARTED.md).

## Add a token

1. Select the account above the dashboard. In **Assets**, choose **+ Add token**.
   Paste the token definition address in **Token address** and choose
   **Inspect token**. Check the definition and program against a trusted
   source. A ticker alone cannot identify a token.
2. If you already have a verified holding, choose **Track in Assets**.
   Tracking is local and free. An unavailable balance can indicate stale
   state. Sync before treating it as zero.
3. If you need a holding, decide how you plan to receive tokens **before**
   initializing. Initialization costs a network fee and creates an empty
   holding. It gives you no tokens.

| Intended use | How to proceed |
| --- | --- |
| Public account | Choose **Review holding initialization**. Review the owner, token, associated holding and fee, then confirm. Each token gets its own associated holding. Existing direct holdings remain usable. |
| Private transfers between your accounts | Choose **Own transfers** and review initialization with the private account. |
| Private payments from another wallet | Start with a fresh private account and follow [Receive from others](#receive-from-others). |

**Each private account can hold only one token definition, permanently.**
Spending its entire balance does not reset that choice.

## Receive publicly

Open the token's **Receive** screen. If both direct and associated holdings
exist, select the one you want credited. Use **Copy address** to share the
actual holding address. Its relationship to the public owner can be visible.
If a sender cannot resolve a public owner address, give them the initialized
holding address for that token.

## Receive from others

For a private payment from another wallet, the sender needs a token-specific
request. Native receive keys alone are insufficient. This flow is limited to
the supported testnet token program.

1. Select a fresh, unused private account. A previously funded or spent account
   can be ineligible even with a zero balance. Inspect the token and choose
   **Receive from others**.
2. Choose a funded public account to pay the native fee. Select
   **Prepare receive request**. The request links your private account to
   the initialization transaction and public fee payer.
3. Choose **Continue** to review the saved draft under the payer account,
   or open that account's **Drafts** later. Verify the private owner and
   public payer separately. Confirm only if you accept the link and fee.
4. After initialization succeeds and sync completes, return to the private
   account. Open the token's **Receive** screen and choose **Copy receive request**.
   Share it only with the intended sender. If Field cannot verify the original
   initialization, use a fresh eligible account.
5. After the sender pays, open [Inbox](PRIVATE_RECEIVE.md#claim-a-payment).
   Verify the token definition and exact amount before **Confirm token claim**.
   Check the synchronized token balance.

## Send a token

Open the token in **Assets**, choose **Send** and check the source holding.
For a public recipient, use the matching initialized holding. For your own
private recipient, synchronize its matching holding first. For **Another private account**,
paste the recipient's complete token receive request.

Review the definition, actual destination, amount and [native fee](NATIVE_SEND_FEE_REVIEW.md).
Use **Advanced details** to check raw units when display precision is missing.
Private spending can also claim up to four eligible native credits. Check
the disclosed effects and acknowledge the risks only if you accept them. A saved draft still needs approval.

## Privacy and upgrade risks

- A public source exposes the recipient account ID and amount on chain,
  even for a private destination. The private balance stays hidden.
- The testnet token and associated holding programs can change after review.
  A private-source proof binds the token image during settlement. It cannot
  guarantee the program will stay unchanged through a later claim.
- For payments to another private wallet, the sender can be debited before
  the recipient claims. An upgrade could strand tokens without an automatic
  refund. Field relies on the configured sequencer for history checks.
- If the outcome is uncertain, use **Check request status** and verify balances.
  Do not repeat the transfer or delete local transaction records.

See [release capabilities](RELEASE_CAPABILITIES.md) for the scope of prior
testnet checks.

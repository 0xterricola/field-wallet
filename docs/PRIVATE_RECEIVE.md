# Receive a private payment

A payment from another wallet arrives as a pending credit. To spend it,
you must claim it and synchronize the private account. You need a funded
public account in the same wallet to pay for the claim. **The fee payer is
public**, and the claim fee can exceed a small payment.

## Share native receive keys

1. Select your private account, or choose **Add private account**.
   Wait for sync, then open **Receive → Copy receive keys**.
2. Send the complete two-line pair to the intended sender. It contains the
   nullifier public key and viewing public key. A private account address alone
   is insufficient. Never share secret keys, wallet files or recovery words.
3. The sender chooses **Send → Private → Another wallet**, pastes both keys
   together and reviews the [fee](NATIVE_SEND_FEE_REVIEW.md) before confirming.
   A public sender can leave a public transaction record. Private receiving
   does not guarantee anonymity.

For fungible tokens, use a [token receive request](TOKENS.md#receive-from-others)
instead. It exposes the initialization transaction and its payer to the sender.

## Claim a payment

1. In Field Wallet, select the receiving private account and open **Inbox**.
   Use **Sync** or **Refresh** as offered. Opening the list is read-only.
2. Review the pending entry. Verify the recipient, asset and amount. For
   tokens, check the definition, raw units and program warning. Stop if you
   cannot identify the payment.
3. Check the public fee payer and choose **Check fee**. Review the estimated
   fee and maximum debit. You can leave the payment pending.
4. Choose **Confirm claim** or **Confirm token claim** once. Keep Field open.
   Wait for a verified receipt and synchronized balance before spending.

## If a payment is missing

Check the wallet, zone and receiving account, then sync again. A sender's
transaction hash or block inclusion alone cannot establish receipt. If a
claim has an uncertain result, use **Refresh receipt status**. Never submit
another claim to resolve a timeout. A reverted claim does not credit the balance.

Fee refunds may be collected automatically on a later private spend. A
separate manual claim incurs its own fee. Connected apps cannot claim for you.

## Verification scope

Field checks the exact pending message before claiming. This does not guarantee
chain finality. Earlier ordinary packages exercised native claims with a
different selection method. The current method was exercised for token
claims. A live native retest and installation of the published packages are
separate checks. See [release capabilities](RELEASE_CAPABILITIES.md).

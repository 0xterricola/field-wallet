# Review a native payment fee

In [Field Wallet](GETTING_STARTED.md#send-a-small-payment), enter the payment
and choose **Continue**, then **Check fee** if needed. Checking a fee does
not sign, generate a proof or send funds. Read the terms for the **account
paying the fee**.

| Fee payer | What you authorize |
| --- | --- |
| Public account | An enforceable maximum fee. For a native payment, check the maximum total debit against your balance. |
| Private account | A reviewed reserve. The network can reprice it at submission. The final fee can be higher and a refund is not guaranteed. |

## Before confirming

- **Public source** — Review the estimated fee, any tip and the maximum.
  The default buffer is 10%. You can enter a whole percentage, including
  zero. Even 10% may be insufficient for the next block. For a public send,
  an optional exact maximum must cover the verified network reserve.
- **Private source** — Check the read-only reserve. If it changes in either
  direction at the final check, review again. Stop if you require a hard cap.
- **All routes** — Verify the zone, source, destination, amount and fee terms.
  Editing the payment requires a fresh review. If a public maximum is too
  low, reconsider the cost before raising it. Choose **Confirm** only once.

A transfer to another wallet's private account also requires a separate
[claim](PRIVATE_RECEIVE.md). The recipient reviews that public fee separately.

## After confirming

Open **Activity** on the sending account. **Submitted** means there is a
hash. **Included** means the sequencer reports a block. Check the execution
receipt and balances for the outcome. If uncertain, choose **Check status**
on the original request. Never send a replacement while the outcome is unknown.

**Estimated gas** predicts usage. **Gas limit** is the allowed quantity.
**Gas used** comes from the execution receipt when available. Check the
reported network fee for the actual charge. Gas units alone do not tell you
the amount paid.

#pragma once

// Read-only summary of the gates that keep wallet-owned execution closed,
// published in wallet_status so the UI can explain why confirmation is
// unavailable. It mirrors the gates; it never opens them. Execution itself
// re-checks every gate (approval_execute_transaction_impl), so a UI that
// ignored this summary still could not submit.

#include "public_fee_safety.h"
#include "submission_gate.h"

namespace field {

struct ExecutionAvailability {
    bool submission_enabled = false;
    bool fee_policy_approved = false;
    // First closed gate, in the order execution checks them; nullptr when
    // both gates are open.
    const char* blocker = "submission_disabled";
};

inline ExecutionAvailability executionAvailability(
    bool submission_enabled,
    const FeeSafetyPolicy& fee_policy)
{
    ExecutionAvailability out;
    out.submission_enabled = submission_enabled;
    out.fee_policy_approved = feeSafetyPolicyApproved(fee_policy);
    if (!out.submission_enabled)
        out.blocker = "submission_disabled";
    else if (!out.fee_policy_approved)
        out.blocker = "fee_policy_unapproved";
    else
        out.blocker = nullptr;
    return out;
}

inline ExecutionAvailability productionExecutionAvailability()
{
    return executionAvailability(
        kTransactionSubmissionEnabled, productionFeeSafetyPolicy());
}

} // namespace field

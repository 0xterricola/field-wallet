#pragma once

// Read-only summary of the gates that keep wallet-owned execution closed,
// published in wallet_status so the UI can explain why confirmation is
// unavailable. It mirrors the gates; it never opens them. Execution itself
// re-checks every gate (approval_execute_transaction_impl), so a UI that
// ignored this summary still could not submit.

#include "submission_gate.h"
#include "testnet_activation.h"

namespace field {

struct ExecutionAvailability {
    bool submission_enabled = false;
    // First closed gate, in the order execution checks them; nullptr when
    // submission is open. Fees are not a gate: each transaction's reviewed
    // fee is approved by the user's confirmation (public_fee_safety.h).
    const char* blocker = "submission_disabled";
};

// `environment_refusal` is the testnet environment gate's answer
// (testnet_activation.h) for an open master switch; it closes submission.
inline ExecutionAvailability executionAvailability(
    bool submission_enabled,
    const char* environment_refusal = nullptr)
{
    ExecutionAvailability out;
    out.submission_enabled = submission_enabled && environment_refusal == nullptr;
    if (!submission_enabled)
        out.blocker = "submission_disabled";
    else if (environment_refusal != nullptr)
        out.blocker = environment_refusal;
    else
        out.blocker = nullptr;
    return out;
}

// Shared authorization decision for execution and wallet_status.
inline const char* configuredSubmissionRefusal(
    bool build_enabled,
    const TestnetSubmissionEnvironment& environment)
{
    if (!build_enabled || !kTransactionSubmissionEnabled)
        return "submission_disabled";

    if constexpr (kTestnetReleaseBuild) {
        return testnetReleaseRefusal(
            environment.wallet_open,
            environment.config_path,
            environment.storage_path,
            environment.verified_zone_id);
    }

    return testnetSubmissionRefusal(build_enabled, environment);
}

inline ExecutionAvailability productionExecutionAvailability(
    const TestnetSubmissionEnvironment& environment)
{
    return executionAvailability(
        kTransactionSubmissionEnabled,
        kTransactionSubmissionEnabled
            ? configuredSubmissionRefusal(kTransactionSubmissionEnabled, environment)
            : nullptr);
}

} // namespace field

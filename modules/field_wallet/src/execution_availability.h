#pragma once

// Read-only summary of the gates that keep wallet-owned execution closed,
// published in wallet_status so the UI can explain why confirmation is
// unavailable. It mirrors the gates; it never opens them. Execution itself
// re-checks every gate (approval_execute_transaction_impl), so a UI that
// ignored this summary still could not submit.

#include "public_fee_safety.h"
#include "submission_gate.h"
#include "testnet_activation.h"

namespace field {

struct ExecutionAvailability {
    bool submission_enabled = false;
    bool fee_policy_approved = false;
    // First closed gate, in the order execution checks them; nullptr when
    // both gates are open.
    const char* blocker = "submission_disabled";
};

// `environment_refusal` is the testnet environment gate's answer
// (testnet_activation.h) for an open master switch; it closes submission.
inline ExecutionAvailability executionAvailability(
    bool submission_enabled,
    const FeeSafetyPolicy& fee_policy,
    const char* environment_refusal = nullptr)
{
    ExecutionAvailability out;
    out.submission_enabled = submission_enabled && environment_refusal == nullptr;
    out.fee_policy_approved = feeSafetyPolicyApproved(fee_policy);
    if (!submission_enabled)
        out.blocker = "submission_disabled";
    else if (environment_refusal != nullptr)
        out.blocker = environment_refusal;
    else if (!out.fee_policy_approved)
        out.blocker = "fee_policy_unapproved";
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

#if defined(FIELD_WALLET_LOCAL_DEVNET_BUILD)
    // Local devnet build: only the fresh preflight decides (local_devnet.h).
    if (!environment.wallet_open || environment.config_path.empty() ||
        environment.storage_path.empty())
        return "devnet_wallet_not_open";
    if (environment.devnet_refusal != nullptr)
        return environment.devnet_refusal;
    if (environment.verified_zone_id.empty())
        return "devnet_zone_unverified";
    return nullptr;
#endif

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
        executionFeeSafetyPolicy(TransactionRequestKind::PublicNativeTransfer),
        kTransactionSubmissionEnabled
            ? configuredSubmissionRefusal(kTransactionSubmissionEnabled, environment)
            : nullptr);
}

} // namespace field

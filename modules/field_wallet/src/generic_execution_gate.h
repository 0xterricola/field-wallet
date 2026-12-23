#pragma once

// Generic program execution: prepared, disabled.
//
// A reviewed public program call (program_call_review.h) is NOT executable on
// official LEZ Core 0.8.1: its generic adapter drops the explicit actor
// authorization these programs require (upstream correction c4a403de is not
// in an official release). This gate is the single place a future execution
// path must pass. It refuses unless ALL of:
//   1. Field is built with the capability on (kGenericProgramExecutionCapability,
//      a compile-time false; there is no flag that turns it on in this tree);
//   2. the running Core reports that it preserves actor authorization
//      (no official Core release reports this today);
//   3. the plan is well formed: every account named, the root mention in
//      range, signing requirements aligned with the accounts, the payer a
//      required signer, and every actor program verified for the zone.
// It never relaxes an actor check to make a call executable.

#include "generic_public_plan.h"

#include <set>
#include <string>

namespace field {

inline constexpr bool kGenericProgramExecutionCapability = false;
inline constexpr const char* kGenericExecutionBlocker =
    "official_core_actor_authorization_unavailable";

struct CoreExecutionCapabilities {
    bool preserves_actor_authorization = false;   // never true for official Core 0.8.1
};

inline const char* genericPlanError(const GenericPublicPlan& plan,
                                    const std::set<std::string>& verified_programs)
{
    if (plan.account_ids.empty() || plan.account_ids.size() != plan.signing_requirements.size())
        return "generic_plan_accounts_invalid";
    if (plan.root_mention >= plan.account_ids.size())
        return "generic_plan_root_invalid";
    if (plan.message.empty())
        return "generic_plan_message_empty";
    bool payer_signs = false;
    for (std::size_t i = 0; i < plan.account_ids.size(); ++i)
        if (plan.account_ids[i] == plan.payer_account_id && plan.signing_requirements[i])
            payer_signs = true;
    if (!payer_signs)
        return "generic_plan_payer_not_signer";
    if (plan.actor_program_ids.empty())
        return "generic_plan_actor_missing";
    for (const auto& program : plan.actor_program_ids)
        if (!verified_programs.contains(program))
            return "generic_plan_actor_unverified";
    return nullptr;
}

// Refusal code, or nullptr only when every gate above passes. `capability`
// defaults to the build constant; tests pass it explicitly to exercise the
// plan checks, and still cannot obtain execution from stock Core (gate 2).
inline const char* genericExecutionRefusal(const GenericPublicPlan& plan,
    const std::set<std::string>& verified_programs, const CoreExecutionCapabilities& core,
    bool capability = kGenericProgramExecutionCapability)
{
    if (!capability)
        return "generic_execution_capability_disabled";
    if (!core.preserves_actor_authorization)
        return kGenericExecutionBlocker;
    return genericPlanError(plan, verified_programs);
}

// What official LEZ Core 0.8.1 reports: no actor-authorization preservation.
inline CoreExecutionCapabilities officialCore081Capabilities()
{
    return {};
}

} // namespace field

#pragma once

#include "activity_scan_cursor.h"

namespace field {

struct ActivityRescanPlan {
    ActivityScanCursor baseline;
    std::string replacement_endpoint;
    std::vector<std::string> replacement_accounts;
    std::uint64_t observed_head_at_start;
    std::uint64_t target_block;

    bool operator==(const ActivityRescanPlan&) const = default;
};

inline std::optional<ActivityRescanPlan> makeActivityRescanPlan(
    const ActivityScanCursor& baseline,
    const std::string& endpoint,
    const std::vector<std::string>& inventory,
    std::uint64_t observed_head)
{
    if (!validActivityScanCursor(baseline) ||
        baseline.first_block == 0 ||
        observed_head < baseline.first_block)
        return std::nullopt;

    const ActivityScanCursor initial{
        endpoint,
        inventory,
        baseline.first_block,
        baseline.first_block,
        baseline.last_hash,
        0
    };

    if (!validActivityScanCursor(initial))
        return std::nullopt;

    return ActivityRescanPlan{
        baseline,
        endpoint,
        inventory,
        observed_head,
        std::min(baseline.last_block, observed_head)
    };
}

inline bool validActivityRescanPlan(
    const ActivityRescanPlan& plan)
{
    const auto expected = makeActivityRescanPlan(
        plan.baseline,
        plan.replacement_endpoint,
        plan.replacement_accounts,
        plan.observed_head_at_start);

    return expected && *expected == plan;
}

// This is a necessary policy check, not authorization to
// replace a snapshot. Persistence must additionally verify
// exact baseline identity and validated candidate evidence.
inline bool activityRescanCanPromote(
    const ActivityRescanPlan& plan,
    const ActivityScanCursor& current,
    const ActivityScanCursor& candidate,
    std::uint64_t observed_head)
{
    return validActivityRescanPlan(plan) &&
        current == plan.baseline &&
        validActivityScanCursor(candidate) &&
        candidate.endpoint_id == plan.replacement_endpoint &&
        candidate.public_accounts == plan.replacement_accounts &&
        candidate.first_block == plan.baseline.first_block &&
        candidate.last_block >= plan.target_block &&
        candidate.last_block <= observed_head;
}

} // namespace field

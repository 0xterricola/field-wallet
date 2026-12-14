#include <logos_test.h>

#include <cstring>

#include "execution_availability.h"

namespace {

bool blockerIs(const field::ExecutionAvailability& a, const char* code)
{
    return a.blocker != nullptr && std::strcmp(a.blocker, code) == 0;
}

} // namespace

LOGOS_TEST(execution_availability_production_has_submission_closed)
{
    // The master submission switch stays closed and is reported as the
    // blocker. Fees are never a gate: each reviewed fee is approved by the
    // user's confirmation.
    const auto a = field::productionExecutionAvailability(field::TestnetSubmissionEnvironment{});
    LOGOS_ASSERT_FALSE(a.submission_enabled);
    LOGOS_ASSERT_TRUE(blockerIs(a, "submission_disabled"));
    LOGOS_ASSERT_FALSE(field::kTransactionSubmissionEnabled);
    // Were the switch open, nothing else would block.
    LOGOS_ASSERT_TRUE(field::executionAvailability(true).blocker == nullptr);
}

LOGOS_TEST(execution_availability_reports_the_first_closed_gate)
{
    LOGOS_ASSERT_TRUE(blockerIs(field::executionAvailability(false), "submission_disabled"));
    LOGOS_ASSERT_TRUE(blockerIs(
        field::executionAvailability(false, "testnet_isolation_stale"), "submission_disabled"));
    LOGOS_ASSERT_TRUE(blockerIs(
        field::executionAvailability(true, "testnet_isolation_stale"), "testnet_isolation_stale"));
}

LOGOS_TEST(execution_availability_has_no_blocker_only_when_submission_is_open)
{
    const auto a = field::executionAvailability(true);
    LOGOS_ASSERT_TRUE(a.submission_enabled);
    LOGOS_ASSERT_TRUE(a.blocker == nullptr);
}

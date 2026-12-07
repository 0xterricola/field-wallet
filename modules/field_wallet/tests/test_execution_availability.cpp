#include <logos_test.h>

#include <cstring>

#include "execution_availability.h"

namespace {

field::FeeSafetyPolicy approvedPolicy()
{
    field::FeeSafetyPolicy policy;
    policy.max_review_age_blocks = 10;
    policy.absolute_max_fee = "1000";
    return policy;
}

bool blockerIs(const field::ExecutionAvailability& a, const char* code)
{
    return a.blocker != nullptr && std::strcmp(a.blocker, code) == 0;
}

} // namespace

LOGOS_TEST(execution_availability_production_has_the_policy_but_submission_closed)
{
    // The approved fee policy does not open execution: the master
    // submission switch stays closed and is reported as the blocker.
    const auto a = field::productionExecutionAvailability(field::TestnetSubmissionEnvironment{});
    LOGOS_ASSERT_FALSE(a.submission_enabled);
    LOGOS_ASSERT_TRUE(a.fee_policy_approved);
    LOGOS_ASSERT_TRUE(blockerIs(a, "submission_disabled"));
    LOGOS_ASSERT_FALSE(field::kTransactionSubmissionEnabled);
    // Were the switch open, the production policy would leave no blocker.
    LOGOS_ASSERT_TRUE(field::executionAvailability(
        true, field::productionFeeSafetyPolicy()).blocker == nullptr);
}

LOGOS_TEST(execution_availability_reports_the_first_closed_gate)
{
    LOGOS_ASSERT_TRUE(blockerIs(
        field::executionAvailability(false, approvedPolicy()), "submission_disabled"));
    LOGOS_ASSERT_TRUE(blockerIs(
        field::executionAvailability(true, field::FeeSafetyPolicy{}), "fee_policy_unapproved"));

    field::FeeSafetyPolicy partial;
    partial.max_review_age_blocks = 10;
    LOGOS_ASSERT_TRUE(blockerIs(
        field::executionAvailability(true, partial), "fee_policy_unapproved"));
}

LOGOS_TEST(execution_availability_has_no_blocker_only_when_both_gates_open)
{
    const auto a = field::executionAvailability(true, approvedPolicy());
    LOGOS_ASSERT_TRUE(a.submission_enabled);
    LOGOS_ASSERT_TRUE(a.fee_policy_approved);
    LOGOS_ASSERT_TRUE(a.blocker == nullptr);
}

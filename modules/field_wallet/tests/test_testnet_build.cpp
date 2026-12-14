#include <logos_test.h>

// Compiled only into field_wallet_testnet_build_tests, with
// FIELD_WALLET_TESTNET_SUBMISSION_BUILD defined, as the testnet-only build
// configuration compiles the module.

#include "execution_availability.h"
#include "public_fee_safety.h"
#include "submission_gate.h"
#include "testnet_activation.h"

#include <cstring>
#include <string>

#if !defined(FIELD_WALLET_TESTNET_SUBMISSION_BUILD)
#error "test_testnet_build.cpp must be compiled with FIELD_WALLET_TESTNET_SUBMISSION_BUILD"
#endif

LOGOS_TEST(testnet_build_opens_only_the_master_switch)
{
    LOGOS_ASSERT_TRUE(field::kTransactionSubmissionEnabled);
}

LOGOS_TEST(testnet_build_fails_closed_without_its_environment)
{
    // An ordinary environment: no opt-in, no disposable root, no wallet.
    field::TestnetSubmissionEnvironment env;
    const char* code = field::testnetSubmissionRefusal(field::kTransactionSubmissionEnabled, env);
    LOGOS_ASSERT_TRUE(code != nullptr &&
                      std::string(code) == "testnet_submission_not_requested");

    const auto a = field::productionExecutionAvailability(env);
    LOGOS_ASSERT_FALSE(a.submission_enabled);
    LOGOS_ASSERT_TRUE(a.blocker != nullptr &&
                      std::strcmp(a.blocker, "testnet_submission_not_requested") == 0);

    // Opted in, but no disposable wallet environment: still closed.
    const std::string zone(field::testnetZonePin()->zone_id);
    env.opt_in = zone.c_str();
    code = field::testnetSubmissionRefusal(field::kTransactionSubmissionEnabled, env);
    LOGOS_ASSERT_TRUE(code != nullptr &&
                      std::string(code) == "testnet_disposable_root_required");
}

LOGOS_TEST(testnet_build_has_no_fee_ceiling_and_fails_closed_for_unknown_routes)
{
    using Kind = field::TransactionRequestKind;
    LOGOS_ASSERT_TRUE(field::feeRouteSupported(
        field::executionFeeSafetyPolicy(Kind::TokenInitializeHolding)));
    LOGOS_ASSERT_FALSE(field::feeRouteSupported(
        field::executionFeeSafetyPolicy(Kind::TokenTransfer)));
    LOGOS_ASSERT_FALSE(field::feeRouteSupported(
        field::executionFeeSafetyPolicy(static_cast<Kind>(999))));
}

LOGOS_TEST(isolated_build_does_not_inherit_release_authorization)
{
    LOGOS_ASSERT_TRUE(field::kIsolatedTestnetSubmissionBuild);
    LOGOS_ASSERT_FALSE(field::kTestnetReleaseBuild);

    field::TestnetSubmissionEnvironment env;
    const auto pin = field::testnetZonePin();

    LOGOS_ASSERT_TRUE(pin.has_value());

    env.wallet_open = true;
    env.config_path = "/ordinary-wallet/config.json";
    env.storage_path = "/ordinary-wallet/storage.json";
    if (pin.has_value())
        env.verified_zone_id = std::string(pin->zone_id);

    const char* code = field::configuredSubmissionRefusal(true, env);

    LOGOS_ASSERT_EQ(std::string(code ? code : ""),
                    std::string("testnet_submission_not_requested"));

    LOGOS_ASSERT_FALSE(
        field::productionExecutionAvailability(env).submission_enabled);
}

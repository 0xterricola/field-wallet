#include <logos_test.h>

// Compiled only into field_wallet_local_devnet_tests, with
// FIELD_WALLET_LOCAL_DEVNET_BUILD defined, as the loopback demo Core is.

#include "execution_availability.h"
#include "execution_eligibility.h"
#include "local_devnet.h"
#include "submission_gate.h"

#include <cstring>
#include <string>

#if !defined(FIELD_WALLET_LOCAL_DEVNET_BUILD)
#error "test_local_devnet_build.cpp must be compiled with FIELD_WALLET_LOCAL_DEVNET_BUILD"
#endif

LOGOS_TEST(devnet_build_is_its_own_mode)
{
    LOGOS_ASSERT_TRUE(field::kLocalDevnetBuild);
    LOGOS_ASSERT_TRUE(field::kTransactionSubmissionEnabled);
    LOGOS_ASSERT_FALSE(field::kTestnetReleaseBuild);
    LOGOS_ASSERT_FALSE(field::kIsolatedTestnetSubmissionBuild);
    LOGOS_ASSERT_EQ(std::string(field::kDevnetBuildMarker),
                    std::string("FIELD_WALLET_LOCAL_DEVNET_BUILD_NOT_FOR_RELEASE"));
}

LOGOS_TEST(devnet_build_allows_public_send_only)
{
    using K = field::TransactionRequestKind;
    const bool all = field::kLocalDevnetAllRoutes;
#if defined(FIELD_WALLET_LOCAL_DEVNET_ALL_ROUTES)
    LOGOS_ASSERT_TRUE(all);
#else
    LOGOS_ASSERT_FALSE(all);
#endif
    LOGOS_ASSERT_EQ(field::kShieldingSubmissionEnabled, all);
    LOGOS_ASSERT_TRUE(field::supportedExecutionRoute(K::PublicNativeTransfer));
    // Public Send only, unless the all-routes acceptance variant is built;
    // program calls never run in either.
    for (const K kind : {K::PublicToOwnedPrivateNativeTransfer, K::PrivateToPublicNativeTransfer,
                         K::PrivateToOwnedPrivateNativeTransfer,
                         K::PublicToForeignPrivateNativeTransfer,
                         K::PrivateToForeignPrivateNativeTransfer,
                         K::PrivateToForeignPublicNativeTransfer})
        LOGOS_ASSERT_EQ(field::supportedExecutionRoute(kind), all);
    LOGOS_ASSERT_FALSE(field::supportedExecutionRoute(K::PublicProgramCallReview));
}

LOGOS_TEST(devnet_build_fails_closed_without_a_fresh_preflight)
{
    field::TestnetSubmissionEnvironment env;
    auto code = [&]() {
        const char* c = field::configuredSubmissionRefusal(field::kTransactionSubmissionEnabled, env);
        return std::string(c ? c : "");
    };
    LOGOS_ASSERT_EQ(code(), std::string("devnet_wallet_not_open"));
    env.wallet_open = true;
    env.config_path = "/fixture/config.json";
    env.storage_path = "/fixture/storage.json";
    LOGOS_ASSERT_EQ(code(), std::string("devnet_unverified"));      // default: never checked
    env.devnet_refusal = "devnet_chain_mismatch";
    LOGOS_ASSERT_EQ(code(), std::string("devnet_chain_mismatch"));
    env.devnet_refusal = nullptr;
    LOGOS_ASSERT_EQ(code(), std::string("devnet_zone_unverified"));
    env.verified_zone_id = std::string(64, 'a');
    LOGOS_ASSERT_EQ(code(), std::string());

    // A testnet opt-in or authorization changes nothing here.
    env.devnet_refusal = "devnet_root_unsafe";
    env.opt_in = "lez-testnet";
    LOGOS_ASSERT_EQ(code(), std::string("devnet_root_unsafe"));
    const auto a = field::productionExecutionAvailability(env);
    LOGOS_ASSERT_FALSE(a.submission_enabled);
    LOGOS_ASSERT_TRUE(a.blocker != nullptr && std::strcmp(a.blocker, "devnet_root_unsafe") == 0);
}

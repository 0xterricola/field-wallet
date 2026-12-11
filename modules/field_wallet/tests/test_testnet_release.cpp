#include <logos_test.h>
#include "execution_availability.h"
#include "submission_gate.h"
#include "testnet_activation.h"
#include <cstring>
#include <string>

#include "execution_availability.h"
#include <string>

namespace {

field::TestnetSubmissionEnvironment releaseEnvironment()
{
    field::TestnetSubmissionEnvironment env;
    const auto pin = field::testnetZonePin();
    env.wallet_open = true;
    env.config_path = "/ordinary-wallet/config.json";
    env.storage_path = "/ordinary-wallet/storage.json";
    if (pin.has_value())
        env.verified_zone_id = std::string(pin->zone_id);
    return env;
}

std::string refusalCode(const field::TestnetSubmissionEnvironment& env)
{
    const char* code = field::configuredSubmissionRefusal(true, env);
    return code ? code : "";
}

} // namespace

LOGOS_TEST(release_build_requires_no_sandbox_activation)
{
    LOGOS_ASSERT_TRUE(field::kTestnetReleaseBuild);
    LOGOS_ASSERT_TRUE(field::kTransactionSubmissionEnabled);
    LOGOS_ASSERT_FALSE(field::kIsolatedTestnetSubmissionBuild);

    const auto env = releaseEnvironment();

    LOGOS_ASSERT_TRUE(field::testnetZonePin().has_value());
    LOGOS_ASSERT_TRUE(env.opt_in == nullptr);
    LOGOS_ASSERT_FALSE(env.disposable_root.has_value());
    LOGOS_ASSERT_FALSE(env.authorization.has_value());
    LOGOS_ASSERT_TRUE(env.session_nonce.empty());
    LOGOS_ASSERT_TRUE(refusalCode(env).empty());

    const auto availability = field::productionExecutionAvailability(env);
    LOGOS_ASSERT_TRUE(availability.submission_enabled);
    LOGOS_ASSERT_TRUE(availability.fee_policy_approved);
    LOGOS_ASSERT_TRUE(availability.blocker == nullptr);
}

LOGOS_TEST(release_build_refuses_missing_or_wrong_zone)
{
    auto env = releaseEnvironment();
    env.verified_zone_id.clear();

    LOGOS_ASSERT_EQ(refusalCode(env),
                    std::string("testnet_zone_unverified"));
    LOGOS_ASSERT_FALSE(
        field::productionExecutionAvailability(env).submission_enabled);

    env.verified_zone_id = std::string(64, 'f');

    LOGOS_ASSERT_EQ(refusalCode(env),
                    std::string("testnet_zone_unverified"));
    LOGOS_ASSERT_FALSE(
        field::productionExecutionAvailability(env).submission_enabled);
}

LOGOS_TEST(release_build_requires_open_wallet_and_paths)
{
    auto env = releaseEnvironment();
    env.wallet_open = false;

    LOGOS_ASSERT_EQ(refusalCode(env),
                    std::string("testnet_wallet_not_open"));

    env = releaseEnvironment();
    env.config_path.clear();

    LOGOS_ASSERT_EQ(refusalCode(env),
                    std::string("testnet_wallet_not_open"));

    env = releaseEnvironment();
    env.storage_path.clear();

    LOGOS_ASSERT_EQ(refusalCode(env),
                    std::string("testnet_wallet_not_open"));
}

LOGOS_TEST(release_build_preserves_master_refusal)
{
    const auto env = releaseEnvironment();
    const char* code = field::configuredSubmissionRefusal(false, env);

    LOGOS_ASSERT_EQ(std::string(code ? code : ""),
                    std::string("submission_disabled"));
}

LOGOS_TEST(release_zone_consistency_requires_existing_binding)
{
    const auto pin = field::testnetZonePin();
    LOGOS_ASSERT_TRUE(pin.has_value());

    const std::string zone(pin->zone_id);
    const std::string endpoint(pin->sequencer);

    const nlohmann::json config = {
        {"zone_id", zone},
        {"sequencer", {{"sequencer_addr", endpoint}}}
    };

    LOGOS_ASSERT_TRUE(
        field::releaseZoneStillMatches(zone, endpoint, config));

    LOGOS_ASSERT_TRUE(
        field::releaseZoneStillMatches(
            zone, endpoint + "/", config));

    for (const auto& suffix : {
            "//", "/rpc", "?x=1", "/?x=1",
            "#fragment", ":443", ".invalid"
        }) {
        LOGOS_ASSERT_FALSE(
            field::releaseZoneStillMatches(
                zone, endpoint + suffix, config));
    }

    LOGOS_ASSERT_FALSE(
        field::releaseZoneStillMatches(
            zone, "http://testnet.lez.logos.co/", config));


    LOGOS_ASSERT_FALSE(
        field::releaseZoneStillMatches("", endpoint, config));

    LOGOS_ASSERT_FALSE(
        field::releaseZoneStillMatches(zone, "", config));

    LOGOS_ASSERT_FALSE(
        field::releaseZoneStillMatches(
            zone, "https://other.invalid", config));

    LOGOS_ASSERT_FALSE(
        field::releaseZoneStillMatches(
            zone, endpoint, nlohmann::json()));

    auto changed = config;
    changed.erase("zone_id");

    LOGOS_ASSERT_FALSE(
        field::releaseZoneStillMatches(zone, endpoint, changed));

    changed = config;
    changed["zone_id"] = std::string(64, 'f');

    LOGOS_ASSERT_FALSE(
        field::releaseZoneStillMatches(zone, endpoint, changed));

    changed = config;
    changed["sequencer"]["sequencer_addr"] =
        "https://other.invalid";

    LOGOS_ASSERT_FALSE(
        field::releaseZoneStillMatches(zone, endpoint, changed));
}

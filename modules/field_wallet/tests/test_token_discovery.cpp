#include <logos_test.h>
#include "token_discovery.h"

namespace {

std::string accountWithActor(
    const std::string& program,
    const std::string& data)
{
    return nlohmann::json{
        {"nonce", "1"},
        {"actor_states", nlohmann::json::array({
            {{"program", program}, {"data", data}}
        })}
    }.dump();
}

const std::string kVesttest =
    "000800000056455354544553540010a5d4e800000000000000000000000000";

} // namespace

LOGOS_TEST(token_discovery_reads_vesttest)
{
    const auto token = field::discoverTokenDefinition(
        accountWithActor(field::kTokenDiscoveryProgram, kVesttest));

    LOGOS_ASSERT_TRUE(token.has_value());
    LOGOS_ASSERT_EQ(token->name, std::string("VESTTEST"));
    LOGOS_ASSERT_EQ(field::tokenQuantityDecimal(token->supply_le),
                    std::string("1000000000000"));
}

LOGOS_TEST(token_discovery_refuses_wrong_program)
{
    LOGOS_ASSERT_FALSE(field::discoverTokenDefinition(
        accountWithActor(std::string(64, 'a'), kVesttest)).has_value());
}

LOGOS_TEST(token_discovery_refuses_duplicate_actor)
{
    auto account = nlohmann::json::parse(
        accountWithActor(field::kTokenDiscoveryProgram, kVesttest));
    const auto actor = account["actor_states"][0];
    account["actor_states"].push_back(actor);

    LOGOS_ASSERT_FALSE(
        field::discoverTokenDefinition(account.dump()).has_value());
}

LOGOS_TEST(token_discovery_refuses_unverified_state)
{
    LOGOS_ASSERT_FALSE(field::discoverTokenDefinition("").has_value());
    LOGOS_ASSERT_FALSE(field::discoverTokenDefinition("{}").has_value());
    LOGOS_ASSERT_FALSE(field::discoverTokenDefinition(
        accountWithActor(field::kTokenDiscoveryProgram, "zz")).has_value());
}

LOGOS_TEST(token_discovery_checks_observed_loader_header)
{
    std::string loader;
    for (unsigned i = 0; i < 32; ++i)
        loader += "fe";

    LOGOS_ASSERT_TRUE(field::matchesObservedTokenProgram(
        accountWithActor(loader, field::kObservedTokenHeader)));

    std::string changed = field::kObservedTokenHeader;
    changed[2] = '0';

    LOGOS_ASSERT_FALSE(field::matchesObservedTokenProgram(
        accountWithActor(loader, changed)));

    LOGOS_ASSERT_FALSE(field::matchesObservedTokenProgram(
        accountWithActor(std::string(64, 'a'),
                         field::kObservedTokenHeader)));
}

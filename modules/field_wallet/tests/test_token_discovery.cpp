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
    "000800000056455354544553540010a5d4e8000000000000000000000000";

} // namespace

LOGOS_TEST(token_discovery_reads_vesttest)
{
    const auto token = field::discoverTokenDefinition(
        accountWithActor(field::kTokenDiscoveryProgram, kVesttest));

    LOGOS_ASSERT_TRUE(token.has_value());
    LOGOS_ASSERT_EQ(token->name, std::string("VESTTEST"));
    LOGOS_ASSERT_TRUE(token->authority_known);
    LOGOS_ASSERT_FALSE(token->authority.has_value());
    LOGOS_ASSERT_FALSE(token->metadata_id.has_value());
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


LOGOS_TEST(token_inspection_detects_uninitialized_holding)
{
    const auto result = field::inspectTokenHolding(
        accountWithActor(std::string(64, '0'),
                         std::string(32, '0')),
        std::string(64, 'a'));

    LOGOS_ASSERT_EQ(result.status, std::string("not_initialized"));
    LOGOS_ASSERT_FALSE(result.balance_raw.has_value());
}

LOGOS_TEST(token_inspection_preserves_zero_balance)
{
    const auto result = field::inspectTokenHolding(
        accountWithActor(field::kTokenDiscoveryProgram,
            "01" + std::string(64, 'a') + std::string(32, '0')),
        std::string(64, 'a'));

    LOGOS_ASSERT_EQ(result.status, std::string("initialized"));
    LOGOS_ASSERT_TRUE(result.balance_raw.has_value());
    LOGOS_ASSERT_EQ(*result.balance_raw, std::string("0"));
}

LOGOS_TEST(token_inspection_preserves_full_width_balance)
{
    const auto result = field::inspectTokenHolding(
        accountWithActor(field::kTokenDiscoveryProgram,
            "01" + std::string(64, 'a') + std::string(32, 'f')),
        std::string(64, 'a'));

    LOGOS_ASSERT_EQ(result.status, std::string("initialized"));
    LOGOS_ASSERT_TRUE(result.balance_raw.has_value());
    LOGOS_ASSERT_EQ(*result.balance_raw,
        std::string("340282366920938463463374607431768211455"));
}

LOGOS_TEST(token_inspection_detects_conflicting_definition)
{
    const auto result = field::inspectTokenHolding(
        accountWithActor(field::kTokenDiscoveryProgram,
            "01" + std::string(64, 'b') + std::string(32, '0')),
        std::string(64, 'a'));

    LOGOS_ASSERT_EQ(result.status, std::string("conflicting_token"));
    LOGOS_ASSERT_FALSE(result.balance_raw.has_value());
}

LOGOS_TEST(token_inspection_refuses_ambiguous_responses)
{
    const std::string definition(64, 'a');

    for (const auto& raw : {
            std::string(),
            std::string("{}"),
            accountWithActor(field::kTokenDiscoveryProgram, "zz"),
            accountWithActor(field::kTokenDiscoveryProgram, kVesttest),
            accountWithActor(field::kTokenDiscoveryProgram,
                "00" + definition + std::string(32, '0'))}) {

        const auto result = field::inspectTokenHolding(raw, definition);
        LOGOS_ASSERT_EQ(result.status, std::string("unable_to_verify"));
        LOGOS_ASSERT_FALSE(result.balance_raw.has_value());
    }
}

LOGOS_TEST(token_inspection_refuses_duplicate_actor)
{
    auto account = nlohmann::json::parse(
        accountWithActor(field::kTokenDiscoveryProgram,
            "01" + std::string(64, 'a') + std::string(32, '0')));

    const auto actor = account["actor_states"][0];
    account["actor_states"].push_back(actor);

    const auto result = field::inspectTokenHolding(
        account.dump(), std::string(64, 'a'));

    LOGOS_ASSERT_EQ(result.status, std::string("unable_to_verify"));
    LOGOS_ASSERT_FALSE(result.balance_raw.has_value());
}


LOGOS_TEST(token_discovery_reports_specific_failures)
{
    std::string reason;

    LOGOS_ASSERT_FALSE(
        field::discoverTokenDefinition("", &reason).has_value());
    LOGOS_ASSERT_EQ(reason, std::string("token_account_unavailable"));

    LOGOS_ASSERT_FALSE(
        field::discoverTokenDefinition("{}", &reason).has_value());
    LOGOS_ASSERT_EQ(reason, std::string("token_account_malformed"));

    LOGOS_ASSERT_FALSE(field::discoverTokenDefinition(
        accountWithActor(std::string(64, 'a'), kVesttest),
        &reason).has_value());
    LOGOS_ASSERT_EQ(reason, std::string("token_actor_missing"));

    LOGOS_ASSERT_FALSE(field::discoverTokenDefinition(
        accountWithActor(field::kTokenDiscoveryProgram, "00"),
        &reason).has_value());
    LOGOS_ASSERT_EQ(reason, std::string("token_definition_invalid"));

    LOGOS_ASSERT_TRUE(field::discoverTokenDefinition(
        accountWithActor(field::kTokenDiscoveryProgram, kVesttest),
        &reason).has_value());
    LOGOS_ASSERT_TRUE(reason.empty());
}

LOGOS_TEST(token_discovery_distinguishes_actor_state_variants)
{
    const std::string definition =
        "001b000000" + std::string(54, '4') + std::string(34, '0');

    LOGOS_ASSERT_TRUE(field::discoverTokenDefinition(
        accountWithActor(field::kTokenDiscoveryProgram, definition))
        .has_value());

    const auto holding = field::inspectTokenHolding(
        accountWithActor(field::kTokenDiscoveryProgram, definition),
        std::string(64, 'a'));

    LOGOS_ASSERT_EQ(holding.status, std::string("unable_to_verify"));
}

LOGOS_TEST(token_inspection_accepts_empty_actor_state)
{
    const auto result = field::inspectTokenHolding(
        accountWithActor(field::kTokenDiscoveryProgram, ""),
        std::string(64, 'a'));

    LOGOS_ASSERT_EQ(result.status, std::string("not_initialized"));
    LOGOS_ASSERT_FALSE(result.balance_raw.has_value());
}

LOGOS_TEST(token_discovery_keeps_schema_selection_strict)
{
    // Historical metadata-plus-authority encoding is not actor state.
    const std::string modern = kVesttest + "00";
    std::string reason;

    LOGOS_ASSERT_FALSE(field::discoverTokenDefinition(
        accountWithActor(field::kTokenDiscoveryProgram, modern),
        &reason).has_value());

    LOGOS_ASSERT_EQ(reason, std::string("token_definition_invalid"));

    // Truncation and trailing bytes must remain invalid.
    LOGOS_ASSERT_FALSE(field::discoverTokenDefinition(
        accountWithActor(field::kTokenDiscoveryProgram,
                         kVesttest.substr(0, kVesttest.size() - 2)))
        .has_value());
}

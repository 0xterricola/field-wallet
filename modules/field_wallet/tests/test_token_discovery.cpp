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

const std::string kProgram(64, 'c');
const std::string kZone(64, 'd');
const std::string kHeader =
    "00" + std::string(64, 'a') +
    std::string(64, 'b') + "00";

const std::string kVesttest =
    "000800000056455354544553540010a5d4e8000000000000000000000000";

} // namespace

LOGOS_TEST(token_discovery_reads_vesttest)
{
    const auto token = field::discoverTokenDefinition(
        accountWithActor(kProgram, kVesttest), kProgram);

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
        accountWithActor(std::string(64, 'a'), kVesttest), kProgram).has_value());
}

LOGOS_TEST(token_discovery_refuses_duplicate_actor)
{
    auto account = nlohmann::json::parse(
        accountWithActor(kProgram, kVesttest));
    const auto actor = account["actor_states"][0];
    account["actor_states"].push_back(actor);

    LOGOS_ASSERT_FALSE(
        field::discoverTokenDefinition(account.dump(), kProgram).has_value());
}

LOGOS_TEST(token_discovery_refuses_unverified_state)
{
    LOGOS_ASSERT_FALSE(field::discoverTokenDefinition("", kProgram).has_value());
    LOGOS_ASSERT_FALSE(field::discoverTokenDefinition("{}", kProgram).has_value());
    LOGOS_ASSERT_FALSE(field::discoverTokenDefinition(
        accountWithActor(kProgram, "zz"), kProgram).has_value());
}

LOGOS_TEST(token_discovery_checks_loader_header_structure)
{
    std::string loader;
    for (unsigned i = 0; i < 32; ++i)
        loader += "fe";

    LOGOS_ASSERT_TRUE(field::hasCompatibleProgramHeader(
        accountWithActor(loader, kHeader)));

    std::string changed = kHeader;
    changed[1] = '2';

    LOGOS_ASSERT_FALSE(field::hasCompatibleProgramHeader(
        accountWithActor(loader, changed)));

    LOGOS_ASSERT_FALSE(field::hasCompatibleProgramHeader(
        accountWithActor(std::string(64, 'a'),
                         kHeader)));
}


LOGOS_TEST(token_inspection_detects_uninitialized_holding)
{
    const auto result = field::inspectTokenHolding(
        accountWithActor(std::string(64, '0'),
                         std::string(32, '0')),
        std::string(64, 'a'), kProgram);

    LOGOS_ASSERT_EQ(result.status, std::string("not_initialized"));
    LOGOS_ASSERT_FALSE(result.balance_raw.has_value());
}

LOGOS_TEST(token_inspection_preserves_zero_balance)
{
    const auto result = field::inspectTokenHolding(
        accountWithActor(kProgram,
            "01" + std::string(64, 'a') + std::string(32, '0')),
        std::string(64, 'a'), kProgram);

    LOGOS_ASSERT_EQ(result.status, std::string("initialized"));
    LOGOS_ASSERT_TRUE(result.balance_raw.has_value());
    LOGOS_ASSERT_EQ(*result.balance_raw, std::string("0"));
}

LOGOS_TEST(token_inspection_preserves_full_width_balance)
{
    const auto result = field::inspectTokenHolding(
        accountWithActor(kProgram,
            "01" + std::string(64, 'a') + std::string(32, 'f')),
        std::string(64, 'a'), kProgram);

    LOGOS_ASSERT_EQ(result.status, std::string("initialized"));
    LOGOS_ASSERT_TRUE(result.balance_raw.has_value());
    LOGOS_ASSERT_EQ(*result.balance_raw,
        std::string("340282366920938463463374607431768211455"));
}

LOGOS_TEST(token_inspection_detects_conflicting_definition)
{
    const auto result = field::inspectTokenHolding(
        accountWithActor(kProgram,
            "01" + std::string(64, 'b') + std::string(32, '0')),
        std::string(64, 'a'), kProgram);

    LOGOS_ASSERT_EQ(result.status, std::string("conflicting_token"));
    LOGOS_ASSERT_FALSE(result.balance_raw.has_value());
}

LOGOS_TEST(token_inspection_refuses_ambiguous_responses)
{
    const std::string definition(64, 'a');

    for (const auto& raw : {
            std::string(),
            std::string("{}"),
            accountWithActor(kProgram, "zz"),
            accountWithActor(kProgram, kVesttest),
            accountWithActor(kProgram,
                "00" + definition + std::string(32, '0'))}) {

        const auto result = field::inspectTokenHolding(raw, definition, kProgram);
        LOGOS_ASSERT_EQ(result.status, std::string("unable_to_verify"));
        LOGOS_ASSERT_FALSE(result.balance_raw.has_value());
    }
}

LOGOS_TEST(token_inspection_refuses_duplicate_actor)
{
    auto account = nlohmann::json::parse(
        accountWithActor(kProgram,
            "01" + std::string(64, 'a') + std::string(32, '0')));

    const auto actor = account["actor_states"][0];
    account["actor_states"].push_back(actor);

    const auto result = field::inspectTokenHolding(
        account.dump(), std::string(64, 'a'), kProgram);

    LOGOS_ASSERT_EQ(result.status, std::string("unable_to_verify"));
    LOGOS_ASSERT_FALSE(result.balance_raw.has_value());
}


LOGOS_TEST(token_discovery_reports_specific_failures)
{
    std::string reason;

    LOGOS_ASSERT_FALSE(
        field::discoverTokenDefinition("", kProgram, &reason).has_value());
    LOGOS_ASSERT_EQ(reason, std::string("token_account_unavailable"));

    LOGOS_ASSERT_FALSE(
        field::discoverTokenDefinition("{}", kProgram, &reason).has_value());
    LOGOS_ASSERT_EQ(reason, std::string("token_account_malformed"));

    LOGOS_ASSERT_FALSE(field::discoverTokenDefinition(
        accountWithActor(std::string(64, 'a'), kVesttest), kProgram,
        &reason).has_value());
    LOGOS_ASSERT_EQ(reason, std::string("token_actor_missing"));

    LOGOS_ASSERT_FALSE(field::discoverTokenDefinition(
        accountWithActor(kProgram, "00"), kProgram,
        &reason).has_value());
    LOGOS_ASSERT_EQ(reason, std::string("token_definition_invalid"));

    LOGOS_ASSERT_TRUE(field::discoverTokenDefinition(
        accountWithActor(kProgram, kVesttest), kProgram,
        &reason).has_value());
    LOGOS_ASSERT_TRUE(reason.empty());
}

LOGOS_TEST(token_discovery_distinguishes_actor_state_variants)
{
    const std::string definition =
        "001b000000" + std::string(54, '4') + std::string(34, '0');

    LOGOS_ASSERT_TRUE(field::discoverTokenDefinition(
        accountWithActor(kProgram, definition), kProgram)
        .has_value());

    const auto holding = field::inspectTokenHolding(
        accountWithActor(kProgram, definition),
        std::string(64, 'a'), kProgram);

    LOGOS_ASSERT_EQ(holding.status, std::string("unable_to_verify"));
}

LOGOS_TEST(token_inspection_accepts_empty_actor_state)
{
    const auto result = field::inspectTokenHolding(
        accountWithActor(kProgram, ""),
        std::string(64, 'a'), kProgram);

    LOGOS_ASSERT_EQ(result.status, std::string("not_initialized"));
    LOGOS_ASSERT_FALSE(result.balance_raw.has_value());
}

LOGOS_TEST(token_discovery_keeps_schema_selection_strict)
{
    // Historical metadata-plus-authority encoding is not actor state.
    const std::string modern = kVesttest + "00";
    std::string reason;

    LOGOS_ASSERT_FALSE(field::discoverTokenDefinition(
        accountWithActor(kProgram, modern), kProgram,
        &reason).has_value());

    LOGOS_ASSERT_EQ(reason, std::string("token_definition_invalid"));

    // Truncation and trailing bytes must remain invalid.
    LOGOS_ASSERT_FALSE(field::discoverTokenDefinition(
        accountWithActor(kProgram,
                         kVesttest.substr(0, kVesttest.size() - 2)), kProgram)
        .has_value());
}


LOGOS_TEST(token_registry_supports_multiple_deployments)
{
    const std::string second(64, 'e');

    const nlohmann::json entry = {
        {"zoneId", kZone},
        {"programId", kProgram},
        {"loaderHeader", kHeader},
        {"abi", "actor_v04"}
    };

    auto alternate = entry;
    alternate["programId"] = second;

    nlohmann::json doc = {
        {"version", 1},
        {"deployments", nlohmann::json::array({entry, alternate})}
    };

    const auto registry = field::parseTokenProgramRegistry(doc.dump());
    LOGOS_ASSERT_TRUE(registry.has_value());

    std::string loader;
    for (unsigned i = 0; i < 32; ++i)
        loader += "fe";

    const auto state = accountWithActor(loader, kHeader);

    LOGOS_ASSERT_TRUE(field::matchesTrustedTokenProgram(
        *registry, kZone, kProgram, state));

    LOGOS_ASSERT_TRUE(field::matchesTrustedTokenProgram(
        *registry, kZone, second, state));

    LOGOS_ASSERT_FALSE(field::matchesTrustedTokenProgram(
        *registry, std::string(64, 'a'), kProgram, state));

    LOGOS_ASSERT_FALSE(field::matchesTrustedTokenProgram(
        *registry, kZone, std::string(64, 'b'), state));

    auto changed = kHeader;
    changed[2] = '9';

    LOGOS_ASSERT_FALSE(field::matchesTrustedTokenProgram(
        *registry, kZone, kProgram,
        accountWithActor(loader, changed)));

    doc["deployments"].push_back(entry);

    LOGOS_ASSERT_FALSE(
        field::parseTokenProgramRegistry(doc.dump()).has_value());
}

#include "token_deployment.h"

LOGOS_TEST(token_deployment_rejects_wrong_zone_header_and_context_before_reads)
{
    const auto& pin = field::kTokenDeployment;
    int reads = 0;
    auto read = [&](const std::string&) -> std::optional<std::string> {
        ++reads;
        return std::nullopt;
    };
    auto current = [] { return true; };
    auto raw = accountWithActor(std::string(pin.loader),
        "00" + std::string(pin.image) + std::string(pin.segment_accounts.front()) + "00");
    LOGOS_ASSERT_FALSE(field::verifyTokenDeployment(kZone, pin.program, raw, read, current));
    LOGOS_ASSERT_FALSE(field::verifyTokenDeployment(pin.zone, kProgram, raw, read, current));
    LOGOS_ASSERT_FALSE(field::verifyTokenDeployment(pin.zone, pin.program, raw, read, [] { return false; }));
    LOGOS_ASSERT_FALSE(field::verifyTokenDeployment(pin.zone, pin.program,
        accountWithActor(std::string(pin.loader), kHeader), read, current));
    LOGOS_ASSERT_EQ(reads, 0);
    LOGOS_ASSERT_FALSE(field::verifyTokenDeployment(pin.zone, pin.program, raw, read, current));
    LOGOS_ASSERT_EQ(reads, 1);
    LOGOS_ASSERT_TRUE(field::publishedTokenSymbol(kProgram).empty());
    LOGOS_ASSERT_TRUE(field::publishedTokenSymbol(
        "044b4d1cae0af8fc3ab2adf709be6159f40e01bd2ebb04ffd6befb509fc537a8") == "TKNA");
    LOGOS_ASSERT_TRUE(field::publishedTokenSymbol(
        "69f1cc53f040cac4e131e9e5ede5c70e7159fb1c6fb475f4ec6bd6561d85db9c") == "TKNB");
}

#include "token_deployment.h"

LOGOS_TEST(token_published_header_accepts_only_exact_image_chain_and_freeze)
{
    const auto prefix = "00" + std::string(field::kTokenDeployment.image) +
        std::string(field::kTokenSegments.front());
    const auto mutable_header = field::tokenDeploymentHeaderImmutable(prefix + "00");
    const auto immutable_header = field::tokenDeploymentHeaderImmutable(prefix + "01");
    LOGOS_ASSERT_TRUE(mutable_header.has_value() && !*mutable_header);
    LOGOS_ASSERT_TRUE(immutable_header.has_value() && *immutable_header);
    LOGOS_ASSERT_FALSE(field::tokenDeploymentHeaderImmutable(prefix + "02").has_value());
    auto wrong = prefix + "01";
    wrong[2] = wrong[2] == 'a' ? 'b' : 'a';
    LOGOS_ASSERT_FALSE(field::tokenDeploymentHeaderImmutable(wrong).has_value());
    wrong = prefix + "01";
    wrong[66] = wrong[66] == 'a' ? 'b' : 'a';
    LOGOS_ASSERT_FALSE(field::tokenDeploymentHeaderImmutable(wrong).has_value());
}


LOGOS_TEST(token_receive_link_setup_requires_entire_default_private_state)
{
    const auto state=[](const std::string& nonce, nlohmann::json actors) {
        return nlohmann::json{{"nonce",nonce},{"actor_states",actors}}.dump();
    };
    const auto empty=nlohmann::json::array();
    LOGOS_ASSERT_EQ(std::string(field::privateTokenReceiveLinkSetupState(state("0",empty))),std::string("eligible"));
    // A spent account with zero residual balance, even without actors.
    LOGOS_ASSERT_EQ(std::string(field::privateTokenReceiveLinkSetupState(state("1",empty))),std::string("requires_fresh_account"));
    // The absence of the requested token actor does not prove a pristine
    // account; even an empty unrelated actor must refuse.
    for(const auto& data:{std::string{},std::string(32,'0'),std::string("01")}) {
        const auto actors=nlohmann::json::array({{{"program",std::string(64,'0')},{"data",data}}});
        LOGOS_ASSERT_EQ(std::string(field::privateTokenReceiveLinkSetupState(state("0",actors))),std::string("requires_fresh_account"));
        LOGOS_ASSERT_EQ(field::inspectTokenHolding(state("0",actors),std::string(64,'a'),kProgram).status,std::string("not_initialized"));
    }
    for(const auto& raw:{std::string{},std::string("{}"),state("00",empty),state("0",nlohmann::json::object())})
        LOGOS_ASSERT_EQ(std::string(field::privateTokenReceiveLinkSetupState(raw)),std::string("unable_to_verify"));
}


#include "token_receive_recovery_store.h"
LOGOS_TEST(recovered_link_cache_is_scope_bound_owner_only_and_never_overwrites)
{
    const auto holder=std::string(64,'a'),definition=std::string(64,'b'),scope=std::string(64,'c');
    const std::string zone(field::kTokenDeployment.zone),link="field-token-receive:v1:"+std::string(1995,'A');
    auto dirs=(std::filesystem::temp_directory_path()/"field-link-cache-XXXXXX").string();
    char* directory=::mkdtemp(dirs.data());LOGOS_ASSERT_TRUE(directory!=nullptr);
    const auto dir=std::filesystem::canonical(directory);
    struct Clean{std::filesystem::path p;~Clean(){std::error_code ec;std::filesystem::remove_all(p,ec);}}clean{dir};
    using namespace field::token_review;
    auto absent=readRecoveredReceiveLink(dir,scope,zone,holder,definition);
    LOGOS_ASSERT_TRUE(absent.safe&&!absent.link);
    LOGOS_ASSERT_TRUE(persistRecoveredReceiveLink(dir,scope,zone,holder,definition,link));
    const auto saved=readRecoveredReceiveLink(dir,scope,zone,holder,definition);
    LOGOS_ASSERT_TRUE(saved.safe&&saved.link&&*saved.link==link);
    LOGOS_ASSERT_TRUE(persistRecoveredReceiveLink(dir,scope,zone,holder,definition,link));
    std::string different=link;different[24]='B';
    LOGOS_ASSERT_FALSE(persistRecoveredReceiveLink(dir,scope,zone,holder,definition,different));
    LOGOS_ASSERT_TRUE(!readRecoveredReceiveLink(dir,std::string(64,'d'),zone,holder,definition).link);
    LOGOS_ASSERT_TRUE(!readRecoveredReceiveLink(dir,scope,zone,std::string(64,'d'),definition).link);
    auto name=recoveredReceiveLinkFilename(scope,zone,holder,definition);LOGOS_ASSERT_TRUE(name.has_value());
    const auto file=dir/(*name);LOGOS_ASSERT_EQ(::chmod(file.c_str(),0644),0);
    LOGOS_ASSERT_FALSE(readRecoveredReceiveLink(dir,scope,zone,holder,definition).safe);
    LOGOS_ASSERT_EQ(::chmod(file.c_str(),0600),0);
    LOGOS_ASSERT_TRUE(std::filesystem::remove(file));
    std::filesystem::create_symlink("/dev/null",file);
    LOGOS_ASSERT_FALSE(readRecoveredReceiveLink(dir,scope,zone,holder,definition).safe);
    LOGOS_ASSERT_FALSE(persistRecoveredReceiveLink(dir,scope,zone,holder,definition,link));
}

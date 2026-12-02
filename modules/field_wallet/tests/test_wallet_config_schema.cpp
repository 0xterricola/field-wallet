#include <logos_test.h>

#include <string>

#include <nlohmann/json.hpp>

#include "wallet_config_schema.h"

namespace {
const std::string kAddr = "https://testnet.lez.logos.co";
}

LOGOS_TEST(wallet_config_fresh_uses_v04_sequencer_object)
{
    const auto config = field::walletConfigForV04(nlohmann::json(), kAddr);

    LOGOS_ASSERT_FALSE(config.contains("sequencers"));
    LOGOS_ASSERT_TRUE(config["sequencer"].is_object());
    LOGOS_ASSERT_EQ(config["sequencer"]["sequencer_addr"].get<std::string>(), kAddr);
    LOGOS_ASSERT_FALSE(config["sequencer"].contains("basic_auth"));
    LOGOS_ASSERT_FALSE(config.contains("zone_id"));
    LOGOS_ASSERT_EQ(config["seq_poll_timeout"].get<std::string>(), std::string("30s"));
    LOGOS_ASSERT_EQ(config["seq_tx_poll_max_blocks"].get<int>(), 15);
    LOGOS_ASSERT_EQ(config["seq_poll_max_retries"].get<int>(), 10);
    LOGOS_ASSERT_EQ(config["seq_block_poll_max_amount"].get<int>(), 100);
}

LOGOS_TEST(wallet_config_converts_v03_sequencers_array)
{
    const nlohmann::json legacy = {
        {"seq_poll_timeout", "12s"},
        {"seq_tx_poll_max_blocks", 5},
        {"sequencers", nlohmann::json::array({
            {{"sequencer_addr", "https://old.example"}, {"basic_auth", nullptr}}})},
    };

    const auto config = field::walletConfigForV04(legacy, kAddr);

    LOGOS_ASSERT_FALSE(config.contains("sequencers"));
    LOGOS_ASSERT_EQ(config["sequencer"]["sequencer_addr"].get<std::string>(), kAddr);
    LOGOS_ASSERT_EQ(config["seq_poll_timeout"].get<std::string>(), std::string("12s"));
    LOGOS_ASSERT_EQ(config["seq_tx_poll_max_blocks"].get<int>(), 5);
    LOGOS_ASSERT_FALSE(config["sequencer"].contains("basic_auth"));
}

LOGOS_TEST(wallet_config_keeps_auth_only_for_same_endpoint)
{
    const nlohmann::json auth = {{"username", "u"}, {"password", "p"}};

    const nlohmann::json legacy_same = {
        {"sequencers", nlohmann::json::array({
            {{"sequencer_addr", kAddr}, {"basic_auth", auth}}})}};
    LOGOS_ASSERT_EQ(field::walletConfigForV04(legacy_same, kAddr)["sequencer"]["basic_auth"], auth);

    const nlohmann::json v04_same = {
        {"sequencer", {{"sequencer_addr", kAddr}, {"basic_auth", auth}}}};
    LOGOS_ASSERT_EQ(field::walletConfigForV04(v04_same, kAddr)["sequencer"]["basic_auth"], auth);

    const nlohmann::json other = {
        {"sequencer", {{"sequencer_addr", "https://other.example"}, {"basic_auth", auth}}}};
    LOGOS_ASSERT_FALSE(
        field::walletConfigForV04(other, kAddr)["sequencer"].contains("basic_auth"));
}

LOGOS_TEST(wallet_config_preserves_existing_zone_and_unknown_keys)
{
    const std::string zone(64, 'a');
    const nlohmann::json existing = {
        {"zone_id", zone},
        {"fee_headroom_blocks", 7},
        {"sequencer", {{"sequencer_addr", kAddr}}}};

    const auto config = field::walletConfigForV04(existing, kAddr);

    LOGOS_ASSERT_EQ(config["zone_id"].get<std::string>(), zone);
    LOGOS_ASSERT_EQ(config["fee_headroom_blocks"].get<int>(), 7);
}

LOGOS_TEST(wallet_config_ignores_non_object_input)
{
    const auto config = field::walletConfigForV04(nlohmann::json::array({1, 2}), kAddr);
    LOGOS_ASSERT_TRUE(config.is_object());
    LOGOS_ASSERT_EQ(config["sequencer"]["sequencer_addr"].get<std::string>(), kAddr);
}

LOGOS_TEST(wallet_config_detects_legacy_v03_shape)
{
    const nlohmann::json legacy = {
        {"seq_poll_timeout", "12s"},
        {"sequencers", nlohmann::json::array({{{"sequencer_addr", kAddr}}})}};
    LOGOS_ASSERT_TRUE(field::isLegacyV03WalletConfig(legacy));

    LOGOS_ASSERT_FALSE(field::isLegacyV03WalletConfig(
        field::walletConfigForV04(legacy, kAddr)));
    LOGOS_ASSERT_FALSE(field::isLegacyV03WalletConfig(
        {{"sequencer", {{"sequencer_addr", kAddr}}}}));

    // Both keys present: the v0.4.1 object wins; not refused as legacy.
    nlohmann::json both = legacy;
    both["sequencer"] = {{"sequencer_addr", kAddr}};
    LOGOS_ASSERT_FALSE(field::isLegacyV03WalletConfig(both));

    LOGOS_ASSERT_FALSE(field::isLegacyV03WalletConfig(nlohmann::json()));
    LOGOS_ASSERT_FALSE(field::isLegacyV03WalletConfig(nlohmann::json::array()));
}

#pragma once

// Wallet config.json shape for LEZ v0.4.1.
//
// v0.4.1 `WalletConfig` requires one `sequencer` object
// ({"sequencer_addr", "basic_auth"?}) and ignores unknown keys. The 0.3
// `sequencers` array is not read, so a config carrying only that array fails
// to parse. `zone_id` is optional; when absent the wallet signs for whatever
// zone its sequencer reports. Field never invents a zone_id here.

#include <string>

#include <nlohmann/json.hpp>

namespace field {

// LEZ 3478211 WalletConfig.seq_block_poll_max_amount: blocks per
// getBlockRange RPC while a wallet scans the chain. 100 is LEZ's default and
// stays for new wallets. A restore scans from genesis, where a 100-block
// window can exceed the sequencer's 10 MiB response limit (-32008), so a new
// restore is configured with smaller batches, as the official LEZ wallet
// troubleshooting recommends. Bounded mitigation only, unverified until the
// restore-chunk test (scripts/e2e/restore-chunk-mitigation.py) passes on the
// target sequencer; it is not adaptive or resumable restore.
inline constexpr int kDefaultBlockPollMaxAmount = 100;
inline constexpr int kRestoreBlockPollMaxAmount = 5;

// A LEZ 0.3 wallet config carries the `sequencers` array and no v0.4.1
// `sequencer` object. Opening such a wallet with the v0.4 runtime is not a
// validated migration path, so Field refuses it explicitly.
inline bool isLegacyV03WalletConfig(const nlohmann::json& config)
{
    return config.is_object() &&
           config.contains("sequencers") &&
           !config.contains("sequencer");
}

inline nlohmann::json walletConfigForV04(
    const nlohmann::json& existing,
    const std::string& sequencer_addr)
{
    nlohmann::json config = existing.is_object()
        ? existing
        : nlohmann::json::object();

    if (config.empty()) {
        config["seq_poll_timeout"] = "30s";
        config["seq_tx_poll_max_blocks"] = 15;
        config["seq_poll_max_retries"] = 10;
        config["seq_block_poll_max_amount"] = kDefaultBlockPollMaxAmount;
    }

    // Carry credentials forward only when they were already configured for
    // the same endpoint, in either schema.
    nlohmann::json basic_auth;

    const auto sameEndpointAuth = [&](const nlohmann::json& entry) {
        if (entry.is_object() &&
            entry.value("sequencer_addr", std::string()) == sequencer_addr &&
            entry.contains("basic_auth") &&
            !entry["basic_auth"].is_null()) {
            basic_auth = entry["basic_auth"];
        }
    };

    if (config.contains("sequencers") && config["sequencers"].is_array() &&
        !config["sequencers"].empty()) {
        sameEndpointAuth(config["sequencers"].front());
    }

    if (config.contains("sequencer"))
        sameEndpointAuth(config["sequencer"]);

    config.erase("sequencers");

    nlohmann::json sequencer = {{"sequencer_addr", sequencer_addr}};

    if (!basic_auth.is_null())
        sequencer["basic_auth"] = basic_auth;

    config["sequencer"] = sequencer;

    return config;
}

// The config written for a NEW restore, before its wallet handle is opened
// (restore_guard.h writeConfig runs before createVault). Existing configs are
// never rewritten.
inline nlohmann::json walletConfigForNewRestore(const std::string& sequencer_addr)
{
    nlohmann::json config = walletConfigForV04(nlohmann::json::object(), sequencer_addr);
    config["seq_block_poll_max_amount"] = kRestoreBlockPollMaxAmount;
    return config;
}

} // namespace field

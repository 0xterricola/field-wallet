#pragma once

#include "account_readiness.h"
#include "token_definition_codec.h"

namespace field {

// Observed testnet deployment. Read-only compatibility pin,
// not an audited execution allowlist.
inline constexpr char kTokenDiscoveryZone[] =
    "52a0e23142834d7fd34215a14622015982d3c0b2e5c0252a74addf9bb6671bcb";

inline constexpr char kTokenDiscoveryProgram[] =
    "bf6d3a49d4fcc1651feedb069e6c79c2254d40f9856be616de422920b7998026";

inline constexpr char kObservedTokenHeader[] =
    "0054f2860c965d0251c0a86cb6608a111a47a3ca694237bcb59c0e93645fc6c8c7"
    "736efd2c9050f0189f613dbecd0c7a85bc474d3f2536b33cd29aa3ac19015ba900";

inline std::optional<std::string> tokenActorData(
    const std::string& raw,
    const std::string& program)
{
    if (!isLezPublicAccountJson(raw))
        return std::nullopt;

    const auto account = nlohmann::json::parse(raw);
    std::optional<std::string> selected;

    for (const auto& actor : account["actor_states"]) {
        if (actor["program"] != program)
            continue;
        if (selected.has_value())
            return std::nullopt;
        selected = actor["data"].get<std::string>();
    }
    return selected;
}

inline bool matchesObservedTokenProgram(const std::string& raw)
{
    // Native loader account: 32 bytes of 0xfe.
    std::string loader;
    for (unsigned i = 0; i < 32; ++i)
        loader += "fe";

    const auto state = tokenActorData(raw, loader);
    return state.has_value() && *state == kObservedTokenHeader;
}

inline std::optional<FungibleTokenDefinition> discoverTokenDefinition(
    const std::string& raw)
{
    const auto state = tokenActorData(raw, kTokenDiscoveryProgram);
    if (!state || state->empty() || state->size() > 2222)
        return std::nullopt;

    const auto nibble = [](char c) -> unsigned {
        return c <= '9' ? c - '0' : c - 'a' + 10;
    };

    std::vector<std::uint8_t> bytes;
    bytes.reserve(state->size() / 2);

    for (std::size_t i = 0; i < state->size(); i += 2)
        bytes.push_back(static_cast<std::uint8_t>(
            (nibble((*state)[i]) << 4) | nibble((*state)[i + 1])));

    return decodeTokenDefinition(bytes);
}

} // namespace field

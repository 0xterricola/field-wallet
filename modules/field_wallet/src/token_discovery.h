#pragma once

#include "account_readiness.h"
#include "token_definition_codec.h"
#include "token_holding_codec.h"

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
    const std::string& raw,
    std::string* reason = nullptr)
{
    const auto fail = [&](const char* code)
        -> std::optional<FungibleTokenDefinition> {
        if (reason)
            *reason = code;
        return std::nullopt;
    };

    if (reason)
        reason->clear();

    if (raw.empty())
        return fail("token_account_unavailable");

    if (!isLezPublicAccountJson(raw))
        return fail("token_account_malformed");

    const auto account = nlohmann::json::parse(raw);
    unsigned matches = 0;

    for (const auto& actor : account["actor_states"])
        if (actor["program"] == kTokenDiscoveryProgram)
            ++matches;

    if (matches == 0)
        return fail("token_actor_missing");

    if (matches != 1)
        return fail("token_actor_ambiguous");

    const auto state = tokenActorData(raw, kTokenDiscoveryProgram);

    if (!state || state->empty())
        return fail("token_state_empty");

    if (state->size() > 2222)
        return fail("token_state_oversized");

    const auto nibble = [](char c) -> unsigned {
        return c <= '9' ? c - '0' : c - 'a' + 10;
    };

    std::vector<std::uint8_t> bytes;
    bytes.reserve(state->size() / 2);

    for (std::size_t i = 0; i < state->size(); i += 2)
        bytes.push_back(static_cast<std::uint8_t>(
            (nibble((*state)[i]) << 4) | nibble((*state)[i + 1])));

    // The observed deployment's live state matches the older
    // metadata-only layout. This is read-only compatibility,
    // not authentication of the deployed executable.
    const auto definition = decodeTokenDefinition(
        bytes, TokenDefinitionLayout::LegacyMetadataOnly);

    if (!definition)
        return fail("token_definition_invalid");

    if (decodeTokenHolding(bytes).has_value())
        return fail("token_state_ambiguous");

    return definition;
}


struct TokenHoldingInspection {
    std::string status;
    std::optional<std::string> balance_raw;
};

inline TokenHoldingInspection inspectTokenHolding(
    const std::string& raw,
    const std::string& definition_id)
{
    const TokenHoldingInspection unknown{
        "unable_to_verify", std::nullopt};

    if (!detail::isLowerHexString(definition_id, 64) ||
        !isLezPublicAccountJson(raw))
        return unknown;

    const auto account = nlohmann::json::parse(raw);
    unsigned matches = 0;

    for (const auto& actor : account["actor_states"]) {
        if (actor["program"] == kTokenDiscoveryProgram)
            ++matches;
    }

    if (matches == 0)
        return {"not_initialized", std::nullopt};

    if (matches != 1)
        return unknown;

    const auto state = tokenActorData(raw, kTokenDiscoveryProgram);

    if (!state || state->size() != 98)
        return unknown;

    const auto nibble = [](char c) -> unsigned {
        return c <= '9' ? c - '0' : c - 'a' + 10;
    };

    std::vector<std::uint8_t> bytes;
    bytes.reserve(49);

    for (std::size_t i = 0; i < state->size(); i += 2)
        bytes.push_back(static_cast<std::uint8_t>(
            (nibble((*state)[i]) << 4) |
            nibble((*state)[i + 1])));

    const auto holding = decodeTokenHolding(bytes);

    if (!holding ||
        holding->kind != TokenHoldingKind::Fungible ||
        decodeTokenDefinition(bytes).has_value() ||
        decodeTokenDefinition(
            bytes, TokenDefinitionLayout::LegacyMetadataOnly).has_value())
        return unknown;

    constexpr char hex[] = "0123456789abcdef";
    std::string actual_definition;

    for (const auto byte : holding->definition_id) {
        actual_definition += hex[byte >> 4];
        actual_definition += hex[byte & 15];
    }

    if (actual_definition != definition_id)
        return {"conflicting_token", std::nullopt};

    return {
        "initialized",
        tokenQuantityDecimal(holding->quantity_le)
    };
}

} // namespace field

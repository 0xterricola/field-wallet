#pragma once

#include "account_readiness.h"
#include <optional>
#include <set>
#include <stdexcept>
#include <vector>

namespace field {

// Bound the response to the provider SDK's wire budget. This is a read
// transport limit, not a transaction, state-size or fee policy.
inline constexpr std::size_t kPublicActorResponseLimit = 262144;
inline constexpr std::size_t kPublicActorDataHexLimit = 131072;

struct PublicActorStateLookup {
    std::string code;
    std::optional<std::string> data_hex;
};

inline PublicActorStateLookup selectPublicActorStateBounded(
    bool call_ok, const std::string& raw, const std::string& program_id,
    std::size_t response_limit, std::size_t data_hex_limit)
{
    if (!detail::isLowerHexString(program_id, 64))
        return {"invalid_request", std::nullopt};
    if (!call_ok || raw.empty())
        return {"public_state_unavailable", std::nullopt};
    if (raw.size() > response_limit)
        return {"public_state_too_large", std::nullopt};
    try {
        std::vector<std::set<std::string>> keys;
        auto callback = [&](int depth, nlohmann::json::parse_event_t event,
                            nlohmann::json& value) {
            if (depth > 8) throw std::runtime_error("depth");
            if (event == nlohmann::json::parse_event_t::object_start)
                keys.emplace_back();
            if (event == nlohmann::json::parse_event_t::key &&
                (keys.empty() || !keys.back().insert(value.get<std::string>()).second))
                throw std::runtime_error("duplicate key");
            if (event == nlohmann::json::parse_event_t::object_end)
                keys.pop_back();
            return true;
        };
        const auto doc = nlohmann::json::parse(raw, callback);
        if (!isLezPublicAccountJson(raw))
            return {"public_state_malformed", std::nullopt};
        std::set<std::string> programs;
        std::optional<std::string> selected;
        for (const auto& actor : doc["actor_states"]) {
            const auto program = actor["program"].get<std::string>();
            if (!programs.insert(program).second)
                return {"public_state_malformed", std::nullopt};
            if (program == program_id) {
                const auto data = actor["data"].get<std::string>();
                if (data.size() > data_hex_limit)
                    return {"public_state_too_large", std::nullopt};
                selected = data;
            }
        }
        return {"", selected};
    } catch (const std::exception&) {
        return {"public_state_malformed", std::nullopt};
    }
}

// Existing provider-facing limits remain unchanged.
inline PublicActorStateLookup selectPublicActorState(
    bool call_ok, const std::string& raw, const std::string& program_id)
{
    return selectPublicActorStateBounded(
        call_ok, raw, program_id,
        kPublicActorResponseLimit, kPublicActorDataHexLimit);
}

} // namespace field

#pragma once

#include "token_discovery.h"
#include "token_holding_codec.h"
#include "transaction_request_store.h"

#include <array>
#include <cstdint>
#include <optional>
#include <string>
#include <vector>

namespace field {

struct TokenInitializationPlan {
    std::vector<std::string> account_ids;
    std::uint64_t root_mention = 0;
    std::vector<bool> signing_requirements;
    std::vector<std::uint8_t> message;
    std::string payer_account_id;
    std::vector<std::string> actor_program_ids;
};

inline std::optional<TokenInitializationPlan> buildTokenInitializationPlan(
    const TransactionRequest& request,
    const std::string& verified_zone)
{
    if (!isValidTokenInitializationRequest(request) ||
        verified_zone != kTokenDiscoveryZone ||
        request.token_program_id != kTokenDiscoveryProgram)
        return std::nullopt;

    std::array<std::uint8_t, 32> definition{};

    const auto nibble = [](char c) -> unsigned {
        return c <= '9' ? c - '0' : c - 'a' + 10;
    };

    for (std::size_t i = 0; i < definition.size(); ++i) {
        definition[i] = static_cast<std::uint8_t>(
            (nibble(request.token_definition_id[i * 2]) << 4) |
            nibble(request.token_definition_id[i * 2 + 1]));
    }

    const auto encoded = encodeActorInitializeHolding(definition);

    TokenInitializationPlan plan;
    plan.account_ids = {
        request.account_id,
        request.token_definition_id
    };
    plan.signing_requirements = {true, false};
    plan.message.assign(encoded.begin(), encoded.end());
    plan.payer_account_id = request.account_id;
    plan.actor_program_ids = {
        request.token_program_id,
        request.token_program_id
    };

    return plan;
}

} // namespace field

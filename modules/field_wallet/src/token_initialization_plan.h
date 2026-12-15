#pragma once

#include "token_discovery.h"
#include "token_holding_codec.h"
#include "transaction_request_store.h"
#include "generic_public_plan.h"

#include <array>
#include <cstdint>
#include <optional>
#include <string>
#include <vector>

namespace field {

using TokenInitializationPlan = GenericPublicPlan;

inline std::optional<TokenInitializationPlan> buildTokenInitializationPlan(
    const TransactionRequest& request,
    const std::string& verified_zone)
{
    if (!isValidTokenInitializationRequest(request) ||
        !detail::isLowerHexString(verified_zone, 64))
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

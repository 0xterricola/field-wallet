#pragma once

// Offline plan for a public fungible-token holding initialization: the exact
// arguments LEZ Core's generic public transaction would receive. Planning
// only. Field journals, signs and submits no token transaction (see
// execution_eligibility.h: no token route is in the execution allowlist).

#include "generic_public_plan.h"
#include "token_holding_codec.h"

#include <algorithm>
#include <array>
#include <cstdint>
#include <optional>
#include <string>

namespace field {

using TokenInitializationPlan = GenericPublicPlan;

// Holder: the wallet-owned public account that pays and signs. The
// definition and program ids must be canonical lowercase 64-hex values,
// distinct from each other and from the holder.
inline std::optional<TokenInitializationPlan> buildTokenInitializationPlan(
    const std::string& holder,
    const std::string& definition,
    const std::string& program)
{
    const auto canonical = [](const std::string& value) {
        return value.size() == 64 &&
            std::all_of(value.begin(), value.end(), [](char c) {
                return (c >= '0' && c <= '9') || (c >= 'a' && c <= 'f');
            }) &&
            value.find_first_not_of('0') != std::string::npos;
    };
    if (!canonical(holder) || !canonical(definition) || !canonical(program) ||
        holder == definition || holder == program || definition == program)
        return std::nullopt;

    const auto nibble = [](char c) -> unsigned {
        return c <= '9' ? c - '0' : c - 'a' + 10;
    };
    std::array<std::uint8_t, 32> definition_bytes{};
    for (std::size_t i = 0; i < definition_bytes.size(); ++i)
        definition_bytes[i] = static_cast<std::uint8_t>(
            (nibble(definition[i * 2]) << 4) | nibble(definition[i * 2 + 1]));

    const auto encoded = encodeActorInitializeHolding(definition_bytes);

    TokenInitializationPlan plan;
    plan.account_ids = {holder, definition};
    plan.signing_requirements = {true, false};
    plan.message.assign(encoded.begin(), encoded.end());
    plan.payer_account_id = holder;
    plan.actor_program_ids = {program, program};
    return plan;
}

} // namespace field

#pragma once

#include "token_transfer_codec.h"

#include <algorithm>
#include <optional>
#include <string>
#include <vector>

namespace field {

struct TokenTransferPlan {
    std::vector<std::string> account_ids;
    std::uint64_t root_mention = 0;
    std::vector<bool> signing_requirements;
    std::vector<std::uint8_t> message;
    std::string payer_account_id;
    std::vector<std::string> actor_program_ids;
};

inline std::optional<TokenTransferPlan> buildTokenTransferPlan(
    const std::string& sender,
    const std::string& recipient,
    const std::string& definition,
    const std::string& program,
    const std::string& amount_le_hex)
{
    const auto canonical = [](const std::string& value, std::size_t size) {
        return value.size() == size &&
            std::all_of(value.begin(), value.end(), [](char c) {
                return (c >= '0' && c <= '9') ||
                       (c >= 'a' && c <= 'f');
            }) &&
            value.find_first_not_of('0') != std::string::npos;
    };

    if (!canonical(sender, 64) ||
        !canonical(recipient, 64) ||
        !canonical(definition, 64) ||
        !canonical(program, 64) ||
        !canonical(amount_le_hex, 32) ||
        sender == recipient ||
        sender == definition ||
        recipient == definition ||
        sender == program ||
        recipient == program ||
        definition == program)
        return std::nullopt;

    const auto nibble = [](char c) {
        return c <= '9' ? c - '0' : c - 'a' + 10;
    };

    const auto decode = [&](const std::string& hex, auto& output) {
        for (std::size_t i = 0; i < output.size(); ++i)
            output[i] = static_cast<std::uint8_t>(
                (nibble(hex[i * 2]) << 4) | nibble(hex[i * 2 + 1]));
    };

    ActorTokenTransfer transfer;
    decode(recipient, transfer.recipient);
    decode(amount_le_hex, transfer.amount_le);

    const auto encoded = encodeActorTransfer(transfer);

    TokenTransferPlan plan;
    plan.account_ids = {sender, recipient};
    plan.signing_requirements = {true, false};
    plan.message.assign(encoded.begin(), encoded.end());
    plan.payer_account_id = sender;
    plan.actor_program_ids = {program, program};

    return plan;
}

} // namespace field

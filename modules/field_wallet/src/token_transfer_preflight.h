#pragma once

#include "token_holding_codec.h"
#include "token_discovery.h"
#include "token_transfer_plan.h"

namespace field {

// Pure holding validation. The caller must independently verify
// deployment identity, account ownership, zone and actor provenance.
inline const char* tokenTransferHoldingError(
    const std::vector<std::uint8_t>& sender_data,
    const std::vector<std::uint8_t>& recipient_data,
    const std::array<std::uint8_t, 32>& definition,
    const std::array<std::uint8_t, 16>& amount)
{
    const auto sender =
        decodeTokenHolding(sender_data, TokenHoldingLayout::ActorV04);

    const auto recipient =
        decodeTokenHolding(recipient_data, TokenHoldingLayout::ActorV04);

    if (!sender || sender->definition_id != definition)
        return "token_sender_holding_invalid";

    if (!recipient || recipient->definition_id != definition)
        return "token_recipient_holding_invalid";

    bool nonzero = false;
    for (const auto byte : amount)
        nonzero |= byte != 0;

    if (!nonzero)
        return "token_amount_zero";

    // Compare unsigned 128-bit little-endian quantities exactly.
    for (std::size_t i = amount.size(); i > 0; --i) {
        const auto n = i - 1;

        if (amount[n] > sender->quantity_le[n])
            return "token_balance_insufficient";

        if (amount[n] < sender->quantity_le[n])
            break;
    }

    // Reject a recipient balance that would overflow u128.
    unsigned carry = 0;

    for (std::size_t i = 0; i < amount.size(); ++i) {
        const unsigned sum =
            static_cast<unsigned>(recipient->quantity_le[i]) +
            static_cast<unsigned>(amount[i]) + carry;

        carry = sum >> 8;
    }

    if (carry != 0)
        return "token_recipient_balance_overflow";

    return nullptr;
}

// Read-only account-state validation. Deployment trust and wallet
// context must be established separately by the calling endpoint.
inline const char* tokenTransferAccountError(
    const std::string& sender_raw,
    const std::string& recipient_raw,
    const std::string& sender,
    const std::string& recipient,
    const std::string& definition,
    const std::string& program,
    const std::string& amount_le_hex)
{
    const auto plan = buildTokenTransferPlan(
        sender, recipient, definition, program, amount_le_hex);

    if (!plan)
        return "token_transfer_invalid";

    const auto transfer = decodeActorTransfer(plan->message);
    if (!transfer)
        return "token_transfer_invalid";

    const auto nibble = [](char c) -> unsigned {
        return c <= '9' ? c - '0' : c - 'a' + 10;
    };

    const auto holdingBytes = [&](const std::string& raw)
        -> std::vector<std::uint8_t> {
        if (!isLezPublicAccountJson(raw))
            return {};

        const auto state = tokenActorData(raw, program);

        if (!state || !detail::isLowerHexString(*state, 98))
            return {};

        std::vector<std::uint8_t> bytes;
        bytes.reserve(49);

        for (std::size_t i = 0; i < state->size(); i += 2)
            bytes.push_back(static_cast<std::uint8_t>(
                (nibble((*state)[i]) << 4) |
                nibble((*state)[i + 1])));

        return bytes;
    };

    std::array<std::uint8_t, 32> definition_bytes{};

    for (std::size_t i = 0; i < definition_bytes.size(); ++i)
        definition_bytes[i] = static_cast<std::uint8_t>(
            (nibble(definition[i * 2]) << 4) |
            nibble(definition[i * 2 + 1]));

    return tokenTransferHoldingError(
        holdingBytes(sender_raw),
        holdingBytes(recipient_raw),
        definition_bytes,
        transfer->amount_le);
}

} // namespace field

#include <cstdint>
#include <stdexcept>
#include <string>
#include <string_view>
#include <vector>

#include <logos_test.h>

#include "token_transfer_codec.h"
#include "token_transfer_plan.h"

namespace {

std::vector<std::uint8_t>
bytesFromHex(std::string_view hex)
{
    if ((hex.size() % 2) != 0) {
        throw std::runtime_error(
            "hex input must have even length");
    }

    const auto nibble =
        [](char c) -> std::uint8_t {
            if (c >= '0' && c <= '9') {
                return static_cast<std::uint8_t>(
                    c - '0');
            }

            if (c >= 'a' && c <= 'f') {
                return static_cast<std::uint8_t>(
                    10 + (c - 'a'));
            }

            if (c >= 'A' && c <= 'F') {
                return static_cast<std::uint8_t>(
                    10 + (c - 'A'));
            }

            throw std::runtime_error(
                "invalid hex input");
        };

    std::vector<std::uint8_t> bytes;
    bytes.reserve(hex.size() / 2);

    for (std::size_t i = 0;
         i < hex.size();
         i += 2) {
        bytes.push_back(
            static_cast<std::uint8_t>(
                (nibble(hex[i]) << 4) |
                nibble(hex[i + 1])));
    }

    return bytes;
}

void assertTransferVector(
    std::string_view encoded_instruction,
    std::string_view expected_amount_le)
{
    const auto decoded =
        field::decodeTokenTransferInstruction(
            bytesFromHex(encoded_instruction));

    LOGOS_ASSERT_TRUE(
        decoded.has_value());

    LOGOS_ASSERT_EQ(
        field::tokenAmountLeHex(*decoded),
        std::string(expected_amount_le));
}

} // namespace

LOGOS_TEST(token_transfer_codec_matches_rc2_zero_vector) {
    assertTransferVector(
        "0000000000000000000000000000000000",
        "00000000000000000000000000000000");
}

LOGOS_TEST(token_transfer_codec_matches_rc2_one_vector) {
    assertTransferVector(
        "0001000000000000000000000000000000",
        "01000000000000000000000000000000");
}

LOGOS_TEST(token_transfer_codec_matches_rc2_500000_vector) {
    assertTransferVector(
        "0020a10700000000000000000000000000",
        "20a10700000000000000000000000000");
}

LOGOS_TEST(token_transfer_codec_matches_rc2_full_width_vector) {
    assertTransferVector(
        "0000ffeeddccbbaa998877665544332211",
        "00ffeeddccbbaa998877665544332211");
}

LOGOS_TEST(token_transfer_codec_rejects_wrong_size) {
    LOGOS_ASSERT_FALSE(
        field::decodeTokenTransferInstruction(
            bytesFromHex(
                "00010000000000000000000000000000"))
            .has_value());

    LOGOS_ASSERT_FALSE(
        field::decodeTokenTransferInstruction(
            bytesFromHex(
                "000100000000000000000000000000000000"))
            .has_value());
}

LOGOS_TEST(token_transfer_codec_rejects_non_transfer_variant) {
    LOGOS_ASSERT_FALSE(
        field::decodeTokenTransferInstruction(
            bytesFromHex(
                "0101000000000000000000000000000000"))
            .has_value());

    LOGOS_ASSERT_FALSE(
        field::decodeTokenTransferInstruction(
            bytesFromHex(
                "ff01000000000000000000000000000000"))
            .has_value());
}

LOGOS_TEST(token_transfer_actor_v04_matches_wire_vector) {
    field::ActorTokenTransfer transfer;
    transfer.recipient.fill(0x07);
    transfer.amount_le[0] = 0x20;
    transfer.amount_le[1] = 0xa1;
    transfer.amount_le[2] = 0x07;

    const auto encoded = field::encodeActorTransfer(transfer);

    const auto expected = bytesFromHex(
        "02"
        "07070707070707070707070707070707"
        "07070707070707070707070707070707"
        "20a10700000000000000000000000000");

    LOGOS_ASSERT_TRUE(
        std::vector<std::uint8_t>(
            encoded.begin(), encoded.end()) == expected);
}

LOGOS_TEST(token_transfer_actor_v04_preserves_u128) {
    field::ActorTokenTransfer transfer;
    transfer.recipient.fill(0x07);
    transfer.amount_le.fill(0xff);

    const auto encoded = field::encodeActorTransfer(transfer);
    const auto decoded = field::decodeActorTransfer(
        {encoded.begin(), encoded.end()});

    LOGOS_ASSERT_TRUE(decoded.has_value());
    LOGOS_ASSERT_TRUE(decoded->recipient == transfer.recipient);
    LOGOS_ASSERT_TRUE(decoded->amount_le == transfer.amount_le);
}

LOGOS_TEST(token_transfer_actor_v04_rejects_invalid_wire) {
    std::vector<std::uint8_t> encoded(49, 0);
    encoded[0] = 1;
    LOGOS_ASSERT_FALSE(field::decodeActorTransfer(encoded).has_value());

    encoded[0] = 2;
    encoded.pop_back();
    LOGOS_ASSERT_FALSE(field::decodeActorTransfer(encoded).has_value());

    encoded.resize(50);
    LOGOS_ASSERT_FALSE(field::decodeActorTransfer(encoded).has_value());
}

LOGOS_TEST(token_transfer_plan_actor_routing) {
    const std::string sender(64, '1');
    const std::string recipient(64, '2');
    const std::string definition(64, '3');
    const std::string program(64, '4');

    const auto plan = field::buildTokenTransferPlan(
        sender, recipient, definition, program,
        "01000000000000000000000000000000");

    LOGOS_ASSERT_TRUE(plan.has_value());
    LOGOS_ASSERT_EQ(plan->root_mention, std::uint64_t{0});
    LOGOS_ASSERT_EQ(plan->payer_account_id, sender);
    LOGOS_ASSERT_TRUE((plan->account_ids ==
        std::vector<std::string>{sender, recipient}));
    LOGOS_ASSERT_TRUE((plan->signing_requirements ==
        std::vector<bool>{true, false}));
    LOGOS_ASSERT_TRUE((plan->actor_program_ids ==
        std::vector<std::string>{program, program}));

    const auto message = field::decodeActorTransfer(plan->message);
    LOGOS_ASSERT_TRUE(message.has_value());
    LOGOS_ASSERT_EQ(message->recipient[0], uint8_t{0x22});
    LOGOS_ASSERT_EQ(message->amount_le[0], uint8_t{1});
}

LOGOS_TEST(token_transfer_plan_rejects_invalid_identity) {
    const std::string sender(64, '1');
    const std::string recipient(64, '2');
    const std::string definition(64, '3');
    const std::string program(64, '4');
    const std::string amount = "01000000000000000000000000000000";

    for (const auto& invalid : {
            sender, definition, program,
            std::string(64, '0'),
            std::string(64, 'F'),
            std::string("invalid")}) {
        LOGOS_ASSERT_FALSE(field::buildTokenTransferPlan(
            sender, invalid, definition, program, amount).has_value());
    }
}

LOGOS_TEST(token_transfer_plan_rejects_invalid_amount) {
    for (const auto& amount : {
            std::string(32, '0'),
            std::string(31, '1'),
            std::string(32, 'z'),
            std::string(32, 'F')}) {
        LOGOS_ASSERT_FALSE(field::buildTokenTransferPlan(
            std::string(64, '1'), std::string(64, '2'),
            std::string(64, '3'), std::string(64, '4'),
            amount).has_value());
    }
}

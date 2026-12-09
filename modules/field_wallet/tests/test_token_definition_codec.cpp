#include <logos_test.h>
#include "token_definition_codec.h"

namespace {

std::vector<std::uint8_t> vesttestFixture()
{
    return {
        0, 8, 0, 0, 0,
        86, 69, 83, 84, 84, 69, 83, 84,
        0, 16, 165, 212, 232, 0, 0, 0,
        0, 0, 0, 0, 0, 0, 0, 0,
        0, 0
    };
}

} // namespace

LOGOS_TEST(token_definition_decodes_vesttest)
{
    const auto token =
        field::decodeTokenDefinition(vesttestFixture());

    LOGOS_ASSERT_TRUE(token.has_value());
    LOGOS_ASSERT_EQ(token->name, std::string("VESTTEST"));
    LOGOS_ASSERT_EQ(
        field::tokenQuantityDecimal(token->supply_le),
        std::string("1000000000000"));
    LOGOS_ASSERT_FALSE(token->metadata_id.has_value());
    LOGOS_ASSERT_FALSE(token->authority.has_value());
}

LOGOS_TEST(token_definition_preserves_u128_precision)
{
    std::array<std::uint8_t, 16> amount{};
    LOGOS_ASSERT_EQ(
        field::tokenQuantityDecimal(amount), std::string("0"));

    amount.fill(255);
    LOGOS_ASSERT_EQ(
        field::tokenQuantityDecimal(amount),
        std::string("340282366920938463463374607431768211455"));
}

LOGOS_TEST(token_definition_decodes_optional_accounts)
{
    auto data = vesttestFixture();
    data.resize(29);
    data.push_back(1);
    data.insert(data.end(), 32, 0xab);
    data.push_back(1);
    data.insert(data.end(), 32, 0xcd);

    const auto token = field::decodeTokenDefinition(data);
    LOGOS_ASSERT_TRUE(token.has_value());
    LOGOS_ASSERT_TRUE(token->metadata_id.has_value());
    LOGOS_ASSERT_TRUE(token->authority.has_value());
    LOGOS_ASSERT_EQ((*token->metadata_id)[0], std::uint8_t(0xab));
    LOGOS_ASSERT_EQ((*token->authority)[31], std::uint8_t(0xcd));
}

LOGOS_TEST(token_definition_rejects_truncated_states)
{
    const auto valid = vesttestFixture();

    for (std::size_t i = 0; i < valid.size(); ++i) {
        const std::vector<std::uint8_t> truncated(
            valid.begin(), valid.begin() + i);
        LOGOS_ASSERT_FALSE(
            field::decodeTokenDefinition(truncated).has_value());
    }
}

LOGOS_TEST(token_definition_rejects_malformed_states)
{
    auto data = vesttestFixture();
    data[0] = 1;
    LOGOS_ASSERT_FALSE(field::decodeTokenDefinition(data).has_value());

    data = vesttestFixture();
    data[29] = 2;
    LOGOS_ASSERT_FALSE(field::decodeTokenDefinition(data).has_value());

    data = vesttestFixture();
    data[4] = 255;
    LOGOS_ASSERT_FALSE(field::decodeTokenDefinition(data).has_value());

    data = vesttestFixture();
    data[5] = 255;
    LOGOS_ASSERT_FALSE(field::decodeTokenDefinition(data).has_value());

    data = vesttestFixture();
    data.push_back(0);
    LOGOS_ASSERT_FALSE(field::decodeTokenDefinition(data).has_value());
}

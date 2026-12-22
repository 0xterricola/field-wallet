#ifndef FIELD_TOKEN_DEFINITION_CODEC_H
#define FIELD_TOKEN_DEFINITION_CODEC_H

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>
#include <vector>

namespace field {

enum class TokenDefinitionLayout {
    WithAuthority,
    LegacyMetadataOnly,
    ActorV04
};

struct FungibleTokenDefinition {
    std::string name;
    std::array<std::uint8_t, 16> supply_le{};
    std::optional<std::array<std::uint8_t, 32>> metadata_id;
    std::optional<std::array<std::uint8_t, 32>> authority;
    bool authority_known = true;
};

inline bool validTokenNameUtf8(const std::string& name)
{
    std::size_t i = 0;
    while (i < name.size()) {
        const auto first = static_cast<std::uint8_t>(name[i++]);
        if (first <= 0x7f)
            continue;

        unsigned count = 0;
        std::uint32_t code = 0;
        std::uint32_t minimum = 0;

        if (first >= 0xc2 && first <= 0xdf) {
            count = 1;
            code = first & 0x1f;
            minimum = 0x80;
        } else if (first >= 0xe0 && first <= 0xef) {
            count = 2;
            code = first & 0x0f;
            minimum = 0x800;
        } else if (first >= 0xf0 && first <= 0xf4) {
            count = 3;
            code = first & 0x07;
            minimum = 0x10000;
        } else {
            return false;
        }

        if (count > name.size() - i)
            return false;

        while (count--) {
            const auto next = static_cast<std::uint8_t>(name[i++]);
            if ((next & 0xc0) != 0x80)
                return false;
            code = (code << 6) | (next & 0x3f);
        }

        if (code < minimum || code > 0x10ffff ||
            (code >= 0xd800 && code <= 0xdfff))
            return false;
    }
    return true;
}

inline std::string tokenQuantityDecimal(
    const std::array<std::uint8_t, 16>& quantity_le)
{
    std::string digits = "0";

    for (auto it = quantity_le.rbegin();
         it != quantity_le.rend(); ++it) {
        unsigned carry = *it;

        for (char& digit : digits) {
            const unsigned value =
                static_cast<unsigned>(digit - '0') * 256 + carry;
            digit = static_cast<char>('0' + value % 10);
            carry = value / 10;
        }

        while (carry != 0) {
            digits.push_back(static_cast<char>('0' + carry % 10));
            carry /= 10;
        }
    }

    std::reverse(digits.begin(), digits.end());
    return digits;
}

inline std::optional<FungibleTokenDefinition>
decodeTokenDefinition(
    const std::vector<std::uint8_t>& data,
    TokenDefinitionLayout layout = TokenDefinitionLayout::WithAuthority)
{
    // Wallet policy: bound untrusted display metadata.
    const bool actor_model =
        layout == TokenDefinitionLayout::ActorV04;
    const std::uint32_t kMaxNameBytes = actor_model ? 64 : 1024;

    const bool has_authority =
        layout != TokenDefinitionLayout::LegacyMetadataOnly;
    const bool has_metadata = !actor_model;
    const std::size_t minimum_size =
        21 + (has_metadata ? 1 : 0) + (has_authority ? 1 : 0);

    if (data.size() < minimum_size || data[0] != 0)
        return std::nullopt;

    std::uint32_t name_size = 0;
    for (unsigned i = 0; i < 4; ++i)
        name_size |= std::uint32_t(data[1 + i]) << (8 * i);

    if (name_size > kMaxNameBytes ||
        name_size > data.size() - minimum_size)
        return std::nullopt;

    FungibleTokenDefinition result;
    result.authority_known = has_authority;
    std::size_t offset = 5;

    result.name.assign(
        reinterpret_cast<const char*>(data.data() + offset),
        name_size);

    if (!validTokenNameUtf8(result.name))
        return std::nullopt;

    offset += name_size;

    std::copy_n(data.begin() + offset, 16,
                result.supply_le.begin());
    offset += 16;

    const auto read_option = [&](auto& value) {
        if (offset >= data.size())
            return false;

        const auto tag = data[offset++];
        if (tag == 0)
            return true;

        if (tag != 1 || data.size() - offset < 32)
            return false;

        value.emplace();
        std::copy_n(data.begin() + offset, 32,
                    value->begin());
        offset += 32;
        return true;
    };

    if ((has_metadata && !read_option(result.metadata_id)) ||
        (has_authority && !read_option(result.authority)) ||
        offset != data.size())
        return std::nullopt;

    return result;
}

} // namespace field

#endif

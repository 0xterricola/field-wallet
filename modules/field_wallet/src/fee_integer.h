#pragma once
#include "fee_review.h"

namespace field::detail {
using u128 = unsigned __int128;

inline std::optional<u128> parseU128Decimal(const std::string& value)
{
    if (!isU128Decimal(value))
        return std::nullopt;
    u128 out = 0;
    for (const char c : value)
        out = out * 10 + static_cast<u128>(c - '0');   // bounded by isU128Decimal
    return out;
}

}

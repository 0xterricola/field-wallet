#pragma once

#include <QString>

namespace field_wallet_ui {

// Canonical unsigned decimal within u128 (LEZ max_fee): digits only, no
// leading zero except "0" itself, at most 2^128 - 1. String comparison only.
inline bool isCanonicalU128Decimal(const QString& value)
{
    static const QString kMax = QStringLiteral("340282366920938463463374607431768211455");
    if (value.isEmpty() || value.size() > kMax.size())
        return false;
    for (const QChar c : value)
        if (c < QLatin1Char('0') || c > QLatin1Char('9'))
            return false;
    if (value.size() > 1 && value.front() == QLatin1Char('0'))
        return false;
    return value.size() < kMax.size() || value <= kMax;
}

} // namespace field_wallet_ui

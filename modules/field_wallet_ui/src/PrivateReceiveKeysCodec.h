#pragma once

// Receive keys of a private account (UI side). Mirrors Field Core's
// private_recipient_keys.h: the LEZ CLI share format (`wallet account
// show-keys`: npk hex line, vpk hex line) or LEZ Core's keys JSON. Public
// keys only. Field Core parses and validates again; this only recognizes a
// pasted key text so the wallet can pick the foreign private route.

#include <QJsonDocument>
#include <QJsonObject>
#include <QString>
#include <QStringList>

#include <optional>

namespace field_wallet_ui {

struct PrivateReceiveKeys {
    QString npkHex; // 64 lowercase hex
    QString vpkHex; // 2368 lowercase hex
};

inline std::optional<QString> canonicalKeyHex(const QString& value, int length)
{
    if (value.size() != length)
        return std::nullopt;
    for (const QChar c : value) {
        const ushort u = c.unicode();
        if (!((u >= '0' && u <= '9') || (u >= 'a' && u <= 'f') || (u >= 'A' && u <= 'F')))
            return std::nullopt;
    }
    const QString lower = value.toLower();
    if (lower.count(QLatin1Char('0')) == lower.size())
        return std::nullopt;
    return lower;
}

inline std::optional<PrivateReceiveKeys> parsePrivateReceiveKeys(const QString& text)
{
    const QString trimmed = text.trimmed();
    QString npk;
    QString vpk;
    if (trimmed.startsWith(QLatin1Char('{'))) {
        const QJsonDocument doc = QJsonDocument::fromJson(trimmed.toUtf8());
        const QJsonObject obj = doc.object();
        if (!doc.isObject() || obj.size() != 2 ||
            !obj.value(QStringLiteral("nullifier_public_key")).isString() ||
            !obj.value(QStringLiteral("viewing_public_key")).isString())
            return std::nullopt;
        npk = obj.value(QStringLiteral("nullifier_public_key")).toString();
        vpk = obj.value(QStringLiteral("viewing_public_key")).toString();
    } else {
        QStringList lines;
        for (const QString& line : trimmed.split(QLatin1Char('\n'))) {
            const QString t = line.trimmed();
            if (!t.isEmpty())
                lines.append(t);
        }
        if (lines.size() != 2)
            return std::nullopt;
        npk = lines.at(0);
        vpk = lines.at(1);
    }
    const auto n = canonicalKeyHex(npk, 64);
    const auto v = canonicalKeyHex(vpk, 2368);
    if (!n || !v)
        return std::nullopt;
    return PrivateReceiveKeys{*n, *v};
}

inline QString privateReceiveKeysShareText(const PrivateReceiveKeys& keys)
{
    return keys.npkHex + QLatin1Char('\n') + keys.vpkHex + QLatin1Char('\n');
}

} // namespace field_wallet_ui

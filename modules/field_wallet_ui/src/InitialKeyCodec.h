#ifndef FIELD_WALLET_INITIAL_KEY_CODEC_H
#define FIELD_WALLET_INITIAL_KEY_CODEC_H

#include <QByteArray>
#include <QCryptographicHash>
#include <QString>

namespace field_wallet_ui {

// LEZ v0.4.1 initial public key text (lee/state_machine/core/src/signing_key.rs):
// lowercase hex of the 33-byte borsh SigningKeyState, KeyType byte (append-only;
// Schnorr = 0) then the 32-byte commitment. The CLI prints and parses this
// form ("With initial key ...", --to-initial-key).
//
// The UI accepts the core's key only if it derives the account it is shown
// for, AccountId::for_initial_key (lee/state_machine/core/src/account.rs):
//   Sha256(PUBLIC_ACCOUNT_ID_PREFIX || Sha256(PREFIX_<TYPE> || commitment)).
// This repeats the core's check independently, so a key is never displayed
// for an account it cannot fund.
inline bool initialKeyDerivesAccount(const QString& initialKey, const QString& accountIdHex)
{
    if (initialKey.size() != 66 || accountIdHex.size() != 64)
        return false;
    for (const QChar c : initialKey) {
        const ushort u = c.unicode();
        if (!((u >= '0' && u <= '9') || (u >= 'a' && u <= 'f')))
            return false;
    }
    const QByteArray key = QByteArray::fromHex(initialKey.toLatin1());
    const QByteArray account = QByteArray::fromHex(accountIdHex.toLatin1());
    if (key.size() != 33 || account.size() != 32 ||
        account.toHex() != accountIdHex.toLower().toLatin1())
        return false;

    // Known key types (append only, as upstream).
    QByteArray prefix;
    switch (static_cast<unsigned char>(key.at(0))) {
    case 0:
        prefix = QByteArrayLiteral("/LEE/v0.3/AccountId/Public/Schn/");
        break;
    default:
        return false;
    }
    const QByteArray idPrefix("/LEE/v0.3/AccountId/Public/\0\0\0\0\0", 32);
    const QByteArray keyHash =
        QCryptographicHash::hash(prefix + key.mid(1), QCryptographicHash::Sha256);
    return QCryptographicHash::hash(idPrefix + keyHash, QCryptographicHash::Sha256) == account;
}

} // namespace field_wallet_ui

#endif

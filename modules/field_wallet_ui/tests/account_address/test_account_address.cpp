#include "AccountAddressCodec.h"
#include "InitialKeyCodec.h"

#include <QCoreApplication>
#include <QString>

#include <cstdlib>
#include <iostream>

using field_wallet_ui::accountIdHexFromAddress;
using field_wallet_ui::accountIdHexFromBase58;
using field_wallet_ui::base58FromAccountIdHex;

namespace {

int failures = 0;

void fail(const QString& what)
{
    std::cerr << "FAIL: " << what.toStdString() << "\n";
    ++failures;
}

QString repeat(const char* pair, int count)
{
    QString out;
    for (int i = 0; i < count; ++i)
        out += QLatin1String(pair);
    return out;
}

// Encode, decode and normalize must all agree with the pinned pair.
void expectPair(const QString& hex, const QString& base58)
{
    const auto encoded = base58FromAccountIdHex(hex);
    if (!encoded.has_value() || *encoded != base58)
        fail("encode " + hex + " -> " + encoded.value_or("<none>") + ", expected " + base58);

    const auto decoded = accountIdHexFromBase58(base58);
    if (!decoded.has_value() || *decoded != hex.toLower())
        fail("decode " + base58 + " -> " + decoded.value_or("<none>"));

    // Both input forms give identical account bytes.
    const auto fromHex = accountIdHexFromAddress(hex.toUpper());
    const auto fromBase58 = accountIdHexFromAddress(QStringLiteral("  ") + base58 + QStringLiteral("\n"));
    if (!fromHex.has_value() || !fromBase58.has_value() || *fromHex != *fromBase58 ||
        *fromHex != hex.toLower())
        fail("normalize " + hex + " / " + base58);
}

void expectRejected(const QString& input)
{
    if (accountIdHexFromAddress(input).has_value())
        fail("accepted malformed address: " + input);
}

} // namespace

int main(int argc, char** argv)
{
    QCoreApplication app(argc, argv);

    // Upstream LEZ v0.4.1 pinned vectors:
    //   lee/state_machine/core/src/account.rs parse_valid_account_id (zero id)
    expectPair(QString(64, QLatin1Char('0')), QString(32, QLatin1Char('1')));
    //   lez/indexer/service/protocol/src/lib.rs identifier_encodings_are_pinned ([1; 32])
    expectPair(repeat("01", 32), QStringLiteral("4vJ9JU1bJJE96FWSJKvHsmmFADCg4gpZQff4P3bkLKi"));
    //   lee/state_machine/core/src/account.rs an_initial_key_gives_its_account_id (43 chars)
    expectPair(QStringLiteral("05632aee65b44d0049d2bdef740a5528d4174a379147586752b5a3943a7bf809"),
               QStringLiteral("N2k68narJVM21VGmt8V6nM5o9E38ASXxAwvLZzt7XjE"));
    //   lez/testnet_initial_state/src/lib.rs PUB_ACC_A_TEXT_ADDR
    expectPair(QStringLiteral("6060d0087b51759e8a0c646ad897664728f32dbc1acde8f339e64c81d085890b"),
               QStringLiteral("7VDm7YRPvimbZgCzuFqCGf6RwPsTV3XY5W9DzT71oain"));

    // Same vectors as the core's fee-payer encoder (test_public_fee_safety.cpp).
    expectPair(repeat("aa", 32), QStringLiteral("CVDFLCAjXhVWiPXH9nTCTpCgVzmDVoiPzNJYuccr1dqB"));
    expectPair(repeat("ff", 32), QStringLiteral("JEKNVnkbo3jma5nREBBJCDoXFVeKkD56V3xKrvRmWxFG"));
    expectPair(QString(62, QLatin1Char('0')) + QStringLiteral("01"),
               QStringLiteral("11111111111111111111111111111112"));
    expectPair(QStringLiteral("00") + repeat("ab", 31),
               QStringLiteral("13cpvoZKJ28f1CDBboEmfEXMVVMcSQzBhTEMtecGWQ6v"));

    // Malformed input.
    expectRejected(QString());
    expectRejected(QStringLiteral("   "));
    expectRejected(QString(63, QLatin1Char('a')));                 // short hex
    expectRejected(QString(65, QLatin1Char('a')));                 // long hex
    expectRejected(QString(63, QLatin1Char('a')) + QLatin1Char('g'));
    expectRejected(QStringLiteral("4vJ9JU1bJJE96FWSJKvHsmmFADCg4gpZQff4P3bkLK0"));   // '0'
    expectRejected(QStringLiteral("4vJ9JU1bJJE96FWSJKvHsmmFADCg4gpZQff4P3bkLKO"));   // 'O'
    expectRejected(QStringLiteral("4vJ9JU1bJJE96FWSJKvHsmmFADCg4gpZQff4P3bkLKI"));   // 'I'
    expectRejected(QStringLiteral("4vJ9JU1bJJE96FWSJKvHsmmFADCg4gpZQff4P3bkLKl"));   // 'l'
    expectRejected(QStringLiteral("4vJ9JU1bJJE96 WSJKvHsmmFADCg4gpZQff4P3bkLKi"));   // inner space

    // Upstream CLI form "Public/<base58>" (lez/wallet/src/account.rs).
    const QString ones = repeat("01", 32);
    for (const QString& cli : {
             QStringLiteral("Public/4vJ9JU1bJJE96FWSJKvHsmmFADCg4gpZQff4P3bkLKi"),
             QStringLiteral("  Public/4vJ9JU1bJJE96FWSJKvHsmmFADCg4gpZQff4P3bkLKi\n")}) {
        const auto parsed = accountIdHexFromAddress(cli);
        if (!parsed.has_value() || *parsed != ones)
            fail("CLI public address not accepted: " + cli);
    }
    if (accountIdHexFromAddress(QStringLiteral("Public/") + QString(32, QLatin1Char('1'))) !=
        std::optional<QString>(QString(64, QLatin1Char('0'))))
        fail("CLI public zero address");

    // Private recipients and malformed prefixes are refused for public transfers.
    expectRejected(QStringLiteral("Private/4vJ9JU1bJJE96FWSJKvHsmmFADCg4gpZQff4P3bkLKi"));
    expectRejected(QStringLiteral("Private/") + ones);
    expectRejected(QStringLiteral("public/4vJ9JU1bJJE96FWSJKvHsmmFADCg4gpZQff4P3bkLKi"));
    expectRejected(QStringLiteral("PUBLIC/4vJ9JU1bJJE96FWSJKvHsmmFADCg4gpZQff4P3bkLKi"));
    expectRejected(QStringLiteral("Public/"));
    expectRejected(QStringLiteral("Public/") + ones);                     // hex after the prefix
    expectRejected(QStringLiteral("Public/ 4vJ9JU1bJJE96FWSJKvHsmmFADCg4gpZQff4P3bkLKi"));
    expectRejected(QStringLiteral("Public/Public/4vJ9JU1bJJE96FWSJKvHsmmFADCg4gpZQff4P3bkLKi"));
    expectRejected(QStringLiteral("Public/4vJ9JU1bJJE96FWSJKvHsmmFADCg4gpZQff4P3bkLK"));   // 31 bytes
    expectRejected(QStringLiteral("Public/4vJ9JU1bJJE96FWSJKvHsmmFADCg4gpZQff4P3bkLK0"));  // '0'

    // Incorrect decoded lengths (upstream parse_wrong_length_short/long).
    expectRejected(QString(31, QLatin1Char('1')));                 // 31 zero bytes
    expectRejected(QString(33, QLatin1Char('1')));                 // 33 zero bytes
    expectRejected(QStringLiteral("4vJ9JU1bJJE96FWSJKvHsmmFADCg4gpZQff4P3bkLK"));    // 31 bytes
    expectRejected(QStringLiteral("14vJ9JU1bJJE96FWSJKvHsmmFADCg4gpZQff4P3bkLKi"));  // 33 bytes
    expectRejected(QStringLiteral("JEKNVnkbo3jma5nREBBJCDoXFVeKkD56V3xKrvRmWxFH"));  // > 2^256
    expectRejected(QStringLiteral("2") + QString(44, QLatin1Char('z')));           // too long
    if (base58FromAccountIdHex(QString(62, QLatin1Char('0'))).has_value())
        fail("encoded a 31-byte identifier");

    // Initial public key (signing_key.rs Display; account.rs for_initial_key).
    using field_wallet_ui::initialKeyDerivesAccount;
    const QString sevensId =
        QStringLiteral("05632aee65b44d0049d2bdef740a5528d4174a379147586752b5a3943a7bf809");
    const QString zerosId =
        QStringLiteral("e666cd3bcd05908ab5672ea9bfb3a9d9a8c6d9ddcee1df08911e85f97741a25d");
    const QString sevensKey = QStringLiteral("00") + repeat("07", 32);
    // The upstream account id N2k68narJVM21VGmt8V6nM5o9E38ASXxAwvLZzt7XjE.
    if (accountIdHexFromBase58(QStringLiteral("N2k68narJVM21VGmt8V6nM5o9E38ASXxAwvLZzt7XjE")) !=
        std::optional<QString>(sevensId))
        fail("upstream initial-key account vector");
    if (!initialKeyDerivesAccount(sevensKey, sevensId))
        fail("[7;32] Schnorr key does not derive its upstream account id");
    if (!initialKeyDerivesAccount(sevensKey, sevensId.toUpper()))
        fail("account id case");
    if (!initialKeyDerivesAccount(QString(66, QLatin1Char('0')), zerosId))
        fail("[0;32] Schnorr key");
    for (const QString& key : {
             QString(66, QLatin1Char('0')),                 // another account's key
             QStringLiteral("01") + repeat("07", 32),       // unknown key type
             repeat("07", 32),                              // untyped commitment
             sevensKey + QStringLiteral("00"),
             sevensKey.left(65) + QLatin1Char('g'),
             QString()}) {
        if (initialKeyDerivesAccount(key, sevensId))
            fail("accepted initial key " + key);
    }
    // Canonical text is lowercase: [0xab; 32] derives a3198bc9... only as "00abab...".
    const QString abId =
        QStringLiteral("a3198bc9f3e6056445f0585bae8136da7c49911b28193783e6666759c8792853");
    if (!initialKeyDerivesAccount(QStringLiteral("00") + repeat("ab", 32), abId))
        fail("[0xab;32] Schnorr key");
    if (initialKeyDerivesAccount(QStringLiteral("00") + repeat("AB", 32), abId))
        fail("accepted uppercase initial key");
    if (initialKeyDerivesAccount(sevensKey, sevensId.left(63) + QLatin1Char('g')))
        fail("accepted malformed account id");

    if (failures != 0) {
        std::cerr << failures << " failure(s)\n";
        return 1;
    }
    std::cout << "account address codec: all checks passed\n";
    return 0;
}

#include "SendAmountCodec.h"

#include <QCoreApplication>
#include <QString>

#include <cstdlib>
#include <iostream>

using field_wallet_ui::decimalToLe16Hex;

void expectValid(const QString& input, const QString& expected)
{
    const auto result = decimalToLe16Hex(input);

    if (!result.has_value() || *result != expected) {
        std::cerr << "Expected valid conversion for: "
                  << input.toStdString() << "\n";
        std::exit(1);
    }
}

void expectInvalid(const QString& input)
{
    const auto result = decimalToLe16Hex(input);
    if (result.has_value()) {
        std::cerr << "Expected rejection for: "
                  << input.toStdString() << "\n";
        std::exit(1);
    }
}

int main(int argc, char** argv)
{
    QCoreApplication app(argc, argv);

    expectValid(
        QStringLiteral("1"),
        QStringLiteral("01000000000000000000000000000000"));

    expectValid(
        QStringLiteral("255"),
        QStringLiteral("ff000000000000000000000000000000"));

    expectValid(
        QStringLiteral("256"),
        QStringLiteral("00010000000000000000000000000000"));

    expectValid(
        QStringLiteral("65536"),
        QStringLiteral("00000100000000000000000000000000"));

    expectValid(
        QStringLiteral("340282366920938463463374607431768211455"),
        QStringLiteral("ffffffffffffffffffffffffffffffff"));

    expectInvalid(QStringLiteral("0"));
    expectInvalid(QStringLiteral(""));
    expectInvalid(QStringLiteral("-1"));
    expectInvalid(QStringLiteral("1.5"));
    expectInvalid(QStringLiteral("abc"));

    expectInvalid(
        QStringLiteral("340282366920938463463374607431768211456"));

    std::cout << "SendAmountCodec: all 11 checks passed\n";
    return 0;
}

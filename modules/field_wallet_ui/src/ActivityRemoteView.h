#pragma once

#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QSet>
#include <QString>
#include <optional>

namespace field_activity_ui {

inline bool hex(const QJsonValue& value, qsizetype length)
{
    if (!value.isString())
        return false;

    const auto s = value.toString();

    if (s.size() != length)
        return false;

    for (const QChar c : s) {
        const auto u = c.unicode();

        if (!((u >= '0' && u <= '9') ||
              (u >= 'a' && u <= 'f')))
            return false;
    }

    return true;
}

inline bool decimal(
    const QJsonValue& value,
    const QString& maximum =
        QStringLiteral("340282366920938463463374607431768211455"))
{
    if (!value.isString())
        return false;

    const auto s = value.toString();

    if (s.isEmpty() || s.size() > maximum.size() ||
        (s.size() > 1 && s.startsWith('0')))
        return false;

    for (const QChar c : s) {
        if (c.unicode() < '0' || c.unicode() > '9')
            return false;
    }

    return s.size() < maximum.size() || s <= maximum;
}

inline bool u64(const QJsonValue& value)
{
    return decimal(value, QStringLiteral("18446744073709551615"));
}

inline std::optional<QString> nativeAmount(const QJsonValue& value)
{
    if (!hex(value, 32))
        return std::nullopt;

    const auto bytes = QByteArray::fromHex(
        value.toString().toLatin1());

    // Exact conversion from little-endian u128 to decimal.
    QString result = QStringLiteral("0");

    for (int i = 15; i >= 0; --i) {
        unsigned carry =
            static_cast<unsigned char>(bytes.at(i));

        for (qsizetype j = result.size(); j > 0; --j) {
            const unsigned n =
                result.at(j - 1).digitValue() * 256 + carry;

            result[j - 1] = QChar('0' + n % 10);
            carry = n / 10;
        }

        while (carry) {
            result.prepend(QChar('0' + carry % 10));
            carry /= 10;
        }
    }

    return result;
}

inline std::optional<QJsonObject> validatedView(
    const QString& raw)
{
    if (raw.size() > 16 * 1024 * 1024)
        return std::nullopt;

    QJsonParseError error;
    const auto document =
        QJsonDocument::fromJson(raw.toUtf8(), &error);

    if (error.error != QJsonParseError::NoError ||
        !document.isObject())
        return std::nullopt;

    auto root = document.object();

    if (root.value("ok") != QJsonValue(true) ||
        root.value("source") != "persisted_sequencer_observations" ||
        root.value("finality") != "unproven" ||
        root.value("blockZoneBinding") != "unbound" ||
        root.value("completeHistory") != QJsonValue(false) ||
        !root.value("discoverySdkAvailable").isBool() ||
        !hex(root.value("zoneId"), 64) ||
        !root.value("transactions").isArray())
        return std::nullopt;

    const auto coverage = root.value("coverage");

    if (!coverage.isNull()) {
        if (!coverage.isObject())
            return std::nullopt;

        const auto c = coverage.toObject();

        if (!hex(c.value("endpointId"), 64) ||
            !hex(c.value("lastHash"), 64) ||
            !u64(c.value("firstBlock")) ||
            !u64(c.value("lastBlock")) ||
            !u64(c.value("unsupportedUserTransactions")) ||
            !c.value("inventoryMatches").isBool())
            return std::nullopt;

        const auto first =
            c.value("firstBlock").toString().toULongLong();

        const auto last =
            c.value("lastBlock").toString().toULongLong();

        if (!first || first > last)
            return std::nullopt;
    }

    QJsonArray rows;
    QSet<QString> hashes;
    qsizetype total = 0;

    for (const auto& value : root.value("transactions").toArray()) {
        if (!value.isObject())
            return std::nullopt;

        auto row = value.toObject();

        if (!hex(row.value("txHash"), 64) ||
            row.value("creditDelivery") != "unverified" ||
            !row.value("inclusionConflict").isBool() ||
            !row.value("receiptConflict").isBool() ||
            !row.value("transferConflict").isBool() ||
            !row.value("observations").isArray())
            return std::nullopt;

        const auto hash = row.value("txHash").toString();

        if (hashes.contains(hash))
            return std::nullopt;

        hashes.insert(hash);

        QJsonArray evidence;
        bool relevant = false;

        for (const auto& v : row.value("observations").toArray()) {
            if (!v.isObject() || ++total > 4096)
                return std::nullopt;

            auto e = v.toObject();

            if (!hex(e.value("endpointId"), 64))
                return std::nullopt;

            const auto inclusion = e.value("inclusion");
            const auto receipt = e.value("receipt");
            const auto transfer = e.value("nativeTransfer");

            if (!inclusion.isNull()) {
                if (!inclusion.isObject())
                    return std::nullopt;

                const auto i = inclusion.toObject();

                if (!u64(i.value("blockId")) ||
                    !hex(i.value("blockHash"), 64) ||
                    !u64(i.value("transactionIndex")))
                    return std::nullopt;
            }

            if (!receipt.isNull()) {
                if (!receipt.isObject())
                    return std::nullopt;

                const auto r = receipt.toObject();

                if ((r.value("outcome") != "applied" &&
                     r.value("outcome") != "reverted") ||
                    !decimal(r.value("chargedFee")))
                    return std::nullopt;
            }

            if (!transfer.isNull()) {
                if (!transfer.isObject() ||
                    !inclusion.isObject() ||
                    !receipt.isObject())
                    return std::nullopt;

                auto t = transfer.toObject();

                const auto amount =
                    nativeAmount(t.value("amountLe16Hex"));

                const auto direction =
                    t.value("direction").toString();

                const auto payer = t.value("feePayer");
                const auto owned = t.value("feePayerOwned");

                if (!amount ||
                    !hex(t.value("sender"), 64) ||
                    !hex(t.value("recipient"), 64) ||
                    (direction != "incoming" &&
                     direction != "outgoing" &&
                     direction != "self" &&
                     direction != "unrelated") ||
                    (!payer.isNull() && !hex(payer, 64)) ||
                    (payer.isNull() && !owned.isNull()) ||
                    (!payer.isNull() && !owned.isBool()))
                    return std::nullopt;

                relevant = relevant || direction != "unrelated";

                t["rawAmount"] = *amount;
                e["nativeTransfer"] = t;
            }

            evidence.append(e);
        }

        if (!relevant || evidence.isEmpty())
            return std::nullopt;

        row["observations"] = evidence;
        rows.append(row);
    }

    root["transactions"] = rows;
    return root;
}


inline bool validatedSyncReport(
    const QJsonObject& result,
    const QString& expectedFirst)
{
    if (result.value("ok") != QJsonValue(true) ||
        result.value("reportedBy") != "sequencer" ||
        result.value("finality") != "unproven" ||
        result.value("creditDelivery") != "unverified" ||
        result.value("scope") != "public_native_transfer_intents" ||
        result.value("firstBlock") != expectedFirst ||
        !u64(result.value("firstBlock")) ||
        !u64(result.value("scannedThrough")) ||
        !u64(result.value("observedHead")))
        return false;

    const auto first =
        result.value("firstBlock").toString().toULongLong();

    const auto through =
        result.value("scannedThrough").toString().toULongLong();

    const auto head =
        result.value("observedHead").toString().toULongLong();

    if (!first || through < first || through > head)
        return false;

    if (result.value("status") !=
        (through == head ? "up_to_observed_head" : "partial"))
        return false;

    const auto count = result.value("blocksScanned");

    if (!count.isUndefined()) {
        if (!u64(count))
            return false;

        const auto scanned = count.toString().toULongLong();

        if (scanned > 32 ||
            scanned > through - first + 1 ||
            (scanned == 0 && through != head &&
             !(result.value("rescan") == QJsonValue(true) &&
               result.value("rescanPending") == QJsonValue(false))))
            return false;
    }

    return true;
}

} // namespace field_activity_ui

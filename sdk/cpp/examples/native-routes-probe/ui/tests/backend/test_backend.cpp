#include <QJsonDocument>
#include <QJsonObject>
#include <QtTest>

#include "ProbeBackend.h"
#include "logos_sdk.h"

class ProbeBackendTests : public QObject {
    Q_OBJECT

    static QString state(bool locked = false, const QString& error = {})
    {
        QJsonObject o{{"ok", error.isEmpty()}, {"stage", "connected"}, {"zone", QString(64, 'e')},
            {"publicAccounts", QJsonArray{QString(64, 'a')}}, {"privateAccounts", QJsonArray{}},
            {"lastRequestId", "11"}, {"lastStatus", "queued"}, {"recipientNote", ""}, {"locked", locked}};
        if (!error.isEmpty()) o.insert("error", error);
        return QString::fromUtf8(QJsonDocument(o).toJson(QJsonDocument::Compact));
    }
    static QJsonObject shown(const ProbeBackend& b)
    {
        return QJsonDocument::fromJson(b.stateJson().toUtf8()).object();
    }

private slots:
    void init() { probe_test::state = {}; }

    void eachButtonIsOneModuleCall()
    {
        ProbeBackend b;
        probe_test::state.reply = state();
        b.connectApp(QString(64, 'e'));
        b.requestPrivateAccess();
        b.refresh();
        b.propose("private_to_public", QString(64, 'b'), QString(64, 'a'), "", "", "5");
        b.refreshStatus();
        QCOMPARE(probe_test::state.calls, (QStringList{"connect", "request_private_access", "refresh",
                                                       "propose", "refresh_status"}));
        QCOMPARE(probe_test::state.lastArgs, QStringList{});
        QCOMPARE(shown(b).value("lastRequestId").toString(), QString("11"));
    }

    void unclearProposalLocksAndIsNeverResent()
    {
        ProbeBackend b;
        probe_test::state.reply = "garbled";
        b.propose("public_to_public", QString(64, 'a'), QString(64, 'd'), "", "", "1");
        QCOMPARE(shown(b).value("locked").toBool(), true);
        QCOMPARE(shown(b).value("error").toString(), QString("proposal_outcome_unknown"));
        b.propose("public_to_public", QString(64, 'a'), QString(64, 'd'), "", "", "1");
        QCOMPARE(probe_test::state.calls.count("propose"), 1);
        // A refresh with a clear module answer is shown (the module decides the lock).
        probe_test::state.reply = state(true);
        b.refresh();
        QCOMPARE(shown(b).value("locked").toBool(), true);
    }

    void transportFailureIsShownNotHidden()
    {
        ProbeBackend b;
        probe_test::state.transportFailure = true;
        b.refresh();
        QCOMPARE(shown(b).value("ok").toBool(), false);
        QCOMPARE(shown(b).value("error").toString(), QString("refresh_unavailable"));
        QVERIFY(!b.busy());
    }

    void rejectsMalformedModuleState()
    {
        QVERIFY(isValidProbeState(state()));
        QVERIFY(!isValidProbeState("{}"));
        QVERIFY(!isValidProbeState(R"({"ok":true,"stage":1})"));
    }
};

QTEST_GUILESS_MAIN(ProbeBackendTests)
#include "test_backend.moc"

#include <QJsonDocument>
#include <QJsonObject>
#include <QtTest>

#include "TestimonialDemoBackend.h"
#include "logos_sdk.h"

namespace {
const QString kA(64, 'a');

QString reply(const QString& stage, bool ok = true, const QString& error = {},
              const QString& selected = {}, const QString& request = {})
{
    QJsonObject o{{"ok", ok}, {"stage", stage}, {"accounts", QJsonArray{kA}},
                  {"selectedAccount", selected}, {"requestId", request}};
    if (!error.isEmpty()) o.insert("error", error);
    return QString::fromUtf8(QJsonDocument(o).toJson(QJsonDocument::Compact));
}

QJsonObject shown(const TestimonialDemoBackend& b)
{
    return QJsonDocument::fromJson(b.stateJson().toUtf8()).object();
}
} // namespace

class TestimonialDemoBackendTest : public QObject {
    Q_OBJECT
private slots:
    void init() { demo_test::state = {}; }

    void startsIdleAndShowsModuleReplies() {
        TestimonialDemoBackend b;
        QCOMPARE(shown(b).value("stage").toString(), QString("idle"));
        demo_test::state.reply = reply("awaiting_connection");
        b.connectApp();
        QCOMPARE(demo_test::state.calls, QStringList{"connect"});
        QCOMPARE(shown(b).value("stage").toString(), QString("awaiting_connection"));
        QVERIFY(!b.busy());
    }

    void forwardsSelectionTextAndUsernameExactly() {
        TestimonialDemoBackend b;
        demo_test::state.reply = reply("connected", true, {}, kA);
        b.selectAccount(kA);
        QCOMPARE(demo_test::state.lastAccount, kA);
        b.selectAccount("not-an-account");                 // never reaches the module
        QCOMPARE(demo_test::state.calls.count("select_account"), 1);
        demo_test::state.reply = reply("awaiting_approval", true, {}, kA, "21");
        b.propose("<b>Field works</b>", "terricola");
        QCOMPARE(demo_test::state.lastText, QString("<b>Field works</b>"));
        QCOMPARE(demo_test::state.lastUsername, QString("terricola"));
        QCOMPARE(shown(b).value("requestId").toString(), QString("21"));
    }

    void invalidInputsNeverReachTheModule() {
        TestimonialDemoBackend b;
        b.propose("   ", "");
        b.propose(QString(513, 'x'), "");
        b.propose("ok", QString(65, 'u'));
        QVERIFY(demo_test::state.calls.isEmpty());
    }

    void oneCallAtATime() {
        TestimonialDemoBackend b;
        demo_test::state.deferred = true;
        demo_test::state.reply = reply("connected");
        b.refreshConnection();
        QVERIFY(b.busy());
        b.refreshConnection();
        b.propose("x", "");
        QCOMPARE(demo_test::state.calls, QStringList{"refresh_connection"});
        demo_test::state.pending();
        QVERIFY(!b.busy());
    }

    void lostProposalReplyLocksUntilARefresh() {
        TestimonialDemoBackend b;
        demo_test::state.reply = reply("connected", true, {}, kA);
        b.selectAccount(kA);
        demo_test::state.transportFailure = true;
        b.propose("Field works", "");
        QVERIFY(b.proposalLocked());
        QCOMPARE(shown(b).value("stage").toString(), QString("unknown"));
        QCOMPARE(shown(b).value("error").toString(), QString("proposal_outcome_unknown"));
        // No second proposal while locked.
        demo_test::state.transportFailure = false;
        b.propose("Field works", "");
        QCOMPARE(demo_test::state.calls.count("propose"), 1);
        // A read-only refresh with a clear module answer releases the lock.
        demo_test::state.reply = reply("awaiting_approval", true, {}, kA, "21");
        b.refreshState();
        QVERIFY(!b.proposalLocked());
        QCOMPARE(shown(b).value("stage").toString(), QString("awaiting_approval"));
    }

    void busyStatusAfterApprovalKeepsRequestUntilReconciliation() {
        TestimonialDemoBackend b;
        demo_test::state.reply = reply("awaiting_approval", true, {}, kA, "21");
        b.propose("Field works", "");
        QCOMPARE(demo_test::state.calls.count("propose"), 1);

        demo_test::state.reply = reply("awaiting_approval", false,
                                       "operation_in_progress", kA, "21");
        b.refreshStatus();
        QCOMPARE(shown(b).value("requestId").toString(), QString("21"));
        QCOMPARE(shown(b).value("stage").toString(), QString("awaiting_approval"));
        QCOMPARE(shown(b).value("error").toString(), QString("operation_in_progress"));
        QCOMPARE(demo_test::state.calls.count("propose"), 1);

        demo_test::state.reply = reply("submitted", true, {}, kA, "21");
        b.refreshStatus();
        QCOMPARE(shown(b).value("requestId").toString(), QString("21"));
        QCOMPARE(shown(b).value("stage").toString(), QString("submitted"));
        QCOMPARE(demo_test::state.calls.count("propose"), 1);
    }

    void malformedRepliesAreNeverShownAsState() {
        TestimonialDemoBackend b;
        demo_test::state.reply = reply("connected");
        b.refreshConnection();
        for (const QString bad : {QString("not json"),
                 QString(R"({"ok":true,"stage":"published","accounts":[],"selectedAccount":"","requestId":""})"),
                 QString(R"({"ok":true,"stage":"connected","accounts":["xyz"],"selectedAccount":"","requestId":""})"),
                 QString(R"({"ok":true,"stage":"connected","accounts":[],"selectedAccount":"","requestId":7})")}) {
            demo_test::state.reply = bad;
            b.loadAccounts();
            QCOMPARE(shown(b).value("stage").toString(), QString("connected"));
            QCOMPARE(shown(b).value("error").toString(), QString("load_accounts_unavailable"));
            QVERIFY(!b.proposalLocked());
        }
        QVERIFY(!isValidTestimonialDemoState(R"({"ok":true,"stage":"connected","accounts":[],"selectedAccount":"AA","requestId":""})"));
        QVERIFY(isValidTestimonialDemoState(reply("rejected", false, "permission_denied", kA, "21")));
    }
};

QTEST_GUILESS_MAIN(TestimonialDemoBackendTest)
#include "test_backend.moc"

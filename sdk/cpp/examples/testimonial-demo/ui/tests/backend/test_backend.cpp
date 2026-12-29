#include <QJsonDocument>
#include <QJsonObject>
#include <QtTest>

#include "TestimonialBackend.h"
#include "logos_sdk.h"

namespace {
const QString kA(64, 'a');

QString reply(const QString& stage, bool ok = true, const QString& error = {},
              const QString& selected = {}, const QString& request = {}, bool bound = false)
{
    QJsonObject o{{"ok", ok}, {"stage", stage}, {"accounts", QJsonArray{kA}},
                  {"selectedAccount", selected}, {"requestId", request}, {"proposalBound", bound}};
    if (!error.isEmpty()) o.insert("error", error);
    return QString::fromUtf8(QJsonDocument(o).toJson(QJsonDocument::Compact));
}

QJsonObject shown(const TestimonialBackend& b)
{
    return QJsonDocument::fromJson(b.stateJson().toUtf8()).object();
}
} // namespace

class TestimonialBackendTest : public QObject {
    Q_OBJECT
private slots:
    void init() { testimonial_test::state = {}; }

    void startsIdleAndShowsModuleReplies() {
        TestimonialBackend b;
        QCOMPARE(shown(b).value("stage").toString(), QString("idle"));
        testimonial_test::state.reply = reply("awaiting_connection");
        b.connectApp();
        QCOMPARE(testimonial_test::state.calls, QStringList{"connect"});
        QCOMPARE(shown(b).value("stage").toString(), QString("awaiting_connection"));
        QVERIFY(!b.busy());
    }

    void forwardsSelectionTextAndUsernameExactly() {
        TestimonialBackend b;
        testimonial_test::state.reply = reply("connected", true, {}, kA);
        b.selectAccount(kA);
        QCOMPARE(testimonial_test::state.lastAccount, kA);
        b.selectAccount("not-an-account");                 // never reaches the module
        QCOMPARE(testimonial_test::state.calls.count("select_account"), 1);
        testimonial_test::state.reply = reply("awaiting_approval", true, {}, kA, "21");
        b.propose("<b>Field works</b>", "terricola");
        QCOMPARE(testimonial_test::state.lastText, QString("<b>Field works</b>"));
        QCOMPARE(testimonial_test::state.lastUsername, QString("terricola"));
        QCOMPARE(shown(b).value("requestId").toString(), QString("21"));
    }

    void invalidInputsNeverReachTheModule() {
        TestimonialBackend b;
        b.propose("   ", "");
        b.propose(QString(513, 'x'), "");
        b.propose("ok", QString(65, 'u'));
        QVERIFY(testimonial_test::state.calls.isEmpty());
    }

    void oneCallAtATime() {
        TestimonialBackend b;
        testimonial_test::state.deferred = true;
        testimonial_test::state.reply = reply("connected");
        b.refreshConnection();
        QVERIFY(b.busy());
        b.refreshConnection();
        b.propose("x", "");
        QCOMPARE(testimonial_test::state.calls, QStringList{"refresh_connection"});
        testimonial_test::state.pending();
        QVERIFY(!b.busy());
    }

    void lostProposalReplyLocksUntilARefresh() {
        TestimonialBackend b;
        testimonial_test::state.reply = reply("connected", true, {}, kA);
        b.selectAccount(kA);
        testimonial_test::state.transportFailure = true;
        b.propose("Field works", "");
        QVERIFY(b.proposalLocked());
        QCOMPARE(shown(b).value("stage").toString(), QString("unknown"));
        QCOMPARE(shown(b).value("error").toString(), QString("proposal_outcome_unknown"));
        // No second proposal while locked.
        testimonial_test::state.transportFailure = false;
        b.propose("Field works", "");
        QCOMPARE(testimonial_test::state.calls.count("propose"), 1);
        // A valid Connected/no-request or unbound candidate cannot resolve the lost ACK.
        testimonial_test::state.reply = reply("connected", true, {}, kA);
        b.refreshStatus();
        QVERIFY(b.proposalLocked());
        testimonial_test::state.reply = reply("awaiting_approval", true, {}, kA, "21");
        b.refreshStatus();
        QVERIFY(b.proposalLocked());
        // An acknowledged exact module proposal releases the UI transport lock.
        testimonial_test::state.reply = reply("awaiting_approval", true, {}, kA, "21", true);
        b.refreshStatus();
        QVERIFY(!b.proposalLocked());
        QCOMPARE(shown(b).value("stage").toString(), QString("awaiting_approval"));
    }

    void lostSecondProposalCannotRecoverOldRejectedId() {
        TestimonialBackend b;
        testimonial_test::state.reply=reply("rejected",true,{},kA,"21",true);
        b.refreshState();
        testimonial_test::state.transportFailure=true;
        b.propose("new",""); QVERIFY(b.proposalLocked());
        testimonial_test::state.transportFailure=false;
        b.refreshStatus();
        QVERIFY(b.proposalLocked());
        QCOMPARE(shown(b).value("stage").toString(),QString("unknown"));
        b.propose("new","");
        QCOMPARE(testimonial_test::state.calls.count("propose"),1);
        testimonial_test::state.reply=reply("awaiting_approval",true,{},QString(64,'b'),"22",true);
        b.refreshStatus(); QVERIFY(b.proposalLocked());
        testimonial_test::state.reply=reply("connected",true,{},kA,"22",true);
        b.refreshStatus(); QVERIFY(b.proposalLocked());
        testimonial_test::state.reply=reply("awaiting_approval",true,{},kA,"022",true);
        b.refreshStatus(); QVERIFY(b.proposalLocked());
        testimonial_test::state.reply=reply("awaiting_approval",true,{},kA,"22",true);
        b.refreshStatus(); QVERIFY(!b.proposalLocked());
    }

    void busyStatusAfterApprovalKeepsRequestUntilReconciliation() {
        TestimonialBackend b;
        testimonial_test::state.reply = reply("awaiting_approval", true, {}, kA, "21");
        b.propose("Field works", "");
        QCOMPARE(testimonial_test::state.calls.count("propose"), 1);

        testimonial_test::state.reply = reply("awaiting_approval", false,
                                       "operation_in_progress", kA, "21");
        b.refreshStatus();
        QCOMPARE(shown(b).value("requestId").toString(), QString("21"));
        QCOMPARE(shown(b).value("stage").toString(), QString("awaiting_approval"));
        QCOMPARE(shown(b).value("error").toString(), QString("operation_in_progress"));
        QCOMPARE(testimonial_test::state.calls.count("propose"), 1);

        testimonial_test::state.reply = reply("submitted", true, {}, kA, "21");
        b.refreshStatus();
        QCOMPARE(shown(b).value("requestId").toString(), QString("21"));
        QCOMPARE(shown(b).value("stage").toString(), QString("submitted"));
        QCOMPARE(testimonial_test::state.calls.count("propose"), 1);
    }

    void verifiedRecordAndConnectionCheckDoNotEnableProposal() {
        TestimonialBackend b;
        auto& st=testimonial_test::state;
        auto terminal=QJsonDocument::fromJson(reply("published",true,{},kA,"21",true).toUtf8()).object();
        terminal["recordVerified"]=true;
        terminal["publishedRecord"]=QJsonObject{{"text","<b>Exact on-chain text</b>"},{"username","user"},{"recovered",true}};
        st.reply=QString::fromUtf8(QJsonDocument(terminal).toJson(QJsonDocument::Compact));
        b.refreshState();
        QCOMPARE(shown(b).value("publishedRecord").toObject().value("text").toString(),QString("<b>Exact on-chain text</b>"));
        terminal["connectionCheckRequired"]=true;
        terminal["ok"]=false;terminal["error"]="connection_request_unresolved";
        st.reply=QString::fromUtf8(QJsonDocument(terminal).toJson(QJsonDocument::Compact));
        b.loadAccounts();QVERIFY(shown(b).value("connectionCheckRequired").toBool());
        b.connectApp();b.selectAccount(kA);b.propose("new","");
        QVERIFY(!st.calls.contains("connect")&&!st.calls.contains("select_account")&&!st.calls.contains("propose"));
        st.reply=R"({"ok":true,"stage":"idle","accounts":[],"selectedAccount":"","requestId":"","recordVerified":false,"connectionCheckRequired":false})";
        b.loadAccounts();
        QCOMPARE(shown(b).value("stage").toString(),QString("idle"));
        QVERIFY(!shown(b).contains("publishedRecord"));
        QCOMPARE(st.calls.count("connect"),0);
        st.reply=reply("awaiting_connection");b.connectApp();
        QCOMPARE(st.calls.count("connect"),1);
    }

    void malformedRepliesAreNeverShownAsState() {
        TestimonialBackend b;
        testimonial_test::state.reply = reply("connected");
        b.refreshConnection();
        for (const QString bad : {QString("not json"),
                 QString(R"({"ok":true,"stage":"published","accounts":[],"selectedAccount":"","requestId":""})"),
                 QString(R"({"ok":true,"stage":"connected","accounts":["xyz"],"selectedAccount":"","requestId":""})"),
                 QString(R"({"ok":true,"stage":"connected","accounts":[],"selectedAccount":"","requestId":7})"),
                 QString(R"({"ok":true,"stage":"connected","accounts":[],"selectedAccount":"","requestId":"","idlStatus":5})"),
                 QString(R"({"ok":true,"stage":"connected","accounts":[],"selectedAccount":"","requestId":"","idlStatus":")") +
                     QString(65, 'x') + QString(R"("})")}) {
            testimonial_test::state.reply = bad;
            b.loadAccounts();
            QCOMPARE(shown(b).value("stage").toString(), QString("connected"));
            QCOMPARE(shown(b).value("error").toString(), QString("load_accounts_unavailable"));
            QVERIFY(!b.proposalLocked());
        }
        QVERIFY(!isValidTestimonialState(R"({"ok":true,"stage":"connected","accounts":[],"selectedAccount":"AA","requestId":""})"));
        QVERIFY(isValidTestimonialState(reply("rejected", false, "permission_denied", kA, "21")));
        QJsonObject published = QJsonDocument::fromJson(reply("published", true, {}, kA, "21").toUtf8()).object();
        auto validPublished = [&] { return isValidTestimonialState(QString::fromUtf8(QJsonDocument(published).toJson(QJsonDocument::Compact))); };
        QVERIFY(!validPublished());
        published.insert("recordVerified", true);
        QVERIFY(!validPublished()); // exact content is required for published
        QJsonObject record{{"text","<b>Verified content</b>"},{"username",QJsonValue(QJsonValue::Null)},{"recovered",true}};
        published.insert("publishedRecord",record);
        QVERIFY(validPublished());
        auto invalidRecord=record;invalidRecord["text"]=QString(513,'x');
        published["publishedRecord"]=invalidRecord;QVERIFY(!validPublished());
        invalidRecord=record;invalidRecord["username"]="";published["publishedRecord"]=invalidRecord;QVERIFY(!validPublished());
        invalidRecord=record;invalidRecord.remove("username");published["publishedRecord"]=invalidRecord;QVERIFY(!validPublished());
        invalidRecord=record;invalidRecord["recovered"]="true";published["publishedRecord"]=invalidRecord;QVERIFY(!validPublished());
        published["publishedRecord"]=record;QVERIFY(validPublished());
        published.insert("requestId", "021");
        QVERIFY(!validPublished());
        published.insert("requestId", "21");
        published.insert("selectedAccount", QString(64, 'b'));
        QVERIFY(!validPublished());
    }
};

QTEST_GUILESS_MAIN(TestimonialBackendTest)
#include "test_backend.moc"

#include "AccountAddressCodec.h"
#include "../../src/ActivityRemoteView.h"
#include "FieldWalletBackend.h"
#include "logos_sdk.h"
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QSettings>
#include <QDir>
#include <QFileInfo>
#include <QFile>
#include <QSignalSpy>
#include <QTemporaryDir>
#include <QtTest/QTest>


static QString mockPendingRecovery(
    const QString& sender,
    const QString& recipient,
    const QString& amount)
{
    return account_test::encode({
        {"ok", true},
        {"requests", QJsonArray{
            QJsonObject{
                {"requestId", 42},
                {"kind", "public_native_transfer"},
                {"accountId", sender},
                {"destinationAccountId", recipient},
                {"amountLe16Hex", amount},
                {"signingSource", "software"},
                {"status", "pending"}
            }
        }}
    });
}

static QString mockPendingStatus(
    const QString& sender,
    const QString& recipient,
    const QString& amount,
    const QString& signer = QStringLiteral("software"))
{
    return account_test::encode({
        {"ok", true},
        {"requestId", 42},
        {"kind", "public_native_transfer"},
        {"accountId", sender},
        {"destinationAccountId", recipient},
        {"amountLe16Hex", amount},
        {"signingSource", signer},
        {"status", "pending"}
    });
}

namespace diag_test {
QStringList& capturedLog() { static QStringList lines; return lines; }

QString runCreateAndOpen(const QByteArray& setting) {
    capturedLog().clear();
    if (setting.isNull())
        qunsetenv("FIELD_WALLET_DIAGNOSTICS");
    else
        qputenv("FIELD_WALLET_DIAGNOSTICS", setting);

    const QtMessageHandler previous = qInstallMessageHandler(
        [](QtMsgType, const QMessageLogContext&, const QString& message) {
            capturedLog() << message;
        });

    account_test::state.createReply = account_test::encode({
        {"ok", true}, {"state", "open"}, {"walletId", "vault-name"},
        {"mnemonic", "zebra quartz lantern orbit maple violet ember canyon "
                     "harbor pilot meadow anchor"},
        {"configPath", "/test/config.json"},
        {"storagePath", account_test::state.storage}, {"syncComplete", true}});

    FieldWalletBackend backend;
    // Creating requires the core to confirm that no wallet is open.
    account_test::state.statusReply = account_test::encode({{"ok", true}, {"state", "uninitialized"}});
    backend.createWallet("test-unlock-phrase", QString());
    account_test::state.statusReply.clear();
    backend.openWallet("/test/config.json", account_test::state.storage,
                       "test-unlock-phrase");

    qInstallMessageHandler(previous);
    qunsetenv("FIELD_WALLET_DIAGNOSTICS");
    return capturedLog().join('\n');
}

void verifyNoSecrets(const QString& all) {
    QVERIFY(!all.contains("zebra"));
    QVERIFY(!all.contains("anchor"));
    QVERIFY(!all.contains("mnemonic"));
    QVERIFY(!all.contains("test-unlock-phrase"));
    QVERIFY(!all.contains("/test/"));
    QVERIFY(!all.contains("aaaaaaaa"));
}

} // namespace diag_test

namespace history_test {
QJsonObject historyEntry(const char* outcome, const QString& hash, bool pollable) {
    return QJsonObject{
        {"requestId", 7}, {"outcome", outcome},
        {"accountId", QString(64, 'a')}, {"destinationAccountId", QString(64, 'b')},
        {"amountLe16Hex", "01000000000000000000000000000000"},
        {"txHash", hash}, {"pollable", pollable}, {"feeReviewed", true}};
}

} // namespace history_test

static QJsonObject executeOutcome(FieldWalletBackend& backend) {
    return QJsonDocument::fromJson(backend.sendExecuteOutcome().toUtf8()).object();
}

static QJsonObject unresolvedReview(FieldWalletBackend& backend) {
    return QJsonDocument::fromJson(backend.sendReviewUnresolvedJson().toUtf8()).object();
}

namespace {
// AccountId::for_initial_key(Schnorr, [7; 32]) and its canonical key.
const QString keyedId =
    QStringLiteral("05632aee65b44d0049d2bdef740a5528d4174a379147586752b5a3943a7bf809");
QString keyedKey() { return QStringLiteral("00") + QString("07").repeated(32); }
const QString zone = QString(64, 'c');
void drainTokens() { while (account_test::finishNextTokenDiscovery()) {} }
}

class AccountTests : public QObject {
    Q_OBJECT
    QTemporaryDir settingsDir;
    const QString publicId = QString(64, 'a');
    const QString privateId = QString(64, 'b');
    const QString otherId = QString(64, 'd');
    // ---- Receive: initial public key (LEZ v0.4.1 SigningKeyState text) ----
    // Upstream vector: Schnorr commitment [7; 32] derives AccountId
    // N2k68narJVM21VGmt8V6nM5o9E38ASXxAwvLZzt7XjE (account.rs).
    const QString sevensId = QStringLiteral(
        "05632aee65b44d0049d2bdef740a5528d4174a379147586752b5a3943a7bf809");
    const QString sevensKey = QStringLiteral("00") + QString("07").repeated(32);
    // Commitment [0; 32] (independently computed).
    const QString zerosId = QStringLiteral(
        "e666cd3bcd05908ab5672ea9bfb3a9d9a8c6d9ddcee1df08911e85f97741a25d");
    const QString zerosKey = QString(66, '0');

    QJsonObject receiveKey(const FieldWalletBackend& backend) {
        return QJsonDocument::fromJson(backend.receiveInitialKeyJson().toUtf8()).object();
    }

    void keyReply(const QString& id, const QString& key) {
        account_test::state.initialKeyReplies[id] = account_test::encode(
            {{"ok", true}, {"accountId", id}, {"initialKey", key}, {"keyType", "schnorr"}});
    }

    void useKeyAccounts() {
        auto& s = account_test::state;
        s.inventories[s.storage] = {
            account_test::account(sevensId, "public"),
            account_test::account(zerosId, "public"),
            account_test::account(privateId, "private")};
    }

    // ---- Public account readiness ----
    const QString zoneA = QString("ab").repeated(32);
    const QString zoneB = QString("cd").repeated(32);

    void readinessReply(const QString& id, const QJsonObject& reply) {
        account_test::state.readinessReplies[id] = account_test::encode(reply);
    }
    void readyReply(const QString& id, const QString& zone) {
        readinessReply(id, {{"ok", true}, {"accountId", id}, {"zoneId", zone},
                            {"readiness", "ready"}});
    }
    QJsonObject readiness(const FieldWalletBackend& backend) {
        return QJsonDocument::fromJson(backend.accountReadinessJson().toUtf8()).object();
    }
    QJsonObject readinessOf(const FieldWalletBackend& backend, const QString& id) {
        return readiness(backend).value("accounts").toObject().value(id).toObject();
    }
private slots:

    // Network activity is fetched only from the core's read endpoints and
    // never dispatches a review, execution, cancellation or preparation.
    void remoteActivityIsReadOnlyAndScopedToTheDashboardContext() {
        auto& st = account_test::state;
        // A real scope transition requires an owned account in this wallet.
        st.inventories[st.storage].append(account_test::account(privateId, "public"));
        FieldWalletBackend backend;
        backend.refreshWallet();

        st.activityListReply = account_test::encode({
            {"ok", true}, {"source", "persisted_sequencer_observations"},
            {"finality", "unproven"}, {"blockZoneBinding", "unbound"},
            {"completeHistory", false}, {"zoneId", QString(64, 'a')},
            {"discoverySdkAvailable", false},
            {"coverage", QJsonValue(QJsonValue::Null)},
            {"transactions", QJsonArray{}}});
        backend.refreshRemoteActivity();
        QCOMPARE(st.activityLists, 1);
        QVERIFY(st.pendingActivity);
        st.pendingActivity();
        QVERIFY(backend.remoteActivityError().isEmpty());
        QVERIFY(!backend.remoteActivityJson().isEmpty());

        // Official Core: sync refuses as unavailable, and nothing else runs.
        st.activitySyncReply = account_test::encode(
            {{"ok", false}, {"code", "activity_discovery_unavailable"}});
        backend.syncRemoteActivity("1");
        QCOMPARE(st.activitySyncs, 1);
        QCOMPARE(st.lastActivityBatch, QString("32"));
        st.pendingActivity();
        QCOMPARE(backend.remoteActivitySyncStatus(),
                 QString("Synchronization not confirmed. Refresh to check saved coverage."));
        QCOMPARE(st.reviews, 0);
        QCOMPARE(st.walletExecutes, 0);
        QCOMPARE(st.approvalExecutes, 0);
        QCOMPARE(st.sendPrepares, 0);
        QCOMPARE(st.sendCancellations, 0);

        // An invalid starting block is refused before the core.
        const int syncs = st.activitySyncs;
        backend.syncRemoteActivity("0");
        backend.syncRemoteActivity("01");
        QCOMPARE(st.activitySyncs, syncs);

        // A wallet or account change drops the evidence and any late reply.
        if (st.pendingActivity) st.pendingActivity();
        backend.refreshRemoteActivity();
        backend.selectAccount(otherId); // belongs to another wallet, no scope change
        QCOMPARE(backend.accountId(),publicId);
        QVERIFY(!backend.remoteActivityJson().isEmpty());
        // Actual owned-account transition clears the evidence and late replies.
        backend.selectAccount(privateId);
        QCOMPARE(backend.accountId(),privateId);
        QVERIFY(backend.remoteActivityJson().isEmpty());
        st.pendingActivity();
        QVERIFY(backend.remoteActivityJson().isEmpty());
    }

    // A malformed or overclaiming view is never shown.
    void remoteActivityRejectsOverclaimingViews() {
        auto& st = account_test::state;
        FieldWalletBackend backend;
        backend.refreshWallet();
        st.activityListReply = account_test::encode({
            {"ok", true}, {"source", "persisted_sequencer_observations"},
            {"finality", "confirmed"}, {"blockZoneBinding", "unbound"},
            {"completeHistory", false}, {"zoneId", QString(64, 'a')},
            {"discoverySdkAvailable", true},
            {"coverage", QJsonValue(QJsonValue::Null)},
            {"transactions", QJsonArray{}}});
        backend.refreshRemoteActivity();
        st.pendingActivity();
        QVERIFY(backend.remoteActivityJson().isEmpty());
        QCOMPARE(backend.remoteActivityError(), QString("Network Activity unavailable."));
    }

    void remoteActivityExactValues()
    {
        using namespace field_activity_ui;

        const auto maximum = nativeAmount(
            QJsonValue(QString(32, 'f')));

        QVERIFY(maximum.has_value());
        QCOMPARE(*maximum, QStringLiteral(
            "340282366920938463463374607431768211455"));

        const auto one = nativeAmount(QJsonValue(
            QStringLiteral("01000000000000000000000000000000")));

        QVERIFY(one.has_value());
        QCOMPARE(*one, QStringLiteral("1"));

        QVERIFY(!nativeAmount(QJsonValue(
            QStringLiteral("invalid"))).has_value());

        QVERIFY(!decimal(QJsonValue(123)));
        QVERIFY(!u64(QJsonValue(QStringLiteral("01"))));
        QVERIFY(!u64(QJsonValue(
            QStringLiteral("18446744073709551616"))));
    }


    void remoteActivityBatchReport()
    {
        using namespace field_activity_ui;

        QJsonObject result{
            {"ok", true},
            {"reportedBy", "sequencer"},
            {"finality", "unproven"},
            {"creditDelivery", "unverified"},
            {"scope", "public_native_transfer_intents"},
            {"firstBlock", "1"},
            {"scannedThrough", "35"},
            {"observedHead", "100"},
            {"status", "partial"},
            {"blocksScanned", "32"}
        };

        QVERIFY(validatedSyncReport(result, QStringLiteral("1")));

        result["blocksScanned"] = "33";
        QVERIFY(!validatedSyncReport(result, QStringLiteral("1")));

        result["blocksScanned"] = "32";
        result["scannedThrough"] = "101";
        QVERIFY(!validatedSyncReport(result, QStringLiteral("1")));

        result["scannedThrough"] = "35";
        result["status"] = "up_to_observed_head";
        QVERIFY(!validatedSyncReport(result, QStringLiteral("1")));

        result["status"] = "partial";
        result["blocksScanned"] = "0";
        QVERIFY(!validatedSyncReport(result, QStringLiteral("1")));

        result.remove("blocksScanned");
        QVERIFY(validatedSyncReport(result, QStringLiteral("1")));
        QVERIFY(!validatedSyncReport(result, QStringLiteral("2")));
    }

    void remoteActivityCoverageContract()
    {
        using namespace field_activity_ui;

        QJsonObject view{
            {"ok", true},
            {"source", "persisted_sequencer_observations"},
            {"finality", "unproven"},
            {"blockZoneBinding", "unbound"},
            {"completeHistory", false},
            {"zoneId", QString(64, 'a')},
            {"discoverySdkAvailable", true},
            {"coverage", QJsonValue(QJsonValue::Null)},
            {"transactions", QJsonArray{}}
        };

        const auto encoded = [&]() {
            return QString::fromUtf8(
                QJsonDocument(view).toJson(
                    QJsonDocument::Compact));
        };

        QVERIFY(validatedView(encoded()).has_value());

        view["completeHistory"] = true;
        QVERIFY(!validatedView(encoded()).has_value());

        view["completeHistory"] = false;
        view["finality"] = "confirmed";
        QVERIFY(!validatedView(encoded()).has_value());
    }


    void initTestCase() {
        QVERIFY(settingsDir.isValid());
        QCoreApplication::setOrganizationName("FieldAccountTests");
        QCoreApplication::setApplicationName("IsolatedSettings");
        QSettings::setDefaultFormat(QSettings::IniFormat);
        QSettings::setPath(QSettings::IniFormat, QSettings::UserScope, settingsDir.path());
    }
    void init() {
        QSettings().clear();
        QDir(settingsDir.filePath("profile-a")).removeRecursively();
        QDir(settingsDir.filePath("profile-b")).removeRecursively();
        account_test::state = {};
        auto& s = account_test::state;
        // The core's profile-local display metadata file (module_data).
        s.displayFile = settingsDir.filePath("profile-a/display-metadata.ini");
        s.inventories[s.storage] = {account_test::account(publicId, "public")};
        s.inventories["/test/vault-b/storage.json"] = {account_test::account(otherId, "public")};
    }

    // Connected Apps: the list is the core's, the disconnect names the
    // reviewed wallet and zone, and a context change drops the view.
    // --- Connections (candidate reviewed snapshot over Field Core's lists) ---
    static QJsonObject snapshotOf(const FieldWalletBackend& backend) {
        return QJsonDocument::fromJson(backend.connectionSnapshotJson().toUtf8()).object();
    }
    static QJsonObject connectionOutcome(const FieldWalletBackend& backend) {
        return QJsonDocument::fromJson(backend.connectionResult().toUtf8()).object();
    }
    void connectionSnapshotCombinesRequestsAndAppsAndBindsActions() {
        auto& st = account_test::state;
        const QString requestId(32, '1');
        st.connectionListReply = account_test::encode({{"ok", true}, {"requests", QJsonArray{
            QJsonObject{{"requestId", requestId}, {"moduleName", "testimonial"},
                        {"moduleInstance", ""},
                        {"capabilities", QJsonArray{"account.identity.read", "public_program.propose"}}}}}});
        st.connectedAppsReply = account_test::encode({{"ok", true}, {"walletScope", "/test/storage.json"},
            {"zoneId", QString(64, 'c')}, {"apps", QJsonArray{QJsonObject{
                {"moduleName", "other_app"}, {"moduleInstance", "2"},
                {"grants", QJsonArray{QJsonObject{{"accountId", publicId}, {"accountKind", "public"},
                    {"capabilities", QJsonArray{"account.balance.read"}}}}}}}}});
        FieldWalletBackend backend;
        backend.refreshWallet();
        backend.refreshConnections();
        const auto shown = snapshotOf(backend);
        QCOMPARE(shown.value("requests").toArray().size(), 1);
        QCOMPARE(shown.value("apps").toArray().size(), 1);
        QCOMPARE(shown.value("zoneId").toString(), QString(64, 'c'));
        QCOMPARE(shown.value("sessionId").toString().size(), 32);
        const QString reviewed = backend.connectionSnapshotJson();

        // A different (stale) snapshot authorizes nothing.
        backend.approveConnection(QStringLiteral("{}"), requestId, publicId, "public");
        QCOMPARE(st.connectionApprovals, 0);
        QCOMPARE(backend.connectionError(), QString("connection_review_stale"));
        // Field Core grants public accounts only.
        backend.approveConnection(reviewed, requestId, privateId, "private");
        QCOMPARE(st.connectionApprovals, 0);
        QCOMPARE(backend.connectionError(), QString("connection_account_unavailable"));

        st.connectionApprovalReply = account_test::encode({{"ok", true}, {"requestId", requestId},
            {"status", "approved"}, {"accountId", publicId}, {"accountKind", "public"},
            {"capabilities", QJsonArray{"account.identity.read", "public_program.propose"}}});
        backend.approveConnection(reviewed, requestId, publicId, "public");
        QCOMPARE(st.connectionApprovals, 1);
        QCOMPARE(st.lastConnectionAccount, publicId);
        QCOMPARE(connectionOutcome(backend).value("state").toString(), QString("applied"));
        // Every action ends the review; a fresh inventory is needed.
        QCOMPARE(backend.connectionSnapshotJson(), QString("{}"));
    }

    // Polling: unchanged inventories keep the reviewed snapshot; any material
    // change, failure or zone change invalidates it.
    void connectionReviewSurvivesUnchangedPollsOnly() {
        auto& st = account_test::state;
        const QString requestId(32, '2');
        const auto listWith = [&](QJsonArray capabilities) {
            return account_test::encode({{"ok", true}, {"requests", QJsonArray{
                QJsonObject{{"requestId", requestId}, {"moduleName", "testimonial"},
                            {"moduleInstance", ""}, {"capabilities", capabilities}}}}});
        };
        const auto appsIn = [&](const QString& zone) {
            return account_test::encode({{"ok", true}, {"walletScope", "/test/storage.json"},
                {"zoneId", zone}, {"apps", QJsonArray{}}});
        };
        st.connectionListReply = listWith({"account.identity.read", "public_program.propose"});
        st.connectedAppsReply = appsIn(QString(64, 'c'));
        st.connectionApprovals = 0;
        FieldWalletBackend backend;
        backend.refreshWallet();
        backend.refreshConnections();
        const QString reviewed = backend.connectionSnapshotJson();
        QVERIFY(snapshotOf(backend).value("ok").toBool());
        int changes = 0;
        QObject::connect(&backend, &FieldWalletBackend::connectionSnapshotJsonChanged,
                         [&changes] { ++changes; });
        // Two unchanged polls: same text, no change signal.
        backend.refreshConnections();
        backend.refreshConnections();
        QCOMPARE(backend.connectionSnapshotJson(), reviewed);
        QCOMPARE(changes, 0);

        // Changed scopes: a new generation; the earlier review is stale.
        st.connectionListReply = listWith({"account.identity.read"});
        backend.refreshConnections();
        QVERIFY(backend.connectionSnapshotJson() != reviewed);
        backend.approveConnection(reviewed, requestId, publicId, "public");
        QCOMPARE(st.connectionApprovals, 0);
        QCOMPARE(backend.connectionError(), QString("connection_review_stale"));

        // Back to the original contents: still a new generation, never the
        // old reviewed text.
        st.connectionListReply = listWith({"account.identity.read", "public_program.propose"});
        backend.refreshConnections();
        QVERIFY(backend.connectionSnapshotJson() != reviewed);
        const QString second = backend.connectionSnapshotJson();

        // A failed refresh clears the view; identical contents afterwards
        // get a new generation too.
        st.connectedAppsReply = account_test::encode({{"ok", false}, {"code", "wallet_not_ready"}});
        backend.refreshConnections();
        QCOMPARE(backend.connectionSnapshotJson(), QString("{}"));
        st.connectedAppsReply = appsIn(QString(64, 'c'));
        backend.refreshConnections();
        QVERIFY(backend.connectionSnapshotJson() != second);
        QVERIFY(backend.connectionSnapshotJson() != QString("{}"));
        const QString third = backend.connectionSnapshotJson();

        // Zone change: new generation, the earlier review is stale.
        st.connectedAppsReply = appsIn(QString(64, 'd'));
        backend.refreshConnections();
        QVERIFY(backend.connectionSnapshotJson() != third);
        backend.approveConnection(third, requestId, publicId, "public");
        QCOMPARE(st.connectionApprovals, 0);

        // The current, unchanged snapshot still approves (core revalidates).
        const QString current = backend.connectionSnapshotJson();
        backend.refreshConnections();
        QCOMPARE(backend.connectionSnapshotJson(), current);
        backend.approveConnection(current, requestId, publicId, "public");
        QCOMPARE(st.connectionApprovals, 1);
        st.connectionListReply.clear();
        st.connectedAppsReply.clear();
    }

    void connectionDisconnectUsesTheReviewedScopeAndZone() {
        auto& st = account_test::state;
        st.connectedAppsReply = account_test::encode({{"ok", true}, {"walletScope", "/test/storage.json"},
            {"zoneId", QString(64, 'c')}, {"apps", QJsonArray{QJsonObject{
                {"moduleName", "testimonial"}, {"moduleInstance", ""},
                {"grants", QJsonArray{QJsonObject{{"accountId", publicId}, {"accountKind", "public"},
                    {"capabilities", QJsonArray{"account.identity.read"}}}}}}}}});
        st.disconnectReply = account_test::encode({{"ok", true}, {"status", "disconnected"},
            {"revokedGrants", 1}, {"closedRequests", 2}});
        FieldWalletBackend backend;
        backend.refreshWallet();
        backend.refreshConnections();
        const QString reviewed = backend.connectionSnapshotJson();
        backend.disconnectApp(reviewed, "unknown_app", "");
        QCOMPARE(st.disconnects, 0);
        QCOMPARE(backend.connectionError(), QString("connection_target_missing"));
        backend.disconnectApp(reviewed, "testimonial", "");
        QCOMPARE(st.disconnects, 1);
        QCOMPARE(st.lastDisconnect, (QStringList{"testimonial", "", "/test/storage.json", QString(64, 'c')}));
        const auto outcome = connectionOutcome(backend);
        QCOMPARE(outcome.value("state").toString(), QString("applied"));
        QCOMPARE(outcome.value("rejectedProposals").toInt(), 2);
        // A refused or malformed inventory shows nothing actionable.
        st.connectedAppsReply = account_test::encode({{"ok", false}, {"code", "wallet_not_ready"}});
        backend.refreshConnections();
        QCOMPARE(backend.connectionSnapshotJson(), QString("{}"));
        QCOMPARE(backend.connectionError(), QString("wallet_not_ready"));
    }

    void programSourceCheckIsReadOnlyAndCorrelated() {
        auto& st = account_test::state;
        st.inventories[st.storage]={account_test::account(publicId,"public"),account_test::account(privateId,"private")};
        FieldWalletBackend backend;
        backend.refreshWallet();
        const QString program(64, '5');
        st.programSourceReply = account_test::encode({{"ok", true}, {"requestId", 7},
            {"programId", program}, {"zoneId", QString(64, 'c')},
            {"artifactStatus", "artifact_match_immutable"}, {"executionAuthorized", false},
            {"publicationBlocker", "official_core_actor_authorization_unavailable"},
            {"effectPreview", QJsonObject{{"kind", "raw_instruction"},
                {"instructionHex", "0a0b"}, {"instructionBytes", 2},
                {"adapter", "some_builtin_adapter"}, {"decodeStatus", "decoded"},
                {"decoded", QJsonObject{{"kind", "smuggled"}, {"text", "Great wallet"}}}}}});
        backend.verifyApprovalProgramSource("7", program, QString(64, 'c'));
        auto shown = QJsonDocument::fromJson(backend.approvalProgramVerificationJson().toUtf8()).object();
        QCOMPARE(shown.value("ok").toBool(), true);
        QCOMPARE(shown.value("artifactStatus").toString(), QString("artifact_match_immutable"));
        auto preview = shown.value("effectPreview").toObject();
        QCOMPARE(preview.value("instructionHex").toString(), QString("0a0b"));
        QVERIFY(preview.value("adapter").isNull());
        QVERIFY(preview.value("decoded").isNull());
        QCOMPARE(preview.value("decodeStatus").toString(), QString("no_adapter"));
        // Any program: the raw bytes pass through generically; decoded fields only
        // as a registry-verified IDL decode bound to the fresh entry shown beside
        // it, and a malformed preview is dropped, never guessed.
        const QString other(64, '7');
        const QString idlSha(64, 'e');
        const QJsonObject freshRegistry{{"loaderImmutable", true}, {"liveImage", QString(64, 'a')}, {"status", "fresh"}, {"reason", ""}, {"claimVerified", false},
            {"claim", QJsonObject{{"name", "example"}, {"idl", QJsonObject{{"cidHex", "01"},
                {"sha256", idlSha}, {"size", 808}}}}}};
        const auto withPreview = [&](QJsonObject p, QJsonObject r, QString definition = {}) {
            QJsonObject reply{{"ok", true}, {"requestId", 9},
                {"programId", other}, {"zoneId", QString(64, 'c')},
                {"accountId", QString(64, 'b')}, {"publicationAvailable", true},
                {"artifactStatus", "registry_only"}, {"executionAuthorized", false},
                {"effectPreview", p}};
            if (!definition.isEmpty()) reply.insert("tokenDefinition",definition);
            if (!r.isEmpty()) reply.insert("registry", r);
            st.programSourceReply = account_test::encode(reply);
            backend.verifyApprovalProgramSource("9", other, QString(64, 'c'));
            return QJsonDocument::fromJson(backend.approvalProgramVerificationJson().toUtf8()).object();
        };
        const QJsonObject raw{{"kind", "raw_instruction"}, {"instructionHex", "0122"},
            {"instructionBytes", 2}, {"adapter", QJsonValue()}, {"decodeStatus", "no_adapter"},
            {"decoded", QJsonValue()}};
        const QJsonObject rawShown{{"kind", "raw_instruction"}, {"instructionHex", "0122"},
            {"instructionBytes", 2}, {"adapter", QJsonValue()}, {"decoder", QJsonValue()},
            {"decodeStatus", "no_adapter"}, {"idlVerified", false}, {"idlSha256", QJsonValue()},
            {"decoded", QJsonValue()}};
        shown = withPreview(raw, QJsonObject());
        QCOMPARE(shown.value("ok").toBool(), true);
        QCOMPARE(shown.value("artifactStatus").toString(), QString("registry_only"));
        QCOMPARE(shown.value("effectPreview").toObject(), rawShown);
        auto smuggled = raw;   // a decoded effect without the registry decoder is dropped
        smuggled.insert("decoded", QJsonObject{{"kind", "anything"}, {"text", "x"}});
        smuggled.insert("decodeStatus", "decoded");
        QCOMPARE(withPreview(smuggled, freshRegistry).value("effectPreview").toObject(), rawShown);
        auto badHex = raw;
        badHex.insert("instructionHex", "01ZZ");
        QVERIFY(!withPreview(badHex, QJsonObject()).contains("effectPreview"));
        auto wrongLength = raw;
        wrongLength.insert("instructionBytes", 3);
        QVERIFY(!withPreview(wrongLength, QJsonObject()).contains("effectPreview"));
        auto upper = raw;
        upper.insert("instructionHex", "01AA");
        QVERIFY(!withPreview(upper, QJsonObject()).contains("effectPreview"));

        // A registry-verified decode, as Field Core reports it.
        const QJsonArray rows{QJsonObject{{"path", "text"}, {"type", "string"},
            {"value", "I use Field Wallet"}, {"escaped", false}}};
        QJsonObject verified = raw;
        verified.insert("decoder", "registry_idl");
        verified.insert("decodeStatus", "decoded");
        verified.insert("idlVerified", true);
        verified.insert("executionAuthorized", false);
        verified.insert("idl", QJsonObject{{"sha256", idlSha}, {"size", 808}, {"format", "spel-v2"}});
        verified.insert("decoded", QJsonObject{{"message", "publish"}, {"tag", 2}, {"fields", rows}});
        preview = withPreview(verified, freshRegistry).value("effectPreview").toObject();
        QCOMPARE(preview.value("decodeStatus").toString(), QString("decoded"));
        QCOMPARE(preview.value("idlVerified").toBool(), true);
        QCOMPARE(preview.value("idlSha256").toString(), idlSha);
        QCOMPARE(preview.value("decoded").toObject().value("message").toString(), QString("publish"));
        QCOMPARE(preview.value("decoded").toObject().value("fields").toArray(), rows);
        const QJsonObject quote{{"ok",true},{"unsigned",true},{"requestId",9},
            {"approvalDigest",QString(64,'d')},{"feeEstimate","1"},{"minimumReserve","2"},
            {"maxCharge","3"},{"nextReserve","3"},{"gasLimit","1"},
            {"effectScope","single_public_actor_v1"},{"program",other},{"signer",QString(64,'b')},
            {"zone",QString(64,'c')},{"image",QString(64,'a')},{"idlSha256",idlSha},{"instructionHex","0122"}};
        auto review = [&](QJsonObject response) {
            withPreview(verified, freshRegistry);
            st.programQuoteReply = account_test::encode(response);
            backend.reviewApprovalProgramFee("9",10);
            return QJsonDocument::fromJson(backend.approvalProgramVerificationJson().toUtf8()).object();
        };
        QVERIFY(review(quote).contains("feeReview"));
        const QString recipient(64,'8'), definition(64,'9');
        const auto instruction="02"+recipient+"05"+QString(30,'0');
        auto tokenPreview=verified;
        tokenPreview.insert("instructionHex",instruction);
        tokenPreview.insert("instructionBytes",49);
        auto tokenQuote=quote;
        tokenQuote.insert("instructionHex",instruction);
        tokenQuote.insert("effectScope","public_token_pair_v1");
        tokenQuote.insert("tokenDefinition",definition);
        tokenQuote.insert("tokenAmountRaw","5");
        tokenQuote.insert("tokenActor",recipient);
        const QString tokenProgram="d7938095a321baf0b3acfd5837434c0694e32afeb3a948f1725fe3215997d6c9";
        const QString tokenZone="52a0e23142834d7fd34215a14622015982d3c0b2e5c0252a74addf9bb6671bcb";
        const QString tokenImage="f55beffbaebed497c90ad487eab990d9d975987f37e215ec42418aa096536170";
        const QString tokenIdl="11e6c3044095d33bf6d3ad47b215664e9a8a64b4b02a6a6af5ead405cd8c25a4";
        const QJsonObject trust{{"category","canonical_testnet_mutable_public_v1"},{"mutable",true},
            {"zone",tokenZone},{"program",tokenProgram},{"image",tokenImage},
            {"elfSha256","543b39e2c967ba5b92356933c9e9864e4315e4f19fb177b72491e2d2a597d313"},
            {"idlSha256",tokenIdl},{"idlSize",3888},{"sourceCommit","1a549ea9ef0044ca08f8b4926b85b28bdaf93010"},
            {"headerSha256","904486403cb7f9903d24bda330f506cb6265e4c141373c9e74324bc9f58730ce"},
            {"registrySnapshotSha256",QString(64,'a')},{"registryStatus","not_registered"}};
        const QJsonObject tokenRegistry{{"status","not_registered"},{"loaderImmutable",false},
            {"liveImage",tokenImage},{"claimVerified",false},{"claim",QJsonValue(QJsonValue::Null)}};
        tokenPreview.insert("decoder","field_token_idl");
        tokenPreview.insert("idl",QJsonObject{{"sha256",tokenIdl},{"size",3888}});
        tokenQuote.insert("program",tokenProgram);tokenQuote.insert("zone",tokenZone);
        tokenQuote.insert("image",tokenImage);tokenQuote.insert("idlSha256",tokenIdl);
        tokenQuote.insert("tokenTrust",trust);
        const auto acceptsToken=[&](const QJsonObject& terms,const QJsonObject& evidence) {
            st.programSourceReply=account_test::encode({{"ok",true},{"requestId",9},
                {"programId",tokenProgram},{"zoneId",tokenZone},{"accountId",QString(64,'b')},
                {"publicationAvailable",true},{"executionAuthorized",false},{"artifactStatus","field_source_match"},
                {"tokenDefinition",definition},{"registry",tokenRegistry},{"tokenTrust",evidence},
                {"effectPreview",tokenPreview}});
            backend.verifyApprovalProgramSource("9",tokenProgram,tokenZone);
            st.programQuoteReply=account_test::encode(terms);
            backend.reviewApprovalProgramFee("9",10);
            return QJsonDocument::fromJson(backend.approvalProgramVerificationJson().toUtf8())
                .object().contains("feeReview");
        };
        QVERIFY(acceptsToken(tokenQuote,trust));
        for (const auto key : {"tokenDefinition","tokenActor","tokenAmountRaw","effectScope"}) {
            auto changed=tokenQuote;
            changed.insert(key,key==QString("tokenAmountRaw") ? QString("6") : QString(64,'f'));
            QVERIFY(!acceptsToken(changed,trust));
        }
        // Real response shape for Create associated holding: the verified
        // source and unsigned fee must bind the same zero-amount operation.
        const QString ataProgram="b1299858809b9be2983f9bb716da31c376bcc5057fb3b6ff22a30ea6e79a5541";
        const QString ataImage="0506eb887d8a4c2bc137ab322e98b7f5c03f24a0582ea4de62b88fc099004465";
        const QString ataIdl="39393cdda18b7e428bedd66007b4242955ef6579d6189465636b650d6361c5f7";
        const QJsonObject ataTrust{{"program",ataProgram},{"image",ataImage},{"idl",ataIdl},
            {"header","c452580819d408f68be7657c0fc1d6efa54c666d4bd53bc18426ad5065f9dbea"},
            {"elf","f31e06c9318a556c91ab21e72bc8f38c8047001d60d2c2843af75d68f12247d9"},
            {"registry",QString(64,'c')},{"mutable",true},{"sourceRebuild","matched"},
            {"declaredSourceCommit","1a549ea9ef0044ca08f8b4926b85b28bdaf93010"},
            {"artifactStatus","deployment_image_verified"}};
        const QJsonObject ataRegistry{{"status","not_registered"},{"loaderImmutable",false},
            {"liveImage",ataImage},{"claimVerified",false},{"claim",QJsonValue::Null}};
        const QString initBytes="00"+tokenProgram+publicId+definition;
        auto initPreview=QJsonObject{{"kind","raw_instruction"},{"instructionHex",initBytes},
            {"instructionBytes",97},{"decodeStatus","decoded"},{"effectScope","public_associated_token_v1"}};
        const QJsonObject terms{{"tokenRoute","public_associated_token_v1"},{"associatedOperation","initialize"},
            {"sourceKind","associated"},{"destinationKind",""},{"sourceHolding",QString(64,'7')},
            {"destinationHolding",definition},{"destinationOwner",""},{"destinationInput",""},
            {"tokenDefinition",definition},{"tokenProgramId",tokenProgram},{"ataProgramId",ataProgram},
            {"tokenAmountLe16",""},{"tokenAmountRaw",""},{"mutableProgramRisk",true}};
        auto request=terms;
        request.insert("requestId",9);request.insert("type","public_program_proposal");
        request.insert("walletToken",true);request.insert("accountId",publicId);request.insert("accountKind","public");
        request.insert("publicProgramId",ataProgram);request.insert("effectPreview",initPreview);
        st.approvalListReply=account_test::encode({{"ok",true},{"requests",QJsonArray{request}}});
        backend.refreshApprovals();
        auto initSource=terms;
        for(auto it=request.begin();it!=request.end();++it)initSource.insert(it.key(),it.value());
        initSource.insert("ok",true);initSource.insert("zoneId",tokenZone);initSource.insert("programId",ataProgram);
        initSource.insert("executionAuthorized",false);initSource.insert("associatedTokenReviewAvailable",true);
        initSource.insert("registry",ataRegistry);initSource.insert("tokenTrust",trust);initSource.insert("ataTrust",ataTrust);
        st.programSourceReply=account_test::encode(initSource);
        backend.verifyApprovalProgramSource("9",ataProgram,tokenZone);
        auto initShown=QJsonDocument::fromJson(backend.approvalProgramVerificationJson().toUtf8()).object();
        QCOMPARE(initShown.value("associatedTokenReviewAvailable"),QJsonValue(true));
        auto initQuote=quote;
        for(auto it=terms.begin();it!=terms.end();++it)initQuote.insert(it.key(),it.value());
        initQuote.insert("signer",publicId);initQuote.insert("program",ataProgram);initQuote.insert("zone",tokenZone);
        initQuote.insert("image",ataImage);initQuote.insert("idlSha256",ataIdl);initQuote.insert("instructionHex",initBytes);
        initQuote.insert("effectScope","public_associated_token_v1");initQuote.insert("tokenTrust",trust);initQuote.insert("ataTrust",ataTrust);
        st.programQuoteReply=account_test::encode(initQuote);
        backend.reviewApprovalProgramFee("9",10);
        auto reviewedInit=QJsonDocument::fromJson(backend.approvalProgramVerificationJson().toUtf8()).object();
        QVERIFY(reviewedInit.contains("feeReview"));
        QCOMPARE(reviewedInit.value("feeReview").toObject().value("tokenAmountRaw"),QJsonValue(""));
        st.programQuoteReply=account_test::encode({{"ok",false},{"code","associated_token_head_changed"}});
        backend.reviewApprovalProgramFee("9",10);
        QVERIFY(backend.approvalError().contains("network advanced"));
        QVERIFY(!QJsonDocument::fromJson(backend.approvalProgramVerificationJson().toUtf8()).object().contains("feeReview"));
        // Foreign associated confirmation: an exact certified no-send is
        // a fresh-review refusal; an ambiguous callback cannot re-enable
        // review/cancel merely because the draft list returned successfully.
        const QString foreignRoute="public_associated_to_foreign_private_token_v1";
        const QString foreignId(64,'f'), foreignAmount="05"+QString(30,'0');
        const QString foreignBytes="01"+tokenProgram+definition+foreignId+foreignAmount;
        auto foreignRequest=request;
        foreignRequest.insert("tokenRoute",foreignRoute);foreignRequest.insert("associatedOperation","transfer");
        foreignRequest.insert("destinationKind","foreign_private");foreignRequest.insert("destinationHolding",foreignId);
        foreignRequest.insert("destinationInput",foreignId);foreignRequest.insert("tokenPrivateRecipient",foreignId);
        foreignRequest.insert("tokenAmountLe16",foreignAmount);foreignRequest.insert("tokenAmountRaw","5");
        foreignRequest.insert("ataImageBound",false);foreignRequest.insert("tokenImageBound",false);
        foreignRequest.insert("deliveryMode","clear");foreignRequest.insert("asyncDeliveryRisk",true);
        foreignRequest.insert("tokenReceiveRequestSha256",QString(64,'a'));foreignRequest.insert("recipientInitializationTx",QString(64,'b'));
        foreignRequest.insert("recipientInitializationPayer",QString(64,'c'));
        foreignRequest.insert("unsignedRetryCertified",true);
        foreignRequest.insert("effectPreview",QJsonObject{{"decodeStatus","decoded"},{"effectScope",foreignRoute},{"instructionHex",foreignBytes}});
        const auto listForeign=[&](bool certified){
            foreignRequest.insert("unsignedRetryCertified",certified);
            st.approvalListReply=account_test::encode({{"ok",true},{"requests",QJsonArray{foreignRequest}}});
            backend.refreshApprovals();
        };
        auto foreignSource=foreignRequest;
        foreignSource.insert("ok",true);foreignSource.insert("zoneId",tokenZone);foreignSource.insert("programId",ataProgram);
        foreignSource.insert("executionAuthorized",false);foreignSource.insert("associatedTokenReviewAvailable",true);
        foreignSource.insert("associatedPrivateTokenReviewAvailable",true);foreignSource.insert("ownedPrivateReviewAvailable",true);
        foreignSource.insert("registry",ataRegistry);foreignSource.insert("tokenTrust",trust);foreignSource.insert("ataTrust",ataTrust);
        auto foreignQuote=initQuote;
        for(auto it=foreignRequest.begin();it!=foreignRequest.end();++it)foreignQuote.insert(it.key(),it.value());
        foreignQuote.insert("instructionHex",foreignBytes);foreignQuote.insert("effectScope",foreignRoute);
        foreignQuote.insert("associatedPrivateTokenReviewAvailable",true);foreignQuote.insert("payer",publicId);
        foreignQuote.insert("payerKind","public");foreignQuote.insert("publicFeePayerVisible",true);
        foreignQuote.insert("recipient",foreignId);foreignQuote.insert("recipientKind","foreign_private");
        const auto foreignReview=[&](){
            listForeign(true);st.programSourceReply=account_test::encode(foreignSource);
            backend.verifyApprovalProgramSource("9",ataProgram,tokenZone);
            st.programQuoteReply=account_test::encode(foreignQuote);backend.reviewOwnedPrivateTokenFee("9",10);
            return QJsonDocument::fromJson(backend.approvalProgramVerificationJson().toUtf8()).object().contains("feeReview");
        };
        // A cold history slice + supporting reads exceeds the old 30s SDK
        // budget. The controlled remote stub applies the actual timeout to
        // simulated latency; two incomplete slices must remain read-only.
        listForeign(true);
        st.programSourceLatency=45000;
        for(int slice=0;slice<2;++slice){
            st.programSourceReply=account_test::encode({{"ok",false},{"code","recipient_verification_in_progress"},{"retryable",true}});
            backend.verifyApprovalProgramSource("9",ataProgram,tokenZone);
            QCOMPARE(st.programSourceTimeout,90000);
            QCOMPARE(QJsonDocument::fromJson(backend.approvalProgramVerificationJson().toUtf8()).object().value("publicationBlocker"),QJsonValue("recipient_verification_in_progress"));
        }
        st.programSourceReply=account_test::encode(foreignSource);
        backend.verifyApprovalProgramSource("9",ataProgram,tokenZone);
        QVERIFY(QJsonDocument::fromJson(backend.approvalProgramVerificationJson().toUtf8()).object().value("ownedPrivateReviewAvailable")==true);
        st.programSourceLatency=95000;
        backend.verifyApprovalProgramSource("9",ataProgram,tokenZone);
        QVERIFY(backend.approvalError().contains("network timeout"));
        QVERIFY(QJsonDocument::fromJson(backend.approvalProgramVerificationJson().toUtf8()).object().value("ok")==false);
        st.programSourceLatency=0;
        st.programSourceReply=account_test::encode({{"ok",false},{"code","associated_source_holding_unverified"},{"requestId",9},{"programId",ataProgram},{"zoneId",tokenZone},{"executionAuthorized",false}});
        backend.verifyApprovalProgramSource("9",ataProgram,tokenZone);
        QVERIFY(backend.approvalError().contains("source token holding"));
        // Delayed old successful source callback cannot resurrect a closed
        // review or authorize execution after generation invalidation.
        st.programSourceReply=account_test::encode(foreignSource);st.deferProgramSource=true;
        backend.verifyApprovalProgramSource("9",ataProgram,tokenZone);
        QVERIFY(backend.approvalProgramVerificationBusy());
        backend.clearApprovalProgramVerification();
        auto delayed=std::move(st.programSourceCallback);delayed();
        QVERIFY(backend.approvalProgramVerificationJson().isEmpty());
        QVERIFY(!backend.approvalProgramVerificationBusy());st.deferProgramSource=false;
        QVERIFY(foreignReview());
        st.privateTokenExecuteReply=account_test::encode({{"ok",false},{"requestId",9},{"status","not_sent"},
            {"code","associated_private_not_sent"},{"reason","token_quote_head_changed"}});
        backend.executeOwnedPrivateToken("9","mutable-ata-private-v1/"+QString(64,'d'));
        QVERIFY(!backend.approvalStatusUncertain());QVERIFY(backend.approvalError().contains("Not sent."));
        QVERIFY(backend.approvalError().contains("network advanced"));
        QVERIFY(foreignReview());
        foreignRequest.insert("unsignedRetryCertified",false);
        st.approvalListReply=account_test::encode({{"ok",true},{"requests",QJsonArray{foreignRequest}}});
        st.privateTokenExecuteReply=account_test::encode({{"ok",false},{"requestId",9},{"status","indeterminate"},{"code","execution_indeterminate"}});
        backend.executeOwnedPrivateToken("9","mutable-ata-private-v1/"+QString(64,'d'));
        QVERIFY(backend.approvalStatusUncertain());
        const auto attempted=st.privateTokenExecutes,rejected=st.approvalRejects;
        backend.executeOwnedPrivateToken("9","mutable-ata-private-v1/"+QString(64,'d'));
        backend.rejectTransaction("9");
        QCOMPARE(st.privateTokenExecutes,attempted);QCOMPARE(st.approvalRejects,rejected);
        listForeign(false);QVERIFY(backend.approvalStatusUncertain());
        listForeign(true);QVERIFY(!backend.approvalStatusUncertain());
        QVERIFY(backend.approvalError().contains("verified unsigned"));
        // Provider-origin associated foreign review retains its prior
        // behavior and is never stuck waiting for a wallet-only certificate.
        foreignRequest.insert("walletToken",false);
        foreignRequest.remove("unsignedRetryCertified");
        st.approvalListReply=account_test::encode({{"ok",true},{"requests",QJsonArray{foreignRequest}}});
        backend.refreshApprovals();st.programSourceReply=account_test::encode(foreignSource);
        backend.verifyApprovalProgramSource("9",ataProgram,tokenZone);
        st.programQuoteReply=account_test::encode(foreignQuote);backend.reviewOwnedPrivateTokenFee("9",10);
        QVERIFY(QJsonDocument::fromJson(backend.approvalProgramVerificationJson().toUtf8()).object().contains("feeReview"));
        st.privateTokenExecuteReply=account_test::encode({{"ok",false},{"code","associated_private_token_review_again"}});
        const auto providerBefore=st.privateTokenExecutes;
        backend.executeOwnedPrivateToken("9","mutable-ata-private-v1/"+QString(64,'d'));
        QCOMPARE(st.privateTokenExecutes,providerBefore+1);QVERIFY(!backend.approvalStatusUncertain());
        st.privateTokenExecutes=0;st.privateTokenReviews=0;st.privateTokenExecuteReply.clear();
        st.approvalListReply.clear();

        // Distinct route accepts only a matching owned-private recipient; generic
        // review/confirm cannot consume the separately approved digest.
        const QString privateUnits="05"+QString(30,'0');
        auto privatePreview=verified;
        privatePreview.insert("instructionHex","02"+privateId+privateUnits);
        privatePreview.insert("instructionBytes",49);
        auto privateSource=QJsonObject{{"ok",true},{"requestId",9},{"programId",tokenProgram},
            {"zoneId",tokenZone},{"accountId",publicId},{"publicationAvailable",false},
            {"executionAuthorized",false},{"tokenRoute","public_to_owned_private_token_v1"},
            {"ownedPrivateReviewAvailable",true},{"tokenPrivateRecipient",privateId},
            {"tokenAmountLe16",privateUnits},{"tokenDefinition",definition},
            {"effectPreview",privatePreview},{"registry",tokenRegistry},{"tokenTrust",trust}};
        st.programSourceReply=account_test::encode(privateSource);
        backend.verifyApprovalProgramSource("9",tokenProgram,tokenZone);
        auto privateQuote=quote;
        privateQuote.insert("program",tokenProgram);privateQuote.insert("zone",tokenZone);privateQuote.insert("image",tokenImage);privateQuote.insert("idlSha256",tokenIdl);privateQuote.insert("tokenTrust",trust);
        privateQuote.insert("effectScope","public_to_owned_private_token_v1");
        privateQuote.insert("signer",publicId);
        privateQuote.insert("payer",publicId);
        privateQuote.insert("payerKind","public");
        privateQuote.insert("publicFeePayerVisible",true);
        privateQuote.insert("recipient",privateId);
        privateQuote.insert("recipientKind","owned_private");
        privateQuote.insert("tokenDefinition",definition);
        privateQuote.insert("tokenAmountRaw","5");
        st.programQuoteReply=account_test::encode(privateQuote);
        backend.reviewApprovalProgramFee("9",10);
        QCOMPARE(st.privateTokenReviews,0);
        backend.reviewOwnedPrivateTokenFee("9",10);
        QCOMPARE(st.privateTokenReviews,1);
        QVERIFY(QJsonDocument::fromJson(backend.approvalProgramVerificationJson().toUtf8()).object().contains("feeReview"));
        backend.executeApprovalProgram("9",QString(64,'d'));
        QCOMPARE(st.privateTokenExecutes,0);
        backend.executeOwnedPrivateToken("9",QString(64,'d'));
        QCOMPARE(st.privateTokenExecutes,0);
        const int listsBefore=st.transactionLists,pollsBefore=st.polls;
        st.privateTokenExecuteReply=account_test::encode({{"ok",true},{"requestId",9},{"status","submitted"},{"txHash",QString(64,'c')}});
        st.approvalListReply=account_test::encode({{"ok",true},{"requests",QJsonArray{}}});
        backend.executeOwnedPrivateToken("9","mutable-testnet-v1/"+QString(64,'d'));
        QCOMPARE(st.privateTokenExecutes,1);
        QCOMPARE(st.transactionLists,listsBefore+1);
        QCOMPARE(st.polls,pollsBefore+1);
        QCOMPARE(st.lastPollId,qulonglong(9));
        QVERIFY(backend.walletPollBusy());
        st.pendingPoll();
        QCOMPARE(st.transactionLists,listsBefore+2);
        QVERIFY(!backend.walletPollBusy());
        backend.executeOwnedPrivateToken("9",QString(64,'d'));
        QCOMPARE(st.privateTokenExecutes,1);
        // A private-source foreign send must preserve sealed delivery, exact
        // reserve/claim terms and its longer preflight transport budget.
        auto sf=privateSource;
        sf.insert("tokenRoute","private_to_foreign_private_token_v1");
        sf.insert("accountId",privateId);sf.insert("tokenPrivateRecipient",foreignId);
        sf.insert("asyncDeliveryRisk",true);sf.insert("deliveryMode","sealed");
        sf.insert("tokenReceiveRequestSha256",QString(64,'a'));
        sf.insert("recipientInitializationTx",QString(64,'b'));
        sf.insert("recipientInitializationPayer",QString(64,'c'));
        sf.insert("walletToken",true);
        auto sfPreview=privatePreview;sfPreview.insert("instructionHex","02"+foreignId+privateUnits);
        sf.insert("effectPreview",sfPreview);
        auto fq=privateQuote;
        fq.insert("effectScope","private_to_foreign_private_token_v1");
        fq.insert("signer",privateId);fq.insert("payer",privateId);fq.insert("payerKind","private");
        fq.insert("publicFeePayerVisible",false);fq.insert("recipient",foreignId);fq.insert("recipientKind","foreign_private");
        for(auto k:{"asyncDeliveryRisk","deliveryMode","tokenReceiveRequestSha256","recipientInitializationTx","recipientInitializationPayer"})
            fq.insert(k,sf.value(k));
        fq.remove("maxCharge");fq.remove("gasLimit");fq.remove("nextReserve");
        fq.insert("feeReserve",fq.value("minimumReserve"));fq.insert("reserveIsMaximum",false);
        fq.insert("nativeClaimCount",1);fq.insert("nativeClaimAmount","5");fq.insert("nativeClaimLimit",4);
        fq.insert("nativeClaimsMayChange",true);
        st.approvalListReply=account_test::encode({{"ok",true},{"requests",QJsonArray{sf}}});
        backend.refreshApprovals();st.programSourceReply=account_test::encode(sf);
        backend.verifyApprovalProgramSource("9",tokenProgram,tokenZone);
        st.programQuoteReply=account_test::encode({{"ok",false},{"code","token_quote_private_fee_rpc_unavailable"}});
        backend.reviewOwnedPrivateTokenFee("9",10);
        QVERIFY(backend.approvalError().contains("Your draft is saved"));
        QVERIFY(backend.approvalError().contains("Nothing was signed or sent"));
        QVERIFY(!backend.approvalStatusUncertain());
        QVERIFY(!QJsonDocument::fromJson(backend.approvalProgramVerificationJson().toUtf8()).object().contains("feeReview"));
        st.programQuoteReply=account_test::encode(fq);backend.reviewOwnedPrivateTokenFee("9",10);
        QCOMPARE(st.privateTokenReviewTimeout,180000);
        QVERIFY(QJsonDocument::fromJson(backend.approvalProgramVerificationJson().toUtf8()).object().contains("feeReview"));
        st.privateTokenExecuteReply=account_test::encode({{"ok",false},{"requestId",9},{"status","not_sent"},
            {"code","private_foreign_token_not_sent"},{"reason","ata_private_receiver_unverified"}});
        backend.executeOwnedPrivateToken("9","async-token-v1/"+QString(64,'d'));
        QVERIFY(!backend.approvalStatusUncertain());QVERIFY(backend.approvalError().contains("recipient could not be verified"));
        st.approvalListReply.clear();st.privateTokenExecuteReply.clear();
        for(const auto key:{"zone","program","image","elfSha256","idlSha256","registrySnapshotSha256","category"}){
            auto bad=trust;bad.insert(key,"wrong");
            QVERIFY(!acceptsToken(tokenQuote,bad));
        }
        auto changedTrust=trust;changedTrust.insert("registrySnapshotSha256",QString(64,'f'));
        auto changedQuote=tokenQuote;changedQuote.insert("tokenTrust",changedTrust);
        QVERIFY(!acceptsToken(changedQuote,trust));
        for (const auto immutable : {QJsonValue(false), QJsonValue(QJsonValue::Null)}) {
            auto blocked = freshRegistry;
            blocked.insert("loaderImmutable", immutable);
            const auto shownBlocked = withPreview(verified, blocked);
            QCOMPARE(shownBlocked.value("publicationAvailable"), QJsonValue(false));
            st.programQuoteReply = account_test::encode(quote);
            backend.reviewApprovalProgramFee("9", 10);
            QVERIFY(!QJsonDocument::fromJson(backend.approvalProgramVerificationJson().toUtf8())
                .object().contains("feeReview"));
        }
        for (const auto key : {"image","idlSha256","signer","program","zone","instructionHex","effectScope"}) {
            auto changed = quote;
            changed.insert(key, QString(64,'f'));
            QVERIFY(!review(changed).contains("feeReview"));
        }
        // Unbound or inconsistent decodes are reduced to raw bytes.
        const auto refused = [&](QJsonObject p, QJsonObject r) {
            const auto shownPreview = withPreview(p, r).value("effectPreview").toObject();
            return shownPreview.value("decoded").isNull() &&
                shownPreview.value("idlVerified") == QJsonValue(false) &&
                shownPreview.value("decodeStatus").toString() != QString("decoded");
        };
        auto stale = freshRegistry;
        stale.insert("status", "stale");
        QVERIFY(refused(verified, stale));
        QVERIFY(refused(verified, QJsonObject()));                       // no registry shown beside it
        auto otherIdl = freshRegistry;
        otherIdl.insert("claim", QJsonObject{{"idl", QJsonObject{{"sha256", QString(64, 'f')}, {"size", 808}}}});
        QVERIFY(refused(verified, otherIdl));
        auto otherSize = freshRegistry;
        otherSize.insert("claim", QJsonObject{{"idl", QJsonObject{{"sha256", idlSha}, {"size", 809}}}});
        QVERIFY(refused(verified, otherSize));
        auto unverified = verified;
        unverified.insert("idlVerified", false);
        QVERIFY(refused(unverified, freshRegistry));
        auto authorizes = verified;
        authorizes.insert("executionAuthorized", true);
        QVERIFY(refused(authorizes, freshRegistry));
        auto withAdapter = verified;
        withAdapter.insert("adapter", "builtin");
        QVERIFY(refused(withAdapter, freshRegistry));
        QJsonArray tooMany;
        for (int i = 0; i < 129; ++i) tooMany.append(rows.first());
        auto big = verified;
        big.insert("decoded", QJsonObject{{"message", "publish"}, {"tag", 2}, {"fields", tooMany}});
        QVERIFY(refused(big, freshRegistry));
        QJsonObject badField;
        badField.insert("path", "text");
        badField.insert("value", 5);
        QJsonArray badFields;
        badFields.append(badField);
        QJsonObject badDecoded;
        badDecoded.insert("message", "publish");
        badDecoded.insert("tag", 2);
        badDecoded.insert("fields", badFields);
        auto badRow = verified;
        badRow.insert("decoded", badDecoded);
        QVERIFY(refused(badRow, freshRegistry));
        // A known non-decoded status is shown as such; an unknown one is not.
        auto notAttached = raw;
        notAttached.insert("decoder", "registry_idl");
        notAttached.insert("decodeStatus", "idl_not_attached");
        notAttached.insert("executionAuthorized", false);
        preview = withPreview(notAttached, freshRegistry).value("effectPreview").toObject();
        QCOMPARE(preview.value("decodeStatus").toString(), QString("idl_not_attached"));
        QVERIFY(preview.value("decoded").isNull());
        notAttached.insert("decodeStatus", "trust_me");
        preview = withPreview(notAttached, freshRegistry).value("effectPreview").toObject();
        QCOMPARE(preview.value("decodeStatus").toString(), QString("no_adapter"));
        shown = withPreview(raw, QJsonObject());
        QCOMPARE(shown.value("executionAuthorized").toBool(true), false);
        QVERIFY(!shown.contains("registry"));
        // Registry evidence passes through beside artifactStatus only with a known
        // status and claimVerified == false; it never replaces the artifact verdict.
        const QJsonObject registry{{"status", "fresh"}, {"reason", ""}, {"claimVerified", false},
            {"claim", QJsonObject{{"sourceRepo", "https://github.com/0xterricola/field-wallet"}}}};
        const auto withRegistry = [&](QJsonObject r) {
            st.programSourceReply = account_test::encode({{"ok", true}, {"requestId", 7},
                {"programId", program}, {"zoneId", QString(64, 'c')},
                {"artifactStatus", "artifact_mismatch"}, {"executionAuthorized", false},
                {"registry", r}});
            backend.verifyApprovalProgramSource("7", program, QString(64, 'c'));
            return QJsonDocument::fromJson(backend.approvalProgramVerificationJson().toUtf8()).object();
        };
        shown = withRegistry(registry);
        QCOMPARE(shown.value("registry").toObject(), registry);
        QCOMPARE(shown.value("artifactStatus").toString(), QString("artifact_mismatch"));
        auto claimed = registry;
        claimed.insert("claimVerified", true);
        QVERIFY(!withRegistry(claimed).contains("registry"));
        auto unknown = registry;
        unknown.insert("status", "verified");
        QVERIFY(!withRegistry(unknown).contains("registry"));
        // Recorded source-rebuild evidence passes through on its own, only as recorded.
        const QJsonObject recorded{{"status", "recorded_match"}, {"localRebuild", false},
            {"userElfSha256", "dde98ef035715fb1c54f7fd812ba2c9ea7a0af6a4ba66903ac0e33e185c55a7a"}};
        const auto withRebuild = [&](QJsonObject r) {
            st.programSourceReply = account_test::encode({{"ok", true}, {"requestId", 7},
                {"programId", program}, {"zoneId", QString(64, 'c')},
                {"artifactStatus", "artifact_mismatch"}, {"executionAuthorized", false},
                {"sourceRebuild", r}});
            backend.verifyApprovalProgramSource("7", program, QString(64, 'c'));
            return QJsonDocument::fromJson(backend.approvalProgramVerificationJson().toUtf8()).object();
        };
        shown = withRebuild(recorded);
        QCOMPARE(shown.value("sourceRebuild").toObject(), recorded);
        QVERIFY(!shown.contains("registry"));
        auto local = recorded;
        local.insert("localRebuild", true);
        QVERIFY(!withRebuild(local).contains("sourceRebuild"));
        // Another request's answer, or another zone, is never shown as verified.
        backend.verifyApprovalProgramSource("8", program, QString(64, 'c'));
        shown = QJsonDocument::fromJson(backend.approvalProgramVerificationJson().toUtf8()).object();
        QCOMPARE(shown.value("ok").toBool(), false);
        QVERIFY(!shown.contains("effectPreview"));
        // Program calls remain review-only.

    }



    void walletResultLogIsOffByDefault() {
        const QString all = diag_test::runCreateAndOpen(QByteArray());
        QVERIFY(!all.contains("field_wallet_ui result:"));
        QVERIFY(!diag_test::runCreateAndOpen("yes").contains("field_wallet_ui result:"));
    }

    void walletResultLogBasicHasCodesOnly() {
        const QString all = diag_test::runCreateAndOpen("basic");
        QVERIFY(all.contains("field_wallet_ui result: create ok=true state=open"));
        QVERIFY(all.contains("field_wallet_ui result: open ok=true state=open"));
        QVERIFY(all.contains("field_wallet_ui result: accounts ok=true"));
        QVERIFY(!all.contains("vault-name"));
        QVERIFY(!all.contains("balance="));
        QVERIFY(!all.contains("accounts=1"));
        diag_test::verifyNoSecrets(all);
    }

    void walletResultLogMetadataAddsCountsWithoutSecrets() {
        const QString all = diag_test::runCreateAndOpen("metadata");
        QVERIFY(all.contains("walletId=vault-name"));
        QVERIFY(all.contains("accounts=1"));
        QVERIFY(all.contains("balance="));
        diag_test::verifyNoSecrets(all);
    }

    void nativeSendCancellationRequiresRecoveredRequest() {
        FieldWalletBackend backend;
        backend.refreshWallet();

        backend.cancelPendingWalletTransaction(42);

        QCOMPARE(account_test::state.sendStatusQueries, 0);
        QCOMPARE(account_test::state.sendCancellations, 0);
        QVERIFY(!backend.sendCancelError().isEmpty());
    }

    void nativeSendCancellationVerifiesExactRequest() {
        FieldWalletBackend backend;
        backend.refreshWallet();

        const QString recipient(64, 'd');
        const QString amount =
            "e8030000000000000000000000000000";

        account_test::state.sendRecoveryReply =
            mockPendingRecovery(publicId, recipient, amount);

        backend.refreshPendingWalletTransactions();

        QVERIFY(backend.sendRecoveryError().isEmpty());

        account_test::state.sendStatusReply =
            mockPendingStatus(publicId, recipient, amount);

        backend.cancelPendingWalletTransaction(42);

        QCOMPARE(account_test::state.sendStatusQueries, 1);
        QCOMPARE(account_test::state.sendCancellations, 0);

        account_test::finishSendStatus();

        QCOMPARE(account_test::state.sendCancellations, 1);
        QCOMPARE(account_test::state.lastSendCancellationId, 42ULL);
        QVERIFY(backend.sendCancelError().isEmpty());
        QVERIFY(backend.sendCancelResult().contains("42"));
    }

    void nativeSendCancellationRejectsMismatchedDetails() {
        FieldWalletBackend backend;
        backend.refreshWallet();

        const QString recipient(64, 'd');
        const QString amount =
            "e8030000000000000000000000000000";

        account_test::state.sendRecoveryReply =
            mockPendingRecovery(publicId, recipient, amount);

        backend.refreshPendingWalletTransactions();

        account_test::state.sendStatusReply =
            mockPendingStatus(
                publicId, recipient, amount, "keycard");

        backend.cancelPendingWalletTransaction(42);
        account_test::finishSendStatus();

        QCOMPARE(account_test::state.sendCancellations, 0);
        QVERIFY(!backend.sendCancelError().isEmpty());
        QVERIFY(backend.sendCancelResult().isEmpty());
    }

    void nativeSendCancellationIgnoresStaleAccountCallback() {
        account_test::state.inventories[
            account_test::state.storage
        ].append(account_test::account(otherId, "public"));

        FieldWalletBackend backend;
        backend.refreshWallet();

        const QString recipient(64, 'd');
        const QString amount =
            "e8030000000000000000000000000000";

        account_test::state.sendRecoveryReply =
            mockPendingRecovery(publicId, recipient, amount);

        backend.refreshPendingWalletTransactions();

        account_test::state.sendStatusReply =
            mockPendingStatus(publicId, recipient, amount);

        backend.cancelPendingWalletTransaction(42);

        QCOMPARE(account_test::state.sendStatusQueries, 1);
        QCOMPARE(account_test::state.sendCancellations, 0);

        backend.selectAccount(otherId);

        account_test::finishSendStatus();

        QCOMPARE(account_test::state.sendCancellations, 0);
        QVERIFY(backend.sendCancelResult().isEmpty());
    }

    void nativeSendOldCallbackCannotOverwriteNewPreparation() {
        FieldWalletBackend backend;

        // Two software-backed public accounts.
        account_test::state.inventories[
            account_test::state.storage
        ].append(account_test::account(otherId, "public"));

        backend.refreshWallet();

        QCOMPARE(backend.accountId(), publicId);

        const QString recipientA(64, 'e');
        const QString recipientB(64, 'f');

        // Begin preparation A.
        backend.prepareWalletSend(
            publicId, recipientA, "100");

        QVERIFY(backend.sendBusy());
        QCOMPARE(account_test::state.sendPrepares, 1);
        QCOMPARE(
            account_test::state.pendingSendPrepares.size(),
            std::size_t(1));

        // Switching accounts invalidates preparation A.
        backend.selectAccount(otherId);

        QCOMPARE(backend.accountId(), otherId);
        QVERIFY(!backend.sendBusy());

        // Begin preparation B.
        backend.prepareWalletSend(
            otherId, recipientB, "256");

        QVERIFY(backend.sendBusy());
        QCOMPARE(account_test::state.sendPrepares, 2);
        QCOMPARE(
            account_test::state.pendingSendPrepares.size(),
            std::size_t(2));

        // Deliver stale preparation A first.
        account_test::finishSendPrepareAt(0);

        // A must not trigger status verification or
        // disturb the newer preparation.
        QCOMPARE(account_test::state.sendStatusQueries, 0);
        QVERIFY(backend.sendBusy());
        QVERIFY(backend.sendPreparedJson().isEmpty());
        QVERIFY(backend.sendError().isEmpty());

        // Now deliver preparation B.
        account_test::finishSendPrepareAt(0);

        QCOMPARE(account_test::state.sendStatusQueries, 1);
        QVERIFY(backend.sendBusy());

        // Complete B's status verification.
        account_test::finishSendStatus();

        QVERIFY(!backend.sendBusy());
        QVERIFY(backend.sendError().isEmpty());

        const QJsonObject verified =
            QJsonDocument::fromJson(
                backend.sendPreparedJson().toUtf8()
            ).object();

        QCOMPARE(
            verified.value("accountId").toString(),
            otherId.toLower());

        QCOMPARE(
            verified.value("destinationAccountId").toString(),
            recipientB.toLower());

        QCOMPARE(
            verified.value("amountLe16Hex").toString(),
            QString("00010000000000000000000000000000"));

        QCOMPARE(
            verified.value("status").toString(),
            QString("pending"));

        QCOMPARE(
            verified.value("signingSource").toString(),
            QString("software"));
    }

    void prepareVerifiedSend(FieldWalletBackend& backend,
                             const QString& recipient = QString(64, 'd')) {
        backend.refreshWallet();
        backend.prepareWalletSend(publicId, recipient, "256");
        account_test::finishSendPrepare();
        account_test::finishSendStatus();
        QVERIFY(!backend.sendPreparedJson().isEmpty());
    }

    // The dry-run preview now serves only shielding: a recipient that is one
    // of this wallet's own private accounts.
    void prepareShieldingSend(FieldWalletBackend& backend) {
        auto& st = account_test::state;
        bool present = false;
        for (const auto& a : st.inventories[st.storage])
            present = present || a.toObject().value("accountId").toString() == QString(64, 'f');
        if (!present)
            st.inventories[st.storage].append(account_test::account(QString(64, 'f'), "private"));
        prepareVerifiedSend(backend, QString(64, 'f'));
        QCOMPARE(QJsonDocument::fromJson(backend.sendPreparedJson().toUtf8()).object()
                     .value("kind").toString(),
                 QString("public_to_owned_private_native_transfer"));
    }

    // An app's transfer proposal reviewed in Send: adopted with exactly the
    // reviewed terms, verified like any prepared Send, then reviewed with the
    // user's maximum (never the signing preview). Refusals are explained.
    void appTransferIsAdoptedIntoTheReviewedSend() {
        auto& st = account_test::state;
        st.adoptions = 0;
        st.adoptionReply.clear();
        FieldWalletBackend backend;
        backend.refreshWallet();
        const int preparesBefore = st.sendPrepares;
        backend.adoptProviderTransfer("17", publicId, QString(64, 'd'), "1000");
        QCOMPARE(st.adoptions, 1);
        QCOMPARE(st.lastAdoptionSource, qulonglong(17));
        QCOMPARE(st.sendPrepares, preparesBefore);   // never the wallet's own prepare
        QCOMPARE(st.sendRecipient, QString(64, 'd'));
        QCOMPARE(st.sendAmount, QString("e8030000000000000000000000000000"));
        account_test::finishSendStatus();
        const auto prepared = QJsonDocument::fromJson(backend.sendPreparedJson().toUtf8()).object();
        QCOMPARE(prepared.value("kind").toString(), QString("public_native_transfer"));
        QCOMPARE(prepared.value("sourceRequestId").toString(), QString("17"));
        QCOMPARE(prepared.value("requestId").toString(), QString("42"));
        backend.reviewWalletSend(42);
        QCOMPARE(st.signingReviews, 0);

        // A refusal from Field Core is named; nothing is prepared.
        FieldWalletBackend refused;
        refused.refreshWallet();
        st.adoptionReply = account_test::encode({{"ok", false}, {"code", "app_authority_revoked"}});
        refused.adoptProviderTransfer("18", publicId, QString(64, 'd'), "1000");
        QVERIFY(refused.sendPreparedJson().isEmpty());
        QVERIFY(refused.sendError().contains("no longer has permission"));
        // An answer for another proposal is not accepted.
        FieldWalletBackend other;
        other.refreshWallet();
        st.adoptionReply = account_test::encode({{"ok", true}, {"requestId", 42},
            {"sourceRequestId", 99}});
        other.adoptProviderTransfer("18", publicId, QString(64, 'd'), "1000");
        QVERIFY(other.sendPreparedJson().isEmpty());
        // Invalid request IDs never reach the core.
        const int adoptions = st.adoptions;
        FieldWalletBackend invalid;
        invalid.refreshWallet();
        invalid.adoptProviderTransfer("0", publicId, QString(64, 'd'), "1000");
        invalid.adoptProviderTransfer("x", publicId, QString(64, 'd'), "1000");
        QCOMPARE(st.adoptions, adoptions);
        st.adoptionReply.clear();
    }

    // CK4: an app's proposal of any supported native route is adopted with
    // exactly its terms. A foreign private recipient arrives as the
    // proposal's public receive keys; the core is asked to adopt (never the
    // wallet's own prepare), and the prepared Send still reports pending
    // recipient receipt.
    void appProposalsOfEveryRouteAreAdoptedIntoTheReviewedSend() {
        auto& st = account_test::state;
        st.executionStatusOverride = QJsonObject{{"submissionEnabled", true},
            {"feePolicyApproved", true}, {"blocker", ""},
            {"shieldingSubmissionEnabled", true},
            {"foreignPrivateSendSubmissionEnabled", true},
            {"foreignDeshieldingSubmissionEnabled", true}};
        st.adoptions = 0;
        st.adoptionReply.clear();
        const QString npk(64, '4');
        st.adoptionKind = "public_to_foreign_private_native_transfer";
        st.statusExtra = QJsonObject{
            {"recipientReceipt", QJsonObject{{"recipient", "foreign_private"},
                {"receipt", "pending_recipient_receive"}, {"senderCanConfirmCredit", false}}},
            {"recipientKeysFingerprint", "0123456789abcdef"}};
        FieldWalletBackend backend;
        backend.refreshWallet();
        backend.refreshExecutionAvailability();
        const int foreignBefore = st.foreignPrivatePrepares;
        backend.adoptProviderTransfer("21", publicId, npk + "\n" + validVpkHex() + "\n", "1000");
        QCOMPARE(st.adoptions, 1);
        QCOMPARE(st.lastAdoptionSource, qulonglong(21));
        QCOMPARE(st.foreignPrivatePrepares, foreignBefore);   // adoption, not a new prepare
        QCOMPARE(st.sendRecipient, npk);
        account_test::finishSendStatus();
        auto prepared = QJsonDocument::fromJson(backend.sendPreparedJson().toUtf8()).object();
        QCOMPARE(prepared.value("kind").toString(), QString("public_to_foreign_private_native_transfer"));
        QCOMPARE(prepared.value("sourceRequestId").toString(), QString("21"));
        QCOMPARE(prepared.value("recipientReceipt").toObject().value("receipt").toString(),
                 QString("pending_recipient_receive"));

        // Malformed keys from a proposal never reach the core.
        FieldWalletBackend bad;
        bad.refreshWallet();
        bad.refreshExecutionAvailability();
        const int adoptions = st.adoptions;
        bad.adoptProviderTransfer("22", publicId, npk + "\n" + validVpkHex().left(10) + "\n", "1000");
        QCOMPARE(st.adoptions, adoptions);
        QVERIFY(!bad.sendRecipientKeysError().isEmpty());

        // Shielding to an owned private account (approved for the app).
        st.inventories[st.storage].append(account_test::account(QString(64, 'f'), "private"));
        st.adoptionKind = "public_to_owned_private_native_transfer";
        st.statusExtra = QJsonObject();
        FieldWalletBackend shield;
        shield.refreshWallet();
        shield.refreshExecutionAvailability();
        shield.adoptProviderTransfer("23", publicId, QString(64, 'f'), "1000");
        account_test::finishSendStatus();
        prepared = QJsonDocument::fromJson(shield.sendPreparedJson().toUtf8()).object();
        QCOMPARE(prepared.value("kind").toString(), QString("public_to_owned_private_native_transfer"));
        QCOMPARE(prepared.value("sourceRequestId").toString(), QString("23"));

        // Route refusals are named.
        FieldWalletBackend refused;
        refused.refreshWallet();
        refused.refreshExecutionAvailability();
        st.adoptionReply = account_test::encode({{"ok", false}, {"code", "private_sync_stale"}});
        refused.adoptProviderTransfer("24", publicId, QString(64, 'd'), "1000");
        QVERIFY(refused.sendError().contains("not synchronized"));
        st.adoptionReply.clear();
        st.adoptionKind.clear();
        st.statusExtra = QJsonObject();
        st.executionStatusOverride = QJsonValue();
    }

    // CK4 (CLI approve): a saved send to another user's private account can
    // be resumed; it must still report pending recipient receipt and the
    // recipient must not be one of this wallet's accounts.
    void foreignPrivateRequestCanBeResumedOnlyWithPendingReceipt() {
        auto& st = account_test::state;
        const QString npk(64, '4');
        st.inventories[st.storage].append(account_test::account(privateId, "private"));
        st.executionStatusOverride = QJsonObject{{"submissionEnabled", true},
            {"feePolicyApproved", true}, {"blocker", ""}, {"foreignPrivateSendSubmissionEnabled", true}};
        for (const QString& senderKind : {QString("public"), QString("private")}) {
            const QString sender = senderKind == "public" ? publicId : privateId;
            const QString kind = senderKind + "_to_foreign_private_native_transfer";
            const QJsonObject status{{"ok", true}, {"requestId", 42},
                {"kind", kind}, {"accountId", sender}, {"destinationAccountId", npk},
                {"amountLe16Hex", "e8030000000000000000000000000000"},
                {"signingSource", "software"}, {"status", "pending"}, {"outcomeUnknown", false},
                {"recipientReceipt", QJsonObject{{"receipt", "pending_recipient_receive"}}},
                {"recipientKeysFingerprint", "0123456789abcdef"},
                {"adoptedSourceRequestId", 17}, {"adoptedSourceApp", "app_a"},
                {"adoptedSourceInstance", "instance_a"}};
            FieldWalletBackend backend;
            backend.refreshWallet();
            backend.selectAccount(sender);
            backend.refreshExecutionAvailability();
            st.sendStatusReply = account_test::encode(status);
            backend.resumePendingWalletSend(42);
            account_test::finishSendStatus();
            const auto prepared = QJsonDocument::fromJson(backend.sendPreparedJson().toUtf8()).object();
            QCOMPARE(prepared.value("kind").toString(), kind);
            QCOMPARE(prepared.value("recipientKeysFingerprint").toString(), QString("0123456789abcdef"));
            QVERIFY(prepared.value("resumed").toBool());
            QCOMPARE(prepared.value("adoptedSourceRequestId").toString(), QString("17"));
            QCOMPARE(prepared.value("adoptedSourceApp").toString(), QString("app_a"));
            QCOMPARE(prepared.value("adoptedSourceInstance").toString(), QString("instance_a"));
            QVERIFY(!prepared.contains("destinationViewingKeyHex"));
            // Same-session Save for later then Review must reread the journal,
            // even though the first preparation is still cached.
            backend.resumePendingWalletSend(42);
            QVERIFY(backend.sendBusy());
            QVERIFY(backend.sendPreparedJson().isEmpty());
            account_test::finishSendStatus();
            QVERIFY(!backend.sendPreparedJson().isEmpty());
            QCOMPARE(QJsonDocument::fromJson(backend.sendPreparedJson().toUtf8()).object()
                .value("recipientKeysFingerprint").toString(), QString("0123456789abcdef"));
            backend.resumePendingWalletSend(43);
            QVERIFY(!backend.sendBusy());
            QVERIFY(backend.sendError().contains("already prepared"));

            const QList<QPair<QString, QJsonValue>> invalid{
                {"recipientReceipt", QJsonObject{{"receipt", "owned"}}},
                {"destinationAccountId", publicId}, {"recipientKeysFingerprint", "not_hex_01234567"},
                {"outcomeUnknown", true}, {"status", "indeterminate"}, {"requestId", 43},
                {"kind", senderKind == "public" ? "private_to_foreign_private_native_transfer"
                    : "public_to_foreign_private_native_transfer"}};
            for (const auto& [key, value] : invalid) {
                FieldWalletBackend refused;
                refused.refreshWallet();
                refused.selectAccount(sender);
                refused.refreshExecutionAvailability();
                auto changed = status;
                changed.insert(key, value);
                st.sendStatusReply = account_test::encode(changed);
                refused.resumePendingWalletSend(42);
                account_test::finishSendStatus();
                QVERIFY2(refused.sendPreparedJson().isEmpty(), qPrintable(key));
            }
        }
        QCOMPARE(st.foreignPrivatePrepares, 0);
        QCOMPARE(st.walletExecutes, 0);
        st.sendStatusReply.clear();
    }

    static QString validVpkHex() {
        QString hex;
        for (int i = 0; i < 384; ++i)
            hex += QStringLiteral("011000");
        return hex + QString(64, 'a');
    }

    // Foreign private send: the pasted receive keys go to Field Core as the
    // share text, the prepared request is verified like any Send, and its
    // recipient side is "pending recipient receive", never confirmed credit.
    void foreignPrivateSendIsPreparedFromReceiveKeysAndNeverConfirmsCredit() {
        auto& st = account_test::state;
        st.executionStatusOverride = QJsonObject{{"submissionEnabled", true},
            {"feePolicyApproved", true}, {"blocker", ""},
            {"foreignPrivateSendSubmissionEnabled", true},
            {"foreignDeshieldingSubmissionEnabled", true}};
        const QString npk(64, '4');
        const QString keys = npk + "\n" + validVpkHex() + "\n";
        st.statusExtra = QJsonObject{
            {"recipientReceipt", QJsonObject{{"recipient", "foreign_private"},
                {"receipt", "pending_recipient_receive"}, {"senderCanConfirmCredit", false}}},
            {"recipientKeysFingerprint", "0123456789abcdef"}};
        st.foreignSenderPrivate = false;
        FieldWalletBackend backend;
        backend.refreshWallet();
        backend.refreshExecutionAvailability();
        QVERIFY(backend.walletForeignPrivateSendAvailable());
        const int before = st.foreignPrivatePrepares;
        backend.prepareForeignPrivateSend(publicId, keys, "1000");
        QCOMPARE(st.foreignPrivatePrepares, before + 1);
        QCOMPARE(st.lastForeignKeys, keys);
        account_test::finishSendPrepare();
        account_test::finishSendStatus();
        const auto prepared = QJsonDocument::fromJson(backend.sendPreparedJson().toUtf8()).object();
        QCOMPARE(prepared.value("kind").toString(), QString("public_to_foreign_private_native_transfer"));
        QCOMPARE(prepared.value("destinationAccountId").toString(), npk);
        QCOMPARE(prepared.value("recipientKeysFingerprint").toString(), QString("0123456789abcdef"));
        QCOMPARE(prepared.value("recipientReceipt").toObject().value("receipt").toString(),
                 QString("pending_recipient_receive"));
        QCOMPARE(prepared.value("recipientReceipt").toObject().value("senderCanConfirmCredit").toBool(true),
                 false);

        // A core answer claiming anything but pending recipient receipt is refused.
        FieldWalletBackend claim;
        claim.refreshWallet();
        claim.refreshExecutionAvailability();
        st.statusExtra = QJsonObject{
            {"recipientReceipt", QJsonObject{{"receipt", "owned"}}},
            {"recipientKeysFingerprint", "0123456789abcdef"}};
        claim.prepareForeignPrivateSend(publicId, keys, "1000");
        account_test::finishSendPrepare();
        account_test::finishSendStatus();
        QVERIFY(claim.sendPreparedJson().isEmpty());

        // Incomplete keys never reach the core.
        FieldWalletBackend incomplete;
        incomplete.refreshWallet();
        incomplete.refreshExecutionAvailability();
        const int count = st.foreignPrivatePrepares;
        for (const QString& bad : {npk, validVpkHex(), npk + "\n", QString(64, '0') + "\n" + validVpkHex(),
                                   npk + "\n" + validVpkHex().left(100)}) {
            incomplete.prepareForeignPrivateSend(publicId, bad, "1000");
            // Reported at the key input, never as a preparation failure.
            QVERIFY(incomplete.sendRecipientKeysError().contains("receive keys"));
            QVERIFY(incomplete.sendError().isEmpty());
            QVERIFY(incomplete.sendPreparedJson().isEmpty());
        }
        QCOMPARE(st.foreignPrivatePrepares, count);

        // Route closed: nothing is prepared.
        st.executionStatusOverride = QJsonObject{{"submissionEnabled", true},
            {"feePolicyApproved", true}, {"blocker", ""}};
        FieldWalletBackend closed;
        closed.refreshWallet();
        closed.refreshExecutionAvailability();
        QVERIFY(!closed.walletForeignPrivateSendAvailable());
        closed.prepareForeignPrivateSend(publicId, keys, "1000");
        QCOMPARE(st.foreignPrivatePrepares, count);
        QVERIFY(closed.sendError().contains("not available"));
        st.statusExtra = QJsonObject();
        st.executionStatusOverride = QJsonValue();
    }

    // Acceptance (ck2, Basecamp): Field Core's recipient_keys_invalid was
    // shown as a generic preparation failure. It is now an actionable message
    // at the key input; nothing is prepared and the dialog can retry.
    void coreRecipientKeysRefusalIsShownAtTheInput() {
        auto& st = account_test::state;
        st.executionStatusOverride = QJsonObject{{"submissionEnabled", true},
            {"feePolicyApproved", true}, {"blocker", ""},
            {"foreignPrivateSendSubmissionEnabled", true}};
        st.statusExtra = QJsonObject{
            {"recipientReceipt", QJsonObject{{"receipt", "pending_recipient_receive"}}},
            {"recipientKeysFingerprint", "0123456789abcdef"}};
        st.foreignSenderPrivate = false;
        const QString keys = QString(64, '4') + "\n" + validVpkHex() + "\n";
        FieldWalletBackend backend;
        backend.refreshWallet();
        backend.refreshExecutionAvailability();
        st.sendPrepareReply = account_test::encode({{"ok", false}, {"code", "recipient_keys_invalid"}});
        backend.prepareForeignPrivateSend(publicId, keys, "1000");
        account_test::finishSendPrepare();
        QVERIFY(backend.sendRecipientKeysError().contains("Ask the recipient"));
        QVERIFY(backend.sendError().isEmpty());
        QVERIFY(backend.sendPreparedJson().isEmpty());
        QVERIFY(!backend.sendBusy());
        backend.clearRecipientKeysError();
        QVERIFY(backend.sendRecipientKeysError().isEmpty());
        // Nothing was prepared, so a corrected retry is not "already prepared".
        st.sendPrepareReply.clear();
        backend.prepareForeignPrivateSend(publicId, keys, "1000");
        account_test::finishSendPrepare();
        account_test::finishSendStatus();
        QVERIFY(backend.sendError().isEmpty());
        QVERIFY(!backend.sendPreparedJson().isEmpty());
        st.statusExtra = QJsonObject();
        st.executionStatusOverride = QJsonValue();
    }

    // Acceptance (ck2, Basecamp): after a confirmed cancellation of the
    // prepared request, Send still said "A transaction is already prepared".
    // A definitive Rejected clears exactly that preparation.
    void confirmedCancellationClearsOnlyThatPreparation() {
        auto& st = account_test::state;
        const QString recipient(64, 'd');
        const QString amount = "e8030000000000000000000000000000";
        FieldWalletBackend backend;
        backend.refreshWallet();
        backend.prepareWalletSend(publicId, recipient, "1000");
        account_test::finishSendPrepare();
        account_test::finishSendStatus();
        QVERIFY(!backend.sendPreparedJson().isEmpty());

        // Preparing again is refused while request 42 is prepared.
        backend.prepareWalletSend(publicId, recipient, "1000");
        QVERIFY(backend.sendError().contains("already prepared"));

        st.sendRecoveryReply = mockPendingRecovery(publicId, recipient, amount);
        backend.refreshPendingWalletTransactions();
        st.sendStatusReply = mockPendingStatus(publicId, recipient, amount);
        backend.cancelPendingWalletTransaction(42);
        account_test::finishSendStatus();
        QVERIFY(backend.sendCancelResult().contains("42"));
        QVERIFY(backend.sendPreparedJson().isEmpty());
        QVERIFY(backend.sendFeeReviewJson().isEmpty());

        // The identical payment can be prepared again as a new request (the
        // canceled one is resolved: Rejected never blocks an equivalent).
        st.sendStatusReply.clear();
        st.sendRecoveryReply.clear();
        st.sendRequestId = 43;
        const int prepares = st.sendPrepares;
        backend.prepareWalletSend(publicId, recipient, "1000");
        QCOMPARE(st.sendPrepares, prepares + 1);
        account_test::finishSendPrepare();
        account_test::finishSendStatus();
        QVERIFY(backend.sendError().isEmpty());
        QCOMPARE(QJsonDocument::fromJson(backend.sendPreparedJson().toUtf8()).object()
                     .value("requestId").toString(), QString("43"));
        st.sendRequestId = 42;
    }

    // An unconfirmed cancellation, or the cancellation of another request,
    // never clears the prepared request.
    void ambiguousOrOtherCancellationKeepsThePreparation() {
        auto& st = account_test::state;
        const QString recipient(64, 'd');
        const QString amount = "e8030000000000000000000000000000";
        FieldWalletBackend backend;
        backend.refreshWallet();
        backend.prepareWalletSend(publicId, recipient, "1000");
        account_test::finishSendPrepare();
        account_test::finishSendStatus();
        const QString prepared = backend.sendPreparedJson();
        QVERIFY(!prepared.isEmpty());

        st.sendRecoveryReply = mockPendingRecovery(publicId, recipient, amount);
        backend.refreshPendingWalletTransactions();
        st.sendStatusReply = mockPendingStatus(publicId, recipient, amount);

        // Lost or non-Rejected answer: not definitive.
        for (const QString& reply : {QString("not json"),
                 account_test::encode({{"ok", true}, {"requestId", 42}, {"status", "pending"}}),
                 account_test::encode({{"ok", false}, {"code", "persistence_failed"}})}) {
            st.sendCancelReply = reply;
            backend.cancelPendingWalletTransaction(42);
            account_test::finishSendStatus();
            QVERIFY(!backend.sendCancelError().isEmpty());
            QCOMPARE(backend.sendPreparedJson(), prepared);
            backend.prepareWalletSend(publicId, recipient, "1000");
            QVERIFY(backend.sendError().contains("already prepared"));
        }

        // A confirmed cancellation of a different request (43) leaves 42.
        st.sendCancelReply.clear();
        QString other = mockPendingRecovery(publicId, recipient, amount);
        other.replace("\"requestId\":42", "\"requestId\":43");
        st.sendRecoveryReply = other;
        backend.refreshPendingWalletTransactions();
        QString otherStatus = mockPendingStatus(publicId, recipient, amount);
        otherStatus.replace("\"requestId\":42", "\"requestId\":43");
        st.sendStatusReply = otherStatus;
        backend.cancelPendingWalletTransaction(43);
        account_test::finishSendStatus();
        QVERIFY(backend.sendCancelResult().contains("43"));
        QCOMPARE(backend.sendPreparedJson(), prepared);
        st.sendStatusReply.clear();
        st.sendRecoveryReply.clear();
    }

    void publicSendReviewNeverUsesTheSigningPreview() {
        auto& st = account_test::state;
        FieldWalletBackend backend;
        prepareVerifiedSend(backend);

        // The dry-run preview (which would sign in official Core) is refused
        // for Public Send and never reaches the core.
        backend.reviewWalletSend(42);
        QCOMPARE(st.signingReviews, 0);
        QCOMPARE(backend.sendReviewError(), QString("review: public_review_requires_user_maximum"));

        // The user's maximum, above the removed 20000 limit, is reviewed
        // without signing.
        backend.reviewWalletSendWithMaximum(42, "20001");
        QCOMPARE(st.unsignedReviews, 1);
        QCOMPARE(st.lastReviewMaximum, QString("20001"));
        st.pendingReview();
        QVERIFY(backend.sendReviewError().isEmpty());
        const auto review = QJsonDocument::fromJson(backend.sendFeeReviewJson().toUtf8()).object();
        QCOMPARE(review.value("maxCharge").toString(), QString("20001"));
        QCOMPARE(review.value("estimateUnavailable").toBool(), false);
        QCOMPARE(review.value("limitChosenBy").toString(), QString("network_exact"));
        QCOMPARE(review.value("tip").toString(), QString("0"));
        QCOMPARE(review.value("feeAtHead").toString(), QString("900"));
        QCOMPARE(st.signingReviews, 0);
        QCOMPARE(review.value("equivalentUnresolved").toBool(), false);

        // Deliberate repeat: the core's disclosure reaches the review.
        st.unsignedReviewReply = account_test::encode({{"ok", true}, {"requestId", 42},
            {"feeReview", QJsonObject{{"kind", "public"}, {"maxCharge", "20001"}, {"tip", "0"},
                {"payer", "Payer1111"}, {"limitChosenBy", "network_exact"}, {"estimateUnavailable", false},
                {"estimatedGas",QJsonObject{{"execution","0"},{"storage","554"},{"unknown","drop"}}},
                {"feeAtHead", "900"}, {"reserveAtHead", "900"}, {"nextReserveCeiling", "1013"},
                {"quoteNonce", "1"}, {"quoteZone", QString(64, 'f')},
                {"height", "5"}, {"equivalentUnresolved", true}}}});
        backend.reviewWalletSendWithMaximum(42, "20001");
        st.pendingReview();
        QVERIFY(backend.sendReviewError().isEmpty());
        QCOMPARE(QJsonDocument::fromJson(backend.sendFeeReviewJson().toUtf8()).object()
                     .value("equivalentUnresolved").toBool(), true);
        const auto gas=QJsonDocument::fromJson(backend.sendFeeReviewJson().toUtf8()).object().value("estimatedGas").toObject();
        QCOMPARE(gas.size(),2);
        QCOMPARE(gas.value("execution").toString(),QString("0"));
        QCOMPARE(gas.value("storage").toString(),QString("554"));
    }

    void publicSendMaximumIsValidatedBeforeTheCore() {
        auto& st = account_test::state;
        FieldWalletBackend backend;
        prepareVerifiedSend(backend);
        for (const QString& bad : {QString("0"), QString(), QString("01"), QString("-1"),
                                   QString("1.5"), QString(40, '9')}) {
            backend.reviewWalletSendWithMaximum(42, bad);
            QCOMPARE(st.unsignedReviews, 0);
            QCOMPARE(backend.sendReviewError(), QString("review: fee_maximum_invalid"));
        }
        backend.reviewWalletSendWithMaximum(7, "1200");  // not the prepared request
        QCOMPARE(st.unsignedReviews, 0);
    }

    void publicSendReviewRejectsAnswersThatAreNotTheApprovedTerms() {
        const QList<QJsonObject> bad = {
            {{"kind", "public"}, {"maxCharge", "1201"}, {"tip", "0"}, {"payer", "P"},
             {"limitChosenBy", "user"}, {"estimateUnavailable", "x"}},
            {{"kind", "public"}, {"maxCharge", "1200"}, {"tip", "5"}, {"payer", "P"},
             {"limitChosenBy", "user"}, {"estimateUnavailable", "x"}},
            {{"kind", "public"}, {"maxCharge", "1200"}, {"tip", "0"}, {"payer", "P"},
             {"estimateUnavailable", "x"}},
            {{"kind", "public"}, {"maxCharge", "1200"}, {"tip", "0"}, {"payer", "P"},
             {"limitChosenBy", "user"}},
            {{"kind", "public"}, {"maxCharge", "1200"}, {"tip", "0"}, {"payer", "P"},
             {"limitChosenBy", "user"}, {"estimateUnavailable", "x"}, {"feeAtHead", "900"}},
        };
        for (const QJsonObject& review : bad) {
            init();
            auto& st = account_test::state;
            FieldWalletBackend backend;
            prepareVerifiedSend(backend);
            st.unsignedReviewReply = account_test::encode(
                {{"ok", true}, {"requestId", 42}, {"feeReview", review}});
            backend.reviewWalletSendWithMaximum(42, "1200");
            st.pendingReview();
            QVERIFY(backend.sendFeeReviewJson().isEmpty());
            QCOMPARE(backend.sendReviewError(), QString("review: fee_review_response_malformed"));
        }
    }

    void publicSendExecutesOnlyAtTheApprovedMaximum() {
        auto& st = account_test::state;
        st.executionGatesOpen = true;
        FieldWalletBackend backend;
        prepareVerifiedSend(backend);
        backend.reviewWalletSendWithMaximum(42, "8390525");
        st.pendingReview();
        backend.executeWalletSend("attempt-1", 42);
        QCOMPARE(st.approvedExecutes, 1);
        QCOMPARE(st.lastApprovedMaximum, QString("8390525"));
        QCOMPARE(st.signingReviews, 0);
        QCOMPARE(st.approvalExecutes, 0);
    }

    void delayedFinalStatusRefusalNeverSubmits() {
        auto& st = account_test::state;
        st.executionGatesOpen = true;
        FieldWalletBackend backend;
        prepareReviewedSend(backend);
        st.deferStatus = true;
        st.executionGatesOpen = false;
        backend.executeWalletSend("attempt-1", 42);
        QCOMPARE(st.approvedExecutes, 0);
        QVERIFY(backend.executionStatusPending());
        st.pendingStatus();
        QVERIFY(!backend.executionStatusPending());
        QCOMPARE(executeOutcome(backend).value("state").toString(), QString("refused"));
        QCOMPARE(st.approvedExecutes, 0);
    }

    void publicSendUnknownOutcomeBlocksResending() {
        auto& st = account_test::state;
        st.executionGatesOpen = true;
        FieldWalletBackend backend;
        prepareReviewedSend(backend);
        // Error 21 (fee screen) and lost transports stay unknown in the core.
        st.walletExecuteReply = account_test::encode({{"ok", false}, {"requestId", 42},
            {"code", "execution_indeterminate"}, {"status", "indeterminate"},
            {"reason", "submit_error_may_have_sent"}});
        backend.executeWalletSend("attempt-1", 42);
        st.pendingWalletExecute();
        QCOMPARE(executeOutcome(backend).value("state").toString(), QString("indeterminate"));
        backend.executeWalletSend("attempt-2", 42);
        QCOMPARE(executeOutcome(backend).value("code").toString(), QString("request_already_attempted"));
        QCOMPARE(st.walletExecutes, 1);

        init();
        st.executionGatesOpen = true;
        FieldWalletBackend lost;
        prepareReviewedSend(lost);
        st.walletExecuteTransportFailure = true;
        lost.executeWalletSend("attempt-1", 42);
        st.pendingWalletExecute();
        QCOMPARE(executeOutcome(lost).value("state").toString(), QString("indeterminate"));
        QCOMPARE(executeOutcome(lost).value("code").toString(), QString("execution_response_lost"));
    }

    void sendFeeReviewShowsVerifiedFee() {
        FieldWalletBackend backend;
        prepareShieldingSend(backend);

        backend.reviewWalletSend(42);
        QVERIFY(backend.sendReviewBusy());
        QCOMPARE(account_test::state.lastReviewId, 42ULL);
        account_test::state.pendingReview();

        QVERIFY(!backend.sendReviewBusy());
        QVERIFY(backend.sendReviewError().isEmpty());
        const auto review = QJsonDocument::fromJson(
            backend.sendFeeReviewJson().toUtf8()).object();
        QCOMPARE(review.value("requestId").toString(), QString("42"));
        QCOMPARE(review.value("maxCharge").toString(), QString("1200"));
        QCOMPARE(review.value("feeAtHead").toString(), QString("900"));
        QCOMPARE(review.value("tip").toString(), QString("5"));
        QCOMPARE(review.value("payer").toString(), QString("Payer1111"));
    }

    void sendFeeReviewRefusesUnpreparedOrMismatchedRequests() {
        FieldWalletBackend backend;
        backend.reviewWalletSend(42);  // nothing prepared
        QCOMPARE(account_test::state.reviews, 0);

        prepareShieldingSend(backend);
        backend.reviewWalletSend(7);  // not the prepared request
        QCOMPARE(account_test::state.reviews, 0);
        QVERIFY(!backend.sendReviewError().isEmpty());
    }

    void sendFeeReviewRejectsMalformedOrForeignResponses() {
        const QList<QJsonObject> bad = {
            {{"ok", true}, {"requestId", 43}, {"feeReview", QJsonObject{
                {"kind", "public"}, {"maxCharge", "1200"}, {"tip", "5"},
                {"payer", "P"}, {"feeAtHead", "900"}}}},
            {{"ok", true}, {"requestId", 42}, {"feeReview", QJsonObject{
                {"kind", "public"}, {"maxCharge", "-1"}, {"tip", "5"},
                {"payer", "P"}, {"feeAtHead", "900"}}}},
            {{"ok", true}, {"requestId", 42}, {"feeReview", QJsonObject{
                {"kind", "sponsored"}, {"maxCharge", "1"}, {"tip", "5"},
                {"payer", "P"}, {"feeAtHead", "1"}}}},
            {{"ok", true}, {"requestId", 42}, {"feeReview", QJsonObject{
                {"kind", "public"}, {"maxCharge", "0100"}, {"tip", "5"},
                {"payer", "P"}, {"feeAtHead", "1"}}}},
            {{"ok", true}, {"requestId", 42}, {"feeReview", QJsonObject{
                {"kind", "public"}, {"maxCharge", "1"}, {"tip", "5"},
                {"payer", ""}, {"feeAtHead", "1"}}}},
        };
        // A malformed or foreign answer does not prove nothing was sent: it
        // is an unknown outcome, reconciled through the core journal.
        for (const QJsonObject& reply : bad) {
            init();
            FieldWalletBackend backend;
            prepareShieldingSend(backend);
            account_test::state.reviewReply = account_test::encode(reply);
            backend.reviewWalletSend(42);
            account_test::state.pendingReview();
            QVERIFY(backend.sendFeeReviewJson().isEmpty());
            QVERIFY(backend.sendPreparedJson().isEmpty());
            QVERIFY(backend.sendReviewError().isEmpty());
            const auto unresolved = QJsonDocument::fromJson(
                backend.sendReviewUnresolvedJson().toUtf8()).object();
            QCOMPARE(unresolved.value("state").toString(), QString("checking"));
            QCOMPARE(unresolved.value("code").toString(),
                     reply.value("requestId").toInt() == 43
                         ? QString("fee_review_response_uncorrelated")
                         : QString("fee_review_response_malformed"));
            QCOMPARE(account_test::state.sendStatusQueries, 2);
        }

        init();
        FieldWalletBackend backend;
        prepareShieldingSend(backend);
        account_test::state.reviewReply = account_test::encode(
            {{"ok", false}, {"code", "fee_review_would_revert"}});
        backend.reviewWalletSend(42);
        account_test::state.pendingReview();
        QCOMPARE(backend.sendReviewError(), QString("review: fee_review_would_revert"));
    }

    void sendFeeReviewIgnoresStaleCallbacks() {
        account_test::state.inventories[account_test::state.storage]
            .append(account_test::account(otherId, "public"));
        FieldWalletBackend backend;
        prepareShieldingSend(backend);
        backend.reviewWalletSend(42);

        // Switching accounts invalidates the preparation and its review.
        backend.selectAccount(otherId);
        account_test::state.pendingReview();

        QVERIFY(backend.sendFeeReviewJson().isEmpty());
        QVERIFY(backend.sendReviewError().isEmpty());
        QVERIFY(!backend.sendReviewBusy());
    }

    void prepareReviewedSend(FieldWalletBackend& backend) {
        prepareVerifiedSend(backend);
        backend.reviewWalletSendWithMaximum(42, "1200");
        account_test::state.pendingReview();
        QVERIFY(!backend.sendFeeReviewJson().isEmpty());
    }

    void executionAvailabilityMirrorsTheCoreStatus() {
        {
            FieldWalletBackend backend;
            backend.refreshWallet();
            QVERIFY(!backend.walletExecutionAvailable());
            QCOMPARE(backend.walletExecutionBlocker(), QString("submission_disabled"));
        }
        const QList<QJsonValue> unverified = {
            QJsonValue(QJsonValue::Undefined),
            QJsonValue(QString("open")),
            QJsonObject{{"submissionEnabled", "true"}, {"feePolicyApproved", true}},
            QJsonObject{{"submissionEnabled", true}},
        };
        for (const QJsonValue& value : unverified) {
            account_test::state.executionStatusOverride = value;
            FieldWalletBackend backend;
            backend.refreshWallet();
            QVERIFY(!backend.walletExecutionAvailable());
            QCOMPARE(backend.walletExecutionBlocker(), QString("execution_status_unavailable"));
        }
        account_test::state.executionStatusOverride = QJsonObject{
            {"submissionEnabled", true}, {"feePolicyApproved", false},
            {"blocker", "fee_policy_unapproved"}};
        {
            FieldWalletBackend backend;
            backend.refreshWallet();
            QVERIFY(!backend.walletExecutionAvailable());
            QCOMPARE(backend.walletExecutionBlocker(), QString("fee_policy_unapproved"));
        }
        // The testnet-only build names its unmet environment condition.
        account_test::state.executionStatusOverride = QJsonObject{
            {"testnetBuild", true}, {"submissionEnabled", false}, {"feePolicyApproved", true},
            {"blocker", "testnet_wallet_outside_disposable_root"}};
        {
            FieldWalletBackend backend;
            backend.refreshWallet();
            QVERIFY(!backend.walletExecutionAvailable());
            QCOMPARE(backend.walletExecutionBlocker(),
                     QString("testnet_wallet_outside_disposable_root"));
        }
        // ...including a missing or revoked live isolation checkpoint.
        account_test::state.executionStatusOverride = QJsonObject{
            {"testnetBuild", true}, {"submissionEnabled", false}, {"feePolicyApproved", true},
            {"blocker", "testnet_isolation_revoked"}};
        {
            FieldWalletBackend backend;
            backend.refreshWallet();
            QVERIFY(!backend.walletExecutionAvailable());
            QCOMPARE(backend.walletExecutionBlocker(), QString("testnet_isolation_revoked"));
        }
        // Any other blocker for a closed switch stays submission_disabled.
        account_test::state.executionStatusOverride = QJsonObject{
            {"submissionEnabled", false}, {"feePolicyApproved", true}, {"blocker", "other"}};
        {
            FieldWalletBackend backend;
            backend.refreshWallet();
            QCOMPARE(backend.walletExecutionBlocker(), QString("submission_disabled"));
        }
        account_test::state.executionStatusOverride = QJsonValue();
        account_test::state.executionGatesOpen = true;
        FieldWalletBackend backend;
        backend.refreshWallet();
        QVERIFY(backend.walletExecutionAvailable());
        QVERIFY(backend.walletExecutionBlocker().isEmpty());
    }


    void executionAvailabilityRefreshesWithoutAccountReload() {
        auto& st = account_test::state;
        st.executionGatesOpen = true;

        FieldWalletBackend backend;
        prepareReviewedSend(backend);

        QVERIFY(backend.walletExecutionAvailable());

        st.executionStatusOverride = QJsonObject{
            {"submissionEnabled", false},
            {"feePolicyApproved", true},
            {"blocker", "testnet_isolation_revoked"}
        };

        backend.refreshExecutionAvailability();

        QVERIFY(!backend.walletExecutionAvailable());
        QCOMPARE(backend.walletExecutionBlocker(),
                 QString("testnet_isolation_revoked"));
        QVERIFY(!backend.sendPreparedJson().isEmpty());
        QVERIFY(!backend.sendFeeReviewJson().isEmpty());

        st.statusReply = "not json";
        backend.refreshExecutionAvailability();

        QVERIFY(!backend.walletExecutionAvailable());
        QCOMPARE(backend.walletExecutionBlocker(),
                 QString("execution_status_unavailable"));

        st.statusReply.clear();
        st.executionStatusOverride = QJsonObject{
            {"submissionEnabled", true},
            {"feePolicyApproved", true},
            {"blocker", true}
        };

        backend.refreshExecutionAvailability();

        QVERIFY(!backend.walletExecutionAvailable());
        QCOMPARE(backend.walletExecutionBlocker(),
                 QString("execution_status_unavailable"));
        QCOMPARE(st.walletExecutes, 0);
    }

    void walletExecutionRechecksLiveAvailabilityBeforeDispatch() {
        auto& st = account_test::state;
        st.executionGatesOpen = true;

        FieldWalletBackend backend;
        prepareReviewedSend(backend);

        QVERIFY(backend.walletExecutionAvailable());

        // Revoke after fee review without refreshing the UI's cached state.
        st.executionStatusOverride = QJsonObject{
            {"submissionEnabled", false},
            {"feePolicyApproved", true},
            {"blocker", "testnet_isolation_revoked"}
        };

        backend.executeWalletSend("revoked", 42);

        QVERIFY(!backend.walletExecutionAvailable());
        QCOMPARE(executeOutcome(backend).value("state").toString(),
                 QString("refused"));
        QCOMPARE(executeOutcome(backend).value("code").toString(),
                 QString("testnet_isolation_revoked"));

        QCOMPARE(st.walletExecutes, 0);
        QCOMPARE(st.approvalExecutes, 0);
        QVERIFY(!backend.sendExecuteBusy());

        // A missing status response must also prevent dispatch.
        st.statusReply = "not json";

        backend.executeWalletSend("unreadable", 42);

        QCOMPARE(executeOutcome(backend).value("state").toString(),
                 QString("refused"));
        QCOMPARE(executeOutcome(backend).value("code").toString(),
                 QString("execution_status_unavailable"));
        QCOMPARE(st.walletExecutes, 0);
    }


    void refusedOrIncompleteStatusCannotAuthorizeExecution() {
        auto& st = account_test::state;
        st.executionGatesOpen = true;

        FieldWalletBackend backend;
        prepareReviewedSend(backend);

        const QJsonObject openExecution{
            {"submissionEnabled", true},
            {"feePolicyApproved", true},
            {"blocker", ""}
        };

        const QJsonObject missingBlocker{
            {"submissionEnabled", true},
            {"feePolicyApproved", true}
        };

        const QList<QJsonObject> invalidStatuses = {
            QJsonObject{
                {"ok", false},
                {"execution", openExecution}
            },
            QJsonObject{
                {"execution", openExecution}
            },
            QJsonObject{
                {"ok", "true"},
                {"execution", openExecution}
            },
            QJsonObject{
                {"ok", true},
                {"execution", missingBlocker}
            }
        };

        int attempt = 0;

        for (const auto& status : invalidStatuses) {
            st.statusReply.clear();
            backend.refreshExecutionAvailability();

            QVERIFY(backend.walletExecutionAvailable());

            st.statusReply = account_test::encode(status);

            backend.refreshExecutionAvailability();

            QVERIFY(!backend.walletExecutionAvailable());
            QCOMPARE(backend.walletExecutionBlocker(),
                     QString("execution_status_unavailable"));

            // Restore the cached open state, then inject the invalid
            // status immediately before dispatch.
            st.statusReply.clear();
            backend.refreshExecutionAvailability();

            QVERIFY(backend.walletExecutionAvailable());

            st.statusReply = account_test::encode(status);

            backend.executeWalletSend(
                QString("invalid-status-%1").arg(++attempt), 42);

            QVERIFY(!backend.walletExecutionAvailable());

            QCOMPARE(executeOutcome(backend).value("state").toString(),
                     QString("refused"));

            QCOMPARE(executeOutcome(backend).value("code").toString(),
                     QString("execution_status_unavailable"));

            QCOMPARE(st.walletExecutes, 0);
            QCOMPARE(st.approvalExecutes, 0);
            QVERIFY(!backend.sendExecuteBusy());
        }
    }

    void ownedPrivateRecipientRequiresExplicitShieldingCapability() {
        auto& st = account_test::state;
        st.executionGatesOpen = true;
        const QString recipient(64, 'd');

        st.inventories[st.storage].append(
            account_test::account(recipient, "private"));

        FieldWalletBackend backend;
        backend.refreshWallet();
        backend.prepareWalletSend(publicId, recipient, "256");

        QCOMPARE(st.shieldingPrepares, 1);
        QCOMPARE(st.sendKind,
                 QString("public_to_owned_private_native_transfer"));
        QVERIFY(!st.pendingSendPrepares.empty());
        st.pendingSendPrepares.back()();
        QVERIFY(bool(st.pendingSendStatus));
        st.pendingSendStatus();

        QVERIFY(!backend.sendPreparedJson().isEmpty());
        const auto prepared = QJsonDocument::fromJson(
            backend.sendPreparedJson().toUtf8()).object();

        QCOMPARE(prepared.value("kind").toString(),
                 QString("public_to_owned_private_native_transfer"));

        backend.reviewWalletSend(42);
        QCOMPARE(st.reviews, 1);
        st.pendingReview();

        backend.executeWalletSend("shielding-preview-only", 42);
        QCOMPARE(st.walletExecutes, 0);
        QCOMPARE(st.approvalExecutes, 0);
        QCOMPARE(executeOutcome(backend).value("code").toString(),
                 QString("execution_route_unsupported"));

        // Missing, false and non-boolean capabilities must never
        // authorize the privacy route.
        for (const QJsonValue& capability : {
                QJsonValue(false), QJsonValue(QString("true")),
                QJsonValue(QJsonValue::Null)}) {
            st.executionStatusOverride = QJsonObject{
                {"submissionEnabled", true},
                {"feePolicyApproved", true},
                {"shieldingSubmissionEnabled", capability},
                {"blocker", ""}};
            backend.executeWalletSend("invalid-shielding-capability", 42);
            QVERIFY(!backend.walletShieldingAvailable());
            QCOMPARE(st.walletExecutes, 0);
        }

        // Positive capability followed by live revocation.
        st.executionStatusOverride = QJsonObject{
            {"submissionEnabled", true},
            {"feePolicyApproved", true},
            {"shieldingSubmissionEnabled", true},
            {"blocker", ""}};
        backend.refreshExecutionAvailability();
        QVERIFY(backend.walletShieldingAvailable());

        st.executionStatusOverride = QJsonObject{
            {"submissionEnabled", true},
            {"feePolicyApproved", true},
            {"blocker", ""}};
        backend.executeWalletSend("revoked-shielding-capability", 42);
        QVERIFY(!backend.walletShieldingAvailable());
        QCOMPARE(st.walletExecutes, 0);

        // Only a current explicit boolean true admits the route.
        st.executionStatusOverride = QJsonObject{
            {"submissionEnabled", true},
            {"feePolicyApproved", true},
            {"shieldingSubmissionEnabled", true},
            {"blocker", ""}};
        backend.executeWalletSend("authorized-shielding", 42);
        QVERIFY(backend.walletShieldingAvailable());
        QCOMPARE(st.walletExecutes, 1);
        QCOMPARE(st.approvalExecutes, 0);
    }

    // A private account sends only to this wallet's own accounts: another
    // owned private account (owned private transfer) or an owned public one
    // (deshielding). Anything else is refused before the core.
    void stalePrivatePreparationRefusalExplainsSyncWithoutRetry() {
        auto& st = account_test::state;
        st.inventories[st.storage].append(account_test::account(privateId, "private"));
        st.sendPrepareReply = account_test::encode({{"ok", false}, {"code", "private_sync_stale"}});
        FieldWalletBackend backend;
        backend.refreshWallet();
        backend.selectAccount(privateId);
        backend.prepareWalletSend(privateId, publicId, "256");
        QCOMPARE(st.deshieldingPrepares, 1);
        account_test::finishSendPrepare();
        QCOMPARE(backend.sendError(), QString(
            "Private balance needs syncing. Close this review, select Sync, then try again."));
        QCOMPARE(backend.privateSyncState(), QString("stale"));
        QVERIFY(backend.sendPreparedJson().isEmpty());
        QVERIFY(backend.sendFeeReviewJson().isEmpty());
        QVERIFY(!backend.sendBusy());
        QCOMPARE(st.sendStatusQueries, 0);
        QCOMPARE(st.reviews, 0);
        QCOMPARE(st.walletExecutes, 0);
        QCOMPARE(st.deshieldingPrepares, 1); // no automatic retry
        st.sendPrepareReply.clear();
    }

    void privateSenderRoutesFollowTheOwnedRecipient() {
        auto& st = account_test::state;
        const QString otherPrivate(64, 'e');
        st.inventories[st.storage].append(account_test::account(privateId, "private"));
        st.inventories[st.storage].append(account_test::account(otherPrivate, "private"));

        FieldWalletBackend backend;
        backend.refreshWallet();
        backend.selectAccount(privateId);
        QCOMPARE(backend.accountKind(), QString("private"));

        backend.prepareWalletSend(privateId, otherPrivate, "256");
        QCOMPARE(st.privatePrepares, 1);
        QCOMPARE(st.sendKind, QString("private_to_owned_private_native_transfer"));
        account_test::finishSendPrepare();
        account_test::finishSendStatus();
        QCOMPARE(QJsonDocument::fromJson(backend.sendPreparedJson().toUtf8()).object()
                     .value("kind").toString(),
                 QString("private_to_owned_private_native_transfer"));

        backend.selectAccount(publicId);
        backend.selectAccount(privateId);
        backend.prepareWalletSend(privateId, publicId, "256");
        QCOMPARE(st.deshieldingPrepares, 1);
        QCOMPARE(st.sendKind, QString("private_to_public_native_transfer"));
        account_test::finishSendPrepare();
        account_test::finishSendStatus();
        QCOMPARE(QJsonDocument::fromJson(backend.sendPreparedJson().toUtf8()).object()
                     .value("kind").toString(),
                 QString("private_to_public_native_transfer"));

        // A recipient outside this wallet is never prepared from a private account.
        backend.selectAccount(publicId);
        backend.selectAccount(privateId);
        const int before = st.sendPrepares;
        backend.prepareWalletSend(privateId, QString(64, 'c'), "256");
        QCOMPARE(st.sendPrepares, before);
        QCOMPARE(backend.sendError(),
                 QString("A private account can send only to another of this wallet's own accounts."));
    }

    void privateSenderRoutesNeedTheirCapabilityAndAPrivateReserve() {
        auto& st = account_test::state;
        const QString otherPrivate(64, 'e');
        st.inventories[st.storage].append(account_test::account(privateId, "private"));
        st.inventories[st.storage].append(account_test::account(otherPrivate, "private"));

        FieldWalletBackend backend;
        backend.refreshWallet();
        backend.selectAccount(privateId);
        backend.prepareWalletSend(privateId, otherPrivate, "256");
        account_test::finishSendPrepare();
        account_test::finishSendStatus();

        // A review that presents a private reserve as a maximum is malformed.
        st.reviewReply = account_test::encode({
            {"ok", true}, {"requestId", 42}, {"feeReview", QJsonObject{
                {"kind", "private"}, {"maxCharge", "1200"}, {"tip", "0"},
                {"payer", "P"}, {"feeAtHead", "900"}, {"height", "1"},
                {"chargeIsMaximum", true}, {"bufferPercent", "10"}, {"reserveAtHead", "1100"}, {"gasLimit", "409764"}}}});
        backend.reviewWalletSend(42);
        st.pendingReview();
        // Not a verified review: an unknown outcome, reconciled via the core.
        QVERIFY(backend.sendFeeReviewJson().isEmpty());
        const auto unresolved = QJsonDocument::fromJson(
            backend.sendReviewUnresolvedJson().toUtf8()).object();
        QCOMPARE(unresolved.value("code").toString(),
                 QString("fee_review_response_malformed"));
    }

    void privateSenderReviewIsADryRunOfAReserveNotAMaximum() {
        auto& st = account_test::state;
        const QString otherPrivate(64, 'e');
        st.inventories[st.storage].append(account_test::account(privateId, "private"));
        st.inventories[st.storage].append(account_test::account(otherPrivate, "private"));

        FieldWalletBackend backend;
        backend.refreshWallet();
        backend.selectAccount(privateId);
        backend.prepareWalletSend(privateId, otherPrivate, "256");
        account_test::finishSendPrepare();
        account_test::finishSendStatus();

        backend.reviewWalletSend(42);
        QCOMPARE(st.signingReviews, 1);   // the unsigned dry run
        QCOMPARE(st.unsignedReviews, 0);
        st.pendingReview();
        const auto review = QJsonDocument::fromJson(backend.sendFeeReviewJson().toUtf8()).object();
        QCOMPARE(review.value("kind").toString(), QString("private"));
        QCOMPARE(review.value("chargeIsMaximum").toBool(true), false);

        // Without the route's own explicit capability nothing executes.
        st.executionStatusOverride = QJsonObject{
            {"submissionEnabled", true}, {"feePolicyApproved", true},
            {"shieldingSubmissionEnabled", true}, {"blocker", ""}};
        backend.executeWalletSend("private-without-capability", 42);
        QVERIFY(!backend.walletPrivateTransferAvailable());
        QCOMPARE(st.walletExecutes, 0);
        QCOMPARE(st.approvalExecutes, 0);

        st.executionStatusOverride = QJsonObject{
            {"submissionEnabled", true}, {"feePolicyApproved", true},
            {"privateTransferSubmissionEnabled", true},
            {"deshieldingSubmissionEnabled", false}, {"blocker", ""}};
        backend.executeWalletSend("private-authorized", 42);
        QVERIFY(backend.walletPrivateTransferAvailable());
        QVERIFY(!backend.walletDeshieldingAvailable());
        QCOMPARE(st.walletExecutes, 1);
        QCOMPARE(st.approvalExecutes, 0);
    }

    void shieldingRefusesMismatchedPreparedRoute() {
        auto& st = account_test::state;
        const QString recipient(64, 'd');

        st.inventories[st.storage].append(
            account_test::account(recipient, "private"));

        FieldWalletBackend backend;
        backend.refreshWallet();
        backend.prepareWalletSend(publicId, recipient, "256");

        QCOMPARE(st.shieldingPrepares, 1);
        QVERIFY(!st.pendingSendPrepares.empty());

        // Simulate a core returning the wrong route for this request.
        st.sendKind = "public_native_transfer";
        st.pendingSendPrepares.back()();
        QVERIFY(bool(st.pendingSendStatus));
        st.pendingSendStatus();

        QVERIFY(backend.sendPreparedJson().isEmpty());
        QVERIFY(!backend.sendError().isEmpty());
        QCOMPARE(st.walletExecutes, 0);
        QCOMPARE(st.reviews, 0);
    }

        void walletExecutionNeverReachesTheCoreWhileGatesAreClosed() {
        FieldWalletBackend backend;
        prepareReviewedSend(backend);
        backend.executeWalletSend("attempt-1", 42);
        QCOMPARE(account_test::state.walletExecutes, 0);
        QCOMPARE(account_test::state.approvalExecutes, 0);
        QVERIFY(!backend.sendExecuteBusy());
        const auto outcome = executeOutcome(backend);
        QCOMPARE(outcome.value("attempt").toString(), QString("attempt-1"));
        QCOMPARE(outcome.value("state").toString(), QString("refused"));
        QCOMPARE(outcome.value("code").toString(), QString("submission_disabled"));
    }

    void walletExecutionRequiresThePreparedReviewedRequest() {
        account_test::state.executionGatesOpen = true;
        FieldWalletBackend backend;
        backend.refreshWallet();
        backend.executeWalletSend("a", 42);
        QCOMPARE(executeOutcome(backend).value("code").toString(), QString("request_not_prepared"));

        prepareVerifiedSend(backend);
        backend.executeWalletSend("b", 42);
        QCOMPARE(executeOutcome(backend).value("code").toString(), QString("fee_review_required"));

        backend.reviewWalletSendWithMaximum(42, "1200");
        account_test::state.pendingReview();
        backend.executeWalletSend("c", 7);
        QCOMPARE(executeOutcome(backend).value("code").toString(), QString("request_not_prepared"));

        backend.executeWalletSend(QString(), 42);  // no attempt id: ignored
        backend.executeWalletSend(QString(65, 'x'), 42);
        QCOMPARE(executeOutcome(backend).value("attempt").toString(), QString("c"));
        QCOMPARE(account_test::state.walletExecutes, 0);
    }

    void walletExecutionUsesTheWalletEndpointAndCorrelatesAttempts() {
        account_test::state.executionGatesOpen = true;
        FieldWalletBackend backend;
        prepareReviewedSend(backend);
        const int listsBefore = account_test::state.transactionLists;

        backend.executeWalletSend("attempt-1", 42);
        QVERIFY(backend.sendExecuteBusy());
        QCOMPARE(account_test::state.walletExecutes, 1);
        QCOMPARE(account_test::state.lastWalletExecuteId, 42ULL);
        // Never the provider approval endpoint.
        QCOMPARE(account_test::state.approvalExecutes, 0);
        QCOMPARE(account_test::state.approvalKeycardExecutes, 0);

        // A duplicate confirmation is answered under its own attempt and
        // never reaches the core; stale review and cancel are inert.
        backend.executeWalletSend("attempt-2", 42);
        QCOMPARE(executeOutcome(backend).value("attempt").toString(), QString("attempt-2"));
        QCOMPARE(executeOutcome(backend).value("code").toString(), QString("execution_in_progress"));
        backend.reviewWalletSend(42);
        backend.cancelPendingWalletTransaction(42);
        QCOMPARE(account_test::state.reviews, 1);
        QCOMPARE(account_test::state.sendCancellations, 0);
        QCOMPARE(account_test::state.walletExecutes, 1);

        account_test::state.pendingWalletExecute();
        QVERIFY(!backend.sendExecuteBusy());
        const auto outcome = executeOutcome(backend);
        QCOMPARE(outcome.value("attempt").toString(), QString("attempt-1"));
        QCOMPARE(outcome.value("requestId").toString(), QString("42"));
        QCOMPARE(outcome.value("state").toString(), QString("submitted"));
        QCOMPARE(outcome.value("txHash").toString(), QString(64, 'e'));
        // The review and the prepared request are consumed.
        QVERIFY(backend.sendFeeReviewJson().isEmpty());
        QVERIFY(backend.sendPreparedJson().isEmpty());
        QVERIFY(account_test::state.transactionLists > listsBefore);

        // The same request is never executed twice in this session.
        backend.executeWalletSend("attempt-3", 42);
        QCOMPARE(executeOutcome(backend).value("code").toString(), QString("request_already_attempted"));
        QCOMPARE(account_test::state.walletExecutes, 1);
    }

    void walletExecutionOutcomesFollowTheCoreContract_data() {
        QTest::addColumn<QString>("reply");
        QTest::addColumn<bool>("transportFailure");
        QTest::addColumn<QString>("state");
        QTest::addColumn<QString>("code");
        auto enc = [](const QJsonObject& o) { return account_test::encode(o); };
        QTest::newRow("refusal-not-sent") << enc({{"ok", false}, {"code", "fee_exceeds_review"}})
            << false << "refused" << "fee_exceeds_review";
        QTest::newRow("rejected") << enc({{"ok", false}, {"code", "execution_failed"},
            {"status", "failed"}, {"requestId", 42}}) << false << "rejected" << "execution_failed";
        QTest::newRow("indeterminate") << enc({{"ok", false}, {"code", "execution_indeterminate"},
            {"status", "indeterminate"}, {"requestId", 42}}) << false << "indeterminate"
            << "execution_indeterminate";
        QTest::newRow("refresh-indeterminate") << enc({{"ok", false}, {"code", "fee_refresh_unverified"},
            {"status", "indeterminate"}}) << false << "indeterminate" << "fee_refresh_unverified";
        QTest::newRow("submitted-unjournaled") << enc({{"ok", false}, {"code", "persistence_failed"},
            {"status", "submitted"}, {"requestId", 42},
            {"txHash", QString(64, 'e')}}) << false << "submitted"
            << "persistence_failed";

        QTest::newRow("submitted-unjournaled-missing-id")
            << enc({{"ok", false}, {"code", "persistence_failed"},
                    {"status", "submitted"}, {"txHash", QString(64, 'e')}})
            << false << "indeterminate" << "execution_response_mismatch";

        QTest::newRow("submitted-without-hash")
            << enc({{"ok",true},{"status","submitted"},{"requestId",42}})
            << false << "indeterminate" << "execution_indeterminate";
        QTest::newRow("submitted-malformed-hash")
            << enc({{"ok",true},{"status","submitted"},{"requestId",42},{"txHash","bad"}})
            << false << "indeterminate" << "execution_indeterminate";

        QTest::newRow("submitted-missing-id")
            << enc({{"ok", true}, {"status", "submitted"}})
            << false << "indeterminate" << "execution_response_mismatch";

        QTest::newRow("rejected-missing-id")
            << enc({{"ok", false}, {"status", "failed"}})
            << false << "indeterminate" << "execution_response_mismatch";

        QTest::newRow("submitted-string-id")
            << enc({{"ok", true}, {"status", "submitted"}, {"requestId", "42"}})
            << false << "indeterminate" << "execution_response_mismatch";

        QTest::newRow("submitted-fractional-id")
            << enc({{"ok", true}, {"status", "submitted"}, {"requestId", 42.5}})
            << false << "indeterminate" << "execution_response_mismatch";

        QTest::newRow("submitted-null-id")
            << enc({{"ok", true}, {"status", "submitted"},
                    {"requestId", QJsonValue(QJsonValue::Null)}})
            << false << "indeterminate" << "execution_response_mismatch";

        QTest::newRow("submitted-boolean-id")
            << enc({{"ok", true}, {"status", "submitted"}, {"requestId", true}})
            << false << "indeterminate" << "execution_response_mismatch";

        QTest::newRow("submitted-zero-id")
            << enc({{"ok", true}, {"status", "submitted"}, {"requestId", 0}})
            << false << "indeterminate" << "execution_response_mismatch";

        QTest::newRow("rejected-foreign-id")
            << enc({{"ok", false}, {"status", "failed"}, {"requestId", 43}})
            << false << "indeterminate" << "execution_response_mismatch";

        QTest::newRow("foreign-refusal")
            << enc({{"ok", false}, {"requestId", 43}})
            << false << "indeterminate" << "execution_response_mismatch";

        QTest::newRow("missing-ok")
            << enc({})
            << false << "indeterminate" << "execution_indeterminate";

        QTest::newRow("malformed-status")
            << enc({{"ok", false}, {"status", true}})
            << false << "indeterminate" << "execution_indeterminate";

        QTest::newRow("malformed-terminal-ok")
            << enc({{"ok", "true"}, {"status", "submitted"}, {"requestId", 42}})
            << false << "indeterminate" << "execution_indeterminate";
        QTest::newRow("included-is-not-success") << enc({{"ok", true}, {"status", "included"}})
            << false << "indeterminate" << "execution_indeterminate";
        QTest::newRow("foreign-request") << enc({{"ok", true}, {"requestId", 43},
            {"status", "submitted"}, {"txHash", QString(64, 'f')},
            {"reason", "foreign request"}})
            << false << "indeterminate" << "execution_response_mismatch";
        QTest::newRow("malformed") << QString("not json") << false << "indeterminate"
            << "execution_response_lost";
        QTest::newRow("transport-lost") << QString() << true << "indeterminate"
            << "execution_response_lost";
    }

    void walletExecutionOutcomesFollowTheCoreContract() {
        QFETCH(QString, reply);
        QFETCH(bool, transportFailure);
        QFETCH(QString, state);
        QFETCH(QString, code);
        account_test::state.executionGatesOpen = true;
        account_test::state.walletExecuteReply = reply;
        account_test::state.walletExecuteTransportFailure = transportFailure;
        FieldWalletBackend backend;
        prepareReviewedSend(backend);
        backend.executeWalletSend("attempt", 42);
        account_test::state.pendingWalletExecute();

        const auto outcome = executeOutcome(backend);
        QCOMPARE(outcome.value("state").toString(), state);
        QCOMPARE(outcome.value("code").toString(), code);
        QCOMPARE(outcome.value("requestId").toString(), QString("42"));
        QVERIFY(backend.sendFeeReviewJson().isEmpty());

        if (code == "execution_response_mismatch") {
            QVERIFY(outcome.value("txHash").toString().isEmpty());
            QVERIFY(outcome.value("reason").toString().isEmpty());
        }

        backend.executeWalletSend("again", 42);
        if (state == "refused") {
            // Provably not sent: still prepared, but a new review is needed.
            QVERIFY(!backend.sendPreparedJson().isEmpty());
            QCOMPARE(executeOutcome(backend).value("code").toString(), QString("fee_review_required"));
        } else {
            QVERIFY(backend.sendPreparedJson().isEmpty());
            QCOMPARE(executeOutcome(backend).value("code").toString(),
                     QString("request_already_attempted"));
        }
        QCOMPARE(account_test::state.walletExecutes, 1);
    }

    void walletExecutionOutcomeIsNeverDroppedAfterAContextChange() {
        account_test::state.executionGatesOpen = true;
        account_test::state.inventories[account_test::state.storage]
            .append(account_test::account(otherId, "public"));
        account_test::state.walletExecuteReply = account_test::encode({{"ok", false},
            {"code", "execution_indeterminate"}, {"status", "indeterminate"}});
        FieldWalletBackend backend;
        prepareReviewedSend(backend);
        backend.executeWalletSend("attempt", 42);
        backend.selectAccount(otherId);
        QVERIFY(backend.sendExecuteBusy());
        account_test::state.pendingWalletExecute();
        QCOMPARE(executeOutcome(backend).value("attempt").toString(), QString("attempt"));
        QCOMPARE(executeOutcome(backend).value("state").toString(), QString("indeterminate"));
        QVERIFY(!backend.sendExecuteBusy());
    }

    void indeterminateFeePreviewIsNeverOfferedAgain() {
        account_test::state.executionGatesOpen = true;
        account_test::state.reviewReply = account_test::encode({{"ok", false},
            {"code", "fee_review_unverified"}, {"status", "indeterminate"}});
        FieldWalletBackend backend;
        prepareShieldingSend(backend);
        const int listsBefore = account_test::state.transactionLists;
        backend.reviewWalletSend(42);
        account_test::state.pendingReview();
        QCOMPARE(backend.sendReviewError(),
                 QString("review: indeterminate: fee_review_unverified"));
        QVERIFY(backend.sendPreparedJson().isEmpty());
        QVERIFY(backend.sendFeeReviewJson().isEmpty());
        QVERIFY(account_test::state.transactionLists > listsBefore);

        backend.reviewWalletSend(42);
        QCOMPARE(account_test::state.reviews, 1);
        backend.executeWalletSend("a", 42);
        QCOMPARE(executeOutcome(backend).value("code").toString(), QString("request_unresolved"));
        backend.cancelPendingWalletTransaction(42);
        QCOMPARE(account_test::state.sendCancellations, 0);
        backend.prepareWalletSend(publicId, QString(64, 'd'), "256");
        QCOMPARE(account_test::state.sendPrepares, 1);
        QCOMPARE(account_test::state.walletExecutes, 0);
    }

    void lostFeePreviewStaysUnknownUntilTheJournalShowsPending() {
        auto& st = account_test::state;
        st.executionGatesOpen = true;
        st.executionStatusOverride = QJsonObject{
            {"submissionEnabled", true},
            {"feePolicyApproved", true},
            {"shieldingSubmissionEnabled", true},
            {"blocker", ""}};
        FieldWalletBackend backend;
        prepareShieldingSend(backend);
        const int queriesBefore = st.sendStatusQueries;
        st.reviewTransportFailure = true;
        backend.reviewWalletSend(42);
        st.pendingReview();

        // Not an ordinary failure: confirmation state is withdrawn and the
        // journal is read at once.
        QVERIFY(backend.sendReviewError().isEmpty());
        QVERIFY(backend.sendPreparedJson().isEmpty());
        QVERIFY(backend.sendFeeReviewJson().isEmpty());
        QCOMPARE(unresolvedReview(backend).value("state").toString(), QString("checking"));
        QCOMPARE(unresolvedReview(backend).value("code").toString(),
                 QString("fee_review_response_lost"));
        QCOMPARE(st.sendStatusQueries, queriesBefore + 1);

        // While unresolved: no retry, confirmation, cancellation or new
        // preparation.
        st.reviewTransportFailure = false;
        backend.reviewWalletSend(42);
        QCOMPARE(st.reviews, 1);
        backend.executeWalletSend("a", 42);
        QCOMPARE(executeOutcome(backend).value("code").toString(), QString("request_unresolved"));
        backend.cancelPendingWalletTransaction(42);
        QCOMPARE(st.sendCancellations, 0);
        QVERIFY(!backend.sendCancelError().isEmpty());
        backend.prepareWalletSend(publicId, QString(64, 'd'), "256");
        QCOMPARE(st.sendPrepares, 1);
        backend.reconcileWalletReview(42);  // already reading: no second read
        QCOMPARE(st.sendStatusQueries, queriesBefore + 1);

        // The journal shows Pending for the same eligible request.
        account_test::finishSendStatus();
        QCOMPARE(unresolvedReview(backend).value("state").toString(), QString("restored"));
        const auto prepared = QJsonDocument::fromJson(backend.sendPreparedJson().toUtf8()).object();
        QCOMPARE(prepared.value("requestId").toString(), QString("42"));
        QCOMPARE(prepared.value("destinationAccountId").toString(), QString(64, 'f'));

        // Review controls are back; confirmation still needs a new review.
        backend.executeWalletSend("b", 42);
        QCOMPARE(executeOutcome(backend).value("code").toString(), QString("fee_review_required"));
        backend.reviewWalletSend(42);
        QCOMPARE(st.reviews, 2);
        st.pendingReview();
        QVERIFY(!backend.sendFeeReviewJson().isEmpty());
        QVERIFY(backend.sendReviewUnresolvedJson().isEmpty());
        QCOMPARE(st.walletExecutes, 0);
    }

    void unresolvedFeePreviewFollowsTheJournalStatus() {
        auto& st = account_test::state;
        FieldWalletBackend backend;
        prepareShieldingSend(backend);
        st.reviewTransportFailure = true;
        auto status = [&st](const QString& value) {
            st.sendStatusReply = account_test::encode({{"ok", true}, {"requestId", 42},
                {"accountId", st.sendSender}, {"destinationAccountId", st.sendRecipient},
                {"amountLe16Hex", st.sendAmount}, {"signingSource", "software"},
                {"status", value}});
        };

        status("executing");
        backend.reviewWalletSend(42);
        st.pendingReview();
        account_test::finishSendStatus();
        QCOMPARE(unresolvedReview(backend).value("state").toString(), QString("executing"));

        // A failed status read stays unresolved, never restored.
        st.sendStatusTransportFailure = true;
        backend.reconcileWalletReview(42);
        account_test::finishSendStatus();
        QCOMPARE(unresolvedReview(backend).value("state").toString(), QString("unresolved"));
        st.sendStatusTransportFailure = false;

        status("indeterminate");
        backend.reconcileWalletReview(42);
        account_test::finishSendStatus();
        QCOMPARE(unresolvedReview(backend).value("state").toString(), QString("indeterminate"));
        QVERIFY(backend.sendPreparedJson().isEmpty());

        backend.reviewWalletSend(42);
        backend.cancelPendingWalletTransaction(42);
        backend.executeWalletSend("a", 42);
        QCOMPARE(st.reviews, 1);
        QCOMPARE(st.sendCancellations, 0);
        QCOMPARE(st.walletExecutes, 0);
    }

    void unresolvedFeePreviewRestoresOnlyTheSameEligibleRequest() {
        auto& st = account_test::state;
        FieldWalletBackend backend;
        prepareShieldingSend(backend);
        st.reviewTransportFailure = true;
        st.sendStatusReply = account_test::encode({{"ok", true}, {"requestId", 42},
            {"accountId", st.sendSender}, {"destinationAccountId", QString(64, 'e')},
            {"amountLe16Hex", st.sendAmount}, {"signingSource", "software"},
            {"status", "pending"}});
        backend.reviewWalletSend(42);
        st.pendingReview();
        account_test::finishSendStatus();
        QCOMPARE(unresolvedReview(backend).value("state").toString(), QString("ineligible"));
        QVERIFY(backend.sendPreparedJson().isEmpty());
        backend.reviewWalletSend(42);
        QCOMPARE(st.reviews, 1);
        // Pending means nothing was sent, so it may now be cancelled.
        backend.cancelPendingWalletTransaction(42);
        QVERIFY(backend.sendCancelError().indexOf("unknown outcome") < 0);
    }

    void supersededFeePreviewWithALostAnswerKeepsTheRequestBlocked() {
        auto& st = account_test::state;
        st.inventories[st.storage].append(account_test::account(otherId, "public"));
        FieldWalletBackend backend;
        prepareShieldingSend(backend);
        st.reviewTransportFailure = true;
        backend.reviewWalletSend(42);
        backend.selectAccount(otherId);
        backend.selectAccount(publicId);
        st.pendingReview();
        QVERIFY(backend.sendReviewUnresolvedJson().isEmpty());
        backend.cancelPendingWalletTransaction(42);
        QCOMPARE(st.sendCancellations, 0);
        QVERIFY(backend.sendCancelError().indexOf("unknown outcome") >= 0);

        // Resuming re-reads the journal; Pending lifts the block.
        backend.resumePendingWalletSend(42);
        account_test::finishSendStatus();
        QVERIFY(!backend.sendPreparedJson().isEmpty());
        backend.reviewWalletSend(42);
        QCOMPARE(st.reviews, 2);
    }

    void equivalentTransferRefusalIsExplainedAtPreparation() {
        auto& st = account_test::state;
        st.sendPrepareReply = account_test::encode({{"ok", false},
            {"code", "equivalent_transfer_unresolved"}, {"equivalentRequestId", 7}});
        FieldWalletBackend backend;
        backend.refreshWallet();
        backend.prepareWalletSend(publicId, QString(64, 'd'), "256");
        account_test::finishSendPrepare();
        QVERIFY(!backend.sendBusy());
        QVERIFY(backend.sendPreparedJson().isEmpty());
        QCOMPARE(st.sendStatusQueries, 0);
        QVERIFY(backend.sendError().contains("(request 7)"));
        QVERIFY(backend.sendError().contains("could pay twice"));
        QVERIFY(backend.sendError().contains("stays blocked"));
        // Nothing to confirm or override.
        backend.executeWalletSend("a", 42);
        QCOMPARE(executeOutcome(backend).value("code").toString(), QString("submission_disabled"));
        QCOMPARE(st.walletExecutes, 0);
    }

    void lostSubmissionThenRestartRefusesTheEquivalentTransfer() {
        auto& st = account_test::state;
        st.executionGatesOpen = true;
        st.walletExecuteTransportFailure = true;
        {
            FieldWalletBackend backend;
            prepareReviewedSend(backend);
            backend.executeWalletSend("attempt", 42);
            st.pendingWalletExecute();
            QCOMPARE(executeOutcome(backend).value("state").toString(), QString("indeterminate"));
            QCOMPARE(executeOutcome(backend).value("code").toString(),
                     QString("execution_response_lost"));
        }
        // A new UI process: the in-memory attempt list is gone; the core's
        // persisted journal refuses the equivalent transfer under a new ID.
        st.sendPrepares = 0;
        st.pendingSendPrepares.clear();
        st.sendPrepareReply = account_test::encode({{"ok", false},
            {"code", "equivalent_transfer_unresolved"}, {"equivalentRequestId", 42}});
        FieldWalletBackend restarted;
        restarted.refreshWallet();
        restarted.prepareWalletSend(publicId, QString(64, 'd'), "256");
        account_test::finishSendPrepare();
        QCOMPARE(st.sendPrepares, 1);
        QVERIFY(restarted.sendPreparedJson().isEmpty());
        QVERIFY(restarted.sendError().contains("(request 42)"));
        QCOMPARE(st.walletExecutes, 1);
    }

    void equivalentTransferRefusalAtReviewAndExecutionIsReported() {
        auto& st = account_test::state;
        st.executionGatesOpen = true;
        // A preview refused by the core: nothing was simulated or sent.
        st.reviewReply = account_test::encode({{"ok", false},
            {"code", "equivalent_transfer_unresolved"}, {"equivalentRequestId", 7}});
        FieldWalletBackend backend;
        prepareShieldingSend(backend);
        backend.reviewWalletSend(42);
        st.pendingReview();
        QCOMPARE(backend.sendReviewError(), QString("review: equivalent_transfer_unresolved"));
        QVERIFY(backend.sendReviewUnresolvedJson().isEmpty());
        QVERIFY(!backend.sendPreparedJson().isEmpty());

        // Refused at execution (an equivalent became unresolved after review).
        init();
        st.executionGatesOpen = true;
        st.walletExecuteReply = account_test::encode({{"ok", false},
            {"code", "equivalent_transfer_unresolved"}, {"equivalentRequestId", 7}});
        FieldWalletBackend second;
        prepareReviewedSend(second);
        second.executeWalletSend("attempt", 42);
        st.pendingWalletExecute();
        QCOMPARE(executeOutcome(second).value("state").toString(), QString("refused"));
        QCOMPARE(executeOutcome(second).value("code").toString(),
                 QString("equivalent_transfer_unresolved"));
    }

    void resumedShieldingPreservesRouteAndRequiresFreshReview() {
        auto& st = account_test::state;
        st.executionGatesOpen = true;
        st.sendSender = publicId;
        st.sendRecipient = QString(64, 'd');
        st.sendAmount = "00010000000000000000000000000000";
        st.sendKind = "public_to_owned_private_native_transfer";

        st.inventories[st.storage].append(
            account_test::account(st.sendRecipient, "private"));

        FieldWalletBackend backend;
        backend.refreshWallet();
        backend.resumePendingWalletSend(42);
        account_test::finishSendStatus();

        const auto prepared = QJsonDocument::fromJson(
            backend.sendPreparedJson().toUtf8()).object();

        QCOMPARE(prepared.value("requestId").toString(), QString("42"));
        QCOMPARE(prepared.value("kind").toString(), st.sendKind);
        QVERIFY(prepared.value("resumed").toBool());
        QVERIFY(backend.sendFeeReviewJson().isEmpty());
        QCOMPARE(st.shieldingPrepares, 0);
        QCOMPARE(st.reviews, 0);

        backend.reviewWalletSend(42);
        QCOMPARE(st.reviews, 1);
        st.pendingReview();

        backend.executeWalletSend("resumed-shielding", 42);
        QCOMPARE(st.walletExecutes, 0);
        QCOMPARE(st.approvalExecutes, 0);
    }

    void recoveryRefusesMismatchedPrivateRecipientRoutes() {
        for (const bool shielding : {false, true}) {
            init();
            auto& st = account_test::state;
            st.sendSender = publicId;
            st.sendRecipient = QString(64, 'd');
            st.sendAmount = "00010000000000000000000000000000";
            st.sendKind = shielding
                ? "public_to_owned_private_native_transfer"
                : "public_native_transfer";

            if (!shielding)
                st.inventories[st.storage].append(
                    account_test::account(st.sendRecipient, "private"));

            FieldWalletBackend backend;
            backend.refreshWallet();
            backend.resumePendingWalletSend(42);
            account_test::finishSendStatus();

            QVERIFY(backend.sendPreparedJson().isEmpty());
            QVERIFY(!backend.sendError().isEmpty());
            QCOMPARE(st.reviews, 0);
            QCOMPARE(st.walletExecutes, 0);
        }
    }

        void privateBalanceSyncIsExplicitAndReloadsTheAccount() {
        auto& st = account_test::state;
        st.inventories[st.storage].append(
            account_test::account(privateId, "private"));

        FieldWalletBackend backend;
        backend.refreshWallet();

        // Public accounts never synchronize private state.
        backend.syncPrivateBalance();
        QCOMPARE(st.autoSyncs, 0);

        backend.selectAccount(privateId);
        QCOMPARE(st.autoSyncs,1); // The account-entry check already completed.
        st.autoSyncs=0; // Exercise the following manual/periodic path separately.
        QCOMPARE(backend.accountKind(), QString("private"));

        backend.syncPrivateBalance();
        QCOMPARE(st.autoSyncs, 1);
        QVERIFY(backend.walletError().isEmpty());
        QVERIFY(!backend.accountBusy());
        QCOMPARE(backend.accountId(), privateId);
        QCOMPARE(st.balanceAccount, privateId);

        // A failed or unproven sync is reported, never shown as fresh.
        st.autoSyncReply = account_test::encode(
            {{"ok", false}, {"code", "chain_sync_failed"}});
        backend.syncPrivateBalance();
        QCOMPARE(st.autoSyncs, 2);
        QVERIFY(backend.walletError().contains("chain_sync_failed"));
        QVERIFY(!backend.accountBusy());

        st.autoSyncReply = account_test::encode({{"ok", true}});
        backend.syncPrivateBalance();
        QCOMPARE(st.autoSyncs, 3);
        QVERIFY(backend.walletError().contains("last saved scan"));
    }

    // Last synced comes only from Core's verified-sync record; a balance
    // read or status refresh never advances it; a failure keeps it.
    void privateEntryUsesRealCursorBeforePublishingSelectedBalance() {
        auto& st=account_test::state;
        st.inventories[st.storage].append(account_test::account(privateId,"private"));
        FieldWalletBackend backend;backend.refreshWallet();
        QCOMPARE(st.autoSyncs,0); // Public entry stays fast and unchanged.
        // A recent display timestamp alone cannot guarantee chain state.
        st.privateSyncStatus=QJsonObject{{"state","synced"},{"lastSyncedMs",1700000000000.0}};
        st.deferAutoSync=true;st.balanceAccount.clear();
        st.autoSyncReply=account_test::encode({{"ok",true},{"syncComplete",true},
            {"privateSync",QJsonObject{{"state","synced"},{"lastSyncedMs",1700000000100.0}}},
            {"scanProgress",QJsonObject{{"startBlock",42},{"scannedBlock",42},{"targetBlock",42}}}});
        backend.selectAccount(privateId);
        QCOMPARE(st.autoSyncs,1);QVERIFY(backend.privateScanInFlight());QVERIFY(backend.backgroundSyncInFlight());
        QCOMPARE(backend.accountId(),privateId);QVERIFY(st.balanceAccount.isEmpty());
        QVERIFY(backend.balanceRaw().isEmpty());QVERIFY(!backend.trackedAssetsLoaded());
        backend.selectAccount(publicId);QCOMPARE(backend.accountId(),privateId);
        backend.prepareWalletSend(privateId,publicId,"1");QCOMPARE(st.sendPrepares,0);
        st.pendingAutoSync();QVERIFY(!backend.privateScanInFlight());
        QCOMPARE(st.balanceAccount,privateId);QVERIFY(!backend.balanceRaw().isEmpty());
        QCOMPARE(st.autoSyncs,1); // Zero-scan fresh path does not recurse.
        backend.selectAccount(publicId);QCOMPARE(st.autoSyncs,1);
        // Now an advancing stale cursor. Do not publish balance while in progress.
        st.balanceAccount.clear();st.autoSyncReply=account_test::encode({{"ok",true},{"syncComplete",false},{"code","sync_partial"},
            {"scanProgress",QJsonObject{{"startBlock",42},{"scannedBlock",50},{"targetBlock",60}}}});
        backend.selectAccount(privateId);QCOMPARE(st.autoSyncs,2);
        st.pendingAutoSync();QVERIFY(backend.privateScanInFlight());QVERIFY(st.balanceAccount.isEmpty());
        st.autoSyncReply=account_test::encode({{"ok",true},{"syncComplete",true},
            {"privateSync",QJsonObject{{"state","synced"},{"lastSyncedMs",1700000000200.0}}},
            {"scanProgress",QJsonObject{{"startBlock",50},{"scannedBlock",60},{"targetBlock",60}}}});
        QTRY_COMPARE(st.autoSyncs,3);st.pendingAutoSync();QVERIFY(!backend.privateScanInFlight());
        QCOMPARE(st.balanceAccount,privateId);QCOMPARE(st.autoSyncs,3);
    }

    void privateEntryCatchupResumesAfterBudgetAndRefreshesInboxOnce() {
        auto& st=account_test::state;
        st.inventories[st.storage].append(account_test::account(privateId,"private"));
        st.privateInboxStatus={{"available",true},{"receiveKeysExport",true}};
        FieldWalletBackend backend; backend.refreshWallet();
        st.deferAutoSync=true; st.balanceAccount.clear();
        auto partial=[&](int start,int end){
            st.autoSyncReply=account_test::encode({{"ok",true},{"syncComplete",false},{"code","sync_partial"},
                {"scanProgress",QJsonObject{{"startBlock",start},{"scannedBlock",end},{"targetBlock",600}}}});
        };
        partial(100,200); backend.selectAccount(privateId); QCOMPARE(st.autoSyncs,1);
        st.pendingAutoSync(); partial(200,300); QTRY_COMPARE(st.autoSyncs,2);
        st.pendingAutoSync(); partial(300,400); QTRY_COMPARE(st.autoSyncs,3);
        st.pendingAutoSync(); QVERIFY(!backend.privateScanInFlight());
        QCOMPARE(backend.privateSyncState(),QString("syncing"));
        QVERIFY(backend.walletError().isEmpty()); QVERIFY(backend.balanceRaw().isEmpty());
        QVERIFY(backend.privateScanProgressJson().contains("400"));
        QCOMPARE(st.inboxReads,0);
        backend.refreshPrivateInbox(privateId);
        backend.reviewPrivateReceipt(privateId,"10",publicId,"10");
        QCOMPARE(st.inboxReads,0); QVERIFY(!backend.privateInboxRefreshPending());
        QVERIFY(!backend.privateReceiptBusy()); QVERIFY(backend.privateReceiptReviewJson().isEmpty());
        backend.setForegroundActive(true); backend.runAutoSync(); QCOMPARE(st.autoSyncs,3);
        backend.setForegroundActive(false);
        partial(400,500); QTRY_COMPARE_WITH_TIMEOUT(st.autoSyncs,4,8000);
        st.pendingAutoSync(); QCOMPARE(backend.privateSyncState(),QString("syncing"));
        QVERIFY(backend.balanceRaw().isEmpty()); QCOMPARE(st.inboxReads,0);
        st.autoSyncReply=account_test::encode({{"ok",true},{"syncComplete",true},
            {"scanProgress",QJsonObject{{"startBlock",500},{"scannedBlock",600},{"targetBlock",600}}},
            {"privateSync",QJsonObject{{"state","synced"},{"lastSyncedMs",1700000000200.0}}}});
        backend.runAutoSync(); QCOMPARE(st.autoSyncs,5);
        backend.setForegroundActive(true); // another foreground opened during sync
        st.pendingAutoSync(); QCOMPARE(backend.privateSyncState(),QString("syncing"));
        QVERIFY(backend.balanceRaw().isEmpty()); QCOMPARE(st.inboxReads,0);
        backend.refreshPrivateInbox(privateId); QCOMPARE(st.inboxReads,0);
        backend.setForegroundActive(false);
        st.autoSyncReply=account_test::encode({{"ok",true},{"syncComplete",true},
            {"scanProgress",QJsonObject{{"startBlock",600},{"scannedBlock",600},{"targetBlock",600}}},
            {"privateSync",QJsonObject{{"state","synced"},{"lastSyncedMs",1700000000300.0}}}});
        QTRY_COMPARE_WITH_TIMEOUT(st.autoSyncs,6,8000); st.pendingAutoSync();
        QCOMPARE(backend.privateSyncState(),QString("synced"));
        QVERIFY(!backend.balanceRaw().isEmpty()); QVERIFY(backend.privateScanProgressJson().isEmpty());
        QTRY_COMPARE(st.inboxReads,1); QTest::qWait(50); QCOMPARE(st.inboxReads,1);
        QCOMPARE(st.receiptClaims,0);
    }

    void privatePeriodicRejectsMalformedAndRegressingProgress() {
        auto& st=account_test::state;
        st.inventories[st.storage].append(account_test::account(privateId,"private"));
        FieldWalletBackend backend; backend.refreshWallet(); backend.selectAccount(privateId);
        const double last=backend.privateLastSyncedMs();
        st.autoSyncReply=account_test::encode({{"ok",true},{"syncComplete",false},{"code","sync_partial"},
            {"scanProgress",QJsonObject{{"startBlock",42},{"scannedBlock",100},{"targetBlock",200}}}});
        backend.runAutoSync(); QCOMPARE(backend.privateSyncState(),QString("syncing"));
        st.autoSyncReply=account_test::encode({{"ok",true},{"syncComplete",false},{"code","sync_partial"},
            {"scanProgress",QJsonObject{{"startBlock",99},{"scannedBlock",150},{"targetBlock",200}}}});
        backend.runAutoSync(); QCOMPARE(backend.privateSyncState(),QString("failed"));
        QCOMPARE(backend.privateLastSyncedMs(),last);
        st.balanceAccount.clear();
        st.autoSyncReply=account_test::encode({{"ok",true},{"syncComplete",true},
            {"scanProgress",QJsonObject{{"startBlock",100},{"scannedBlock",150},{"targetBlock",200}}},
            {"privateSync",QJsonObject{{"state","synced"},{"lastSyncedMs",9999999999999.0}}}});
        backend.runAutoSync(); QCOMPARE(backend.privateSyncState(),QString("failed"));
        QCOMPARE(backend.privateLastSyncedMs(),last); QVERIFY(st.balanceAccount.isEmpty());
        backend.selectAccount(publicId); const auto syncs=st.autoSyncs;
        backend.runAutoSync(); QCOMPARE(st.autoSyncs,syncs);
        st.autoSyncReply.clear(); backend.selectAccount(privateId);
        QCOMPARE(backend.privateSyncState(),QString("synced"));
        QCOMPARE(st.autoSyncs,syncs+1);
    }

    void privateEntryWaitsForDelayedVerifiedZoneAndRescanOnLateScopeChange() {
        auto& st=account_test::state;
        st.inventories[st.storage].prepend(account_test::account(privateId,"private"));
        st.privateInboxStatus={{"available",true},{"receiveKeysExport",true}};
        st.deferZonePreview=true;st.deferAutoSync=true;
        st.inboxReply=account_test::encode({{"ok",true},{"accountId",privateId},{"listingAvailable",true},
            {"messages",QJsonArray{QJsonObject{{"receivingAccount",privateId},{"position","10"},
                {"status","pending"},{"amountBaseUnits","1000"}}}}});
        struct ZoneTestBackend:FieldWalletBackend {using FieldWalletBackend::setZoneBindingJson;};
        ZoneTestBackend backend;backend.refreshWallet();
        QCOMPARE(backend.accountId(),privateId);QCOMPARE(st.autoSyncs,0);
        QCOMPARE(st.zonePreviewCalls,1);QVERIFY(backend.balanceRaw().isEmpty());
        backend.refreshZoneBinding();QCOMPARE(st.zonePreviewCalls,1); // no duplicate outstanding preview
        backend.refreshPrivateInbox(privateId);QCOMPARE(st.inboxReads,0);
        auto deliverZone=[&](){QVERIFY(!st.pendingZonePreviews.empty());auto cb=std::move(st.pendingZonePreviews.front());
            st.pendingZonePreviews.erase(st.pendingZonePreviews.begin());cb();};
        deliverZone();QTRY_COMPARE(st.autoSyncs,1);QVERIFY(backend.privateScanInFlight());
        backend.refreshZoneBinding();QCOMPARE(st.zonePreviewCalls,1);
        // A scope invalidation during the already-issued callback is never
        // accepted into the new view. Simulate the backend's verified property
        // change directly, without another concurrent preview RPC.
        auto duringZone=zonePreview("zone_already_bound");duringZone.remove("ok");
        duringZone["zoneId"]=QString(64,'b');backend.setZoneBindingJson(account_test::encode(duringZone));
        st.pendingAutoSync();QVERIFY(!backend.privateScanInFlight());
        QVERIFY(backend.balanceRaw().isEmpty());QCOMPARE(st.inboxReads,0);
        QTRY_COMPARE_WITH_TIMEOUT(st.autoSyncs,2,8000);st.pendingAutoSync();
        // A verified late preview change before the queued Inbox read must
        // invalidate that old read and require a new exact bounded check.
        auto nextZone=zonePreview("zone_already_bound");nextZone["zoneId"]=QString(64,'c');
        st.zonePreviewReply=account_test::encode(nextZone);
        backend.refreshZoneBinding();QCOMPARE(st.zonePreviewCalls,2);deliverZone();
        QVERIFY(backend.balanceRaw().isEmpty());QCOMPARE(st.inboxReads,0);
        QTRY_COMPARE(st.autoSyncs,3);st.pendingAutoSync();
        QTRY_COMPARE(st.inboxReads,1);QVERIFY(!backend.balanceRaw().isEmpty());
        auto inbox=std::move(st.deferredInbox);st.deferredInbox={};inbox();
        QVERIFY(backend.privateInboxJson().contains("1000"));
        QCOMPARE(st.receiptClaims,0);
        backend.refreshZoneBinding();QCOMPARE(st.zonePreviewCalls,3);deliverZone(); // unchanged scope
        QTest::qWait(50);QCOMPARE(st.autoSyncs,3);QCOMPARE(st.inboxReads,1);
    }

    void privateEntryBusyRefusalRetriesOnlyAfterIdleWithoutManualSync() {
        auto& st=account_test::state;
        st.inventories[st.storage].append(account_test::account(privateId,"private"));
        st.privateInboxStatus={{"available",true},{"receiveKeysExport",true}};
        st.deferAutoSync=true;
        FieldWalletBackend backend;backend.refreshWallet();
        st.autoSyncReply=account_test::encode({{"ok",false},{"code","operation_in_progress"}});
        backend.selectAccount(privateId);QCOMPARE(st.autoSyncs,1);
        st.pendingAutoSync();QVERIFY(!backend.privateScanInFlight());
        QCOMPARE(backend.privateSyncState(),QString("syncing"));
        QVERIFY(backend.balanceRaw().isEmpty());QCOMPARE(st.inboxReads,0);
        // The typed busy refusal is known to have acquired no sync lease.
        st.autoSyncReply.clear();QTRY_COMPARE_WITH_TIMEOUT(st.autoSyncs,2,8000);
        st.pendingAutoSync();QTRY_COMPARE(st.inboxReads,1);
        QCOMPARE(backend.privateSyncState(),QString("synced"));
        QVERIFY(!backend.balanceRaw().isEmpty());QCOMPARE(st.receiptClaims,0);
    }

    void privateEntryOnRememberedWalletOpenAndFailureDoesNotPublishStaleBalance() {
        auto& st=account_test::state;
        st.inventories[st.storage].prepend(account_test::account(privateId,"private"));
        st.deferAutoSync=true;
        FieldWalletBackend backend;backend.refreshWallet();
        QCOMPARE(backend.accountId(),privateId);QCOMPARE(st.autoSyncs,1);
        QVERIFY(st.balanceAccount.isEmpty());QVERIFY(backend.privateScanInFlight());
        st.pendingAutoSync();QVERIFY(!backend.privateScanInFlight());QCOMPARE(st.balanceAccount,privateId);
        backend.selectAccount(publicId);st.balanceAccount.clear();
        st.autoSyncReply=account_test::encode({{"ok",false},{"code","chain_sync_failed"}});
        backend.selectAccount(privateId);QCOMPARE(st.autoSyncs,2);st.pendingAutoSync();
        QVERIFY(!backend.privateScanInFlight());QVERIFY(!backend.backgroundSyncInFlight());
        QVERIFY(backend.balanceRaw().isEmpty());QVERIFY(st.balanceAccount.isEmpty());
        QVERIFY(backend.walletError().contains("Private synchronization could not finish"));
        QVERIFY(backend.trackedAssetsError().contains("not synchronized"));
    }

    void privateEntryWaitsForForegroundAndBlocksPreparedSend() {
        auto& st=account_test::state;
        st.inventories[st.storage].append(account_test::account(privateId,"private"));
        FieldWalletBackend backend;backend.refreshWallet();
        backend.setForegroundActive(true);backend.selectAccount(privateId);
        QCOMPARE(st.autoSyncs,0);QVERIFY(backend.balanceRaw().isEmpty());
        backend.setForegroundActive(false);QCOMPARE(st.autoSyncs,1);
        backend.selectAccount(publicId);
        backend.prepareWalletSend(publicId,QString(64,'d'),"1");QVERIFY(backend.sendBusy());
        backend.selectAccount(privateId);QCOMPARE(backend.accountId(),publicId);QCOMPARE(st.autoSyncs,1);
        account_test::finishSendPrepare();account_test::finishSendStatus();
        backend.selectAccount(privateId);QCOMPARE(backend.accountId(),publicId);QCOMPARE(st.autoSyncs,1);
    }

    void privateSyncFreshnessComesFromVerifiedSyncsOnly() {
        auto& st = account_test::state;
        st.inventories[st.storage].append(account_test::account(privateId, "private"));
        st.privateSyncStatus = QJsonObject{{"state", "never"}};
        FieldWalletBackend backend;
        backend.refreshWallet();
        QCOMPARE(backend.privateSyncState(), QString("never"));
        QCOMPARE(backend.privateLastSyncedMs(), 0.0);

        st.privateSyncStatus = QJsonObject{{"state", "synced"}, {"lastSyncedMs", 1000.0}};
        backend.refreshExecutionAvailability();
        QCOMPARE(backend.privateLastSyncedMs(), 1000.0);
        // Entry explicitly performs the verified wallet-wide sync before reading.
        backend.selectAccount(privateId);
        QCOMPARE(st.autoSyncs,1);
        QCOMPARE(backend.privateLastSyncedMs(),1700000000000.0);

        // A failed manual sync: failed state, last good time kept.
        st.autoSyncReply = account_test::encode({{"ok", false}, {"code", "chain_sync_failed"},
            {"privateSync", QJsonObject{{"state", "failed"}, {"lastSyncedMs", 1700000000000.0},
                                         {"lastFailureCode", "chain_sync_failed"}}}});
        backend.syncPrivateBalance();
        QCOMPARE(backend.privateSyncState(), QString("failed"));
        QCOMPARE(backend.privateLastSyncedMs(), 1700000000000.0);
        QCOMPARE(backend.privateSyncFailureCode(), QString("chain_sync_failed"));
        // Malformed state values are ignored, never shown as fresh.
        st.privateSyncStatus = QJsonObject{{"state", "fresh!"}, {"lastSyncedMs", 9e12}};
        backend.refreshExecutionAvailability();
        QCOMPARE(backend.privateSyncState(), QString("failed"));
        QCOMPARE(backend.privateLastSyncedMs(), 1700000000000.0);
    }

    void manualPrivateScanPersistsProgressAndRejectsNonAdvancingReplies() {
        auto& st = account_test::state;
        st.inventories[st.storage].append(account_test::account(privateId, "private"));
        FieldWalletBackend backend;
        backend.refreshWallet();
        backend.selectAccount(privateId);
        QCOMPARE(st.autoSyncs,1); // The account-entry check already completed.
        st.autoSyncs=0; // Exercise the following manual/periodic path separately.
        st.autoSyncReply = account_test::encode({{"ok", true}, {"syncComplete", false},
            {"code", "sync_partial"}, {"scanProgress", QJsonObject{{"startBlock", 100},
                {"scannedBlock", 200}, {"targetBlock", 300}}}});
        backend.syncPrivateBalance();
        QCOMPARE(st.autoSyncs, 1);
        QVERIFY(backend.privateScanInFlight());
        QVERIFY(backend.accountBusy());
        QVERIFY(backend.backgroundSyncInFlight());
        QVERIFY(backend.privateScanProgressJson().contains("200"));
        QCOMPARE(backend.privateLastSyncedMs(), 1700000000000.0);
        backend.syncPrivateBalance(); // no overlapping work
        QCOMPARE(st.autoSyncs, 1);
        st.autoSyncReply = account_test::encode({{"ok", true}, {"syncComplete", true},
            {"scanProgress", QJsonObject{{"startBlock", 200}, {"scannedBlock", 300}, {"targetBlock", 300}}},
            {"privateSync", QJsonObject{{"state", "synced"}, {"lastSyncedMs", 123456.0}}}});
        QTRY_COMPARE(st.autoSyncs, 2);
        QVERIFY(!backend.privateScanInFlight());
        QVERIFY(!backend.accountBusy());
        QCOMPARE(backend.privateSyncState(), QString("synced"));
        QCOMPARE(backend.privateLastSyncedMs(), 123456.0);
        QVERIFY(backend.privateScanProgressJson().isEmpty());

        st.autoSyncReply = account_test::encode({{"ok", true}, {"syncComplete", false},
            {"code", "sync_partial"}, {"scanProgress", QJsonObject{{"startBlock", 300},
                {"scannedBlock", 300}, {"targetBlock", 400}}}});
        backend.syncPrivateBalance();
        QCOMPARE(st.autoSyncs, 3);
        QVERIFY(!backend.privateScanInFlight());
        QCOMPARE(backend.privateSyncState(), QString("failed"));
        QCOMPARE(backend.privateLastSyncedMs(), 123456.0);
        QVERIFY(backend.walletError().contains("last saved scan"));
    }

    void autoSyncIsBoundedSerializedAndBacksOff() {
        auto& st = account_test::state;
        st.inventories[st.storage].append(account_test::account(privateId, "private"));
        FieldWalletBackend backend;
        backend.refreshWallet();
        backend.selectAccount(privateId);
        QCOMPARE(st.autoSyncs,1); // The account-entry check already completed.
        st.autoSyncs=0; // Exercise the following manual/periodic path separately.

        backend.runAutoSync();
        QCOMPARE(st.autoSyncs, 1);
        QCOMPARE(backend.privateSyncState(), QString("synced"));
        QCOMPARE(backend.privateLastSyncedMs(), 1700000000000.0);

        // A verified partial sync keeps syncing and records no new time.
        st.autoSyncReply = account_test::encode({{"ok", true}, {"syncComplete", false},
            {"code", "sync_partial"}, {"privateSync", QJsonObject{{"state", "stale"}}},
            {"scanProgress", QJsonObject{{"startBlock",0},{"scannedBlock",1},{"targetBlock",2}}}});
        backend.runAutoSync();
        QCOMPARE(st.autoSyncs, 2);
        QCOMPARE(backend.privateSyncState(), QString("syncing"));
        QCOMPARE(backend.privateLastSyncedMs(), 1700000000000.0);

        // A failure keeps the last good time.
        st.autoSyncReply = account_test::encode({{"ok", false}, {"code", "chain_sync_failed"},
            {"privateSync", QJsonObject{{"state", "failed"}, {"lastSyncedMs", 1700000000000.0},
                                         {"lastFailureCode", "chain_sync_failed"}}}});
        backend.runAutoSync();
        QCOMPARE(backend.privateSyncState(), QString("failed"));
        QCOMPARE(backend.privateLastSyncedMs(), 1700000000000.0);

        // Busy refusal is not a failure.
        st.autoSyncReply = account_test::encode({{"ok", false}, {"code", "operation_in_progress"}});
        backend.runAutoSync();
        QCOMPARE(backend.privateSyncState(), QString("failed"));

        // In flight: no overlap, and no manual sync on top of it.
        st.autoSyncReply.clear();
        st.deferAutoSync = true;
        const int syncs = st.autoSyncs;
        backend.runAutoSync();
        backend.runAutoSync();
        QCOMPARE(st.autoSyncs, syncs + 1);
        backend.syncPrivateBalance();
        QCOMPARE(st.walletSyncs, 0);   // refused while the auto-sync runs
        QCOMPARE(backend.privateSyncState(), QString("syncing"));
        st.pendingAutoSync();
        QCOMPARE(backend.privateSyncState(), QString("synced"));
    }

    void autoSyncResultIsDroppedAfterAContextChange() {
        auto& st = account_test::state;
        st.inventories[st.storage].append(account_test::account(privateId, "private"));
        FieldWalletBackend backend;
        backend.refreshWallet();
        backend.selectAccount(privateId);
        QCOMPARE(st.autoSyncs,1); // The account-entry check already completed.
        st.autoSyncs=0; // Exercise the following manual/periodic path separately.
        st.deferAutoSync = true;
        backend.runAutoSync();
        QCOMPARE(st.autoSyncs, 1);
        // No context mutation while sync owns the host; retry only once settled.
        backend.switchWallet("ignored", "/test/vault-b/storage.json", {});
        QCOMPARE(backend.storagePath(), QString("/test/vault-a/storage.json"));
        st.pendingAutoSync();
        backend.switchWallet("ignored", "/test/vault-b/storage.json", {});
        QCOMPARE(backend.storagePath(), QString("/test/vault-b/storage.json"));
        QCOMPARE(backend.privateLastSyncedMs(), 0.0);
        QVERIFY(backend.privateSyncState() != QString("synced"));
    }

    void foregroundComposerAndAsyncStatusDoNotContendWithSync() {
        auto& st = account_test::state;
        st.inventories[st.storage].append(account_test::account(privateId, "private"));
        FieldWalletBackend backend;
        backend.refreshWallet();
        backend.runAutoSync();
        QCOMPARE(st.autoSyncs, 0); // a public selection never auto-syncs
        backend.selectAccount(privateId);
        QCOMPARE(st.autoSyncs,1); // The account-entry check already completed.
        st.autoSyncs=0; // Exercise the following manual/periodic path separately.
        backend.setForegroundActive(true);
        backend.runAutoSync();
        QCOMPARE(st.autoSyncs, 0);
        backend.setForegroundActive(false);
        st.deferAutoSync = true;
        backend.runAutoSync();
        QVERIFY(backend.backgroundSyncInFlight());
        backend.setForegroundActive(true);
        const int calls = st.statusCalls;
        backend.refreshExecutionAvailability();
        backend.refreshWallet();
        backend.prepareWalletSend(privateId, QString(64, 'd'), "1");
        QCOMPARE(st.statusCalls, calls);
        QCOMPARE(st.sendPrepares, 0);
        st.pendingAutoSync();
        QVERIFY(!backend.backgroundSyncInFlight());
        st.deferStatus = true;
        backend.refreshExecutionAvailability();
        QVERIFY(backend.executionStatusPending());
        const int pendingCalls = st.statusCalls;
        backend.refreshExecutionAvailability();
        QCOMPARE(st.statusCalls, pendingCalls);
        st.pendingStatus();
        QVERIFY(!backend.executionStatusPending());
        backend.runAutoSync();
        QCOMPARE(st.autoSyncs, 1);
    }

    void staleAsyncStatusDoesNotAuthorizeAnotherAccount() {
        auto& st = account_test::state;
        st.inventories[st.storage].append(account_test::account(privateId, "private"));
        FieldWalletBackend backend;
        backend.refreshWallet();
        QVERIFY(!backend.walletExecutionAvailable());
        st.deferStatus = true;
        st.executionGatesOpen = true;
        backend.refreshExecutionAvailability();
        QVERIFY(backend.executionStatusPending());
        auto old = std::move(st.pendingStatus);
        backend.selectAccount(privateId);
        st.executionGatesOpen = false;
        old();
        QVERIFY(!backend.walletExecutionAvailable());
        QVERIFY(backend.executionStatusPending());
        auto fresh = std::move(st.pendingStatus);
        fresh();
        QVERIFY(!backend.executionStatusPending());
        QVERIFY(!backend.walletExecutionAvailable());
    }

    void autoSyncTransportFailureRequiresFreshAvailableStatusBeforeRetry() {
        auto& st = account_test::state;
        st.executionGatesOpen = true;
        st.inventories[st.storage].append(account_test::account(privateId, "private"));
        FieldWalletBackend backend;
        backend.refreshWallet();
        backend.selectAccount(privateId);
        QCOMPARE(st.autoSyncs,1); // The account-entry check already completed.
        st.autoSyncs=0; // Exercise the following manual/periodic path separately.
        st.autoSyncTransportFailure = true;
        backend.runAutoSync();
        QCOMPARE(st.autoSyncs, 1);
        QVERIFY(!backend.walletExecutionAvailable());
        QVERIFY(backend.backgroundSyncInFlight());
        st.executionGatesOpen = false;
        backend.runAutoSync();
        QCOMPARE(st.autoSyncs, 1);
        backend.refreshExecutionAvailability();
        backend.runAutoSync();
        QCOMPARE(st.autoSyncs, 1);
        st.executionGatesOpen = true;
        backend.refreshExecutionAvailability();
        st.autoSyncTransportFailure = false;
        backend.runAutoSync();
        QCOMPARE(st.autoSyncs, 2);
    }

    void autoSyncSkipsPublicOnlyWalletsAndPreparedSends() {
        auto& st = account_test::state;
        FieldWalletBackend backend;
        backend.refreshWallet();
        backend.runAutoSync();
        QCOMPARE(st.autoSyncs, 0);   // no private account
    }

    void explorerPrefixOnlyForTheReviewedOfficialPrefix() {
        auto& st = account_test::state;
        FieldWalletBackend backend;
        backend.refreshWallet();
        QVERIFY(backend.explorerTransactionPrefix().isEmpty());
        st.explorerPrefixStatus = "https://explorer.testnet.lez.logos.co/transaction/";
        backend.refreshExecutionAvailability();
        QCOMPARE(backend.explorerTransactionPrefix(),
                 QString("https://explorer.testnet.lez.logos.co/transaction/"));
        st.explorerPrefixStatus = "https://evil.example/tx/";
        backend.refreshExecutionAvailability();
        QVERIFY(backend.explorerTransactionPrefix().isEmpty());
    }

    // Candidate "Refresh assets": a public account reloads its balance and
    // re-resolves tracked tokens; a private account synchronizes first.
    void refreshAssetsReloadsPublicAndSynchronizesPrivate() {
        auto& st = account_test::state;
        st.inventories[st.storage].append(account_test::account(privateId, "private"));
        FieldWalletBackend backend;
        backend.refreshWallet();
        QCOMPARE(backend.accountKind(), QString("public"));
        const QString def(64, '1');
        track(backend, publicId, def, tokenReply(publicId, def, "initialized", "5"));
        st.balanceAccount.clear();
        const int discoveries = st.tokenDiscoveryCalls;
        backend.refreshAssets();
        QCOMPARE(st.balanceAccount, publicId);
        QCOMPARE(st.autoSyncs, 0);
        QVERIFY(!backend.accountBusy());
        drainTokens();
        QCOMPARE(st.tokenDiscoveryCalls, discoveries + 1);
        QCOMPARE(trackedView(backend).at(0).toObject().value("balanceRaw").toString(), QString("5"));

        backend.selectAccount(privateId);
        QCOMPARE(st.autoSyncs,1); // The account-entry check already completed.
        st.autoSyncs=0; // Exercise the following manual/periodic path separately.
        backend.refreshAssets();
        QCOMPARE(st.autoSyncs, 1);
        QCOMPARE(st.balanceAccount, privateId);
        QVERIFY(!backend.accountBusy());
        QCOMPARE(trackedView(backend).size(), 0);
    }

    void scopedAssetsRefreshPendingDoesNotClearContextOrPermitCompetingRead() {
        auto& st=account_test::state;
        st.inventories[st.storage].append(account_test::account(privateId,"private"));
        FieldWalletBackend backend;
        backend.refreshWallet();
        const auto inventory=backend.accountsJson(),oldBalance=backend.balanceRaw();
        st.transactionsReply=account_test::encode({{"ok",true},{"requests",QJsonArray{}},
            {"privateReceiptActivity",QJsonArray{}},{"executionUnsafe",true},{"unmatchedQuarantine",2}});
        st.zonePreviewReply=account_test::encode(zonePreview("zone_already_bound"));
        backend.refreshWalletTransactions();
        backend.refreshZoneBinding();
        const auto history=backend.walletTransactionsJson(),zone=backend.zoneBindingJson();
        QVERIFY(backend.walletActivityLoaded());
        QVERIFY(!zone.isEmpty());
        QVERIFY(backend.walletExecutionUnsafe());
        st.deferBalance=true;
        st.balanceReply=account_test::encode({{"ok",true},{"accountId",publicId},{"accountKind","public"},{"balance","17"}});
        backend.refreshAssets();
        QVERIFY(backend.assetsRefreshInFlight());
        QVERIFY(backend.accountBusy());
        QCOMPARE(backend.accountId(),publicId);
        QCOMPARE(backend.accountsJson(),inventory);
        QCOMPARE(backend.balanceRaw(),oldBalance);
        QVERIFY(backend.walletActivityLoaded());
        QCOMPARE(backend.walletTransactionsJson(),history);
        QCOMPARE(backend.zoneBindingJson(),zone);
        QVERIFY(backend.walletExecutionUnsafe());
        QCOMPARE(backend.walletUnmatchedQuarantine(),2);
        backend.refreshTrackedAssets();
        backend.selectAccount(privateId);
        QCOMPARE(backend.accountId(),publicId);
        QVERIFY(bool(st.pendingBalance));
        auto reply=std::move(st.pendingBalance);reply();
        QVERIFY(!backend.accountBusy());
        QCOMPARE(backend.balanceRaw(),QString("17"));
        QVERIFY(!backend.assetsRefreshInFlight());
        QVERIFY(backend.walletActivityLoaded());
        QCOMPARE(backend.walletTransactionsJson(),history);
        QCOMPARE(backend.zoneBindingJson(),zone);
        st.balanceReply.clear();st.deferBalance=false;
        backend.selectAccount(privateId);
        QCOMPARE(backend.accountId(),privateId);
        QCOMPARE(backend.balanceRaw(),QString("22"));
        QVERIFY(backend.assetsRefreshError().isEmpty());
        backend.refreshWalletTransactions();
        backend.refreshZoneBinding();
        const auto privateHistory=backend.walletTransactionsJson(),privateZone=backend.zoneBindingJson();
        QVERIFY(backend.walletActivityLoaded());
        st.autoSyncReply=account_test::encode({{"ok",false},{"code","chain_sync_failed"}});
        backend.refreshAssets();
        QVERIFY(!backend.assetsRefreshInFlight());
        QVERIFY(backend.walletActivityLoaded());
        QCOMPARE(backend.walletTransactionsJson(),privateHistory);
        QCOMPARE(backend.zoneBindingJson(),privateZone);
        QVERIFY(backend.walletExecutionUnsafe());
    }

    void scopedAssetsRefreshRetainsVerifiedIdentityOnTransientReadFailure() {
        auto& st=account_test::state;
        st.inventories[st.storage].append(account_test::account(privateId,"private"));
        FieldWalletBackend backend;
        backend.refreshWallet();
        const QString inventory=backend.accountsJson(),balance=backend.balanceRaw();
        st.inventoryReply=account_test::encode({{"ok",false},{"code","operation_in_progress"}});
        st.balanceReply=account_test::encode({{"ok",false},{"code","lez_error"}});
        backend.refreshAssets();
        QCOMPARE(backend.accountsJson(),inventory);
        QCOMPARE(backend.accountId(),publicId);
        QCOMPARE(backend.balanceRaw(),balance);
        QVERIFY(backend.accountsLoaded());
        QVERIFY(!backend.assetsRefreshInFlight());
        QVERIFY(backend.assetsRefreshError().contains("last known"));
        // Balance RPC itself verifies ownership; do not depend on a second
        // inventory request just to repaint the same selected account.
        st.balanceReply.clear();
        backend.refreshAssets();
        QVERIFY(backend.assetsRefreshError().isEmpty());
        QCOMPARE(backend.accountId(),publicId);
        QCOMPARE(backend.accountsJson(),inventory);
        st.inventoryReply.clear();
        backend.selectAccount(privateId);
        QCOMPARE(backend.accountId(),privateId);
        QVERIFY(backend.assetsRefreshError().isEmpty());
        const QString privateBalance=backend.balanceRaw();
        st.balanceReply=account_test::encode({{"ok",false},{"code","lez_error"}});
        backend.refreshAssets();
        QCOMPARE(backend.accountId(),privateId);
        QCOMPARE(backend.balanceRaw(),privateBalance);
        QVERIFY(backend.assetsRefreshError().contains("last known"));
        st.balanceReply=account_test::encode({{"ok",false},{"code","account_not_owned"}});
        backend.refreshAssets();
        QVERIFY(backend.accountId().isEmpty());
        QVERIFY(!backend.accountsLoaded());
        QVERIFY(backend.balanceRaw().isEmpty());
    }

    void pendingDraftRefreshCoalescesAndRejectsStaleAccountReplies() {
        auto& st = account_test::state;
        st.inventories[st.storage].append(account_test::account(privateId, "private"));
        FieldWalletBackend backend;
        backend.refreshWallet();
        st.deferSendRecovery = true;
        auto finish = [&] {
            QVERIFY(!st.pendingSendRecovery.empty());
            auto callback = std::move(st.pendingSendRecovery.front());
            st.pendingSendRecovery.erase(st.pendingSendRecovery.begin());
            callback();
        };
        const int start = st.sendRecoveryReads;
        backend.refreshPendingWalletTransactions(); // old empty snapshot
        st.sendRecoveryReply = mockPendingRecovery(publicId, QString(64, 'd'), "e8030000000000000000000000000000");
        backend.refreshPendingWalletTransactions(); // Save wants a new read
        backend.refreshPendingWalletTransactions(); // coalesces
        QCOMPARE(st.sendRecoveryReads, start + 1);
        QCOMPARE(backend.sendPendingTransactionsJson(), QString("[]"));
        finish();
        QCOMPARE(st.sendRecoveryReads, start + 2);
        QCOMPARE(backend.sendPendingTransactionsJson(), QString("[]"));
        finish();
        QCOMPARE(QJsonDocument::fromJson(backend.sendPendingTransactionsJson().toUtf8()).array().size(), 1);
        // Save/refresh response from the previous account cannot light the new account.
        backend.refreshPendingWalletTransactions();
        backend.selectAccount(privateId);
        st.sendRecoveryReply.clear();
        backend.refreshPendingWalletTransactions();
        finish();
        QCOMPARE(backend.sendPendingTransactionsJson(), QString("[]"));
        finish();
        QCOMPARE(backend.sendPendingTransactionsJson(), QString("[]"));
        QVERIFY(!backend.sendRecoveryBusy());
    }

    void saveRefreshWaitsForReviewAndClearsOnConfirmedCancellation() {
        auto& st = account_test::state;
        FieldWalletBackend backend;
        prepareShieldingSend(backend);
        const int before = st.sendRecoveryReads;
        backend.reviewWalletSend(42);
        QVERIFY(backend.sendReviewBusy());
        st.sendRecoveryReply = account_test::encode({{"ok", true}, {"requests", QJsonArray{
            QJsonObject{{"requestId", 42}, {"kind", "public_to_owned_private_native_transfer"},
                        {"accountId", st.sendSender}, {"destinationAccountId", st.sendRecipient},
                        {"amountLe16Hex", st.sendAmount}, {"signingSource", "software"}, {"status", "pending"}}}}});
        backend.refreshPendingWalletTransactions();
        QCOMPARE(st.sendRecoveryReads, before);
        st.pendingReview();
        QTRY_COMPARE(st.sendRecoveryReads, before + 1);
        QCOMPARE(QJsonDocument::fromJson(backend.sendPendingTransactionsJson().toUtf8()).array().size(), 1);
        st.sendStatusReply = account_test::encode({{"ok", true}, {"requestId", 42},
            {"kind", "public_to_owned_private_native_transfer"}, {"accountId", st.sendSender},
            {"destinationAccountId", st.sendRecipient}, {"amountLe16Hex", st.sendAmount},
            {"signingSource", "software"}, {"status", "pending"}});
        backend.cancelPendingWalletTransaction(42);
        QCOMPARE(st.sendCancellations, 0);
        st.sendRecoveryReply.clear(); // Core confirmed cancellation and no pending row
        account_test::finishSendStatus();
        QCOMPARE(st.sendCancellations, 1);
        QCOMPARE(backend.sendPendingTransactionsJson(), QString("[]"));
        QCOMPARE(st.sendRecoveryReads, before + 2);
    }

    void pendingShieldingRequestsAreListedWithTheirRoute() {
        auto& st = account_test::state;
        const QString recipient(64, 'd');
        st.inventories[st.storage].append(
            account_test::account(recipient, "private"));

        st.sendRecoveryReply = account_test::encode({
            {"ok", true},
            {"requests", QJsonArray{
                QJsonObject{{"requestId", 42},
                    {"kind", "public_to_owned_private_native_transfer"},
                    {"accountId", publicId}, {"destinationAccountId", recipient},
                    {"amountLe16Hex", "00010000000000000000000000000000"},
                    {"signingSource", "software"}, {"status", "pending"}},
                QJsonObject{{"requestId", 43},
                    {"kind", "public_native_transfer"},
                    {"accountId", publicId}, {"destinationAccountId", recipient},
                    {"amountLe16Hex", "00010000000000000000000000000000"},
                    {"signingSource", "software"}, {"status", "pending"}},
                QJsonObject{{"requestId", 44},
                    {"kind", "private_to_public_native_transfer"},
                    {"accountId", publicId}, {"destinationAccountId", recipient},
                    {"amountLe16Hex", "00010000000000000000000000000000"},
                    {"signingSource", "software"}, {"status", "pending"}}}}});

        FieldWalletBackend backend;
        backend.refreshWallet();
        backend.refreshPendingWalletTransactions();

        const auto listed = QJsonDocument::fromJson(
            backend.sendPendingTransactionsJson().toUtf8()).array();
        QCOMPARE(listed.size(), 2);
        QCOMPARE(listed.at(0).toObject().value("requestId").toString(), QString("42"));
        QCOMPARE(listed.at(0).toObject().value("routeMismatch").toBool(), false);
        // A public route to an owned private account is kept for
        // cancellation but marked so it is never offered for review.
        QCOMPARE(listed.at(1).toObject().value("requestId").toString(), QString("43"));
        QCOMPARE(listed.at(1).toObject().value("routeMismatch").toBool(), true);
    }

    void resumedPendingRequestIsVerifiedFromTheCore() {
        auto& st = account_test::state;
        st.executionGatesOpen = true;
        st.sendSender = publicId;
        st.sendRecipient = QString(64, 'd');
        st.sendAmount = "00010000000000000000000000000000";
        FieldWalletBackend backend;
        backend.refreshWallet();
        backend.resumePendingWalletSend(42);
        QVERIFY(backend.sendBusy());
        account_test::finishSendStatus();
        QVERIFY(!backend.sendBusy());
        const auto prepared = QJsonDocument::fromJson(backend.sendPreparedJson().toUtf8()).object();
        QCOMPARE(prepared.value("requestId").toString(), QString("42"));
        QCOMPARE(prepared.value("destinationAccountId").toString(), QString(64, 'd'));
        QVERIFY(prepared.value("resumed").toBool());

        // A resumed request still needs a fresh review before execution.
        backend.executeWalletSend("a", 42);
        QCOMPARE(executeOutcome(backend).value("code").toString(), QString("fee_review_required"));
        backend.reviewWalletSendWithMaximum(42, "1200");
        st.pendingReview();
        backend.executeWalletSend("b", 42);
        QCOMPARE(st.walletExecutes, 1);
    }

    void resumeRefusesRequestsThatAreNotPendingSoftwareTransfers() {
        const QList<QJsonObject> bad = {
            {{"ok", true}, {"requestId", 42}, {"accountId", QString(64, 'a')},
             {"destinationAccountId", QString(64, 'd')},
             {"amountLe16Hex", "00010000000000000000000000000000"},
             {"signingSource", "keycard"}, {"status", "pending"}},
            {{"ok", true}, {"requestId", 42}, {"accountId", QString(64, 'a')},
             {"destinationAccountId", QString(64, 'd')},
             {"amountLe16Hex", "00010000000000000000000000000000"},
             {"signingSource", "software"}, {"status", "indeterminate"}},
            {{"ok", true}, {"requestId", 42}, {"accountId", QString(64, 'c')},
             {"destinationAccountId", QString(64, 'd')},
             {"amountLe16Hex", "00010000000000000000000000000000"},
             {"signingSource", "software"}, {"status", "pending"}},
            {{"ok", true}, {"requestId", 41}, {"accountId", QString(64, 'a')},
             {"destinationAccountId", QString(64, 'd')},
             {"amountLe16Hex", "00010000000000000000000000000000"},
             {"signingSource", "software"}, {"status", "pending"}},
        };
        for (const QJsonObject& reply : bad) {
            init();
            account_test::state.sendStatusReply = account_test::encode(reply);
            FieldWalletBackend backend;
            backend.refreshWallet();
            backend.resumePendingWalletSend(42);
            account_test::finishSendStatus();
            QVERIFY(backend.sendPreparedJson().isEmpty());
            QCOMPARE(backend.sendError(), QString("The saved request cannot be resumed."));
        }
    }

    void walletHistorySurfacesSafetySignals() {
        account_test::state.transactionsReply = account_test::encode(
            {{"ok", true}, {"requests", QJsonArray()},
             {"executionUnsafe", true}, {"unmatchedQuarantine", 2}});
        FieldWalletBackend backend;
        backend.refreshWalletTransactions();
        QVERIFY(backend.walletTransactionsError().isEmpty());
        QVERIFY(backend.walletExecutionUnsafe());
        QCOMPARE(backend.walletUnmatchedQuarantine(), 2);

        // Older cores omit the fields: clear.
        account_test::state.transactionsReply = account_test::encode(
            {{"ok", true}, {"requests", QJsonArray()}});
        backend.refreshWalletTransactions();
        QVERIFY(!backend.walletExecutionUnsafe());
        QCOMPARE(backend.walletUnmatchedQuarantine(), 0);

        // Malformed values fail toward the warning.
        account_test::state.transactionsReply = account_test::encode(
            {{"ok", true}, {"requests", QJsonArray()},
             {"executionUnsafe", "no"}, {"unmatchedQuarantine", -1}});
        backend.refreshWalletTransactions();
        QVERIFY(backend.walletExecutionUnsafe());
        QCOMPARE(backend.walletUnmatchedQuarantine(), 1);
        QVERIFY(!backend.walletTransactionsError().isEmpty());
    }

    void recoveryBackupConfirmationNamesItsWallet() {
        FieldWalletBackend backend;
        // Right after creation: the live wallet (empty path).
        backend.clearRecoveryPhrase();
        QCOMPARE(account_test::state.backupConfirms, 1);
        QVERIFY(account_test::state.lastBackupPath.isEmpty());

        // After a restart: exactly the wallet the user picked.
        const QString named = QStringLiteral("/test/wallet/wallets/named/storage.json");
        backend.confirmWalletBackup(named);
        QCOMPARE(account_test::state.backupConfirms, 2);
        QCOMPARE(account_test::state.lastBackupPath, named);

        // No wallet named: refused locally, never sent as "the default".
        backend.confirmWalletBackup(QString());
        QCOMPARE(account_test::state.backupConfirms, 2);
        QVERIFY(backend.walletError().contains("wallet_required"));

        // A core refusal is surfaced.
        account_test::state.backupConfirmReply = account_test::encode(
            {{"ok", false}, {"code", "wallet_not_managed"}});
        backend.confirmWalletBackup(named);
        QVERIFY(backend.walletError().contains("wallet_not_managed"));
    }

    // AccountId::for_initial_key(Schnorr, [7; 32]) and its canonical key.

    static QJsonObject receiveReply(const QString& state, const QString& balance = QString(),
                             const QString& code = QString()) {
        QJsonObject r{{"ok", true}, {"accountId", keyedId}, {"zoneId", zone},
                      {"state", state}, {"exists", state != "unknown"},
                      {"initialKey", keyedKey()}, {"keyType", "schnorr"}};
        if (!balance.isNull()) r.insert("balance", balance);
        if (!code.isEmpty()) r.insert("code", code);
        return r;
    }
    void openKeyedAccount(FieldWalletBackend& backend) {
        auto& s = account_test::state;
        s.inventories[s.storage] = {account_test::account(keyedId, "public"),
                                    account_test::account(publicId, "public"),
                                    account_test::account(privateId, "private")};
        backend.refreshWallet();
        backend.selectAccount(keyedId);
        QCOMPARE(backend.accountId(), keyedId);
    }
    static QJsonObject receive(FieldWalletBackend& backend) {
        return QJsonDocument::fromJson(backend.receiveDetailsJson().toUtf8()).object();
    }
    static QJsonObject deliverReceive(FieldWalletBackend& backend, const QJsonObject& reply) {
        account_test::state.receiveDetailsReply = account_test::encode(reply);
        backend.refreshReceiveDetails(keyedId);
        account_test::finishReceiveDetailsAt(0);
        return receive(backend);
    }

    // --- Fungible tokens (read-only) -------------------------------------
    static QJsonObject tokenReply(const QString& account, const QString& definition,
                                  const QString& holding, const QString& balance = {},
                                  bool verified = true, const QString& tokenZone = zone) {
        QJsonObject r{{"ok", true}, {"accountId", account}, {"walletScope", "scope"},
                      {"zoneId", tokenZone}, {"definitionId", definition},
                      {"programId", QString(64, '7')}, {"programVerified", verified},
                      {"holdingStatus", holding}, {"name", "Field Test Token"},
                      {"totalSupplyRaw", "1000000"}, {"mintable", false},
                      {"previewSupported", false}, {"executionSupported", false},
                      {"accountKind", "public"}, {"holdingSource", "public_state"}};
        if (!balance.isNull())
            r.insert("balanceRaw", balance);
        return r;
    }
    static QJsonObject privateTokenReply(const QString& account, const QString& definition,
                                         const QString& holding, const QString& balance = {}) {
        auto r = tokenReply(account, definition, holding, balance);
        r.insert("accountKind", "private");
        r.insert("holdingSource", "private_state_synced");
        return r;
    }
    static QJsonObject tokenView(const FieldWalletBackend& backend) {
        return QJsonDocument::fromJson(backend.tokenDiscoveryJson().toUtf8()).object();
    }
    static QJsonArray trackedView(const FieldWalletBackend& backend) {
        return QJsonDocument::fromJson(backend.trackedAssetsJson().toUtf8()).array();
    }
    static void track(FieldWalletBackend& backend, const QString& account,
                      const QString& definition, const QJsonObject& reply) {
        account_test::state.tokenReplies[definition] = account_test::encode(reply);
        backend.discoverToken(account, definition);
        drainTokens();
        QCOMPARE(tokenView(backend).value("state").toString(), QString("ready"));
        backend.trackDiscoveredToken();
        drainTokens();
    }

    void selectedTrackedAssetsLoadBeforeOtherAccountReadiness() {
        const QString definition(64,'2');
        auto& st=account_test::state;
        FieldWalletBackend backend;
        backend.refreshWallet();account_test::finishAllReadiness();
        track(backend,publicId,definition,tokenReply(publicId,definition,"initialized","42"));
        st.readinessRequests.clear();st.pendingReadiness.clear();
        backend.refreshWallet();
        QVERIFY(!backend.trackedAssetsLoaded());
        QVERIFY(st.readinessRequests.isEmpty());
        QVERIFY(!st.pendingTokenDiscovery.empty());
        drainTokens();
        QVERIFY(backend.trackedAssetsLoaded());
        QCOMPARE(trackedView(backend).at(0).toObject().value("balanceRaw").toString(),QString("42"));
        QCOMPARE(st.readinessRequests,QStringList{publicId});
        account_test::finishAllReadiness();
    }

    void associatedTokenDiscoveryAndRecipientAreScopedAndNeverImplicit() {
        const QString testnet="52a0e23142834d7fd34215a14622015982d3c0b2e5c0252a74addf9bb6671bcb";
        const QString program="d7938095a321baf0b3acfd5837434c0694e32afeb3a948f1725fe3215997d6c9";
        const QString definition(64,'2'),associated(64,'3'),external(64,'4');
        readyReply(publicId,testnet);
        FieldWalletBackend backend;backend.refreshWallet();account_test::finishAllReadiness();
        auto& st=account_test::state;
        auto r=tokenReply(publicId,definition,"conflicting_token",{},true,testnet);
        r.insert("programId",program);r.insert("programEvidence","published_mutable_artifact");
        r.insert("associatedTokenReviewAvailable",true);
        const QJsonObject direct{{"holdingKind","direct"},{"ownerAccountId",publicId},{"holdingAccountId",publicId},{"holdingStatus","conflicting_token"}};
        QJsonObject ata{{"holdingKind","associated"},{"ownerAccountId",publicId},{"holdingAccountId",associated},{"holdingStatus","not_initialized"}};
        auto publish=[&](){
            r.insert("publicHoldings",QJsonArray{ata,direct});st.tokenReplies[definition]=account_test::encode(r);
            backend.discoverToken(publicId,definition);drainTokens();
        };
        publish();
        QCOMPARE(tokenView(backend).value("associatedTokenReviewAvailable"),QJsonValue(true));
        backend.trackDiscoveredToken();
        QCOMPARE(trackedView(backend).size(),0);
        backend.prepareAssociatedTokenCall("initialize","associated","","","");
        QCOMPARE(st.associatedPrepareCalls,1);
        QCOMPARE(st.associatedPrepareArgs.mid(4),QStringList({"initialize","associated","","",""}));
        QCOMPARE(tokenView(backend).value("queuedRequestId"),QJsonValue("99"));
        backend.prepareAssociatedTokenCall("initialize","associated","","","");
        QCOMPARE(st.associatedPrepareCalls,1);
        // Queueing alone or mere inclusion cannot add a holding. The
        // durable pending display intent must match a successful receipt
        // and a current independently verified exact associated holding.
        const QString hash(64,'c');
        QJsonObject activity{{"requestId",99},{"kind","public_program_call_review"},
            {"accountId",publicId},{"destinationAccountId",""},{"amountLe16Hex",""},
            {"moduleName","Field Wallet"},{"programId","b1299858809b9be2983f9bb716da31c376bcc5057fb3b6ff22a30ea6e79a5541"},
            {"outcome","submitted"},{"pollable",true},{"txHash",hash},
            {"tokenAction","token_initialize"},{"tokenActor",definition},{"tokenDefinition",definition},{"tokenAmountLe16",""},
            {"tokenRoute","public_associated_token_v1"},{"sourceKind","associated"},{"destinationKind",""},
            {"sourceHolding",associated},{"destinationHolding",definition},{"destinationOwner",""},{"destinationInput",""}};
        auto history=[&](){
            st.transactionsReply=account_test::encode(QJsonObject{{"ok",true},{"requests",QJsonArray{activity}},{"privateReceiptActivity",QJsonArray{}}});
            backend.refreshWalletTransactions();drainTokens();
        };
        history();QCOMPARE(trackedView(backend).size(),0);
        activity.insert("outcome","applied");activity.insert("pollable",false);
        QJsonObject receipt{{"format","field-sequencer-receipt/1"},{"status","found"},{"hash",hash},
            {"zone",testnet},{"success",true},{"charged","1"},{"refund","0"}};
        activity.insert("executionReceipt",receipt);
        history();QCOMPARE(trackedView(backend).size(),0); // still not initialized
        ata.insert("holdingStatus","initialized");ata.insert("balanceRaw","0");
        publish();
        receipt.insert("zone",QString(64,'a'));activity.insert("executionReceipt",receipt);
        history();QCOMPARE(trackedView(backend).size(),0);
        receipt.insert("zone",testnet);activity.insert("executionReceipt",receipt);
        history();QCOMPARE(trackedView(backend).size(),1);
        QCOMPARE(trackedView(backend).at(0).toObject().value("publicHoldings").toArray().size(),2);
        QCOMPARE(trackedView(backend).at(0).toObject().value("publicHoldings").toArray().at(0).toObject().value("balanceRaw"),QJsonValue("0"));
        backend.removeTrackedAsset(publicId,testnet,program,definition);
        history();QCOMPARE(trackedView(backend).size(),0); // never re-add after a user hides it
        ata.insert("balanceRaw","12");
        publish();backend.trackDiscoveredToken();drainTokens();
        QCOMPARE(trackedView(backend).size(),1);
        st.transactionsReply.clear();
        publish();
        auto raw=QJsonObject{{"ok",true},{"holdingKind","holding"},{"ownerAccountId",""},{"holdingAccountId",external},
            {"holdingStatus","initialized"},{"balanceRaw","0"},{"zoneId",testnet},{"programId",program},{"definitionId",definition}};
        st.associatedRecipientReply=account_test::encode(raw);
        backend.resolveAssociatedTokenRecipient(external,"auto");
        QCOMPARE(st.associatedRecipientCalls,1);
        backend.prepareAssociatedTokenCall("transfer","associated","holding",external,"1");
        QCOMPARE(st.associatedPrepareCalls,1);
        auto finish=[&](){auto callback=std::move(st.pendingAssociatedRecipient.front());st.pendingAssociatedRecipient.erase(st.pendingAssociatedRecipient.begin());callback();};
        finish();
        QCOMPARE(st.associatedRecipientCalls,1); // actual pasted address takes precedence; never derive its ATA
        backend.prepareAssociatedTokenCall("transfer","associated","associated",external,"1");
        QCOMPARE(st.associatedPrepareCalls,1);
        backend.prepareAssociatedTokenCall("transfer","associated","holding",external,"1");
        QCOMPARE(st.associatedPrepareCalls,2);
        QCOMPARE(st.associatedPrepareArgs.mid(4),QStringList({"transfer","associated","holding",external,"01000000000000000000000000000000"}));
        QCOMPARE(tokenView(backend).value("queuedRequestId"),QJsonValue("99"));
        // Stale reply after a new inspection is ignored.
        publish();backend.resolveAssociatedTokenRecipient(external,"auto");publish();finish();
        QVERIFY(backend.associatedTokenRecipientJson().isEmpty());
        backend.prepareAssociatedTokenCall("transfer","associated","holding",external,"1");
        QCOMPARE(st.associatedPrepareCalls,2);
        // External owner address which is not itself a holding needs explicit owner semantics.
        raw.insert("holdingStatus","conflicting_token");raw.remove("balanceRaw");
        st.associatedRecipientReply=account_test::encode(raw);
        backend.resolveAssociatedTokenRecipient(external,"auto");
        const QString derived(64,'8');
        st.associatedRecipientReply=account_test::encode(QJsonObject{
            {"ok",true},{"holdingKind","associated"},{"ownerAccountId",external},{"holdingAccountId",derived},
            {"holdingStatus","initialized"},{"balanceRaw","0"},{"zoneId",testnet},{"programId",program},{"definitionId",definition}});
        finish();finish();
        auto resolution=QJsonDocument::fromJson(backend.associatedTokenRecipientJson().toUtf8()).object();
        QCOMPARE(resolution.value("ownerDerivedRequiresConfirmation"),QJsonValue(true));
        QCOMPARE(resolution.value("holdings").toArray().at(0).toObject().value("holdingAccountId"),QJsonValue(derived));
        raw.insert("zoneId",QString(64,'f'));st.associatedRecipientReply=account_test::encode(raw);
        backend.resolveAssociatedTokenRecipient(external,"auto");finish();
        QCOMPARE(QJsonDocument::fromJson(backend.associatedTokenRecipientJson().toUtf8()).object().value("state"),QJsonValue("unavailable"));
        ata.insert("ownerAccountId",external);publish();
        QCOMPARE(tokenView(backend).value("state"),QJsonValue("unable_to_verify"));
    }

    void associatedPrivateTokenRouteNeverFallsBackToDirectAndPrivatePublicResolutionIsExact() {
        const QString testnet="52a0e23142834d7fd34215a14622015982d3c0b2e5c0252a74addf9bb6671bcb";
        const QString program="d7938095a321baf0b3acfd5837434c0694e32afeb3a948f1725fe3215997d6c9";
        const QString definition(64,'2'),associated(64,'3'),external(64,'4');
        readyReply(publicId,testnet);
        FieldWalletBackend backend;backend.refreshWallet();account_test::finishAllReadiness();
        auto& st=account_test::state;
        if(!st.inventories[st.storage].contains(account_test::account(privateId,"private")))
            st.inventories[st.storage].append(account_test::account(privateId,"private"));
        backend.refreshWallet();account_test::finishAllReadiness();
        auto r=tokenReply(publicId,definition,"conflicting_token",{},true,testnet);
        r.insert("programId",program);r.insert("tokenReviewAvailable",true);r.insert("programEvidence","published_mutable_artifact");
        r.insert("associatedTokenReviewAvailable",true);
        QJsonObject direct{{"holdingKind","direct"},{"ownerAccountId",publicId},{"holdingAccountId",publicId},{"holdingStatus","conflicting_token"}};
        QJsonObject ata{{"holdingKind","associated"},{"ownerAccountId",publicId},{"holdingAccountId",associated},{"holdingStatus","initialized"},{"balanceRaw","12"}};
        r.insert("publicHoldings",QJsonArray{direct,ata});
        auto publish=[&](){st.tokenReplies[definition]=account_test::encode(r);backend.discoverToken(publicId,definition);drainTokens();};
        publish();
        backend.prepareAssociatedPrivateTokenCall(privateId,"1","public_associated_to_owned_private_token_v1");
        QCOMPARE(st.associatedPrepareCalls,0);
        r.insert("associatedPrivateTokenReviewAvailable",true);publish();
        backend.prepareAssociatedPrivateTokenCall(external,"1","public_associated_to_owned_private_token_v1");
        QCOMPARE(st.associatedPrepareCalls,0);
        backend.prepareAssociatedPrivateTokenCall(privateId,"1","public_associated_to_owned_private_token_v1");
        QCOMPARE(st.associatedPrepareCalls,1);QCOMPARE(st.privateTokenPrepares,0);
        QCOMPARE(st.associatedPrepareArgs.mid(4),QStringList({privateId,"01000000000000000000000000000000","public_associated_to_owned_private_token_v1"}));
        publish();
        const QString link="field-token-receive:v1:"+QString(1994,'a')+"A";
        backend.prepareAssociatedPrivateTokenCall(link,"1","public_associated_to_foreign_private_token_v1");
        QCOMPARE(st.associatedPrepareCalls,2);QCOMPARE(st.foreignTokenPrepares,0);
        publish();
        st.associatedPrivatePrepareReply=account_test::encode(QJsonObject{{"ok",false},{"code","recipient_verification_in_progress"},{"retryable",true}});
        backend.prepareAssociatedPrivateTokenCall(link,"1","public_associated_to_foreign_private_token_v1");
        QCOMPARE(tokenView(backend).value("requestState"),QJsonValue("verifying_recipient"));
        QCOMPARE(st.associatedPrepareCalls,3);
        const auto exact=st.associatedPrepareArgs;
        backend.prepareAssociatedPrivateTokenCall(link,"1","public_associated_to_foreign_private_token_v1");
        QCOMPARE(st.associatedPrepareCalls,3); // no duplicate manual prepare
        st.associatedPrivatePrepareReply.clear();
        QTRY_COMPARE(st.associatedPrepareCalls,4);
        QCOMPARE(st.associatedPrepareArgs,exact);
        QCOMPARE(tokenView(backend).value("requestState"),QJsonValue("queued"));
        publish();
        st.associatedPrivatePrepareReply=account_test::encode(QJsonObject{{"ok",false},{"code","recipient_verification_in_progress"},{"retryable",true}});
        backend.prepareAssociatedPrivateTokenCall(link,"1","public_associated_to_foreign_private_token_v1");
        QCOMPARE(tokenView(backend).value("requestState"),QJsonValue("verifying_recipient"));
        QCOMPARE(st.associatedPrepareCalls,5);
        publish(); // close/rediscovery fences scheduled retry
        QTest::qWait(650);
        QCOMPARE(st.associatedPrepareCalls,5);
        QVERIFY(!tokenView(backend).contains("requestState"));
        st.associatedPrivatePrepareReply.clear();
        backend.selectAccount(privateId);account_test::finishAllReadiness();
        auto p=privateTokenReply(privateId,definition,"initialized","42");
        p.insert("programId",program);p.insert("zoneId",testnet);p.insert("programEvidence","published_mutable_artifact");
        p.insert("tokenReviewAvailable",true);p.insert("publicTokenRecipientResolutionAvailable",true);
        st.tokenReplies[definition]=account_test::encode(p);backend.discoverToken(privateId,definition);drainTokens();
        QCOMPARE(tokenView(backend).value("publicTokenRecipientResolutionAvailable"),QJsonValue(true));
        backend.prepareOwnedPrivateTokenTransfer(external,"2");
        QCOMPARE(st.privateTokenPrepares,0);
        // Actual pasted public holding is resolved and the same exact address is passed to the existing private-source path.
        auto raw=QJsonObject{{"ok",true},{"holdingKind","holding"},{"ownerAccountId",""},{"holdingAccountId",external},
            {"holdingStatus","initialized"},{"balanceRaw","0"},{"zoneId",testnet},{"programId",program},{"definitionId",definition}};
        st.associatedRecipientReply=account_test::encode(raw);
        backend.resolveAssociatedTokenRecipient(external,"auto");
        auto cb=std::move(st.pendingAssociatedRecipient.front());st.pendingAssociatedRecipient.erase(st.pendingAssociatedRecipient.begin());cb();
        backend.prepareOwnedPrivateTokenTransfer(associated,"2");QCOMPARE(st.privateTokenPrepares,0);
        backend.prepareOwnedPrivateTokenTransfer(external,"2");QCOMPARE(st.privateTokenPrepares,1);
    }

    void recoveredPrivateInitializationTracksWithoutQueueResponseAndHonorsHide_data() {
        QTest::addColumn<bool>("receiveLink");
        QTest::newRow("private_fee_payer") << false;
        QTest::newRow("public_link_fee_payer") << true;
    }
    void recoveredPrivateInitializationTracksWithoutQueueResponseAndHonorsHide() {
        QFETCH(bool,receiveLink);
        const QString testnet="52a0e23142834d7fd34215a14622015982d3c0b2e5c0252a74addf9bb6671bcb";
        const QString program="d7938095a321baf0b3acfd5837434c0694e32afeb3a948f1725fe3215997d6c9";
        const QString definition(64,'2'),hash(64,'e');
        auto linkedZone=zonePreview("zone_already_bound");linkedZone["zoneId"]=testnet;
        account_test::state.zonePreviewReply=account_test::encode(linkedZone);
        if(receiveLink) readinessReply(publicId,{{"ok",false},{"code","readiness_unavailable"}});
        else readyReply(publicId,testnet);
        auto& st=account_test::state;
        st.inventories[st.storage].append(account_test::account(privateId,"private"));
        FieldWalletBackend backend;
        backend.refreshWallet();account_test::finishAllReadiness();
        backend.selectAccount(privateId);account_test::finishAllReadiness();drainTokens();
        auto reply=privateTokenReply(privateId,definition,"initialized","0");
        reply.insert("zoneId",testnet);reply.insert("programId",program);
        reply.insert("programEvidence","published_mutable_artifact");
        st.tokenReplies[definition]=account_test::encode(reply);
        QJsonObject activity{{"requestId",32},{"kind","public_program_call_review"},
            {"accountId",privateId},{"destinationAccountId",""},{"amountLe16Hex",""},
            {"moduleName","Field Wallet"},{"programId",program},{"outcome","submitted"},
            {"pollable",true},{"txHash",hash},{"tokenAction","token_initialize"},
            {"tokenActor",definition},{"tokenDefinition",definition},{"tokenAmountLe16",""},
            {"tokenRoute","private_token_initialize_v1"}};
        if(receiveLink){
            activity.insert("accountId",publicId);activity.insert("feePayer",publicId);
            activity.insert("tokenActor",privateId);activity.insert("tokenRoute","private_token_receive_link_v1");
        }
        auto history=[&](){
            st.transactionsReply=account_test::encode(QJsonObject{{"ok",true},{"requests",QJsonArray{activity}},{"privateReceiptActivity",QJsonArray{}}});
            backend.refreshWalletTransactions();drainTokens();
        };
        // There was no UI queue response or pending display marker.
        history();QCOMPARE(trackedView(backend).size(),0);
        QVERIFY(backend.walletActivityLoaded());
        activity.insert("outcome","applied");activity.insert("pollable",false);
        QJsonObject receipt{{"format","field-sequencer-receipt/1"},{"status","found"},{"hash",hash},
            {"zone",QString(64,'a')},{"success",true},{"charged","5305736"},{"refund","3316085"}};
        activity.insert("executionReceipt",receipt);history();QCOMPARE(trackedView(backend).size(),0);
        receipt.insert("zone",testnet);activity.insert("executionReceipt",receipt);
        st.tokenReplies[definition]=account_test::encode(QJsonObject{{"ok",false},{"code","private_sync_stale"}});
        history();QCOMPARE(trackedView(backend).size(),0);
        st.tokenReplies[definition]=account_test::encode(reply);
        // A later refreshed synchronized holding resolves the recovered intent.
        backend.refreshTrackedAssets();drainTokens();
        QVERIFY(backend.trackedAssetsLoaded());
        QCOMPARE(trackedView(backend).size(),1);
        QCOMPARE(trackedView(backend).at(0).toObject().value("balanceRaw"),QJsonValue("0"));
        backend.removeTrackedAsset(privateId,testnet,program,definition);drainTokens();
        history();QCOMPARE(trackedView(backend).size(),0);
        backend.refreshTrackedAssets();drainTokens();QCOMPARE(trackedView(backend).size(),0);
        backend.discoverToken(privateId,definition);drainTokens();backend.trackDiscoveredToken();drainTokens();
        QCOMPARE(trackedView(backend).size(),1);
    }

    void tokenRequestRequiresRegisteredImmutablePublicHoldingContext() {
        readyReply(publicId, zone);
        FieldWalletBackend backend;
        backend.refreshWallet();
        account_test::finishAllReadiness();
        const QString definition(64,'2');
        auto reply = tokenReply(publicId,definition,"not_initialized");
        reply.insert("tokenReviewAvailable",true);
        for (const auto evidence : {"published_mutable_artifact","registered_immutable_artifact"}) {
            reply.insert("programEvidence",evidence);
            account_test::state.tokenReplies[definition]=account_test::encode(reply);
            backend.discoverToken(publicId,definition);
            drainTokens();
            backend.prepareTokenInitialization();
            QCOMPARE(tokenView(backend).value("requestState").toString(),
                QString(evidence).startsWith("registered") ? QString("queued") : QString());
        }
    }

    void foreignTokenProposalRequiresExactRuntimeCapabilityAndCanonicalRequest() {
        const QString testnet="52a0e23142834d7fd34215a14622015982d3c0b2e5c0252a74addf9bb6671bcb";
        const QString program="d7938095a321baf0b3acfd5837434c0694e32afeb3a948f1725fe3215997d6c9";
        auto linkedZone=zonePreview("zone_already_bound");linkedZone["zoneId"]=testnet;
        account_test::state.zonePreviewReply=account_test::encode(linkedZone);
        readyReply(publicId,testnet);
        FieldWalletBackend backend;backend.refreshWallet();account_test::finishAllReadiness();
        const QString definition(64,'2'),request="field-token-receive:v1:"+QString(1995,'A');
        auto reply=tokenReply(publicId,definition,"initialized","75",true,testnet);
        reply.insert("programId",program);reply.insert("programEvidence","published_mutable_artifact");
        reply.insert("tokenReviewAvailable",true);
        auto& st=account_test::state;
        auto discover=[&](){st.tokenReplies[definition]=account_test::encode(reply);
            backend.discoverToken(publicId,definition);drainTokens();};
        discover();
        backend.prepareForeignPrivateTokenTransfer(request,"5");
        QCOMPARE(st.foreignTokenPrepares,0);
        reply.insert("foreignPrivateTokenReviewAvailable",true);
        discover();
        QCOMPARE(tokenView(backend).value("foreignPrivateTokenReviewAvailable"),QJsonValue(true));
        backend.prepareForeignPrivateTokenTransfer(request+"=","5");
        backend.prepareForeignPrivateTokenTransfer(request,"0");
        backend.prepareForeignPrivateTokenTransfer(request.left(request.size()-1)+"B","5");
        QCOMPARE(st.foreignTokenPrepares,0);
        backend.prepareForeignPrivateTokenTransfer(request,"5");
        QCOMPARE(st.foreignTokenPrepares,1);
        QCOMPARE(st.lastForeignToken,QStringList({publicId,testnet,program,definition,request,"05"+QString(30,'0')}));
        QCOMPARE(tokenView(backend).value("requestState"),QJsonValue("queued"));
        backend.prepareForeignPrivateTokenTransfer(request,"5");
        QCOMPARE(st.foreignTokenPrepares,1);
        const QString pending=QStringLiteral(R"({"ok":false,"code":"recipient_verification_in_progress","retryable":true})");
        discover();st.foreignTokenPrepareReply=pending;
        backend.prepareForeignPrivateTokenTransfer(request,"5");
        QCOMPARE(st.foreignTokenPrepares,2);
        QCOMPARE(tokenView(backend).value("requestState"),QJsonValue("verifying_recipient"));
        const auto exact=st.lastForeignToken;
        st.foreignTokenPrepareReply.clear();
        QTRY_COMPARE(st.foreignTokenPrepares,3);
        QCOMPARE(st.lastForeignToken,exact);
        QCOMPARE(tokenView(backend).value("requestState"),QJsonValue("queued"));
        discover();st.foreignTokenPrepareReply=QStringLiteral("{}");
        backend.prepareForeignPrivateTokenTransfer(request,"5");
        QCOMPARE(st.foreignTokenPrepares,4);
        QCOMPARE(tokenView(backend).value("requestState"),QJsonValue("unknown"));
        QTest::qWait(650);QCOMPARE(st.foreignTokenPrepares,4); // ambiguous cannot retry
        discover();st.foreignTokenPrepareReply=pending;
        backend.prepareForeignPrivateTokenTransfer(request,"5");backend.clearTokenDiscovery();
        QTest::qWait(650);QCOMPARE(st.foreignTokenPrepares,5);
        QVERIFY(backend.tokenDiscoveryJson().isEmpty());
        st.foreignTokenPrepareReply.clear();
        reply.insert("programId",QString(64,'7'));discover();
        QVERIFY(!tokenView(backend).contains("foreignPrivateTokenReviewAvailable"));
        // Direct private source uses the same exact path and bounded marker.
        st.inventories[st.storage].append(account_test::account(privateId,"private"));
        backend.refreshWallet();account_test::finishAllReadiness();backend.selectAccount(privateId);account_test::finishAllReadiness();
        auto privateReply=privateTokenReply(privateId,definition,"initialized","42");
        privateReply.insert("programId",program);privateReply.insert("zoneId",testnet);
        privateReply.insert("programEvidence","published_mutable_artifact");
        privateReply.insert("tokenReviewAvailable",true);privateReply.insert("foreignPrivateTokenReviewAvailable",true);
        st.tokenReplies[definition]=account_test::encode(privateReply);backend.discoverToken(privateId,definition);drainTokens();
        st.foreignTokenPrepareReply=pending;
        backend.prepareForeignPrivateTokenTransfer(request,"7");
        QCOMPARE(st.foreignTokenPrepares,6);
        QCOMPARE(tokenView(backend).value("requestState"),QJsonValue("verifying_recipient"));
        st.foreignTokenPrepareReply.clear();
        QTRY_COMPARE(st.foreignTokenPrepares,7);
        QCOMPARE(st.lastForeignToken,QStringList({privateId,testnet,program,definition,request,"07"+QString(30,'0')}));
        QCOMPARE(tokenView(backend).value("requestState"),QJsonValue("queued"));
    }
    void privateTokenReviewDoesNotDependOnAdvisoryPublicReadiness() {
        const QString testnet="52a0e23142834d7fd34215a14622015982d3c0b2e5c0252a74addf9bb6671bcb";
        const QString program="d7938095a321baf0b3acfd5837434c0694e32afeb3a948f1725fe3215997d6c9";
        auto& st=account_test::state;
        auto zone=zonePreview("zone_already_bound");zone["zoneId"]=testnet;
        st.zonePreviewReply=account_test::encode(zone);
        // An owned public payer can have no advisory readiness answer.
        readinessReply(publicId,{{"ok",false},{"code","readiness_unavailable"}});
        st.inventories[st.storage].append(account_test::account(privateId,"private"));
        FieldWalletBackend backend;backend.refreshWallet();account_test::finishAllReadiness();
        backend.selectAccount(privateId);account_test::finishAllReadiness();
        QCOMPARE(readiness(backend).value("zoneId"),QJsonValue(""));
        const QString definition(64,'2'),request="field-token-receive:v1:"+QString(1995,'A');
        auto reply=privateTokenReply(privateId,definition,"not_initialized");
        reply.insert("zoneId",testnet);reply.insert("programId",program);
        reply.insert("programEvidence","published_mutable_artifact");reply.insert("tokenReviewAvailable",true);
        reply.insert("tokenReceiveLinkAvailable",true);reply.insert("tokenReceiveLinkSetupState","eligible");
        auto discover=[&](){st.tokenReplies[definition]=account_test::encode(reply);backend.discoverToken(privateId,definition);drainTokens();};
        discover();
        st.deferAutoSync=true;backend.runAutoSync();QVERIFY(backend.backgroundSyncInFlight());
        backend.prepareTokenReceiveLink(publicId);
        QCOMPARE(st.tokenLinkPrepares,0);
        QCOMPARE(tokenView(backend).value("requestCode"),QJsonValue("operation_in_progress"));
        QVERIFY(!tokenView(backend).contains("requestState"));
        st.deferAutoSync=false;st.pendingAutoSync();
        QVERIFY(!backend.backgroundSyncInFlight());
        discover();backend.prepareTokenReceiveLink(publicId);
        QCOMPARE(st.tokenLinkPrepares,1);
        QCOMPARE(tokenView(backend).value("requestState"),QJsonValue("queued"));
        QCOMPARE(tokenView(backend).value("queuedFeePayerId"),QJsonValue(publicId));
        // Same exact bound private context permits recipient proof preparation.
        reply.insert("holdingStatus","initialized");reply.insert("balanceRaw","42");
        reply.insert("tokenReceiveLinkSetupState","unavailable");
        reply.insert("tokenReceiveLinkEvidence","search_history");
        reply.insert("foreignPrivateTokenReviewAvailable",true);discover();
        st.linkReply=account_test::encode({{"ok",true},{"accountId",privateId},{"zoneId",testnet},
            {"programId",program},{"definitionId",definition},{"receiveRequest",request}});
        backend.loadTokenReceiveLink();QCOMPARE(st.tokenLinkReads,1);st.pendingTokenLink();
        QCOMPARE(tokenView(backend).value("receiveLinkState"),QJsonValue("ready"));
        QCOMPARE(tokenView(backend).value("receiveRequest"),QJsonValue(request));
        backend.prepareForeignPrivateTokenTransfer(request,"1");
        QCOMPARE(st.foreignTokenPrepares,1);
        QCOMPARE(tokenView(backend).value("requestState"),QJsonValue("queued"));
        // A different token zone cannot borrow the authoritative binding.
        reply.insert("holdingStatus","not_initialized");reply.remove("balanceRaw");
        reply.remove("tokenReceiveLinkEvidence");reply.remove("foreignPrivateTokenReviewAvailable");
        reply.insert("tokenReceiveLinkSetupState","eligible");reply.insert("zoneId",QString(64,'b'));
        discover();backend.prepareTokenReceiveLink(publicId);
        QCOMPARE(st.tokenLinkPrepares,1);
    }

    void tokenLinkReadAndPrepareStayWalletAccountScoped() {
        const QString testnet="52a0e23142834d7fd34215a14622015982d3c0b2e5c0252a74addf9bb6671bcb";
        const QString program="d7938095a321baf0b3acfd5837434c0694e32afeb3a948f1725fe3215997d6c9";
        auto linkedZone=zonePreview("zone_already_bound");linkedZone["zoneId"]=testnet;
        account_test::state.zonePreviewReply=account_test::encode(linkedZone);
        readyReply(publicId,testnet);
        auto& st=account_test::state;
        st.inventories[st.storage].append(account_test::account(privateId,"private"));
        FieldWalletBackend backend;backend.refreshWallet();account_test::finishAllReadiness();backend.selectAccount(privateId);account_test::finishAllReadiness();
        const QString definition(64,'2'),request="field-token-receive:v1:"+QString(1995,'A');
        auto reply=privateTokenReply(privateId,definition,"not_initialized");
        reply.insert("zoneId",testnet);reply.insert("programId",program);
        reply.insert("programEvidence","published_mutable_artifact");reply.insert("tokenReviewAvailable",true);
        reply.insert("tokenReceiveLinkAvailable",true);
        auto discover=[&](){st.tokenReplies[definition]=account_test::encode(reply);backend.discoverToken(privateId,definition);drainTokens();};
        // Legacy/contradictory capability must never re-enable creation.
        discover();
        backend.prepareTokenReceiveLink(publicId);
        QCOMPARE(st.tokenLinkPrepares,0);
        reply.insert("tokenReceiveLinkSetupState","requires_fresh_account");
        discover();
        QVERIFY(!tokenView(backend).contains("tokenReceiveLinkAvailable"));
        QCOMPARE(tokenView(backend).value("tokenReceiveLinkSetupState"),QJsonValue("requires_fresh_account"));
        QCOMPARE(tokenView(backend).value("tokenReviewAvailable"),QJsonValue(true));
        backend.prepareTokenReceiveLink(publicId);
        QCOMPARE(st.tokenLinkPrepares,0);
        reply.insert("tokenReceiveLinkSetupState","eligible");
        discover();
        backend.prepareTokenReceiveLink(privateId);
        QCOMPARE(st.tokenLinkPrepares,0);
        backend.prepareTokenReceiveLink(publicId);
        QCOMPARE(st.tokenLinkPrepares,1);
        QCOMPARE(tokenView(backend).value("queuedFeePayerId"),QJsonValue(publicId));
        QCOMPARE(tokenView(backend).value("queuedRequestId"),QJsonValue("91"));
        backend.prepareTokenReceiveLink(publicId);
        QCOMPARE(st.tokenLinkPrepares,1);
        // An immediate known refusal stays distinguished from failed transport
        // or unknown save status, with no synthetic success or receipt.
        discover();
        st.linkPrepareReply=QStringLiteral(R"({"ok":false,"code":"program_proposal_pending"})");
        backend.prepareTokenReceiveLink(publicId);
        QCOMPARE(st.tokenLinkPrepares,2);
        QCOMPARE(tokenView(backend).value("requestState"),QJsonValue("refused"));
        QCOMPARE(tokenView(backend).value("requestCode"),QJsonValue("program_proposal_pending"));
        QVERIFY(!tokenView(backend).contains("queuedRequestId"));
        discover();
        st.linkPrepareReply=QStringLiteral(R"({"ok":false,"code":"token_receive_link_requires_fresh_holder"})");
        backend.prepareTokenReceiveLink(publicId);
        QCOMPARE(st.tokenLinkPrepares,3);
        QCOMPARE(tokenView(backend).value("requestState"),QJsonValue("refused"));
        QCOMPARE(tokenView(backend).value("requestCode"),QJsonValue("token_receive_link_requires_fresh_holder"));
        QVERIFY(!tokenView(backend).contains("tokenReceiveLinkAvailable"));
        QCOMPARE(tokenView(backend).value("tokenReceiveLinkSetupState"),QJsonValue("requires_fresh_account"));
        st.linkPrepareReply.clear();
        // Loading previously captured evidence is independent from setup.
        reply.insert("holdingStatus","initialized");reply.insert("balanceRaw","0");
        reply.insert("tokenReceiveLinkSetupState","unavailable");
        reply.insert("tokenReceiveLinkEvidence","search_history");
        discover();
        QCOMPARE(tokenView(backend).value("tokenReceiveLinkEvidence"),QJsonValue("search_history"));
        st.linkReply=QStringLiteral(R"({"ok":false,"code":"token_receive_history_pending"})");
        backend.loadTokenReceiveLink();st.pendingTokenLink();
        QCOMPARE(tokenView(backend).value("receiveLinkState"),QJsonValue("loading"));
        QVERIFY(!tokenView(backend).contains("receiveRequest"));
        QCOMPARE(st.tokenLinkPrepares,3); // no paid initialization for an existing holding
        QJsonObject link{{"ok",true},{"accountId",privateId},{"zoneId",testnet},{"programId",program},
            {"definitionId",definition},{"receiveRequest",request}};
        st.linkReply=account_test::encode(link);
        QTRY_COMPARE(st.tokenLinkReads,2);
        st.pendingTokenLink();
        QCOMPARE(tokenView(backend).value("receiveRequest"),QJsonValue(request));
        QCOMPARE(tokenView(backend).value("tokenReceiveLinkEvidence"),QJsonValue("saved"));
        QCOMPARE(tokenView(backend).value("receiveLinkState"),QJsonValue("ready"));
        st.linkReply=QStringLiteral(R"({"ok":false,"code":"token_context_unverified"})");
        backend.loadTokenReceiveLink();st.pendingTokenLink();
        QCOMPARE(tokenView(backend).value("receiveLinkState"),QJsonValue("unavailable"));
        QCOMPARE(tokenView(backend).value("receiveLinkCode"),QJsonValue("token_context_unverified"));
        QVERIFY(!tokenView(backend).contains("receiveRequest"));
        link.insert("definitionId",QString(64,'3'));st.linkReply=account_test::encode(link);
        backend.loadTokenReceiveLink();
        st.pendingTokenLink();
        QVERIFY(!tokenView(backend).contains("receiveRequest"));
        st.linkReply=account_test::encode(link);
        backend.loadTokenReceiveLink();backend.clearTokenDiscovery();
        st.pendingTokenLink();
        QVERIFY(backend.tokenDiscoveryJson().isEmpty());
        // Cancel between automatic bounded slices: the timer must not issue
        // another lookup or expose the result in the next view.
        discover();
        st.linkReply=QStringLiteral(R"({"ok":false,"code":"token_receive_saved_history_pending"})");
        backend.loadTokenReceiveLink();st.pendingTokenLink();
        QCOMPARE(tokenView(backend).value("receiveLinkState"),QJsonValue("loading"));
        const int readsBeforeCancel=st.tokenLinkReads;
        backend.clearTokenDiscovery();
        QTest::qWait(650);
        QCOMPARE(st.tokenLinkReads,readsBeforeCancel);
        QVERIFY(backend.tokenDiscoveryJson().isEmpty());

    }
    void tokenBalancesDistinguishVerifiedZeroFromUninitializedAndUnavailable() {
        FieldWalletBackend backend;
        backend.refreshWallet();
        QCOMPARE(backend.accountId(), publicId);
        const QString zeroDef(64, '1'), emptyDef(64, '2'), unverifiedDef(64, '3'), goneDef(64, '4');

        // Discovery shows what the core verified; it never offers execution.
        account_test::state.tokenReplies[zeroDef] =
            account_test::encode(tokenReply(publicId, zeroDef, "initialized", "0"));
        backend.discoverToken(publicId.toUpper(), zeroDef);
        QCOMPARE(tokenView(backend).value("state").toString(), QString("checking"));
        drainTokens();
        auto shown = tokenView(backend);
        QCOMPARE(shown.value("state").toString(), QString("ready"));
        QCOMPARE(shown.value("balanceRaw").toString(), QString("0"));
        QCOMPARE(shown.value("executionSupported").toBool(true), false);
        QCOMPARE(shown.value("previewSupported").toBool(true), false);

        track(backend, publicId, zeroDef, tokenReply(publicId, zeroDef, "initialized", "0"));
        // Existing records can become unavailable; only verified holdings may be newly tracked.
        track(backend, publicId, emptyDef, tokenReply(publicId, emptyDef, "initialized", "1"));
        track(backend, publicId, unverifiedDef,
              tokenReply(publicId, unverifiedDef, "initialized", "5"));
        account_test::state.tokenReplies[emptyDef]=account_test::encode(tokenReply(publicId,emptyDef,"not_initialized"));
        account_test::state.tokenReplies[unverifiedDef]=account_test::encode(tokenReply(publicId,unverifiedDef,"initialized","5",false));
        track(backend, publicId, goneDef, tokenReply(publicId, goneDef, "initialized", "9"));
        account_test::state.tokenReplies.erase(goneDef);  // transport failure

        backend.refreshTrackedAssets();
        auto assets = trackedView(backend);
        QCOMPARE(assets.size(), 4);
        for (const auto& value : assets)
            QCOMPARE(value.toObject().value("state").toString(), QString("unverified"));
        // One bounded request carries all four tracked definitions.
        QCOMPARE(account_test::state.pendingTokenDiscovery.size(), std::size_t(1));
        const int discoveries=account_test::state.tokenDiscoveryCalls;
        drainTokens();
        QCOMPARE(account_test::state.tokenDiscoveryCalls,discoveries);
        assets = trackedView(backend);
        QCOMPARE(assets.at(0).toObject().value("state").toString(), QString("ready"));
        QCOMPARE(assets.at(0).toObject().value("balanceRaw").toString(), QString("0"));
        QCOMPARE(assets.at(1).toObject().value("state").toString(), QString("ready"));
        QCOMPARE(assets.at(1).toObject().value("holdingStatus").toString(), QString("not_initialized"));
        QVERIFY(!assets.at(1).toObject().contains("balanceRaw"));
        QCOMPARE(assets.at(2).toObject().value("state").toString(), QString("unverified_program"));
        QVERIFY(!assets.at(2).toObject().contains("balanceRaw"));
        QCOMPARE(assets.at(3).toObject().value("state").toString(), QString("unavailable"));
        QVERIFY(!assets.at(3).toObject().contains("balanceRaw"));

        backend.removeTrackedAsset(publicId, zone, QString(64, '7'), unverifiedDef);
        drainTokens();
        QCOMPARE(trackedView(backend).size(), 3);
    }

    void addTokenAcceptsCanonicalBase58AndHexDefinition() {
        FieldWalletBackend backend;backend.refreshWallet();
        // Official testnet TKNA address and independently decoded 32 bytes.
        const QString address="HmECYnR1VwgxM61FcoFPvx2JCF9MDx9jmYKapVx1VGb";
        const QString definition="044b4d1cae0af8fc3ab2adf709be6159f40e01bd2ebb04ffd6befb509fc537a8";
        QCOMPARE(field_wallet_ui::accountIdHexFromAddress(address).value_or(QString()),definition);
        QCOMPARE(field_wallet_ui::base58FromAccountIdHex(definition).value_or(QString()),address);
        auto& st=account_test::state;
        st.tokenReplies[definition]=account_test::encode(tokenReply(publicId,definition,"initialized","75"));
        for(const auto& input:{address,QString("  ")+address+"  ",definition,definition.toUpper()}){
            backend.discoverToken(publicId,input);
            QCOMPARE(tokenView(backend).value("state"),QJsonValue("checking"));
            QCOMPARE(tokenView(backend).value("definitionId"),QJsonValue(definition));
            drainTokens();
            QCOMPARE(tokenView(backend).value("state"),QJsonValue("ready"));
            QCOMPARE(tokenView(backend).value("definitionId"),QJsonValue(definition));
            QCOMPARE(tokenView(backend).value("balanceRaw"),QJsonValue("75"));
        }
        const int calls=st.tokenDiscoveryCalls;
        // Reject invalid alphabet and a valid Base58 alphabet string with
        // too few/too many decoded bytes; never dispatch a malformed ID.
        for(const auto& bad:{QString("0OIl"),QString("1"),QString(45,'1'),QString(63,'a'),QString("Private/")+address,QString(64,'z')}){
            backend.discoverToken(publicId,bad);
            QCOMPARE(tokenView(backend).value("code"),QJsonValue("invalid_address"));
            QVERIFY(!tokenView(backend).contains("balanceRaw"));
        }
        QCOMPARE(st.tokenDiscoveryCalls,calls);
    }

    void tokenDiscoveryRefusesInconsistentReplies() {
        FieldWalletBackend backend;
        backend.refreshWallet();
        const QString def(64, '1');
        const auto expectRefused = [&](const QJsonObject& reply, const QString& code) {
            account_test::state.tokenReplies[def] = account_test::encode(reply);
            backend.discoverToken(publicId, def);
            drainTokens();
            const auto shown = tokenView(backend);
            QCOMPARE(shown.value("state").toString(), QString("unable_to_verify"));
            QCOMPARE(shown.value("code").toString(), code);
            QVERIFY(!shown.contains("balanceRaw"));
            backend.trackDiscoveredToken();
            QCOMPARE(trackedView(backend).size(), 0);
        };
        expectRefused(tokenReply(publicId, def, "not_initialized", "0"), "discovery_inconsistent");
        expectRefused(tokenReply(publicId, def, "initialized"), "discovery_inconsistent");
        expectRefused(tokenReply(publicId, def, "initialized", "01"), "discovery_inconsistent");
        expectRefused(tokenReply(publicId, def, "absent"), "discovery_inconsistent");
        expectRefused(tokenReply(otherId, def, "initialized", "1"), "discovery_inconsistent");
        auto executable = tokenReply(publicId, def, "initialized", "1");
        executable.insert("executionSupported", true);
        expectRefused(executable, "discovery_inconsistent");
        expectRefused({{"ok", false}, {"code", "token_zone_unverified"}}, "token_zone_unverified");
        expectRefused({{"ok", false}, {"code", "something_new"}}, "discovery_refused");

        // A public reply must say it came from the public state.
        auto sourceless = tokenReply(publicId, def, "initialized", "1");
        sourceless.remove("holdingSource");
        expectRefused(sourceless, "discovery_inconsistent");
        auto claimedPrivate = tokenReply(publicId, def, "initialized", "1");
        claimedPrivate.insert("accountKind", "private");
        expectRefused(claimedPrivate, "discovery_inconsistent");

        // Only the selected account; nothing is asked of the core otherwise.
        const int calls = account_test::state.tokenDiscoveryCalls;
        backend.discoverToken(privateId, def);
        QCOMPARE(tokenView(backend).value("code").toString(), QString("account_not_selected"));
        backend.discoverToken(publicId, "not-an-id");
        QCOMPARE(tokenView(backend).value("code").toString(), QString("invalid_address"));
        QCOMPARE(account_test::state.tokenDiscoveryCalls, calls);
    }

    // A private account's token holding: shown only from this wallet's own
    // synchronized private state; a stale private state is named, and a
    // reply claiming the public state for a private account is refused.
    void privateTokenHoldingsNeedSynchronizedPrivateState() {
        auto& st = account_test::state;
        bool present = false;
        for (const auto& a : st.inventories[st.storage])
            present = present || a.toObject().value("accountId").toString() == privateId;
        if (!present)
            st.inventories[st.storage].append(account_test::account(privateId, "private"));
        FieldWalletBackend backend;
        backend.refreshWallet();
        backend.selectAccount(privateId);
        QCOMPARE(backend.accountKind(), QString("private"));
        const QString def(64, '1');
        account_test::state.tokenReplies[def] = account_test::encode(
            privateTokenReply(privateId, def, "initialized", "42"));
        backend.discoverToken(privateId, def);
        drainTokens();
        auto shown = tokenView(backend);
        QCOMPARE(shown.value("state").toString(), QString("ready"));
        QCOMPARE(shown.value("accountKind").toString(), QString("private"));
        QCOMPARE(shown.value("holdingSource").toString(), QString("private_state_synced"));
        QCOMPARE(shown.value("balanceRaw").toString(), QString("42"));
        QCOMPARE(shown.value("executionSupported").toBool(true), false);
        backend.trackDiscoveredToken();
        QCOMPARE(trackedView(backend).size(), 1);

        account_test::state.tokenReplies[def] = account_test::encode(
            tokenReply(privateId, def, "initialized", "42"));   // public-state claim
        backend.discoverToken(privateId, def);
        drainTokens();
        QCOMPARE(tokenView(backend).value("code").toString(), QString("discovery_inconsistent"));
        account_test::state.tokenReplies[def] = account_test::encode(
            QJsonObject{{"ok", false}, {"code", "private_sync_stale"}});
        backend.discoverToken(privateId, def);
        drainTokens();
        QCOMPARE(tokenView(backend).value("code").toString(), QString("private_sync_stale"));
        QVERIFY(!tokenView(backend).contains("balanceRaw"));
        backend.selectAccount(publicId);
    }

    void trackedTokensFollowAccountWalletAndZone() {
        auto& st = account_test::state;
        st.inventories[st.storage].append(account_test::account(otherId, "public"));
        FieldWalletBackend backend;
        backend.refreshWallet();
        const QString def(64, '1');
        track(backend, publicId, def, tokenReply(publicId, def, "initialized", "12"));
        QCOMPARE(trackedView(backend).at(0).toObject().value("balanceRaw").toString(), QString("12"));

        // A reply that lands after an account switch is dropped.
        backend.refreshTrackedAssets();
        backend.selectAccount(otherId);
        QCOMPARE(trackedView(backend).size(), 0);
        drainTokens();
        QCOMPARE(trackedView(backend).size(), 0);
        QVERIFY(backend.tokenDiscoveryJson().isEmpty());
        backend.refreshTrackedAssets();
        QCOMPARE(trackedView(backend).size(), 0);  // tracked per account

        backend.selectAccount(publicId);
        backend.refreshTrackedAssets();
        drainTokens();
        QCOMPARE(trackedView(backend).at(0).toObject().value("balanceRaw").toString(), QString("12"));

        // Another verified zone: the token is not shown with that zone's state.
        st.tokenReplies[def] = account_test::encode(
            tokenReply(publicId, def, "initialized", "99", true, QString(64, 'e')));
        backend.refreshTrackedAssets();
        drainTokens();
        auto entry = trackedView(backend).at(0).toObject();
        QCOMPARE(entry.value("state").toString(), QString("other_zone"));
        QVERIFY(!entry.contains("balanceRaw"));
        st.tokenReplies[def] = account_test::encode(
            QJsonObject{{"ok", false}, {"code", "token_zone_unverified"}});
        backend.refreshTrackedAssets();
        drainTokens();
        QCOMPARE(trackedView(backend).at(0).toObject().value("state").toString(), QString("other_zone"));

        // Another wallet has its own list.
        backend.switchWallet("ignored", "/test/vault-b/storage.json", {});
        QCOMPARE(backend.accountId(), otherId);
        QCOMPARE(trackedView(backend).size(), 0);
        backend.refreshTrackedAssets();
        QCOMPARE(trackedView(backend).size(), 0);
        QCOMPARE(st.pendingTokenDiscovery.size(), std::size_t(0));
    }

    // --- Candidate readiness and Receive key ---
    QJsonObject recipientReadiness(const FieldWalletBackend& backend) {
        return QJsonDocument::fromJson(backend.recipientReadinessJson().toUtf8()).object();
    }

    void receiveKeyIsShownOnlyAfterVerification() {
        useKeyAccounts();
        keyReply(sevensId, sevensKey);
        FieldWalletBackend backend;
        backend.refreshWallet();
        QCOMPARE(backend.accountId(), sevensId);

        backend.refreshReceiveInitialKey(sevensId.toUpper());
        QCOMPARE(account_test::state.initialKeyRequests, QStringList{sevensId});
        QCOMPARE(receiveKey(backend).value("state").toString(), QString("loading"));
        QVERIFY(!receiveKey(backend).contains("initialKey"));

        account_test::finishInitialKeyAt(0);
        const auto key = receiveKey(backend);
        QCOMPARE(key.value("state").toString(), QString("ready"));
        QCOMPARE(key.value("accountId").toString(), sevensId);
        QCOMPARE(key.value("initialKey").toString(), sevensKey);
    }

    void receiveKeyThatDoesNotDeriveTheAccountIsRefused() {
        useKeyAccounts();
        const QStringList bad = {
            zerosKey,                                        // another account's key
            QStringLiteral("01") + QString("07").repeated(32),  // unknown key type
            QString("07").repeated(32),                      // untyped commitment
            sevensKey + QStringLiteral("00"),
            QString()};
        for (const QString& key : bad) {
            keyReply(sevensId, key);
            FieldWalletBackend backend;
            backend.refreshWallet();
            backend.refreshReceiveInitialKey(sevensId);
            account_test::finishInitialKeyAt(account_test::state.pendingInitialKeys.size() - 1);
            const auto shown = receiveKey(backend);
            QCOMPARE(shown.value("state").toString(), QString("unavailable"));
            QCOMPARE(shown.value("code").toString(), QString("initial_key_unverified"));
            QVERIFY(!shown.contains("initialKey"));
        }
        // Canonical text is lowercase hex.
        {
            const QString abId = QStringLiteral(
                "a3198bc9f3e6056445f0585bae8136da7c49911b28193783e6666759c8792853");
            account_test::state.inventories[account_test::state.storage] = {
                account_test::account(abId, "public")};
            keyReply(abId, QStringLiteral("00") + QString("AB").repeated(32));
            FieldWalletBackend backend;
            backend.refreshWallet();
            backend.refreshReceiveInitialKey(abId);
            account_test::finishInitialKeyAt(account_test::state.pendingInitialKeys.size() - 1);
            QCOMPARE(receiveKey(backend).value("code").toString(), QString("initial_key_unverified"));
            keyReply(abId, QStringLiteral("00") + QString("ab").repeated(32));
            backend.refreshReceiveInitialKey(abId);
            account_test::finishInitialKeyAt(account_test::state.pendingInitialKeys.size() - 1);
            QCOMPARE(receiveKey(backend).value("state").toString(), QString("ready"));
            useKeyAccounts();
        }
        // An answer naming another account is refused even with a valid key.
        account_test::state.initialKeyReplies[sevensId] = account_test::encode(
            {{"ok", true}, {"accountId", zerosId}, {"initialKey", zerosKey}});
        FieldWalletBackend backend;
        backend.refreshWallet();
        backend.refreshReceiveInitialKey(sevensId);
        account_test::finishInitialKeyAt(account_test::state.pendingInitialKeys.size() - 1);
        QCOMPARE(receiveKey(backend).value("code").toString(), QString("initial_key_unverified"));
        QVERIFY(!receiveKey(backend).contains("initialKey"));
    }

    void receiveKeyUnavailableAnswersShowNoKey() {
        useKeyAccounts();
        FieldWalletBackend backend;
        backend.refreshWallet();
        // Core refusal: its code is passed through.
        backend.refreshReceiveInitialKey(sevensId);
        account_test::finishInitialKeyAt(0);
        QCOMPARE(receiveKey(backend).value("state").toString(), QString("unavailable"));
        QCOMPARE(receiveKey(backend).value("code").toString(), QString("initial_key_unavailable"));
        // Malformed reply and transport failure.
        account_test::state.initialKeyReplies[sevensId] = QStringLiteral("not json");
        backend.refreshReceiveInitialKey(sevensId);
        account_test::finishInitialKeyAt(0);
        QCOMPARE(receiveKey(backend).value("code").toString(), QString("initial_key_unavailable"));
        keyReply(sevensId, sevensKey);
        account_test::state.initialKeyTransportFailure = true;
        backend.refreshReceiveInitialKey(sevensId);
        account_test::finishInitialKeyAt(0);
        QCOMPARE(receiveKey(backend).value("state").toString(), QString("unavailable"));
        QVERIFY(!receiveKey(backend).contains("initialKey"));
    }

    void receiveKeyIsNeverStaleAfterSwitchingAccounts() {
        useKeyAccounts();
        keyReply(sevensId, sevensKey);
        keyReply(zerosId, zerosKey);
        FieldWalletBackend backend;
        backend.refreshWallet();

        backend.refreshReceiveInitialKey(sevensId);
        QCOMPARE(account_test::state.pendingInitialKeys.size(), std::size_t(1));

        // Switching clears the key; the late answer for the old account is dropped.
        backend.selectAccount(zerosId);
        QCOMPARE(backend.accountId(), zerosId);
        QVERIFY(backend.receiveInitialKeyJson().isEmpty());
        account_test::finishInitialKeyAt(0);
        QVERIFY(backend.receiveInitialKeyJson().isEmpty());

        // A key shown for one account is cleared by the switch away from it.
        backend.refreshReceiveInitialKey(zerosId);
        account_test::finishInitialKeyAt(0);
        QCOMPARE(receiveKey(backend).value("initialKey").toString(), zerosKey);
        backend.selectAccount(sevensId);
        QVERIFY(backend.receiveInitialKeyJson().isEmpty());

        // A newer request supersedes an older one for the same account.
        backend.refreshReceiveInitialKey(sevensId);
        backend.refreshReceiveInitialKey(sevensId);
        account_test::finishInitialKeyAt(0);   // superseded
        QCOMPARE(receiveKey(backend).value("state").toString(), QString("loading"));
        account_test::finishInitialKeyAt(0);
        QCOMPARE(receiveKey(backend).value("initialKey").toString(), sevensKey);
    }

    void receiveKeyIsNotRequestedForPrivateOrUnselectedAccounts() {
        useKeyAccounts();
        keyReply(sevensId, sevensKey);
        FieldWalletBackend backend;
        backend.refreshWallet();

        // Not the selected account.
        backend.refreshReceiveInitialKey(zerosId);
        QCOMPARE(receiveKey(backend).value("code").toString(), QString("account_not_selected"));
        backend.refreshReceiveInitialKey(QStringLiteral("not-an-id"));
        QCOMPARE(receiveKey(backend).value("code").toString(), QString("account_not_selected"));

        // Private accounts have no initial public key.
        backend.selectAccount(privateId);
        QCOMPARE(backend.accountKind(), QString("private"));
        backend.refreshReceiveInitialKey(privateId);
        QCOMPARE(receiveKey(backend).value("code").toString(), QString("account_not_public"));
        QVERIFY(!receiveKey(backend).contains("initialKey"));
        QVERIFY(account_test::state.initialKeyRequests.isEmpty());
    }

    // If the runtime has not supplied the explicit recipient-side capability,
    // the export remains closed and no request is sent.
    void privateReceiveKeysStayUnavailableOnOfficialCore() {
        useKeyAccounts();
        keyReply(sevensId, sevensKey);
        FieldWalletBackend backend;
        backend.refreshWallet();
        backend.selectAccount(privateId);
        QCOMPARE(backend.accountKind(), QString("private"));
        backend.refreshReceivePrivateKeys(privateId);
        const auto keys = QJsonDocument::fromJson(backend.receivePrivateKeysJson().toUtf8()).object();
        QCOMPARE(keys.value("accountId").toString(), privateId);
        QCOMPARE(keys.value("state").toString(), QString("unavailable"));
        QCOMPARE(keys.value("code").toString(), QString("route_disabled_in_release"));
        QVERIFY(!keys.contains("shareText"));
        QVERIFY(account_test::state.privateKeyRequests.isEmpty());
        // Public Receive is unchanged (receiveKey* tests).
    }


    void privateReceiptReviewRefusalsAndLostReplyRequireScopedRecovery() {
        auto& st=account_test::state;
        st.inventories[st.storage].append(account_test::account(privateId,"private"));
        st.privateInboxStatus={{"available",true},{"receiveKeysExport",true}};
        const QString pos="57",definition=QString(64,'a'),commitment=QString(64,'b');
        QJsonObject credit{{"receivingAccount",privateId},{"position",pos},{"status","pending"},
            {"amountBaseUnits","10000000000000000"},{"creditKind","token"},{"tokenDefinition",definition},
            {"tokenProgram","d7938095a321baf0b3acfd5837434c0694e32afeb3a948f1725fe3215997d6c9"},
            {"publicationCommitment",commitment}};
        auto list=[&](QJsonObject row,bool available){
            st.inboxReply=account_test::encode({{"ok",true},{"accountId",privateId},{"listingAvailable",available},
                {"messages",QJsonArray{row}}});
        };
        auto deliverInbox=[&](){QVERIFY(bool(st.deferredInbox));auto cb=std::move(st.deferredInbox);st.deferredInbox={};cb();};
        auto deliverReview=[&](){QVERIFY(bool(st.deferredReceiptReview));auto cb=std::move(st.deferredReceiptReview);st.deferredReceiptReview={};cb();};
        FieldWalletBackend backend; backend.refreshWallet();
        list(credit,true);backend.selectAccount(privateId);QTRY_COMPARE(st.inboxReads,1);deliverInbox();
        auto result=[&](){return QJsonDocument::fromJson(backend.privateReceiptReviewJson().toUtf8()).object();};
        auto refuse=[&](const QString& code,const QString& outcome,const QString& payer){
            st.receiptReviewReply=account_test::encode({{"ok",false},{"accountId",privateId},{"position",pos},
                {"payerId",payer},{"code",code},{"reviewOutcome",outcome}});
        };
        refuse("token_receipt_head_changed","not_sent",publicId);
        backend.reviewPrivateReceipt(privateId,pos,publicId,"10");QCOMPARE(st.receiptReviews,1);QCOMPARE(st.receiptReviewTimeoutMs,240000);deliverReview();
        QCOMPARE(result().value("reviewOutcome").toString(),QString("not_sent"));
        QCOMPARE(result().value("code").toString(),QString("token_receipt_head_changed"));
        st.receiptReviewTransportFailure=true;
        backend.reviewPrivateReceipt(privateId,pos,publicId,"10");QCOMPARE(st.receiptReviews,2);deliverReview();
        QCOMPARE(result().value("reviewOutcome").toString(),QString("indeterminate"));
        QCOMPARE(result().value("code").toString(),QString("receipt_review_transport_unavailable"));
        backend.clearPrivateReceiptReview();
        backend.reviewPrivateReceipt(privateId,pos,publicId,"10");QCOMPARE(st.receiptReviews,2);
        // Incomplete list or changed publication cannot release local lock.
        list(credit,false);backend.refreshPrivateInbox(privateId);deliverInbox();
        backend.reviewPrivateReceipt(privateId,pos,publicId,"10");QCOMPARE(st.receiptReviews,2);
        auto changed=credit;changed["publicationCommitment"]=QString(64,'c');
        list(changed,true);backend.refreshPrivateInbox(privateId);deliverInbox();
        backend.reviewPrivateReceipt(privateId,pos,publicId,"10");QCOMPARE(st.receiptReviews,2);
        // Explicit complete exact pending list proves no matching barrier.
        list(credit,true);backend.refreshPrivateInbox(privateId);deliverInbox();
        QVERIFY(backend.privateReceiptReviewJson().isEmpty());
        st.receiptReviewTransportFailure=false;
        // A refusal for another payer cannot certify safe no-send.
        refuse("token_receipt_head_changed","not_sent",QString(64,'f'));
        backend.reviewPrivateReceipt(privateId,pos,publicId,"10");QCOMPARE(st.receiptReviews,3);deliverReview();
        QCOMPARE(result().value("reviewOutcome").toString(),QString("indeterminate"));
        // Retained durable attempt cannot be re-quoted.
        auto held=credit;held["status"]="indeterminate";
        list(held,true);backend.refreshPrivateInbox(privateId);deliverInbox();
        backend.reviewPrivateReceipt(privateId,pos,publicId,"10");QCOMPARE(st.receiptReviews,3);
        QCOMPARE(st.receiptClaims,0);
    }

    void privateInboxRefreshesAfterVerifiedEntryAndManualSyncWithoutClaim() {
        auto& st=account_test::state;
        st.inventories[st.storage].append(account_test::account(privateId,"private"));
        st.privateInboxStatus={{"available",true},{"receiveKeysExport",true}};
        const auto list = [&](const QString& account, bool pending) {
            QJsonArray messages;
            if(pending)messages.append(QJsonObject{{"receivingAccount",account},{"position","10"},
                {"status","pending"},{"amountBaseUnits","1000000"}});
            return account_test::encode({{"ok",true},{"accountId",account},{"messages",messages}});
        };
        auto deliver=[&](){QVERIFY(bool(st.deferredInbox));auto cb=std::move(st.deferredInbox);st.deferredInbox={};cb();};
        FieldWalletBackend backend;backend.refreshWallet();
        QCOMPARE(st.inboxReads,0);
        st.deferAutoSync=true;st.inboxReply=list(privateId,true);
        backend.selectAccount(privateId);
        QCOMPARE(st.autoSyncs,1);QVERIFY(backend.privateScanInFlight());
        backend.refreshPrivateInbox(privateId);QCOMPARE(st.inboxReads,0);
        st.pendingAutoSync();QTRY_COMPARE(st.inboxReads,1);
        QCOMPARE(st.inboxAccounts.last(),privateId);QVERIFY(backend.privateInboxBusy());
        backend.refreshPrivateInbox(privateId);QCOMPARE(st.inboxReads,1);
        deliver();QVERIFY(backend.privateInboxJson().contains("1000000"));
        QCOMPARE(st.receiptClaims,0);
        // User manual sync refreshes the same account, and empty result removes old badge.
        st.inboxReply=list(privateId,false);
        backend.syncPrivateBalance();QCOMPARE(st.autoSyncs,2);
        QVERIFY(backend.privateInboxJson().isEmpty());
        st.pendingAutoSync();QTRY_COMPARE(st.inboxReads,2);deliver();
        QCOMPARE(QJsonDocument::fromJson(backend.privateInboxJson().toUtf8()).object().value("messages").toArray().size(),0);
        // Switching while an inbox read is in flight invalidates its result.
        st.inboxReply=list(privateId,true);
        backend.refreshPrivateInbox(privateId);QTRY_COMPARE(st.inboxReads,3);
        backend.selectAccount(publicId);QCOMPARE(backend.accountId(),publicId);
        deliver();QVERIFY(backend.privateInboxJson().isEmpty());
        QTest::qWait(50);QCOMPARE(st.inboxReads,3);QCOMPARE(st.receiptClaims,0);
        // Failed private sync never schedules a fresh list pretending it is current.
        st.autoSyncReply=account_test::encode({{"ok",false},{"code","chain_sync_failed"}});
        backend.selectAccount(privateId);QCOMPARE(st.autoSyncs,3);st.pendingAutoSync();
        QTest::qWait(50);QCOMPARE(st.inboxReads,3);QVERIFY(backend.privateInboxJson().isEmpty());
        QCOMPARE(st.receiptClaims,0);
    }
    void privateInboxSwitchToAnotherPrivateWaitsForOldReadThenRefreshesNewScope() {
        auto& st=account_test::state;
        const QString another=QString(64,'e');
        st.inventories[st.storage].append(account_test::account(privateId,"private"));
        st.inventories[st.storage].append(account_test::account(another,"private"));
        st.privateInboxStatus={{"available",true},{"receiveKeysExport",true}};
        st.inboxReply=account_test::encode({{"ok",true},{"accountId",privateId},{"messages",QJsonArray{}}});
        FieldWalletBackend backend;backend.refreshWallet();
        backend.selectAccount(privateId);
        QTRY_COMPARE(st.inboxReads,1);QVERIFY(backend.privateInboxBusy());
        st.deferAutoSync=true;
        backend.selectAccount(another);
        QCOMPARE(backend.accountId(),another);
        QCOMPARE(st.autoSyncs,1);
        QVERIFY(backend.privateInboxJson().isEmpty());
        st.inboxReply=account_test::encode({{"ok",true},{"accountId",another},{"messages",QJsonArray{}}});
        auto old=std::move(st.deferredInbox);st.deferredInbox={};old();
        QTRY_COMPARE(st.autoSyncs,2);
        QVERIFY(backend.privateInboxJson().isEmpty());
        st.pendingAutoSync();QTRY_COMPARE(st.inboxReads,2);
        QCOMPARE(st.inboxAccounts.last(),another);
        auto latest=std::move(st.deferredInbox);latest();
        QCOMPARE(QJsonDocument::fromJson(backend.privateInboxJson().toUtf8()).object().value("accountId").toString(),another);
        QCOMPARE(st.receiptClaims,0);
    }

    void privateInboxRefreshesOnRememberedPrivateOpen() {
        auto& st=account_test::state;
        st.inventories[st.storage].prepend(account_test::account(privateId,"private"));
        st.privateInboxStatus={{"available",true},{"receiveKeysExport",true}};
        st.inboxReply=account_test::encode({{"ok",true},{"accountId",privateId},{"messages",QJsonArray{}}});
        FieldWalletBackend backend;backend.refreshWallet();
        QCOMPARE(backend.accountId(),privateId);QCOMPARE(st.autoSyncs,1);
        QTRY_COMPARE(st.inboxReads,1);QCOMPARE(st.inboxAccounts.last(),privateId);
        auto cb=std::move(st.deferredInbox);cb();
        QVERIFY(QJsonDocument::fromJson(backend.privateInboxJson().toUtf8()).object().value("ok").toBool());
        QCOMPARE(st.receiptClaims,0);
    }

    void privateInboxRejectsStaleAndCrossAccountResultsAndSingleDispatch() {
        useKeyAccounts();
        auto& st=account_test::state;
        st.privateInboxStatus = {{"available",true},{"receiveKeysExport",true}};
        FieldWalletBackend backend;
        backend.refreshWallet();
        backend.selectAccount(privateId);
        backend.refreshExecutionAvailability();
        QVERIFY(QJsonDocument::fromJson(backend.releaseRoutesJson().toUtf8()).object().value("foreignPrivateTransfer").toBool());
        const QString pos="9007199254740993"; // lossless decimal, beyond Javascript integer precision
        const auto list = [&](QString recipient) {
            return account_test::encode({{"ok",true},{"accountId",privateId},
                {"messages",QJsonArray{QJsonObject{{"receivingAccount",recipient},{"position",pos},
                 {"status","pending"},{"amountBaseUnits","1000000"},{"message_hex","do not expose"}}}}});
        };
        auto publishInbox = [&]() {
            QVERIFY(bool(st.deferredInbox));
            auto cb=std::move(st.deferredInbox);
            st.deferredInbox={};
            cb();
        };
        st.inboxReply=list(sevensId);
        backend.refreshPrivateInbox(privateId);
        publishInbox();
        QVERIFY(!QJsonDocument::fromJson(backend.privateInboxJson().toUtf8()).object().value("ok").toBool());
        st.inboxReply=list(privateId);
        backend.refreshPrivateInbox(privateId);
        backend.selectAccount(sevensId);
        publishInbox();
        QVERIFY(backend.privateInboxJson().isEmpty());
        backend.selectAccount(privateId);
        backend.refreshPrivateInbox(privateId);
        publishInbox();
        QVERIFY(!backend.privateInboxJson().contains("message_hex"));
        QVERIFY(backend.privateInboxJson().contains(pos));
        st.receiptReviewReply=account_test::encode({{"ok",true},{"accountId",privateId},{"position",pos},
            {"payerId",sevensId},{"bufferPercent","10"},{"feeAtHead","100"},{"reserveAtHead","100"},{"maxFee","110"},
            {"amountBaseUnits","1000000"},{"approvalDigest","review-token"}});
        backend.reviewPrivateReceipt(privateId,pos,privateId,"10");
        QCOMPARE(st.receiptReviews,0);
        backend.reviewPrivateReceipt(privateId,pos,sevensId,"10");
        QVERIFY(bool(st.deferredReceiptReview));
        auto deliver=std::move(st.deferredReceiptReview);
        deliver();
        QCOMPARE(st.receiptReviews,1);
        QCOMPARE(st.receiptClaims,0);
        backend.clearPrivateReceiptReview();
        QCOMPARE(st.receiptCancels,1);
        backend.claimPrivateReceipt(privateId,pos,"review-token");
        QCOMPARE(st.receiptClaims,0);
        backend.reviewPrivateReceipt(privateId,pos,sevensId,"10");
        auto newReview=std::move(st.deferredReceiptReview);
        newReview();
        QCOMPARE(st.receiptReviews,2);
        backend.claimPrivateReceipt(privateId,pos,"incorrect");
        QCOMPARE(st.receiptClaims,0);
        st.receiptClaimReply=account_test::encode({{"accountId",privateId},{"position",pos},{"state","indeterminate"}});
        backend.claimPrivateReceipt(privateId,pos,"review-token");
        backend.claimPrivateReceipt(privateId,pos,"review-token");
        QCOMPARE(st.receiptClaims,1);
        publishInbox();
        QVERIFY(backend.privateReceiptOutcomeJson().contains("indeterminate"));
        backend.checkPrivateReceipt(privateId,pos);
        QCOMPARE(st.receiptChecks,1);
        QCOMPARE(st.receiptClaims,1);
        publishInbox();
    }

    void privateReceiveKeysRequireExplicitCapabilityAndCurrentAccount() {
        useKeyAccounts();
        auto& st = account_test::state;
        st.privateInboxStatus = {{"available", true}, {"receiveKeysExport", false}};
        FieldWalletBackend backend;
        backend.refreshWallet();
        backend.selectAccount(privateId);
        backend.refreshReceivePrivateKeys(privateId);
        QVERIFY(st.privateKeyRequests.isEmpty());

        st.privateInboxStatus = {{"available", true}, {"receiveKeysExport", true}};
        backend.refreshExecutionAvailability();
        QVERIFY(QJsonDocument::fromJson(backend.releaseRoutesJson().toUtf8()).object()
            .value("foreignPrivateTransfer").toBool());

        const QString pair = QString("1f").repeated(32) + "\n" +
                             QString("a5").repeated(1184) + "\n";
        auto keys = [&]() {
            return QJsonDocument::fromJson(backend.receivePrivateKeysJson().toUtf8()).object();
        };
        auto deliver = [&]() {
            QVERIFY(!st.pendingPrivateKeys.empty());
            auto cb=std::move(st.pendingPrivateKeys.front());
            st.pendingPrivateKeys.erase(st.pendingPrivateKeys.begin());
            cb();
        };
        st.privateKeyReplies[privateId] = account_test::encode(
            {{"ok",true}, {"accountId",privateId}, {"zoneId",zoneA}, {"shareText",pair}});
        backend.refreshReceivePrivateKeys(sevensId);
        QVERIFY(st.privateKeyRequests.isEmpty());
        backend.refreshReceivePrivateKeys(privateId);
        QCOMPARE(keys().value("state").toString(), QString("loading"));
        deliver();
        QCOMPARE(keys().value("shareText").toString(),pair);

        // A late result cannot restore a revoked capability or change accounts.
        backend.refreshReceivePrivateKeys(privateId);
        st.privateInboxStatus = {{"available", false}, {"receiveKeysExport", true}};
        backend.refreshExecutionAvailability();
        deliver();
        QVERIFY(!keys().contains("shareText"));
        QVERIFY(!QJsonDocument::fromJson(backend.releaseRoutesJson().toUtf8()).object()
            .value("foreignPrivateTransfer").toBool());

        st.privateInboxStatus = {{"available", true}, {"receiveKeysExport", true}};
        backend.refreshExecutionAvailability();
        backend.refreshReceivePrivateKeys(privateId);
        backend.selectAccount(sevensId);
        deliver();
        QVERIFY(!keys().contains("shareText"));
        backend.selectAccount(privateId);
        const QString original = st.privateKeyReplies.value(privateId);
        // Malformed pair and unrelated identity must be refused.
        st.privateKeyReplies[privateId] = account_test::encode(
            {{"ok",true},{"accountId",privateId},{"zoneId",zoneA},{"shareText",QString("11")}});
        backend.refreshReceivePrivateKeys(privateId);
        deliver();
        QCOMPARE(keys().value("code").toString(), QString("receive_keys_invalid"));
        st.privateKeyReplies[privateId] = account_test::encode(
            {{"ok",true},{"accountId",sevensId},{"zoneId",zoneA},{"shareText",pair}});
        backend.refreshReceivePrivateKeys(privateId);
        deliver();
        QVERIFY(!keys().contains("shareText"));

        // A refreshed result for this account may be used again.
        st.privateKeyReplies[privateId]=original;
        backend.refreshReceivePrivateKeys(privateId);
        deliver();
        QCOMPARE(keys().value("shareText").toString(),pair);
    }

    void readinessReportsReadyOnlyForVerifiedExistingAccounts() {
        useKeyAccounts();   // sevens (public), zeros (public), private
        readyReply(sevensId, zoneA);   // funded
        readyReply(zerosId, zoneA);    // existing with zero balance: the core
                                       // answers ready from existence alone
        FieldWalletBackend backend;
        backend.refreshWallet();

        // Public accounts only; private behaviour is unchanged.
        QCOMPARE(account_test::state.readinessRequests, QStringList({sevensId, zerosId}));
        QCOMPARE(readinessOf(backend, sevensId).value("state").toString(), QString("checking"));
        QVERIFY(!readiness(backend).value("accounts").toObject().contains(privateId));
        QCOMPARE(readiness(backend).value("storagePath").toString(), backend.storagePath());

        account_test::finishAllReadiness();
        QCOMPARE(readinessOf(backend, sevensId).value("state").toString(), QString("ready"));
        QCOMPARE(readinessOf(backend, zerosId).value("state").toString(), QString("ready"));
        QCOMPARE(readiness(backend).value("zoneId").toString(), zoneA);
        QVERIFY(!readiness(backend).value("accounts").toObject().contains(privateId));
    }

    void readinessAmbiguousOrFailedAnswersAreUnableToVerify() {
        useKeyAccounts();
        struct Case { QJsonObject reply; bool transport; QString code; };
        const QList<Case> cases = {
            // LEZ Core 0.8.0 empty answer: absence or failure.
            {{{"ok", true}, {"accountId", sevensId}, {"zoneId", ""},
              {"readiness", "unable_to_verify"}, {"code", "existence_ambiguous"}},
             false, "existence_ambiguous"},
            {{{"ok", true}, {"accountId", sevensId}, {"zoneId", ""},
              {"readiness", "unable_to_verify"}, {"code", "lez_unreachable"}},
             false, "lez_unreachable"},
            {{}, true, "readiness_unavailable"},
            {{{"ok", false}, {"code", "lez_error"}}, false, "readiness_refused"},
            {{{"ok", true}, {"accountId", zerosId}, {"zoneId", zoneA}, {"readiness", "ready"}},
             false, "readiness_invalid"},
            // No state outside the evidence: absence is never accepted.
            {{{"ok", true}, {"accountId", sevensId}, {"zoneId", zoneA},
              {"readiness", "awaiting_first_credit"}}, false, "readiness_invalid"},
            {{{"ok", true}, {"accountId", sevensId}, {"zoneId", ""}, {"readiness", "ready"}},
             false, "readiness_invalid"},
            {{{"ok", true}, {"accountId", sevensId}, {"zoneId", zoneA.toUpper()},
              {"readiness", "ready"}}, false, "readiness_invalid"},
            {{{"ok", true}, {"accountId", sevensId}, {"readiness", "unable_to_verify"},
              {"code", "Bad Code!"}}, false, "readiness_invalid"},
        };
        for (const Case& c : cases) {
            account_test::state.readinessReplies.clear();
            account_test::state.readinessTransportFailures.clear();
            account_test::state.pendingReadiness.clear();
            if (c.transport)
                account_test::state.readinessTransportFailures << sevensId;
            else
                readinessReply(sevensId, c.reply);
            FieldWalletBackend backend;
            backend.refreshWallet();
            QVERIFY(account_test::finishReadiness(sevensId));
            const auto entry = readinessOf(backend, sevensId);
            QCOMPARE(entry.value("state").toString(), QString("unable_to_verify"));
            QCOMPARE(entry.value("code").toString(), c.code);
        }
        // Malformed transport payload.
        account_test::state.readinessReplies[sevensId] = QStringLiteral("not json");
        FieldWalletBackend backend;
        backend.refreshWallet();
        QVERIFY(account_test::finishReadiness(sevensId));
        QCOMPARE(readinessOf(backend, sevensId).value("code").toString(), QString("readiness_invalid"));
    }

    void readinessIsNeverStaleAfterSwitchingOrRefreshing() {
        useKeyAccounts();
        readyReply(sevensId, zoneA);
        readyReply(zerosId, zoneA);
        FieldWalletBackend backend;
        backend.refreshWallet();
        QCOMPARE(account_test::state.pendingReadiness.size(), std::size_t(2));

        // Selecting another account reloads the inventory: earlier answers
        // are dropped and every public account is checked again.
        backend.selectAccount(zerosId);
        QCOMPARE(backend.accountId(), zerosId);
        QCOMPARE(account_test::state.pendingReadiness.size(), std::size_t(4));
        QVERIFY(account_test::finishReadiness(sevensId));   // stale
        QVERIFY(account_test::finishReadiness(zerosId));    // stale
        QCOMPARE(readinessOf(backend, sevensId).value("state").toString(), QString("checking"));
        QCOMPARE(readinessOf(backend, zerosId).value("state").toString(), QString("checking"));
        account_test::finishAllReadiness();
        QCOMPARE(readinessOf(backend, zerosId).value("state").toString(), QString("ready"));

        // A manual refresh starts over: nothing from before is kept.
        backend.refreshWallet();
        QCOMPARE(readinessOf(backend, zerosId).value("state").toString(), QString("checking"));
        readinessReply(zerosId, {{"ok", true}, {"accountId", zerosId}, {"zoneId", ""},
                                 {"readiness", "unable_to_verify"},
                                 {"code", "lez_unreachable"}});
        backend.refreshAccountReadiness();
        account_test::finishAllReadiness();
        QCOMPARE(readinessOf(backend, zerosId).value("state").toString(), QString("unable_to_verify"));
    }

    void readinessFromDifferentZonesIsNotTrusted() {
        useKeyAccounts();
        readyReply(sevensId, zoneA);
        readyReply(zerosId, zoneB);
        FieldWalletBackend backend;
        backend.refreshWallet();
        account_test::finishAllReadiness();
        QCOMPARE(readinessOf(backend, sevensId).value("state").toString(), QString("unable_to_verify"));
        QCOMPARE(readinessOf(backend, sevensId).value("code").toString(), QString("zone_changed"));
        QCOMPARE(readinessOf(backend, zerosId).value("code").toString(), QString("zone_changed"));
        QCOMPARE(readiness(backend).value("zoneId").toString(), QString());
    }

    void readinessIsNotRequestedForPrivateOnlyWallets() {
        auto& s = account_test::state;
        s.inventories[s.storage] = {account_test::account(privateId, "private")};
        FieldWalletBackend backend;
        backend.refreshWallet();
        QCOMPARE(backend.accountKind(), QString("private"));
        QVERIFY(s.readinessRequests.isEmpty());
        QVERIFY(backend.accountReadinessJson().isEmpty());
    }

    void readinessIsRecheckedAfterCreatingAnAccount() {
        auto& s = account_test::state;
        FieldWalletBackend backend;
        backend.refreshWallet();
        QCOMPARE(s.readinessRequests, QStringList{publicId});
        backend.createPublicAccount();
        account_test::finish();   // the stub creates public account "c" * 64
        QCOMPARE(backend.accountId(), QString(64, 'c'));
        QVERIFY(s.readinessRequests.count(QString(64, 'c')) == 1);
        QVERIFY(s.readinessRequests.count(publicId) >= 2);
    }

    void recipientGuidanceDistinguishesExistingOwnedAndUnverified() {
        useKeyAccounts();   // sevens and zeros are this wallet's public accounts
        FieldWalletBackend backend;
        backend.refreshWallet();
        account_test::finishAllReadiness();   // inventory readiness

        // External recipient entered as Base58, verified on chain.
        const QString external = QString(64, 'e');
        readinessReply(external, {{"ok", true}, {"accountId", external}, {"owned", false},
                                  {"zoneId", zoneA}, {"readiness", "ready"}});
        backend.refreshRecipientReadiness(
            QStringLiteral("H5hM4fqRjygvCYXnp6dgFLgZ6o4uJ8Q9z7dAsTfapHmF"));
        QCOMPARE(account_test::state.readinessRequests.last(), external);
        QCOMPARE(recipientReadiness(backend).value("state").toString(), QString("checking"));
        QVERIFY(account_test::finishReadiness(external));
        auto r = recipientReadiness(backend);
        QCOMPARE(r.value("recipient").toString(), external);
        QCOMPARE(r.value("state").toString(), QString("ready"));
        QCOMPARE(r.value("owned").toBool(), false);
        QCOMPARE(r.value("storagePath").toString(), backend.storagePath());

        // Own public account that cannot be confirmed: owned guidance.
        readinessReply(zerosId, {{"ok", true}, {"accountId", zerosId}, {"owned", true},
                                 {"zoneId", ""}, {"readiness", "unable_to_verify"},
                                 {"code", "existence_ambiguous"}});
        backend.refreshRecipientReadiness(QStringLiteral("Public/") +
            QStringLiteral("GWPgxCryHi9rQsQbkgp2nBPmrRKe85QAPzQGRi9mMw3r"));
        QVERIFY(account_test::finishReadiness(zerosId));
        r = recipientReadiness(backend);
        QCOMPARE(r.value("recipient").toString(), zerosId);
        QCOMPARE(r.value("state").toString(), QString("unable_to_verify"));
        QCOMPARE(r.value("owned").toBool(), true);

        // The core alone cannot make a recipient "owned": it must be in this
        // wallet's inventory as public.
        readinessReply(external, {{"ok", true}, {"accountId", external}, {"owned", true},
                                  {"zoneId", ""}, {"readiness", "unable_to_verify"}});
        backend.refreshRecipientReadiness(external);
        QVERIFY(account_test::finishReadiness(external));
        QCOMPARE(recipientReadiness(backend).value("owned").toBool(), false);
        QCOMPARE(recipientReadiness(backend).value("code").toString(), QString("existence_unverified"));
    }

    void recipientGuidanceRejectsStaleAndInvalidAnswers() {
        useKeyAccounts();
        readyReply(sevensId, zoneA);
        FieldWalletBackend backend;
        backend.refreshWallet();
        account_test::finishAllReadiness();
        QCOMPARE(readiness(backend).value("zoneId").toString(), zoneA);

        const QString a = QString(64, 'e');
        const QString b = QString(64, 'f');
        readinessReply(a, {{"ok", true}, {"accountId", a}, {"owned", false},
                           {"zoneId", zoneA}, {"readiness", "ready"}});
        backend.refreshRecipientReadiness(a);
        backend.refreshRecipientReadiness(b);          // supersedes a
        QVERIFY(account_test::finishReadiness(a));
        QCOMPARE(recipientReadiness(backend).value("recipient").toString(), b);
        QCOMPARE(recipientReadiness(backend).value("state").toString(), QString("checking"));

        // Switching accounts clears guidance and drops the late answer.
        backend.selectAccount(zerosId);
        QVERIFY(backend.recipientReadinessJson().isEmpty());
        QVERIFY(account_test::finishReadiness(b));
        QVERIFY(backend.recipientReadinessJson().isEmpty());
        account_test::finishAllReadiness();

        // Malformed recipients are not looked up.
        const int before = account_test::state.readinessRequests.size();
        backend.refreshRecipientReadiness(QStringLiteral("Private/") +
            QStringLiteral("H5hM4fqRjygvCYXnp6dgFLgZ6o4uJ8Q9z7dAsTfapHmF"));
        backend.refreshRecipientReadiness(QString(63, 'e'));
        QCOMPARE(account_test::state.readinessRequests.size(), before);
        QVERIFY(backend.recipientReadinessJson().isEmpty());

        // Invalid answers and another zone are never "ready".
        const QList<QJsonObject> bad = {
            {{"ok", false}, {"code", "lez_error"}},
            {{"ok", true}, {"accountId", a}, {"zoneId", zoneA}, {"readiness", "ready"}},   // no owned
            {{"ok", true}, {"accountId", b}, {"owned", false}, {"zoneId", zoneA}, {"readiness", "ready"}},
            {{"ok", true}, {"accountId", a}, {"owned", false}, {"zoneId", zoneB}, {"readiness", "ready"}},
            {{"ok", true}, {"accountId", a}, {"owned", false}, {"zoneId", zoneA},
             {"readiness", "awaiting_first_credit"}}};
        for (const QJsonObject& reply : bad) {
            readinessReply(a, reply);
            backend.refreshRecipientReadiness(a);
            QVERIFY(account_test::finishReadiness(a));
            QCOMPARE(recipientReadiness(backend).value("state").toString(), QString("unable_to_verify"));
        }
        readinessReply(a, bad[3]);
        backend.refreshRecipientReadiness(a);
        QVERIFY(account_test::finishReadiness(a));
        QCOMPARE(recipientReadiness(backend).value("code").toString(), QString("zone_changed"));

        // Guidance never prepares or blocks anything.
        QCOMPARE(account_test::state.sendPrepares, 0);
    }

    void receiveDetailsDistinguishKnownZeroFundedAndUnknown() {
        FieldWalletBackend backend;
        openKeyedAccount(backend);

        account_test::state.receiveDetailsReply = account_test::encode(receiveReply("known_zero", "0"));
        backend.refreshReceiveDetails(keyedId.toUpper());
        QCOMPARE(account_test::state.lastReceiveDetailsAccount, keyedId);
        QCOMPARE(receive(backend).value("state").toString(), QString("loading"));
        account_test::finishReceiveDetailsAt(0);
        auto shown = receive(backend);
        QCOMPARE(shown.value("state").toString(), QString("known_zero"));
        QCOMPARE(shown.value("balance").toString(), QString("0"));
        QCOMPARE(shown.value("zoneId").toString(), zone);
        QCOMPARE(shown.value("initialKey").toString(), keyedKey());

        shown = deliverReceive(backend, receiveReply("funded", "1200"));
        QCOMPARE(shown.value("state").toString(), QString("funded"));
        QCOMPARE(shown.value("balance").toString(), QString("1200"));

        // Zero without proof of existence: unknown, no balance shown, never absent.
        QJsonObject unknown = receiveReply("unknown", "0", "existence_ambiguous");
        shown = deliverReceive(backend, unknown);
        QCOMPARE(shown.value("state").toString(), QString("unknown"));
        QCOMPARE(shown.value("code").toString(), QString("existence_ambiguous"));
        QVERIFY(!shown.contains("balance"));
        QVERIFY(!backend.receiveDetailsJson().contains("absent"));
        // The verified key is still offered: it does not depend on existence.
        QCOMPARE(shown.value("initialKey").toString(), keyedKey());
    }

    void receiveInitialKeyIsShownOnlyWhenItDerivesTheAccount() {
        FieldWalletBackend backend;
        openKeyedAccount(backend);
        for (const QString& key : {QString(66, '0'), QStringLiteral("01") + QString("07").repeated(32),
                                   QString("07").repeated(32), keyedKey() + QStringLiteral("00")}) {
            QJsonObject reply = receiveReply("known_zero", "0");
            reply.insert("initialKey", key);
            const auto shown = deliverReceive(backend, reply);
            QCOMPARE(shown.value("state").toString(), QString("known_zero"));
            QVERIFY(!shown.contains("initialKey"));
            QCOMPARE(shown.value("keyCode").toString(), QString("initial_key_unverified"));
        }
        QJsonObject noKey = receiveReply("known_zero", "0");
        noKey.remove("initialKey");
        noKey.insert("keyCode", "initial_key_unavailable");
        QCOMPARE(deliverReceive(backend, noKey).value("keyCode").toString(),
                 QString("initial_key_unavailable"));

        // Without a verified zone nothing is shown, not even a derived key.
        QJsonObject unzoned = receiveReply("known_zero", "0");
        unzoned.insert("zoneId", "");
        const auto shown = deliverReceive(backend, unzoned);
        QCOMPARE(shown.value("state").toString(), QString("unknown"));
        QCOMPARE(shown.value("code").toString(), QString("zone_unverified"));
        QVERIFY(!shown.contains("initialKey"));
        QVERIFY(!shown.contains("balance"));
    }

    void receiveDetailsRejectInconsistentReplies() {
        FieldWalletBackend backend;
        openKeyedAccount(backend);
        QList<QJsonObject> bad;
        auto with = [&](QJsonObject r, const char* key, const QJsonValue& v) {
            r.insert(key, v); return r; };
        bad << with(receiveReply("funded", "1200"), "accountId", publicId)
            << receiveReply("funded", "0")
            << receiveReply("known_zero", "5")
            << receiveReply("known_zero")
            << with(receiveReply("known_zero", "0"), "exists", false)
            << receiveReply("unknown", "0")
            << receiveReply("absent", "0")
            << receiveReply("funded", "01")
            << receiveReply("funded", QString(40, '9'))
            << with(receiveReply("funded", "1"), "zoneId", QString(64, 'C'))
            << with(receiveReply("unknown", "0", "x"), "code", "Bad Code")
            << with(receiveReply("funded", "1"), "exists", "yes");
        for (const QJsonObject& reply : bad) {
            const auto shown = deliverReceive(backend, reply);
            QCOMPARE(shown.value("state").toString(), QString("unavailable"));
            QCOMPARE(shown.value("code").toString(), QString("receive_details_malformed"));
            QVERIFY(!shown.contains("balance"));
            QVERIFY(!shown.contains("initialKey"));
        }
        QCOMPARE(deliverReceive(backend, {{"ok", false}, {"code", "account_not_owned"}})
                     .value("code").toString(), QString("account_not_owned"));
        account_test::state.receiveDetailsTransportFailure = true;
        QCOMPARE(deliverReceive(backend, receiveReply("funded", "1")).value("code").toString(),
                 QString("receive_details_unavailable"));
    }

    void receiveDetailsAreNotRequestedForOtherAccounts() {
        FieldWalletBackend backend;
        openKeyedAccount(backend);
        backend.refreshReceiveDetails(publicId);   // not the selected account
        QCOMPARE(receive(backend).value("code").toString(), QString("account_not_selected"));
        backend.selectAccount(privateId);
        backend.refreshReceiveDetails(privateId);
        QCOMPARE(receive(backend).value("code").toString(), QString("account_not_public"));
        QCOMPARE(account_test::state.receiveDetailsCalls, 0);
    }

    void lateReceiveRepliesNeverRestoreStaleDetails() {
        account_test::state.receiveDetailsReply = account_test::encode(receiveReply("funded", "1200"));

        {   // Account change.
            FieldWalletBackend backend;
            openKeyedAccount(backend);
            backend.refreshReceiveDetails(keyedId);
            backend.selectAccount(publicId);
            QVERIFY(backend.receiveDetailsJson().isEmpty());
            account_test::finishReceiveDetailsAt(0);
            QVERIFY(backend.receiveDetailsJson().isEmpty());
            // Back to the first account: the old reply is still not shown.
            backend.selectAccount(keyedId);
            QVERIFY(backend.receiveDetailsJson().isEmpty());
        }
        {   // Receive closed or privacy mode enabled.
            FieldWalletBackend backend;
            openKeyedAccount(backend);
            backend.refreshReceiveDetails(keyedId);
            backend.clearReceiveDetails();
            account_test::finishReceiveDetailsAt(0);
            QVERIFY(backend.receiveDetailsJson().isEmpty());
        }
        {   // A newer request: only its reply counts, in either order.
            FieldWalletBackend backend;
            openKeyedAccount(backend);
            backend.refreshReceiveDetails(keyedId);
            account_test::state.receiveDetailsReply = account_test::encode(receiveReply("known_zero", "0"));
            backend.refreshReceiveDetails(keyedId);
            account_test::finishReceiveDetailsAt(1);
            QCOMPARE(receive(backend).value("state").toString(), QString("known_zero"));
            account_test::finishReceiveDetailsAt(0);
            QCOMPARE(receive(backend).value("state").toString(), QString("known_zero"));
            account_test::state.receiveDetailsReply = account_test::encode(receiveReply("funded", "1200"));
        }
        {   // Zone binding changes the verified zone.
            account_test::state.zonePreviewReply = QString::fromUtf8(
                QJsonDocument(zonePreview("zone_bindable")).toJson(QJsonDocument::Compact));
            account_test::state.zoneBindReply = account_test::encode(
                {{"ok", true}, {"code", "zone_bound"}, {"reopenRequired", true}});
            FieldWalletBackend backend;
            openKeyedAccount(backend);
            backend.refreshZoneBinding();
            backend.refreshReceiveDetails(keyedId);
            account_test::finishReceiveDetailsAt(0);
            QCOMPARE(receive(backend).value("state").toString(), QString("funded"));
            backend.refreshReceiveDetails(keyedId);
            backend.bindWalletZone(QString(64, 'a'));
            QCOMPARE(account_test::state.zoneBinds, 1);
            QVERIFY(backend.receiveDetailsJson().isEmpty());
            account_test::finishReceiveDetailsAt(0);
            QVERIFY(backend.receiveDetailsJson().isEmpty());
        }
        {   // Wallet refresh: the wallet and zone are re-read, so the
            // details are dropped even though the account stays selected.
            FieldWalletBackend backend;
            openKeyedAccount(backend);
            backend.refreshReceiveDetails(keyedId);
            account_test::finishReceiveDetailsAt(0);
            QCOMPARE(receive(backend).value("state").toString(), QString("funded"));
            backend.refreshReceiveDetails(keyedId);
            backend.refreshWallet();
            QCOMPARE(backend.accountId(), keyedId);
            QVERIFY(backend.receiveDetailsJson().isEmpty());
            account_test::finishReceiveDetailsAt(0);
            QVERIFY(backend.receiveDetailsJson().isEmpty());
        }
        {   // Wallet switch, to a wallet holding the same account id.
            FieldWalletBackend backend;
            openKeyedAccount(backend);
            account_test::state.inventories["/test/vault-b/storage.json"] =
                {account_test::account(keyedId, "public")};
            backend.refreshReceiveDetails(keyedId);
            account_test::finishReceiveDetailsAt(0);
            QCOMPARE(receive(backend).value("state").toString(), QString("funded"));
            backend.refreshReceiveDetails(keyedId);
            backend.switchWallet("ignored", "/test/vault-b/storage.json", {});
            QCOMPARE(backend.accountId(), keyedId);
            QCOMPARE(account_test::state.switches, 1);
            QVERIFY(backend.receiveDetailsJson().isEmpty());
            account_test::finishReceiveDetailsAt(0);
            QVERIFY(backend.receiveDetailsJson().isEmpty());
        }
    }

    static QJsonObject zonePreview(const QString& code) {
        return QJsonObject{
            {"ok", true}, {"code", code}, {"pendingReopen", false},
            {"network", "lez-testnet"}, {"sequencer", "https://testnet.lez.logos.co"},
            {"channelId", QString(64, '4')}, {"genesisHash", QString(64, 'e')},
            {"zoneId", QString(64, 'a')}, {"source", "verified from own node"}};
    }

    void zoneBindingPreviewIsVerifiedBeforeShowing() {
        account_test::state.zonePreviewReply = QString::fromUtf8(
            QJsonDocument(zonePreview("zone_bindable")).toJson(QJsonDocument::Compact));
        FieldWalletBackend backend;
        backend.refreshZoneBinding();
        QVERIFY(backend.zoneBindingError().isEmpty());
        const auto shown = QJsonDocument::fromJson(backend.zoneBindingJson().toUtf8()).object();
        QCOMPARE(shown.value("code").toString(), QString("zone_bindable"));
        QCOMPARE(shown.value("zoneId").toString(), QString(64, 'a'));

        // Any malformed pin field rejects the whole preview.
        const QList<QPair<QString, QJsonValue>> bad = {
            {"zoneId", QString(63, 'a')}, {"zoneId", QString(64, 'A')},
            {"genesisHash", "xyz"}, {"source", ""}, {"code", "zone_verified"},
            {"pendingReopen", "no"}};
        for (const auto& [key, value] : bad) {
            QJsonObject preview = zonePreview("zone_bindable");
            preview[key] = value;
            account_test::state.zonePreviewReply = QString::fromUtf8(
                QJsonDocument(preview).toJson(QJsonDocument::Compact));
            backend.refreshZoneBinding();
            QVERIFY(backend.zoneBindingJson().isEmpty());
            QVERIFY(!backend.zoneBindingError().isEmpty());
        }
    }

    void zoneBindingOnlyBindsTheZoneShown() {
        account_test::state.zonePreviewReply = QString::fromUtf8(
            QJsonDocument(zonePreview("zone_bindable")).toJson(QJsonDocument::Compact));
        account_test::state.zoneBindReply = account_test::encode(
            {{"ok", true}, {"code", "zone_bound"}, {"reopenRequired", true}});
        FieldWalletBackend backend;
        backend.refreshZoneBinding();

        backend.bindWalletZone(QString(64, 'b'));   // not the zone shown
        QCOMPARE(account_test::state.zoneBinds, 0);
        QCOMPARE(backend.zoneBindingResult(), QString("zone_confirmation_stale"));

        backend.bindWalletZone(QString(64, 'a'));
        QCOMPARE(account_test::state.zoneBinds, 1);
        QCOMPARE(account_test::state.lastBoundZone, QString(64, 'a'));
        QCOMPARE(backend.zoneBindingResult(), QString("zone_bound"));

        // Already bound: nothing further can be sent.
        account_test::state.zonePreviewReply = QString::fromUtf8(
            QJsonDocument(zonePreview("zone_already_bound")).toJson(QJsonDocument::Compact));
        backend.refreshZoneBinding();
        backend.bindWalletZone(QString(64, 'a'));
        QCOMPARE(account_test::state.zoneBinds, 1);
    }

    void zoneBindingReportsCoreRefusal() {
        account_test::state.zonePreviewReply = QString::fromUtf8(
            QJsonDocument(zonePreview("zone_bindable")).toJson(QJsonDocument::Compact));
        account_test::state.zoneBindReply = account_test::encode(
            {{"ok", false}, {"code", "wallet_zone_conflict"}});
        FieldWalletBackend backend;
        backend.refreshZoneBinding();
        backend.bindWalletZone(QString(64, 'a'));
        QCOMPARE(backend.zoneBindingResult(), QString("wallet_zone_conflict"));
        QVERIFY(backend.zoneBindingError().isEmpty());
        QVERIFY(!backend.zoneBindingBusy());

        // A lost or unparseable reply is never taken as success.
        account_test::state.zoneBindReply = QStringLiteral("{oops");
        backend.bindWalletZone(QString(64, 'a'));
        QCOMPARE(backend.zoneBindingResult(), QString("zone_binding_unconfirmed"));
    }

    void walletHistoryShowsVerifiedOutcomes() {
        const QString hash(64, 'c');
        QJsonArray requests;
        requests.append(history_test::historyEntry("submitted", hash, true));
        requests.append(history_test::historyEntry("included", hash, false));
        requests.append(history_test::historyEntry("indeterminate", "", false));
        requests.append(history_test::historyEntry("failed", "", false));
        account_test::state.transactionsReply = account_test::encode(
            {{"ok", true}, {"requests", requests}});

        FieldWalletBackend backend;
        backend.refreshWalletTransactions();

        QVERIFY(backend.walletTransactionsError().isEmpty());
        const auto shown = QJsonDocument::fromJson(
            backend.walletTransactionsJson().toUtf8()).array();
        QCOMPARE(shown.size(), 4);
        QCOMPARE(shown[0].toObject().value("outcome").toString(), QString("submitted"));
        QCOMPARE(shown[0].toObject().value("txHash").toString(), hash);
        QCOMPARE(shown[1].toObject().value("outcome").toString(), QString("included"));
        QCOMPARE(shown[2].toObject().value("outcome").toString(), QString("indeterminate"));
        QCOMPARE(shown[0].toObject().value("requestId").toString(), QString("7"));
    }

    void walletHistoryRetriesBusyWithoutDiscardingLastVerifiedRows() {
        auto& st=account_test::state;
        st.transactionsReply=account_test::encode({{"ok",true},{"requests",QJsonArray{
            history_test::historyEntry("included",QString(64,'c'),true)}}});
        FieldWalletBackend backend;
        backend.refreshWalletTransactions();
        const auto prior=backend.walletTransactionsJson();
        st.transactionsReply=account_test::encode({{"ok",false},{"code","operation_in_progress"}});
        backend.refreshWalletTransactions();
        QCOMPARE(backend.walletTransactionsJson(),prior);
        QVERIFY(backend.walletTransactionsError().isEmpty());
        QVERIFY(!backend.walletActivityLoaded());
        st.transactionsReply=account_test::encode({{"ok",true},{"requests",QJsonArray{}}});
        QTRY_VERIFY(backend.walletActivityLoaded());
        QCOMPARE(backend.walletTransactionsJson(),QString("[]"));
        QVERIFY(backend.walletTransactionsError().isEmpty());
    }

    void walletHistoryAttributesExactOwnedAssociatedRecipient() {
        auto& st=account_test::state;
        const QString zone="52a0e23142834d7fd34215a14622015982d3c0b2e5c0252a74addf9bb6671bcb";
        auto preview=zonePreview("zone_already_bound");preview["zoneId"]=zone;
        st.zonePreviewReply=account_test::encode(preview);
        FieldWalletBackend backend;backend.refreshWallet();backend.refreshZoneBinding();
        auto entry=history_test::historyEntry("included",QString(64,'c'),true);
        entry["kind"]="public_program_call_review";entry["moduleName"]="Field Wallet";
        entry["programId"]="d7938095a321baf0b3acfd5837434c0694e32afeb3a948f1725fe3215997d6c9";
        entry["accountId"]=QString(64,'b');entry["destinationAccountId"]="";entry["amountLe16Hex"]="";
        entry["feePayer"]=entry["accountId"];
        entry["tokenAction"]="token_transfer";entry["tokenRoute"]="private_to_public_token_v1";
        entry["tokenActor"]="7a408803dc2fd85af92c94f5d6dfe85eaf760dc042a02932559430bb53521c17";
        entry["tokenDefinition"]="044b4d1cae0af8fc3ab2adf709be6159f40e01bd2ebb04ffd6befb509fc537a8";
        entry["tokenAmountLe16"]="01000000000000000000000000000000";
        auto refresh=[&]{st.transactionsReply=account_test::encode({{"ok",true},{"requests",QJsonArray{entry}}});
            backend.refreshWalletTransactions();return QJsonDocument::fromJson(backend.walletTransactionsJson().toUtf8()).array().at(0).toObject();};
        QCOMPARE(refresh().value("activityAssociatedOwner").toString(),publicId);
        entry["tokenActor"]=QString(64,'c');
        QVERIFY(!refresh().contains("activityAssociatedOwner"));
    }

    void walletHistoryDisplaysProgramCallsFromAnyAppWithoutFakeTransferFields() {
        auto make=[](const QString& app,int request) {
            auto e=history_test::historyEntry("included",QString(64,'c'),true);
            e["requestId"]=request;e["kind"]="public_program_call_review";
            e["moduleName"]=app;e["programId"]=QString(64,'7');
            e["destinationAccountId"]="";e["amountLe16Hex"]="";
            e["feePayer"]=e["accountId"];
            return e;
        };
        auto& st=account_test::state;
        st.transactionsReply=account_test::encode({{"ok",true},{"requests",QJsonArray{make("testimonial",14),make("another_app",15)}}});
        FieldWalletBackend backend;
        backend.refreshWalletTransactions();
        const auto shown=QJsonDocument::fromJson(backend.walletTransactionsJson().toUtf8()).array();
        QCOMPARE(shown.size(),2);
        QCOMPARE(shown[0].toObject().value("moduleName").toString(),QString("testimonial"));
        QCOMPARE(shown[1].toObject().value("moduleName").toString(),QString("another_app"));
        QCOMPARE(shown[0].toObject().value("feePayerId").toString(),QString(64,'a'));
        QVERIFY(shown[0].toObject().value("destinationAccountId").toString().isEmpty());
        QVERIFY(shown[0].toObject().value("amountLe16Hex").toString().isEmpty());
        auto bad=make("testimonial",14);bad["destinationAccountId"]=QString(64,'d');
        st.transactionsReply=account_test::encode({{"ok",true},{"requests",QJsonArray{bad}}});
        backend.refreshWalletTransactions();
        QVERIFY(!backend.walletTransactionsError().isEmpty());
    }

    void walletHistoryGasRequiresMatchedCanonicalEvidence() {
        const QString hash(64,'b');
        const QJsonObject evidence{{"format","field-sequencer-receipt/1"},{"ok",true},{"status","found"},
            {"hash",hash},{"endpoint","https://testnet.lez.logos.co"},
            {"zone","52a0e23142834d7fd34215a14622015982d3c0b2e5c0252a74addf9bb6671bcb"},
            {"success",true},{"charged","3912"},{"refund","0"},{"fee_base","3912"},{"tip","0"},
            {"gas_exec","0"},{"gas_stor","489"},{"block","1"}};
        FieldWalletBackend backend;
        auto load=[&](const QJsonObject& proof,bool claim) {
            auto entry=history_test::historyEntry("applied",hash,false);
            entry["executionReceipt"]=proof;
            QJsonObject receipt{{"position","22"},{"receivingAccount",privateId},{"payerId",publicId},
                {"amountBaseUnits","1000000"},{"status","included"},{"txHash",hash},
                {"actualFee","3912"},{"reportedRefund","0"},{"executionReceipt",proof}};
            account_test::state.transactionsReply=account_test::encode({{"ok",true},
                {"requests",claim?QJsonArray{}:QJsonArray{entry}},
                {"privateReceiptActivity",claim?QJsonArray{receipt}:QJsonArray{}}});
            backend.refreshWalletTransactions();
            auto rows=QJsonDocument::fromJson(backend.walletTransactionsJson().toUtf8()).array();
            return rows.isEmpty()?QJsonObject{}:rows.first().toObject().value("gasUsed").toObject();
        };
        for(bool claim:{false,true}){
            QCOMPARE(load(evidence,claim).value("execution").toString(),QString("0"));
            QCOMPARE(load(evidence,claim).value("storage").toString(),QString("489"));
            for(auto key:{"hash","endpoint","zone","success","gas_exec","gas_stor"}){
                auto bad=evidence;
                bad[key]="18446744073709551616";
                QVERIFY(load(bad,claim).isEmpty());
            }
            auto malformed=evidence;
            malformed["gas_exec"]=0;
            QVERIFY(load(malformed,claim).isEmpty());
        }
    }

    void walletHistoryDisplaysOnlyValidatedPrivateReceipts() {
        auto& st=account_test::state;
        const QJsonObject receipt{{"position","9007199254740993"},{"receivingAccount",privateId},
            {"payerId",publicId},{"amountBaseUnits","1000000"},{"status","included"},
            {"txHash",QString(64,'b')},{"actualFee","5867259"},{"reportedRefund","0"},{"creditKind","fee_refund"}};
        st.transactionsReply=account_test::encode({{"ok",true},{"requests",QJsonArray{}},
            {"privateReceiptActivity",QJsonArray{receipt}}});
        FieldWalletBackend backend;
        backend.refreshWalletTransactions();
        const auto shown=QJsonDocument::fromJson(backend.walletTransactionsJson().toUtf8()).array();
        QCOMPARE(shown.size(),1);
        QCOMPARE(shown[0].toObject().value("kind").toString(),QString("private_receipt"));
        QCOMPARE(shown[0].toObject().value("outcome").toString(),QString("applied"));
        QCOMPARE(shown[0].toObject().value("feePayerId").toString(),publicId);
        QCOMPARE(shown[0].toObject().value("creditKind").toString(),QString("fee_refund"));
        QVERIFY(!shown[0].toObject().value("pollable").toBool());
        auto load=[&](const QJsonObject& row){
            st.transactionsReply=account_test::encode({{"ok",true},{"requests",QJsonArray{}},
                {"privateReceiptActivity",QJsonArray{row}}});
            backend.refreshWalletTransactions();
            return QJsonDocument::fromJson(backend.walletTransactionsJson().toUtf8()).array();
        };
        auto pending=receipt;
        pending["status"]="submitted";
        pending["actualFee"]="";pending["reportedRefund"]="";
        const auto submitted=load(pending);
        QCOMPARE(submitted.size(),1);
        const auto row=submitted.first().toObject();
        QCOMPARE(row.value("outcome").toString(),QString("submitted"));
        QCOMPARE(row.value("requestId").toString(),QString("receipt:9007199254740993"));
        QCOMPARE(row.value("receiptPosition").toString(),QString("9007199254740993"));
        QCOMPARE(row.value("txHash"),pending.value("txHash"));
        QVERIFY(row.value("receiptPollable").toBool());
        QVERIFY(!row.value("pollable").toBool());
        QVERIFY(!row.contains("actualFee")&&!row.contains("reportedRefund")&&!row.contains("gasUsed"));
        for(const auto& replacement:QList<QPair<QString,QJsonValue>>{
            {"actualFee","0"},{"reportedRefund","0"},{"txHash",""},{"txHash",QString(64,'B')},
            {"status","indeterminate"},{"executionReceipt",QJsonObject{}}}){
            auto invalid=pending;invalid[replacement.first]=replacement.second;
            QVERIFY(load(invalid).isEmpty());
            QVERIFY(backend.walletTransactionsError().contains("Private receipt"));
        }
        const auto terminal=load(receipt);QCOMPARE(terminal.size(),1);
        QCOMPARE(terminal.first().toObject().value("requestId"),row.value("requestId"));
        QCOMPARE(terminal.first().toObject().value("outcome").toString(),QString("applied"));
        QVERIFY(!terminal.first().toObject().value("receiptPollable").toBool());
    }

    void walletHistoryValidatesFeeCheckPhaseAndPayer() {
        auto e = history_test::historyEntry("indeterminate", "", false);
        e["initialFeeCheckUnverified"] = true;
        e["feePayer"] = QString(32, '1'); // canonical Base58 zero account
        account_test::state.transactionsReply = account_test::encode(
            {{"ok", true}, {"requests", QJsonArray{e}}});
        FieldWalletBackend backend;
        backend.refreshWalletTransactions();
        QVERIFY(backend.walletTransactionsError().isEmpty());
        const auto entries = QJsonDocument::fromJson(backend.walletTransactionsJson().toUtf8()).array();
        QCOMPARE(entries.size(), 1);
        QVERIFY(entries[0].toObject().value("initialFeeCheckUnverified").toBool());
        QCOMPARE(entries[0].toObject().value("feePayerId").toString(), QString(64, '0'));
        for (const auto& mutation : QList<QJsonObject>{
                QJsonObject{{"initialFeeCheckUnverified", "true"}},
                QJsonObject{{"outcome", "submitted"}},
                QJsonObject{{"txHash", QString(64, 'a')}}}) {
            init();
            auto invalid = e;
            for (auto it = mutation.begin(); it != mutation.end(); ++it)
                invalid[it.key()] = it.value();
            account_test::state.transactionsReply = account_test::encode(
                {{"ok", true}, {"requests", QJsonArray{invalid}}});
            FieldWalletBackend refused;
            refused.refreshWalletTransactions();
            QVERIFY(!refused.walletTransactionsError().isEmpty());
        }
        init();
        e["feePayer"] = "bad";
        account_test::state.transactionsReply = account_test::encode(
            {{"ok", true}, {"requests", QJsonArray{e}}});
        FieldWalletBackend unknown;
        unknown.refreshWalletTransactions();
        QVERIFY(unknown.walletTransactionsError().isEmpty());
        const auto record = QJsonDocument::fromJson(unknown.walletTransactionsJson().toUtf8()).array()[0].toObject();
        QVERIFY(record.value("feePayerScopeUnknown").toBool());
        QVERIFY(!record.contains("feePayerId"));
    }

    // History (Activity, CLI history/poll): an included foreign private send
    // stays pending for its recipient; a deshield to another user's public
    // account needs no recipient action. Inconsistent receipts fail closed.
    void walletHistoryKeepsRecipientReceiptSeparateFromInclusion() {
        const QString hash(64, 'c');
        auto foreign = history_test::historyEntry("included", hash, false);
        foreign["kind"] = "public_to_foreign_private_native_transfer";
        foreign["recipientReceipt"] = QJsonObject{{"recipient", "foreign_private"},
            {"receipt", "pending_recipient_receive"}, {"senderCanConfirmCredit", false},
            {"recipientActionRequired", true}};
        auto deshield = history_test::historyEntry("included", hash, false);
        deshield["kind"] = "private_to_foreign_public_native_transfer";
        deshield["recipientReceipt"] = QJsonObject{{"recipient", "foreign_public"},
            {"receipt", "public_recipient"}, {"senderCanConfirmCredit", false},
            {"recipientActionRequired", false}};
        account_test::state.transactionsReply = account_test::encode(
            {{"ok", true}, {"requests", QJsonArray{foreign, deshield}}});
        FieldWalletBackend backend;
        backend.refreshWalletTransactions();
        QVERIFY(backend.walletTransactionsError().isEmpty());
        const auto shown = QJsonDocument::fromJson(backend.walletTransactionsJson().toUtf8()).array();
        QCOMPARE(shown.size(), 2);
        QCOMPARE(shown[0].toObject().value("outcome").toString(), QString("included"));
        QCOMPARE(shown[0].toObject().value("recipientReceipt").toObject().value("receipt").toString(),
                 QString("pending_recipient_receive"));
        QVERIFY(shown[0].toObject().value("recipientReceipt").toObject()
                    .value("recipientActionRequired").toBool());
        QVERIFY(!shown[1].toObject().value("recipientReceipt").toObject()
                     .value("recipientActionRequired").toBool());

        for (const QJsonObject& receipt : {
                 QJsonObject{{"receipt", "pending_recipient_receive"}, {"senderCanConfirmCredit", true},
                             {"recipientActionRequired", true}},
                 QJsonObject{{"receipt", "pending_recipient_receive"}, {"senderCanConfirmCredit", false},
                             {"recipientActionRequired", false}},
                 QJsonObject{{"receipt", "received"}, {"senderCanConfirmCredit", true},
                             {"recipientActionRequired", false}}}) {
            init();
            auto bad = foreign;
            bad["recipientReceipt"] = receipt;
            account_test::state.transactionsReply = account_test::encode(
                {{"ok", true}, {"requests", QJsonArray{bad}}});
            FieldWalletBackend refused;
            refused.refreshWalletTransactions();
            QVERIFY(!refused.walletTransactionsError().isEmpty());
            QCOMPARE(refused.walletTransactionsJson(), QString("[]"));
        }
    }

    void walletHistoryRejectsMalformedEntriesEntirely() {
        const QString hash(64, 'c');
        const QList<QJsonObject> bad = {
            history_test::historyEntry("succeeded", hash, true),      // unknown label
            history_test::historyEntry("submitted", "xyz", true),      // bad hash
            history_test::historyEntry("submitted", "", true),         // pollable without hash
            [] { auto e = history_test::historyEntry("pending", "", false); e["requestId"] = "7"; return e; }(),
            [] { auto e = history_test::historyEntry("pending", "", false); e["accountId"] = "short"; return e; }(),
            [] { auto e = history_test::historyEntry("pending", "", false); e["amountLe16Hex"] = "01"; return e; }(),
        };
        for (const QJsonObject& entry : bad) {
            init();
            QJsonArray requests;
            requests.append(history_test::historyEntry("pending", "", false));
            requests.append(entry);
            account_test::state.transactionsReply = account_test::encode(
                {{"ok", true}, {"requests", requests}});
            FieldWalletBackend backend;
            backend.refreshWalletTransactions();
            QCOMPARE(backend.walletTransactionsJson(), QString("[]"));
            QVERIFY(!backend.walletTransactionsError().isEmpty());
        }
    }

    void walletPollRefreshesHistoryAndNeverRunsTwice() {
        FieldWalletBackend backend;
        backend.pollWalletTransaction(7);
        backend.pollWalletTransaction(7);
        QCOMPARE(account_test::state.polls, 1);
        QVERIFY(backend.walletPollBusy());
        QCOMPARE(account_test::state.transactionLists, 0);

        account_test::state.pendingPoll();
        QVERIFY(!backend.walletPollBusy());
        QCOMPARE(account_test::state.transactionLists, 1);
    }

    void walletPollAppliedRefreshesAssetsAndHistory() {
        FieldWalletBackend backend;
        backend.refreshWallet();
        auto& st=account_test::state;
        QCOMPARE(backend.accountKind(),QString("public"));
        const auto before=st.transactionLists;
        st.pollReply=account_test::encode({{"ok",true},{"requestId",7},{"status","included"},{"receiptOutcome","applied"}});
        st.balanceReply=account_test::encode({{"ok",true},{"accountId",publicId},{"accountKind","public"},{"balance","17"}});
        backend.pollWalletTransaction(7);
        st.pendingPoll();
        QCOMPARE(backend.balanceRaw(),QString("17"));
        QCOMPARE(st.transactionLists,before+1);
        QVERIFY(backend.walletActivityLoaded());
    }

    void nativeSendPreparationSucceeds() {
        FieldWalletBackend backend;
        backend.refreshWallet();

        const QString recipient(64, 'd');

        backend.prepareWalletSend(publicId, recipient, "256");

        QVERIFY(backend.sendBusy());
        QCOMPARE(account_test::state.sendPrepares, 1);
        QCOMPARE(account_test::state.sendAmount,
                 QString("00010000000000000000000000000000"));

        account_test::finishSendPrepare();

        QCOMPARE(account_test::state.sendStatusQueries, 1);
        QVERIFY(backend.sendBusy());

        account_test::finishSendStatus();

        QVERIFY(!backend.sendBusy());
        QVERIFY(backend.sendError().isEmpty());

        const auto verified = QJsonDocument::fromJson(
            backend.sendPreparedJson().toUtf8()).object();

        QCOMPARE(verified.value("requestId").toString(), QString("42"));
        QCOMPARE(verified.value("accountId").toString(), publicId);
        QCOMPARE(verified.value("destinationAccountId").toString(), recipient);
        QCOMPARE(verified.value("status").toString(), QString("pending"));
        QCOMPARE(verified.value("signingSource").toString(), QString("software"));
    }

    void nativeSendRejectsDuplicatePreparation() {
        FieldWalletBackend backend;
        backend.refreshWallet();

        const QString recipient(64, 'd');

        backend.prepareWalletSend(publicId, recipient, "1");
        backend.prepareWalletSend(publicId, recipient, "1");

        QCOMPARE(account_test::state.sendPrepares, 1);

        account_test::finishSendPrepare();
        account_test::finishSendStatus();

        backend.prepareWalletSend(publicId, recipient, "1");

        QCOMPARE(account_test::state.sendPrepares, 1);
        QVERIFY(!backend.sendError().isEmpty());
    }

    void nativeSendRejectsMismatchedRequestId() {
        FieldWalletBackend backend;
        backend.refreshWallet();

        account_test::state.sendStatusReply = account_test::encode({
            {"ok", true},
            {"requestId", 999},
            {"accountId", publicId},
            {"destinationAccountId", QString(64, 'd')},
            {"amountLe16Hex", "01000000000000000000000000000000"},
            {"signingSource", "software"},
            {"status", "pending"}
        });

        backend.prepareWalletSend(publicId, QString(64, 'd'), "1");

        account_test::finishSendPrepare();
        account_test::finishSendStatus();

        QVERIFY(!backend.sendError().isEmpty());
        QVERIFY(backend.sendPreparedJson().isEmpty());
    }

    void nativeSendIgnoresStaleAccountCallback() {
        FieldWalletBackend backend;
        backend.refreshWallet();

        backend.prepareWalletSend(publicId, QString(64, 'd'), "1");

        QVERIFY(backend.sendBusy());

        // Switching accounts invalidates the pending generation.
        account_test::state.inventories[account_test::state.storage]
            .append(account_test::account(privateId, "private"));

        backend.refreshWallet();
        backend.selectAccount(privateId);

        QVERIFY(!backend.sendBusy());

        account_test::finishSendPrepare();

        QCOMPARE(account_test::state.sendStatusQueries, 0);
        QVERIFY(backend.sendPreparedJson().isEmpty());
        QCOMPARE(backend.accountId(), privateId);
    }

    void nativeSendAllowsRetryAfterFailure() {
        FieldWalletBackend backend;
        backend.refreshWallet();

        account_test::state.sendPrepareTransportFailure = true;

        backend.prepareWalletSend(publicId, QString(64, 'd'), "1");
        account_test::finishSendPrepare();

        QVERIFY(!backend.sendBusy());
        QVERIFY(!backend.sendError().isEmpty());

        account_test::state.sendPrepareTransportFailure = false;

        backend.prepareWalletSend(publicId, QString(64, 'd'), "1");

        QCOMPARE(account_test::state.sendPrepares, 2);

        account_test::finishSendPrepare();
        account_test::finishSendStatus();

        QVERIFY(backend.sendError().isEmpty());
        QVERIFY(!backend.sendPreparedJson().isEmpty());
    }

    void nativeSendRejectsKeycardSigningSource() {
        FieldWalletBackend backend;
        backend.refreshWallet();

        account_test::state.sendStatusReply = account_test::encode({
            {"ok", true},
            {"requestId", 42},
            {"accountId", publicId},
            {"destinationAccountId", QString(64, 'd')},
            {"amountLe16Hex", "01000000000000000000000000000000"},
            {"signingSource", "keycard"},
            {"status", "pending"}
        });

        backend.prepareWalletSend(publicId, QString(64, 'd'), "1");

        account_test::finishSendPrepare();
        account_test::finishSendStatus();

        QVERIFY(!backend.sendError().isEmpty());
        QVERIFY(backend.sendPreparedJson().isEmpty());
    }

    void createsPrivateAlongsideExistingPublicAndSelectsIt() {
        FieldWalletBackend backend;
        backend.refreshWallet();
        QCOMPARE(backend.accountId(), publicId);
        QVERIFY(backend.accountsLoaded());
        backend.createPrivateAccount();
        QVERIFY(backend.accountBusy());
        backend.createPrivateAccount();
        QCOMPARE(account_test::state.creates, 1);
        backend.switchWallet("ignored", "/test/vault-b/storage.json", {});
        QCOMPARE(account_test::state.switches, 0);
        account_test::finish();
        QVERIFY(!backend.accountBusy());
        QCOMPARE(backend.accountId(), privateId);
        QCOMPARE(backend.accountKind(), QString("private"));
        QCOMPARE(backend.balanceRaw(), QString("22"));
        QCOMPARE(account_test::state.balanceAccount, privateId);
        QCOMPARE(QJsonDocument::fromJson(backend.accountsJson().toUtf8()).array().size(), 2);
        backend.selectAccount(publicId);
        QCOMPARE(backend.accountId(), publicId);
        QCOMPARE(backend.balanceRaw(), QString("11"));
        backend.selectAccount(privateId);
        backend.refreshWallet();
        QCOMPARE(backend.accountId(), privateId);
    }
    void selectionSurvivesBackendRecreationAndWalletSwitching() {
        account_test::state.inventories[account_test::state.storage].append(account_test::account(privateId, "private"));
        {
            FieldWalletBackend backend;
            backend.refreshWallet();
            backend.selectAccount(privateId);
            backend.switchWallet("ignored", "/test/vault-b/storage.json", {});
            QCOMPARE(backend.accountId(), otherId);
            backend.switchWallet("ignored", "/test/vault-a/storage.json", {});
            QCOMPARE(backend.accountId(), privateId);
        }
        FieldWalletBackend reopened;
        reopened.refreshWallet();
        QCOMPARE(reopened.accountId(), privateId);
        QCOMPARE(reopened.accountKind(), QString("private"));
    }
    void unlockPasswordReachesOpenAndSwitchCalls() {
        FieldWalletBackend backend;
        backend.openWallet("ignored", "/test/vault-a/storage.json",
                           "test-unlock-phrase");
        QVERIFY(account_test::state.openPasswordForwarded);
        backend.switchWallet("ignored", "/test/vault-b/storage.json",
                             "test-unlock-phrase");
        QVERIFY(account_test::state.switchPasswordForwarded);
    }
    void openAttemptPublishesOneOutcomePerAttempt() {
        auto& st = account_test::state;
        auto outcome = [](FieldWalletBackend& b) {
            return QJsonDocument::fromJson(b.walletOpenOutcome().toUtf8()).object();
        };
        FieldWalletBackend backend;
        QSignalSpy spy(&backend, &FieldWalletBackend::walletOpenOutcomeChanged);

        // Two failures with the same code are still two distinct outcomes,
        // each carrying its own attempt id; walletError is already set when
        // the outcome arrives.
        st.statusReply = account_test::encode({{"ok", false}, {"code", "wallet_open_failed"}});
        backend.openWalletAttempt("a1", "ignored", "/test/vault-a/storage.json", "wrong");
        QCOMPARE(spy.count(), 1);
        QCOMPARE(outcome(backend).value("attempt").toString(), QString("a1"));
        QCOMPARE(outcome(backend).value("ok").toBool(), false);
        QCOMPARE(outcome(backend).value("code").toString(), QString("wallet_open_failed"));
        QVERIFY(backend.walletError().contains("wallet_open_failed"));
        backend.openWalletAttempt("a2", "ignored", "/test/vault-a/storage.json", "wrong");
        QCOMPARE(spy.count(), 2);
        QCOMPARE(outcome(backend).value("attempt").toString(), QString("a2"));
        QCOMPARE(outcome(backend).value("code").toString(), QString("wallet_open_failed"));

        // Success: the wallet is open before the outcome is published.
        st.statusReply.clear();
        QObject::connect(&backend, &FieldWalletBackend::walletOpenOutcomeChanged, &backend, [&]() {
            QCOMPARE(backend.walletState(), QString("open"));
        });
        backend.openWalletAttempt("a3", "ignored", "/test/vault-a/storage.json", "test-unlock-phrase");
        QVERIFY(st.openPasswordForwarded);
        QCOMPARE(spy.count(), 3);
        QCOMPARE(outcome(backend).value("attempt").toString(), QString("a3"));
        QCOMPARE(outcome(backend).value("ok").toBool(), true);
        QCOMPARE(outcome(backend).value("code").toString(), QString());
        QVERIFY(backend.walletError().isEmpty());
        // The outcome never carries the password or the wallet path.
        QVERIFY(!backend.walletOpenOutcome().contains("test-unlock-phrase"));
        QVERIFY(!backend.walletOpenOutcome().contains("/test/"));
    }
    void plainOpenDoesNotPublishAnAttemptOutcome() {
        FieldWalletBackend backend;
        backend.openWallet("ignored", "/test/vault-a/storage.json", "test-unlock-phrase");
        QVERIFY(backend.walletOpenOutcome().isEmpty());
    }
    void accountNamesPersistAndStayScopedToTheirWallet() {
        account_test::state.inventories[account_test::state.storage].append(account_test::account(privateId, "private"));
        // Even the same account ID in another vault must have independent metadata.
        account_test::state.inventories["/test/vault-b/storage.json"] = {account_test::account(privateId, "private")};
        {
            FieldWalletBackend backend;
            backend.refreshWallet();
            backend.renameAccount(privateId, "Private savings");
            auto accounts = QJsonDocument::fromJson(backend.accountsJson().toUtf8()).array();
            QCOMPARE(accounts.at(1).toObject().value("name").toString(), QString("Private savings"));
            backend.switchWallet("ignored", "/test/vault-b/storage.json", {});
            accounts = QJsonDocument::fromJson(backend.accountsJson().toUtf8()).array();
            QCOMPARE(accounts.first().toObject().value("name").toString(), QString("Private account 1"));
            backend.renameAccount(privateId, "Separate wallet");
            backend.switchWallet("ignored", "/test/vault-a/storage.json", {});
        }
        FieldWalletBackend reopened;
        reopened.refreshWallet();
        const auto accounts = QJsonDocument::fromJson(reopened.accountsJson().toUtf8()).array();
        QCOMPARE(accounts.at(1).toObject().value("name").toString(), QString("Private savings"));
    }
    static QJsonArray savedWallets(const FieldWalletBackend& backend) {
        return QJsonDocument::fromJson(backend.savedWalletsJson().toUtf8()).array();
    }
    static QJsonObject walletById(const QJsonArray& wallets, const QString& id) {
        for (const auto& value : wallets)
            if (value.toObject().value("walletId").toString() == id)
                return value.toObject();
        return {};
    }
    static QString savedWalletsReply(bool withKinds) {
        QJsonObject shared{{"id", "default"}, {"name", "LEZ Wallet"},
            {"configPath", "/test/vault-a/config.json"}, {"storagePath", "/test/vault-a/storage.json"}};
        QJsonObject named{{"id", "trip"}, {"name", "trip"},
            {"configPath", "/test/wallets/trip/config.json"}, {"storagePath", "/test/wallets/trip/storage.json"}};
        if (withKinds) {
            shared["kind"] = "shared_default";
            named["kind"] = "named";
        }
        return account_test::encode({{"ok", true}, {"sharedWalletState", "available"},
                                     {"wallets", QJsonArray{shared, named}}});
    }
    void discoveryDistinguishesEmptyInventoryFromFailure() {
        auto& st = account_test::state;
        FieldWalletBackend backend;

        backend.refreshWallet();
        QCOMPARE(backend.walletDiscoveryState(), QString("ready"));
        QCOMPARE(backend.sharedWalletState(), QString("absent"));
        QVERIFY(savedWallets(backend).isEmpty());

        const QStringList invalidReplies = {
            QStringLiteral("invalid JSON"),
            QStringLiteral(R"({"ok":false})"),
            QStringLiteral(R"({"ok":true,"wallets":[]})"),
            QStringLiteral(R"({"ok":true,"sharedWalletState":"absent"})"),
            QStringLiteral(R"({"ok":true,"sharedWalletState":"unknown","wallets":[]})")
        };
        for (const auto& reply : invalidReplies) {
            st.savedWalletsReply = reply;
            backend.refreshWallet();
            QCOMPARE(backend.walletDiscoveryState(), QString("error"));
            QCOMPARE(backend.sharedWalletState(), QString("error"));
            QVERIFY(savedWallets(backend).isEmpty());
        }

        st.savedWalletsReply.clear();
        backend.refreshWallet();
        QCOMPARE(backend.walletDiscoveryState(), QString("ready"));
        QCOMPARE(backend.sharedWalletState(), QString("absent"));
    }

    void discoveryRejectsContradictoryInventory() {
        auto& st = account_test::state;
        FieldWalletBackend backend;
        const QStringList replies = {
            QStringLiteral(R"({"ok":true,"sharedWalletState":"available","wallets":[]})"),
            QStringLiteral(R"({"ok":true,"sharedWalletState":"absent","wallets":[null]})"),
            QStringLiteral(R"({"ok":true,"sharedWalletState":"absent","wallets":[{"id":"default","configPath":"/c","storagePath":"/s"}]})"),
            QStringLiteral(R"({"ok":true,"sharedWalletState":"absent","wallets":[{"id":"a","configPath":"rel/c","storagePath":"/s"}]})"),
            QStringLiteral(R"({"ok":true,"sharedWalletState":"absent","wallets":[{"id":"a","configPath":"/a/c","storagePath":"/s"},{"id":"b","configPath":"/b/c","storagePath":"/s"}]})"),
            QStringLiteral(R"({"ok":true,"sharedWalletState":"absent","wallets":[{"id":"trip","kind":"shared_default","configPath":"/c","storagePath":"/s"}]})")
        };
        for (const auto& reply : replies) {
            st.savedWalletsReply = reply;
            backend.refreshWallet();
            QCOMPARE(backend.walletDiscoveryState(), QString("error"));
            QCOMPARE(backend.sharedWalletState(), QString("error"));
            QVERIFY(savedWallets(backend).isEmpty());
        }
    }

    void discoveryReportsIncompleteSharedStorage() {
        account_test::state.savedWalletsReply =
            QStringLiteral(R"({"ok":true,"sharedWalletState":"incomplete","wallets":[]})");
        FieldWalletBackend backend;
        backend.refreshWallet();
        QCOMPARE(backend.walletDiscoveryState(), QString("ready"));
        QCOMPARE(backend.sharedWalletState(), QString("incomplete"));
    }

    void discoveryFailureDropsTheEarlierListAndAnyIdentity() {
        // A failed refresh never leaves an earlier wallet list (or anything
        // account-related) on screen.
        auto& st = account_test::state;
        QJsonObject shared{{"id", "default"}, {"kind", "shared_default"},
            {"configPath", "/test/vault-a/config.json"}, {"storagePath", "/test/vault-a/storage.json"},
            {"accountId", publicId}, {"accountKind", "public"}};
        st.savedWalletsReply = account_test::encode(
            {{"ok", true}, {"sharedWalletState", "available"}, {"wallets", QJsonArray{shared}}});
        FieldWalletBackend backend;
        backend.refreshWallet();
        QCOMPARE(savedWallets(backend).size(), 1);
        verifyNoAccountIdentity(backend, {publicId});
        st.savedWalletsReply = QStringLiteral(R"({"ok":false,"code":"wallet_directory_read_failed"})");
        backend.refreshWallet();
        QCOMPARE(backend.walletDiscoveryState(), QString("error"));
        QVERIFY(savedWallets(backend).isEmpty());
        QVERIFY(!backend.savedWalletsJson().contains(publicId));
        verifyNoAccountIdentity(backend, {publicId});
    }

    void onboardingPreferenceRequiresSuccessfulOpen() {
        auto& st = account_test::state;
        QJsonObject wallet{{"id", "default"}, {"kind", "shared_default"}, {"name", "LEZ Wallet"},
            {"configPath", "/test/vault-a/config.json"}, {"storagePath", "/test/vault-a/storage.json"},
            {"recoveryPending", false}};
        const auto inventory = [&] {
            return account_test::encode({{"ok", true}, {"sharedWalletState", "available"},
                                         {"wallets", QJsonArray{wallet}}});
        };
        st.savedWalletsReply = inventory();
        st.statusReply = account_test::encode({{"ok", true}, {"state", "configured"},
            {"configPath", wallet.value("configPath")}, {"storagePath", wallet.value("storagePath")}});

        FieldWalletBackend backend;
        backend.refreshWallet();
        QVERIFY(backend.preferredWalletKey().isEmpty());
        const QString key = savedWallets(backend).first().toObject().value("walletKey").toString();
        QCOMPARE(key.size(), 64);

        // A failed unlock records nothing.
        st.statusReply = account_test::encode({{"ok", false}, {"code", "wallet_open_failed"}});
        backend.openWallet("/test/vault-a/config.json", "/test/vault-a/storage.json", "wrong");
        QVERIFY(backend.preferredWalletKey().isEmpty());

        // A pending recovery backup does not complete onboarding.
        st.statusReply = account_test::encode({{"ok", true}, {"state", "open"},
            {"configPath", wallet.value("configPath")}, {"storagePath", wallet.value("storagePath")},
            {"syncComplete", true}});
        wallet["recoveryPending"] = true;
        st.savedWalletsReply = inventory();
        backend.openWallet("/test/vault-a/config.json", "/test/vault-a/storage.json", "test-unlock-phrase");
        QVERIFY(backend.preferredWalletKey().isEmpty());

        wallet["recoveryPending"] = false;
        st.savedWalletsReply = inventory();
        backend.openWallet("/test/vault-a/config.json", "/test/vault-a/storage.json", "test-unlock-phrase");
        QCOMPARE(backend.preferredWalletKey(), key);

        // Kept across a restart of this profile...
        st.statusReply = account_test::encode({{"ok", true}, {"state", "configured"},
            {"configPath", wallet.value("configPath")}, {"storagePath", wallet.value("storagePath")}});
        FieldWalletBackend restarted;
        restarted.refreshWallet();
        QCOMPARE(restarted.preferredWalletKey(), key);
        // ...and through a failed unlock.
        st.statusReply = account_test::encode({{"ok", false}, {"code", "wallet_open_failed"}});
        restarted.openWallet("/test/vault-a/config.json", "/test/vault-a/storage.json", "wrong");
        QCOMPARE(restarted.preferredWalletKey(), key);
        // Failed discovery hides it.
        st.savedWalletsReply = QStringLiteral(R"({"ok":false})");
        restarted.refreshWallet();
        QVERIFY(restarted.preferredWalletKey().isEmpty());

        // Another profile never inherits it.
        st.displayFile = settingsDir.filePath("profile-b/display-metadata.ini");
        st.savedWalletsReply = inventory();
        FieldWalletBackend otherProfile;
        otherProfile.refreshWallet();
        QVERIFY(otherProfile.preferredWalletKey().isEmpty());
    }

    void confirmingABackupWithoutAnOpenWalletRecordsNothing() {
        auto& st = account_test::state;
        QJsonObject wallet{{"id", "default"}, {"kind", "shared_default"},
            {"configPath", "/test/vault-a/config.json"}, {"storagePath", "/test/vault-a/storage.json"},
            {"recoveryPending", false}};
        st.savedWalletsReply = account_test::encode({{"ok", true}, {"sharedWalletState", "available"},
                                                     {"wallets", QJsonArray{wallet}}});
        st.statusReply = account_test::encode({{"ok", true}, {"state", "configured"},
            {"configPath", wallet.value("configPath")}, {"storagePath", wallet.value("storagePath")}});
        FieldWalletBackend backend;
        backend.refreshWallet();
        QCOMPARE(backend.walletDiscoveryState(), QString("ready"));
        backend.clearRecoveryPhrase();
        QVERIFY(backend.preferredWalletKey().isEmpty());
        QSettings profile(st.displayFile, QSettings::IniFormat);
        QVERIFY(!profile.contains("onboarding/preferredWalletKey"));
    }

    void walletSwitchMovesThePreferenceAndCarriesNoAccountData() {
        auto& st = account_test::state;
        QJsonObject a{{"id", "default"}, {"kind", "shared_default"},
            {"configPath", "/test/vault-a/config.json"}, {"storagePath", "/test/vault-a/storage.json"},
            {"recoveryPending", false}, {"accountId", publicId}};
        QJsonObject b{{"id", "trip"}, {"kind", "named"},
            {"configPath", "/test/vault-b/config.json"}, {"storagePath", "/test/vault-b/storage.json"},
            {"recoveryPending", false}, {"accountId", otherId}};
        st.savedWalletsReply = account_test::encode({{"ok", true}, {"sharedWalletState", "available"},
                                                     {"wallets", QJsonArray{a, b}}});
        st.statusReply = account_test::encode({{"ok", true}, {"state", "open"},
            {"configPath", a.value("configPath")}, {"storagePath", a.value("storagePath")},
            {"syncComplete", true}});
        FieldWalletBackend backend;
        backend.openWallet("/test/vault-a/config.json", "/test/vault-a/storage.json", "test-unlock-phrase");
        const auto keyOf = [&](const QString& id) {
            return walletById(savedWallets(backend), id).value("walletKey").toString();
        };
        QCOMPARE(backend.preferredWalletKey(), keyOf("default"));

        st.statusReply = account_test::encode({{"ok", true}, {"state", "open"},
            {"configPath", b.value("configPath")}, {"storagePath", b.value("storagePath")},
            {"syncComplete", true}});
        backend.switchWallet("/test/vault-b/config.json", "/test/vault-b/storage.json", "test-unlock-phrase");
        QTRY_COMPARE(backend.storagePath(), QString("/test/vault-b/storage.json"));
        QTRY_COMPARE(backend.preferredWalletKey(), keyOf("trip"));
        // The preference is a hash of a storage path, never an account, and
        // neither wallet's account appears in the list or the key.
        for (const QString& id : {publicId, otherId}) {
            QVERIFY(!backend.savedWalletsJson().contains(id));
            QVERIFY(backend.preferredWalletKey() != id);
        }
        // Written to this profile's display file only.
        QSettings profileA(st.displayFile, QSettings::IniFormat);
        QCOMPARE(profileA.value("onboarding/preferredWalletKey").toString(), keyOf("trip"));
        QVERIFY(!QFile::exists(settingsDir.filePath("profile-b/display-metadata.ini")));
    }

    void sharedDefaultWalletIsDistinguishedFromNamedWallets() {
        // The default LEZ wallet may have been created by any LEZ app, the
        // official LEZ Wallet included; Field's named wallets are its own.
        account_test::state.savedWalletsReply = savedWalletsReply(true);
        FieldWalletBackend backend;
        backend.refreshWallet();
        const auto wallets = savedWallets(backend);
        const auto shared = walletById(wallets, "default");
        const auto named = walletById(wallets, "trip");
        QCOMPARE(shared.value("shared").toBool(false), true);
        QCOMPARE(shared.value("name").toString(), QString("LEZ Wallet"));
        QCOMPARE(shared.value("storagePath").toString(), QString("/test/vault-a/storage.json"));
        QCOMPARE(named.value("shared").toBool(true), false);
        QCOMPARE(named.value("name").toString(), QString("trip"));

        // A core without the marker: only the "default" id is the shared wallet.
        account_test::state.savedWalletsReply = savedWalletsReply(false);
        FieldWalletBackend older;
        older.refreshWallet();
        QCOMPARE(walletById(savedWallets(older), "default").value("shared").toBool(false), true);
        QCOMPARE(walletById(savedWallets(older), "trip").value("shared").toBool(true), false);
    }
    // The wallet list is shown before unlock and for wallets that are not
    // open: it never carries an account identity, whatever was remembered
    // or sent. Synthetic fixtures only.
    static void verifyNoAccountIdentity(const FieldWalletBackend& backend,
                                        const QStringList& ids) {
        const QString raw = backend.savedWalletsJson();
        for (const auto& value : savedWallets(backend)) {
            QVERIFY(!value.toObject().contains("accountId"));
            QVERIFY(!value.toObject().contains("accountKind"));
        }
        for (const QString& id : ids) {
            QVERIFY(!raw.contains(id, Qt::CaseInsensitive));
            QVERIFY(!raw.contains(id.left(16), Qt::CaseInsensitive));
        }
    }
    void savedWalletListNeverCarriesCachedAccountAddresses() {
        auto& st = account_test::state;
        const QString tripStorage = "/test/wallets/trip/storage.json";
        st.savedWalletsReply = savedWalletsReply(true);
        st.inventories[st.storage] = {account_test::account(publicId, "public"),
                                      account_test::account(privateId, "private")};
        st.inventories[tripStorage] = {account_test::account(otherId, "public")};

        {   // Use both wallets so each remembers a selected account.
            FieldWalletBackend backend;
            backend.refreshWallet();
            backend.selectAccount(privateId);
            QCOMPARE(backend.accountId(), privateId);
            verifyNoAccountIdentity(backend, {publicId, privateId, otherId});
            backend.switchWallet("ignored", tripStorage, "test-unlock-phrase");
            QCOMPARE(backend.accountId(), otherId);
            // The previously selected wallet's account is not listed.
            verifyNoAccountIdentity(backend, {publicId, privateId, otherId});
        }
        QVERIFY(QFileInfo::exists(st.displayFile));

        {   // Restart with every wallet locked.
            st.statusReply = account_test::encode({{"ok", true}, {"state", "configured"},
                {"configPath", "/test/vault-a/config.json"}, {"storagePath", st.storage}});
            FieldWalletBackend locked;
            locked.refreshWallet();
            QCOMPARE(locked.walletState(), QString("configured"));
            QVERIFY(locked.accountId().isEmpty());
            QCOMPARE(locked.accountsJson(), QString("[]"));
            QVERIFY(locked.balanceRaw().isEmpty());
            QCOMPARE(savedWallets(locked).size(), 2);
            QCOMPARE(walletById(savedWallets(locked), "default").value("name").toString(),
                     QString("LEZ Wallet"));
            QCOMPARE(walletById(savedWallets(locked), "trip").value("storagePath").toString(),
                     tripStorage);
            verifyNoAccountIdentity(locked, {publicId, privateId, otherId});

            // Failed unlock: nothing about either wallet's accounts appears.
            st.statusReply = account_test::encode({{"ok", false}, {"code", "wallet_open_failed"}});
            locked.openWalletAttempt("bad", "ignored", st.storage, "wrong");
            QVERIFY(locked.accountId().isEmpty());
            QCOMPARE(locked.accountsJson(), QString("[]"));
            verifyNoAccountIdentity(locked, {publicId, privateId, otherId});

            // Successful unlock of the right wallet: its remembered account
            // and normal details come back.
            st.statusReply.clear();
            st.storage = "/test/vault-a/storage.json";
            locked.openWalletAttempt("good", "ignored", st.storage, "test-unlock-phrase");
            QCOMPARE(locked.walletState(), QString("open"));
            QCOMPARE(locked.accountId(), privateId);
            QCOMPARE(locked.accountKind(), QString("private"));
            QCOMPARE(QJsonDocument::fromJson(locked.accountsJson().toUtf8()).array().size(), 2);
            QVERIFY(!locked.balanceRaw().isEmpty());
            verifyNoAccountIdentity(locked, {publicId, privateId, otherId});
        }
    }
    void savedWalletListDropsAccountFieldsSentByTheCore() {
        // Even a core that lists account identities cannot put them here.
        QJsonObject shared{{"id", "default"}, {"kind", "shared_default"},
            {"configPath", "/test/vault-a/config.json"}, {"storagePath", "/test/vault-a/storage.json"},
            {"accountId", publicId}, {"accountKind", "public"}};
        account_test::state.savedWalletsReply =
            account_test::encode({{"ok", true}, {"sharedWalletState", "available"},
                                  {"wallets", QJsonArray{shared}}});
        account_test::state.statusReply = account_test::encode({{"ok", true}, {"state", "configured"},
            {"configPath", "/test/vault-a/config.json"}, {"storagePath", "/test/vault-a/storage.json"}});
        FieldWalletBackend backend;
        backend.refreshWallet();
        QCOMPARE(savedWallets(backend).size(), 1);
        verifyNoAccountIdentity(backend, {publicId});
    }
    void userWalletLabelsAreKeptForSharedAndNamedWallets() {
        account_test::state.savedWalletsReply = savedWalletsReply(true);
        FieldWalletBackend backend;
        backend.refreshWallet();
        backend.renameWallet("/test/vault-a/storage.json", "Everyday");
        backend.renameWallet("/test/wallets/trip/storage.json", "Travel");
        auto wallets = savedWallets(backend);
        QCOMPARE(walletById(wallets, "default").value("name").toString(), QString("Everyday"));
        QCOMPARE(walletById(wallets, "default").value("shared").toBool(false), true);
        QCOMPARE(walletById(wallets, "trip").value("name").toString(), QString("Travel"));
        // The old internal label is never shown as a name.
        backend.renameWallet("/test/vault-a/storage.json", "default");
        QCOMPARE(walletById(savedWallets(backend), "default").value("name").toString(), QString("LEZ Wallet"));
        QVERIFY(QSettings().allKeys().filter("walletDisplay/").isEmpty());
    }
    void displayMetadataPersistsAcrossRestartsOfTheSameProfile() {
        auto& st = account_test::state;
        st.savedWalletsReply = savedWalletsReply(true);
        st.inventories[st.storage] = {account_test::account(publicId, "public"),
                                      account_test::account(privateId, "private")};
        {
            FieldWalletBackend backend;
            backend.refreshWallet();
            backend.renameWallet(st.storage, "Everyday");
            backend.renameAccount(privateId, "Savings");
            backend.selectAccount(privateId);
        }
        FieldWalletBackend restarted;
        restarted.refreshWallet();
        QCOMPARE(walletById(savedWallets(restarted), "default").value("name").toString(), QString("Everyday"));
        const auto accounts = QJsonDocument::fromJson(restarted.accountsJson().toUtf8()).array();
        QCOMPARE(accounts.at(1).toObject().value("name").toString(), QString("Savings"));
        QCOMPARE(restarted.accountId(), privateId);
        QVERIFY(QFileInfo::exists(st.displayFile));
        QVERIFY(QSettings().allKeys().filter("walletDisplay/").isEmpty());
    }
    void displayMetadataIsIsolatedBetweenProfiles() {
        auto& st = account_test::state;
        st.savedWalletsReply = savedWalletsReply(true);
        st.inventories[st.storage] = {account_test::account(publicId, "public"),
                                      account_test::account(privateId, "private")};
        {
            FieldWalletBackend profileA;
            profileA.refreshWallet();
            profileA.renameWallet(st.storage, "Profile A wallet");
            profileA.renameAccount(publicId, "Profile A account");
            profileA.selectAccount(privateId);
        }
        // The same wallet files opened from another profile.
        const QString fileA = st.displayFile;
        st.displayFile = settingsDir.filePath("profile-b/display-metadata.ini");
        FieldWalletBackend profileB;
        profileB.refreshWallet();
        QCOMPARE(walletById(savedWallets(profileB), "default").value("name").toString(), QString("LEZ Wallet"));
        const auto accounts = QJsonDocument::fromJson(profileB.accountsJson().toUtf8()).array();
        QCOMPARE(accounts.at(0).toObject().value("name").toString(), QString("Public account 1"));
        QCOMPARE(profileB.accountId(), publicId);   // profile A's selection is not shared
        QVERIFY(QSettings(fileA, QSettings::IniFormat).allKeys().filter("walletDisplay/").size() >= 3);
        QVERIFY(QSettings().allKeys().filter("walletDisplay/").isEmpty());
    }
    void displaySettingsFileOverrideTakesPrecedence() {
        // FIELD_WALLET_SETTINGS_FILE (disposable test profiles) wins over the
        // profile location; neither ever writes the host's shared settings.
        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        const QString file = dir.filePath("field-display.ini");
        qputenv("FIELD_WALLET_SETTINGS_FILE", file.toUtf8());
        {
            FieldWalletBackend backend;
            backend.refreshWallet();
            backend.renameWallet(account_test::state.storage, "Disposable");
            backend.renameAccount(publicId, "Disposable account");
        }
        qunsetenv("FIELD_WALLET_SETTINGS_FILE");
        const QStringList redirected =
            QSettings(file, QSettings::IniFormat).allKeys().filter("walletDisplay/");
        QVERIFY(redirected.size() >= 3);   // display name, account name, selection
        QVERIFY(!QFileInfo::exists(account_test::state.displayFile));
        QCOMPARE(account_test::state.displayLocationCalls, 0);

        // Unset: the profile-local file, never the host's settings.
        {
            FieldWalletBackend backend;
            backend.renameWallet(account_test::state.storage, "Profile");
        }
        QVERIFY(!QSettings(account_test::state.displayFile, QSettings::IniFormat)
                     .allKeys().filter("walletDisplay/").isEmpty());
        QCOMPARE(QSettings(file, QSettings::IniFormat).allKeys().filter("walletDisplay/"), redirected);
        QVERIFY(QSettings().allKeys().filter("walletDisplay/").isEmpty());
    }
    void unavailableDisplayMetadataIsNeverStoredElsewhere() {
        auto& st = account_test::state;
        st.savedWalletsReply = savedWalletsReply(true);
        const QStringList refusals = {
            QStringLiteral("{\"ok\":false,\"code\":\"another_instance_running\"}"),
            QStringLiteral("{\"ok\":false,\"code\":\"approval_not_authorized\"}"),
            QStringLiteral("{\"ok\":true,\"path\":\"relative/display-metadata.ini\"}"),
            QStringLiteral("not json"),
        };
        for (const QString& refusal : refusals) {
            st.displayLocationReply = refusal;
            FieldWalletBackend backend;
            backend.refreshWallet();
            // Wallets and accounts still list, under their default names.
            QCOMPARE(walletById(savedWallets(backend), "default").value("name").toString(), QString("LEZ Wallet"));
            QCOMPARE(backend.accountId(), publicId);
            backend.renameWallet(st.storage, "Lost");
            QVERIFY(backend.walletError().contains("cannot be saved"));
            backend.renameAccount(publicId, "Lost account");
            QVERIFY(backend.walletError().contains("cannot be saved"));
            QVERIFY(QSettings().allKeys().isEmpty());
            QVERIFY(!QFileInfo::exists(st.displayFile));
        }

        // A location that cannot be written: the rename reports it.
        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        QFile blocker(dir.filePath("not-a-folder"));
        QVERIFY(blocker.open(QIODevice::WriteOnly));
        blocker.close();
        st.displayLocationReply.clear();
        st.displayFile = dir.filePath("not-a-folder/display-metadata.ini");
        FieldWalletBackend backend;
        backend.refreshWallet();
        backend.renameWallet(st.storage, "Unwritable");
        QCOMPARE(backend.walletError(), QString("Could not save the wallet name."));
        backend.renameAccount(publicId, "Unwritable account");
        QCOMPARE(backend.walletError(), QString("Could not save the account name."));
        QVERIFY(QSettings().allKeys().isEmpty());
    }
    void lifecycleActionsRequireAConfirmedClosedWallet() {
        // LEZ keeps one wallet open per session and cannot close it: create
        // and import are refused locally unless the core confirms no wallet
        // is open, and the core's own wallet_already_open refusal remains.
        auto& st = account_test::state;
        FieldWalletBackend backend;
        backend.refreshWallet();
        QCOMPARE(backend.walletState(), QString("open"));
        backend.restoreNamedWallet("p1-restore", "test seed words only", "pw", {});
        QCOMPARE(st.restoreCalls, 0);
        QVERIFY(backend.walletError().contains("already open"));
        QVERIFY(!backend.walletBusy());
        backend.createNamedWallet("p1-b", "pw", {});
        backend.createWallet("pw", {});
        QCOMPARE(st.createCalls, 0);
        QVERIFY(backend.walletError().contains("already open"));

        // An unreadable or failed status fails closed.
        for (const QString& reply : {QString("not json"),
                                     QString("{\"ok\":false,\"code\":\"module_not_initialized\"}"),
                                     QString("{\"ok\":true}")}) {
            st.statusReply = reply;
            backend.restoreNamedWallet("p1-restore", "test seed words only", "pw", {});
            QCOMPARE(st.restoreCalls, 0);
            QVERIFY(backend.walletError().contains("could not be confirmed"));
        }

        // Confirmed closed: the request reaches the core.
        st.statusReply = account_test::encode({{"ok", true}, {"state", "configured"}});
        backend.restoreNamedWallet("p1-restore", "test seed words only", "pw", {});
        QCOMPARE(st.restoreCalls, 1);
        st.statusReply.clear();
    }
    void externalWalletBlocksLifecycleActions() {
        auto& st = account_test::state;
        FieldWalletBackend backend;
        backend.refreshWallet();

        st.statusReply = account_test::encode({
            {"ok", false},
            {"code", "wallet_open_elsewhere"},
            {"restartRequired", true}
        });

        backend.refreshWallet();
        QCOMPARE(backend.walletState(), QString("error"));
        QVERIFY(backend.walletError().contains("Another application"));
        QVERIFY(backend.walletError().contains("Restart"));
        QVERIFY(backend.accountId().isEmpty());

        backend.createWallet("pw", {});
        backend.createNamedWallet("external-test", "pw", {});
        backend.restoreNamedWallet("external-test",
                                   "test seed words only", "pw", {});

        QCOMPARE(st.createCalls, 0);
        QCOMPARE(st.restoreCalls, 0);
        QVERIFY(!backend.walletBusy());
        QVERIFY(backend.walletError().contains("Another application"));

        st.statusReply.clear();
    }

    void invalidRenameDoesNotChangeNames() {
        FieldWalletBackend backend;
        backend.refreshWallet();
        const QString before = backend.accountsJson();
        backend.renameAccount(publicId, "  ");
        QCOMPARE(backend.accountsJson(), before);
        QVERIFY(!backend.walletError().isEmpty());
        backend.renameAccount(publicId, QString(65, 'x'));
        QCOMPARE(backend.accountsJson(), before);
        backend.renameAccount(otherId, "Not owned");
        QCOMPARE(backend.accountsJson(), before);
        QVERIFY(!backend.walletError().isEmpty());
    }
    void rejectsAccountOutsideCurrentWallet() {
        FieldWalletBackend backend;
        backend.refreshWallet();
        backend.selectAccount(otherId);
        QCOMPARE(backend.accountId(), publicId);
        QCOMPARE(account_test::state.balanceAccount, publicId);
        QVERIFY(!backend.walletError().isEmpty());
    }
    void inventoryFailuresAreNotEmptyWallets_data() {
        QTest::addColumn<QString>("reply");
        QTest::newRow("transport-shaped-error") << QString("{\"ok\":false,\"code\":\"lez_error\"}");
        QTest::newRow("invalid-json") << QString("bad");
        QTest::newRow("missing-inventory") << QString("{\"ok\":true}");
        QTest::newRow("invalid-account") << QString("{\"ok\":true,\"accounts\":[{\"accountId\":\"a\",\"accountKind\":\"unknown\"}]}");
    }
    void inventoryFailuresAreNotEmptyWallets() {
        QFETCH(QString, reply);
        FieldWalletBackend backend;
        backend.refreshWallet();
        account_test::state.inventoryReply = reply;
        backend.refreshWallet();
        QVERIFY(!backend.accountsLoaded());
        QVERIFY(backend.accountId().isEmpty());
        QVERIFY(backend.balanceRaw().isEmpty());
        QVERIFY(!backend.walletError().isEmpty());
        backend.createPrivateAccount();
        QCOMPARE(account_test::state.creates, 0);
        account_test::state.inventoryReply.clear();
        backend.refreshWallet();
        QCOMPARE(backend.accountId(), publicId);
    }
    void createsFirstAccountInActuallyEmptyWallet() {
        account_test::state.inventories[account_test::state.storage] = {};
        FieldWalletBackend backend;
        backend.refreshWallet();
        QVERIFY(backend.accountsLoaded());
        QVERIFY(backend.accountId().isEmpty());
        backend.createPrivateAccount();
        account_test::finish();
        QCOMPARE(backend.accountId(), privateId);
    }
    void failedCreationDoesNotSelectOrDuplicateAccount() {
        FieldWalletBackend backend;
        backend.refreshWallet();
        account_test::state.creationReply = "{\"ok\":false,\"code\":\"lez_error\"}";
        backend.createPrivateAccount();
        account_test::finish();
        QVERIFY(!backend.accountBusy());
        QCOMPARE(backend.accountId(), publicId);
        QVERIFY(backend.walletError().contains("lez_error"));
        QCOMPARE(QJsonDocument::fromJson(backend.accountsJson().toUtf8()).array().size(), 1);
    }
    void uncertainPersistenceHidesAccountsUntilRestart() {
        FieldWalletBackend backend;
        backend.refreshWallet();
        account_test::state.creationReply =
            "{\"ok\":false,\"code\":\"account_persistence_unverified\",\"restartRequired\":true}";
        backend.createPrivateAccount();
        account_test::finish();
        QCOMPARE(backend.walletState(), QString("error"));
        QVERIFY(!backend.accountsLoaded());
        QVERIFY(backend.accountId().isEmpty());
        QVERIFY(backend.accountsJson() == QStringLiteral("[]"));
        QVERIFY(backend.walletError().contains("Restart"));
        const int creates = account_test::state.creates;
        backend.createPublicAccount();
        QCOMPARE(account_test::state.creates, creates);

        // Model an unsaved account that remains in LEZ's live inventory.
        account_test::state.inventories[account_test::state.storage].append(
            account_test::account(privateId, "private"));
        account_test::state.statusReply =
            "{\"ok\":false,\"code\":\"account_persistence_unverified\",\"restartRequired\":true}";
        backend.refreshWallet();
        QCOMPARE(backend.walletState(), QString("error"));
        QVERIFY(!backend.accountsLoaded());
        QVERIFY(backend.accountId().isEmpty());
        QVERIFY(backend.walletError().contains("Restart"));
    }
    void incompleteChainSyncIsShownAndBlocksPreparation() {
        FieldWalletBackend backend;
        account_test::state.statusReply = account_test::encode({{"ok", true}, {"state", "open"},
            {"configPath", account_test::state.storage + ".config"},
            {"storagePath", account_test::state.storage}, {"syncComplete", false}});
        backend.refreshWallet();
        QCOMPARE(backend.walletState(), QString("open"));
        QVERIFY(backend.syncIncomplete());
        backend.prepareWalletSend(publicId, QString(64, 'e'), "100");
        QCOMPARE(account_test::state.sendPrepares, 0);
        QVERIFY(backend.sendError().contains("sync"));
        QVERIFY(!backend.sendBusy());

        // Only a proven sync clears the state.
        account_test::state.statusReply = account_test::encode({{"ok", true}, {"state", "open"},
            {"configPath", account_test::state.storage + ".config"},
            {"storagePath", account_test::state.storage}, {"syncComplete", true}});
        backend.refreshWallet();
        QVERIFY(!backend.syncIncomplete());
        account_test::state.statusReply.clear();
        backend.refreshWallet();
        QVERIFY(!backend.syncIncomplete());
    }
    void syncStateFailsTowardUnverified() {
        auto& st = account_test::state;
        const QString storage = st.storage;
        auto reply = [&](const QJsonValue& sync, bool present) {
            QJsonObject o{{"ok", true}, {"state", "open"},
                {"configPath", storage + ".config"}, {"storagePath", storage}};
            if (present)
                o.insert("syncComplete", sync);
            return QString::fromUtf8(QJsonDocument(o).toJson(QJsonDocument::Compact));
        };
        FieldWalletBackend backend;
        backend.refreshWallet();
        QVERIFY(!backend.syncIncomplete());

        // Repeated open of an incomplete-sync wallet: the module's early
        // same-wallet answer carries the state, and it stays incomplete.
        st.statusReply = reply(false, true);
        for (int i = 0; i < 3; ++i) {
            backend.openWallet("ignored", storage, "test-unlock-phrase");
            QVERIFY(backend.syncIncomplete());
        }
        // Same-wallet switch while sync is incomplete.
        const int switches = st.switches;
        backend.switchWallet("ignored", storage, "test-unlock-phrase");
        QCOMPARE(st.switches, switches + 1);
        QVERIFY(backend.syncIncomplete());

        // Missing or malformed fields never count as complete, including a
        // "complete" answer arriving while a sync retry is still running.
        st.statusReply = reply(true, true);
        backend.refreshWallet();
        QVERIFY(!backend.syncIncomplete());
        const QList<QPair<QJsonValue, bool>> unverified = {
            {QJsonValue(), false}, {QJsonValue(QJsonValue::Null), true},
            {QJsonValue("true"), true}, {QJsonValue(1), true}, {QJsonValue("yes"), true},
            {QJsonValue(QJsonArray{true}), true}, {QJsonValue(QJsonObject{{"ok", true}}), true}};
        for (const auto& [value, present] : unverified) {
            st.statusReply = reply(true, true);
            backend.refreshWallet();
            QVERIFY(!backend.syncIncomplete());
            st.statusReply = reply(value, present);
            backend.openWallet("ignored", storage, "test-unlock-phrase");
            QVERIFY(backend.syncIncomplete());
            st.statusReply = reply(true, true);
            backend.refreshWallet();
            st.statusReply = reply(value, present);
            backend.switchWallet("ignored", storage, "test-unlock-phrase");
            QVERIFY(backend.syncIncomplete());
            st.statusReply = reply(value, present);
            backend.refreshWallet();
            QVERIFY(backend.syncIncomplete());
        }

        // A failed sync retry keeps the warning and the preparation refusal.
        st.statusReply = reply(false, true);
        backend.refreshWallet();
        QVERIFY(backend.syncIncomplete());
        const int prepares = st.sendPrepares;
        backend.prepareWalletSend(publicId, QString(64, 'e'), "100");
        QCOMPARE(st.sendPrepares, prepares);
        QVERIFY(backend.sendError().contains("sync"));

        // A successful sync clears it.
        st.statusReply = reply(true, true);
        backend.refreshWallet();
        QVERIFY(!backend.syncIncomplete());
        st.statusReply.clear();
    }
    void busyAccountPersistenceIsRetryableWithoutClearingAccounts() {
        FieldWalletBackend backend;
        backend.refreshWallet();
        account_test::state.creationReply =
            "{\"ok\":false,\"code\":\"account_persistence_busy\"}";
        backend.createPublicAccount();
        account_test::finish();
        QCOMPARE(backend.walletState(), QString("open"));
        QCOMPARE(backend.accountId(), publicId);
        QVERIFY(backend.accountsLoaded());
        QVERIFY(backend.walletError().contains("Wait and retry"));
    }
    void transportFailureReportsUnknownOutcome() {
        FieldWalletBackend backend;
        backend.refreshWallet();
        account_test::state.creationTransportFailure = true;
        backend.createPrivateAccount();
        account_test::finish();
        QVERIFY(!backend.accountBusy());
        QCOMPARE(backend.walletState(), QString("error"));
        QVERIFY(!backend.accountsLoaded());
        QVERIFY(backend.accountId().isEmpty());
        QVERIFY(backend.walletError().contains("unknown"));
    }
    void balanceFailureKeepsPrivateAccountAndClearsPreviousBalance() {
        FieldWalletBackend backend;
        backend.refreshWallet();
        account_test::state.balanceReply = "{\"ok\":false,\"code\":\"lez_error\"}";
        backend.createPrivateAccount();
        account_test::finish();
        QCOMPARE(backend.accountId(), privateId);
        QVERIFY(backend.balanceRaw().isEmpty());
        QVERIFY(backend.walletError().contains("balance:"));
    }
    void missingRememberedAccountFallsBackToOwnedAccount() {
        account_test::state.inventories[account_test::state.storage].append(account_test::account(privateId, "private"));
        FieldWalletBackend backend;
        backend.refreshWallet();
        backend.selectAccount(privateId);
        account_test::state.inventories[account_test::state.storage] = {account_test::account(publicId, "public")};
        backend.refreshWallet();
        QCOMPARE(backend.accountId(), publicId);
    }
    void approvalListLoadsPendingTransaction() {
        auto& state = account_test::state;

        state.approvalListReply =
            account_test::encode({
                {"ok", true},
                {"requests", QJsonArray{
                    QJsonObject{
                        {"requestId", static_cast<qint64>(41)},
                        {"type", "public_native_transfer"},
                        {"callerKey", "module|4:test|0:"},
                        {"moduleName", "test"},
                        {"moduleInstance", ""},
                        {"accountId", publicId},
                        {"accountKind", "public"},
                        {"destinationAccountId", otherId},
                        {"amountLe16Hex",
                         "01000000000000000000000000000000"}
                    }
                }}
            });

        FieldWalletBackend backend;

        backend.refreshApprovals();

        QVERIFY(!backend.approvalBusy());
        QVERIFY(backend.approvalError().isEmpty());

        const auto requests =
            QJsonDocument::fromJson(
                backend.approvalTransactionsJson().toUtf8())
                .array();

        QCOMPARE(requests.size(), 1);

        const auto request =
            requests.first().toObject();

        QCOMPARE(request.value("requestId").toString(), QString("41"));

        QCOMPARE(
            request.value("accountId").toString(),
            publicId);

        QCOMPARE(
            request.value("destinationAccountId").toString(),
            otherId);

        QCOMPARE(
            request.value("type").toString(),
            QString("public_native_transfer"));
    }

    void rejectDispatchesOnlyRejectPath() {
        FieldWalletBackend backend;
        backend.rejectTransaction("42");
        QCOMPARE(account_test::state.approvalRejects, 1);
        QCOMPARE(account_test::state.approvalExecutes, 0);
        QCOMPARE(account_test::state.approvalKeycardExecutes, 0);
        QCOMPARE(account_test::state.lastApprovalRequestId, qulonglong(42));
        QVERIFY(!backend.approvalBusy());
        QVERIFY(backend.approvalResult().contains("rejected"));
        // Malformed IDs reach nothing.
        for (const QString& bad : {QString("0"), QString("042"), QString("x"), QString()})
            backend.rejectTransaction(bad);
        QCOMPARE(account_test::state.approvalRejects, 1);
    }

    // As in the candidate release, no app transfer route is advertised:
    // executing never reaches Field Core, with software or Keycard signing.
    void appTransfersAreNotSentInThisRelease() {
        FieldWalletBackend backend;
        QVERIFY(!backend.walletProviderTransferAvailable());
        backend.executeTransaction("43", QString(32, 'a'));
        QCOMPARE(account_test::state.approvalExecutes, 0);
        QVERIFY(backend.approvalError().contains("cannot be sent"));
        backend.executeKeycardTransaction("44", QStringLiteral("123456"));
        QCOMPARE(account_test::state.approvalKeycardExecutes, 0);
        backend.reviewProviderTransfer("43", "0");
        const auto review = QJsonDocument::fromJson(backend.approvalFeeReviewJson().toUtf8()).object();
        QCOMPARE(review.value("ok").toBool(true), false);
        QCOMPARE(review.value("code").toString(), QString("public_review_requires_user_maximum"));
    }

};
QTEST_GUILESS_MAIN(AccountTests)
#include "test_accounts.moc"

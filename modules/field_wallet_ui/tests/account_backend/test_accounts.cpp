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
                {"destinationAccountId", recipient}, {"destinationInitialKey", ""},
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
        {"ok", true}, {"kind", "public_native_transfer"},
        {"requestId", 42},
        {"accountId", sender},
        {"destinationAccountId", recipient}, {"destinationInitialKey", ""},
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
        {"accountId", QString(64, 'a')}, {"destinationAccountId", QString(64, 'b')}, {"destinationInitialKey", ""},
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

    void tokenCancellationRequiresMatchingRecoveredIdentity() {
        FieldWalletBackend backend;
        backend.refreshWallet();

        auto& st = account_test::state;

        const QJsonObject request{
            {"requestId", 42},
            {"kind", "token_initialize_holding"},
            {"status", "pending"},
            {"signingSource", "software"},
            {"accountId", backend.accountId()},
            {"tokenDefinitionId", QString(64, 'd')},
            {"tokenProgramId", QString(64, 'e')},
            {"destinationAccountId", ""},
            {"destinationInitialKey", ""},
            {"amountLe16Hex", ""}
        };

        st.sendRecoveryReply = account_test::encode({
            {"ok", true},
            {"requests", QJsonArray{request}}
        });

        backend.refreshPendingWalletTransactions();

        QCOMPARE(QJsonDocument::fromJson(
            backend.tokenPendingTransactionsJson().toUtf8())
                .array().size(), 1);

        QCOMPARE(QJsonDocument::fromJson(
            backend.sendPendingTransactionsJson().toUtf8())
                .array().size(), 0);

        const int queriesBefore = st.sendStatusQueries;

        backend.cancelPendingWalletTransaction(42);

        QCOMPARE(st.sendStatusQueries, queriesBefore);
        QCOMPARE(st.sendCancellations, 0);

        auto status = request;
        status.insert("ok", true);
        status.insert("tokenProgramId", QString(64, 'f'));

        st.sendStatusReply = account_test::encode(status);

        backend.cancelPendingTokenInitialization(42);
        account_test::finishSendStatus();

        QCOMPARE(st.sendCancellations, 0);
        QVERIFY(!backend.sendCancelError().isEmpty());

        status.insert("tokenProgramId", QString(64, 'e'));
        st.sendStatusReply = account_test::encode(status);

        backend.cancelPendingTokenInitialization(42);
        account_test::finishSendStatus();

        QCOMPARE(st.sendCancellations, 1);
        QCOMPARE(st.lastSendCancellationId, 42ULL);
        QCOMPARE(st.walletExecutes, 0);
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

    void prepareVerifiedSend(FieldWalletBackend& backend) {
        backend.refreshWallet();
        backend.prepareWalletSend(publicId, QString(64, 'd'), "256");
        account_test::finishSendPrepare();
        account_test::finishSendStatus();
        QVERIFY(!backend.sendPreparedJson().isEmpty());
    }

    void sendFeeReviewShowsVerifiedFee() {
        FieldWalletBackend backend;
        prepareVerifiedSend(backend);

        backend.reviewWalletSendWithTip(42, "5");
        QVERIFY(backend.sendReviewBusy());
        QCOMPARE(account_test::state.lastReviewId, 42ULL);
        QCOMPARE(account_test::state.lastReviewTip, QString("5"));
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
        // Public fee: the enforceable maximum and the temporary hold at head.
        QCOMPARE(review.value("reserveAtHead").toString(), QString("1000"));
        QCOMPARE(review.value("maxChargeEnforceable").toBool(), true);
    }

    void sendFeeReviewDefaultsToZeroTipAndRefusesInvalidTips() {
        {
            FieldWalletBackend backend;
            prepareVerifiedSend(backend);
            backend.reviewWalletSend(42);
            QCOMPARE(account_test::state.lastReviewTip, QString("0"));
            account_test::state.pendingReview();
            QCOMPARE(QJsonDocument::fromJson(backend.sendFeeReviewJson().toUtf8())
                         .object().value("tip").toString(), QString("0"));
        }
        for (const QString& bad : {QString(""), QString("-1"), QString("01"), QString("1.5"),
                                   QString("18446744073709551616"), QString("1e3")}) {
            init();
            FieldWalletBackend backend;
            prepareVerifiedSend(backend);
            backend.reviewWalletSendWithTip(42, bad);
            QCOMPARE(account_test::state.reviews, 0);
            QCOMPARE(backend.sendReviewError(), QString("review: fee_tip_invalid"));
        }
        init();
        FieldWalletBackend backend;
        prepareVerifiedSend(backend);
        backend.reviewWalletSendWithTip(42, "18446744073709551615");
        QCOMPARE(account_test::state.reviews, 1);
    }

    void sendFeeReviewRefusesUnpreparedOrMismatchedRequests() {
        FieldWalletBackend backend;
        backend.reviewWalletSend(42);  // nothing prepared
        QCOMPARE(account_test::state.reviews, 0);

        prepareVerifiedSend(backend);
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
            // Well formed, but not the tip the user chose (zero).
            {{"ok", true}, {"requestId", 42}, {"feeReview", QJsonObject{
                {"kind", "public"}, {"maxCharge", "1200"}, {"tip", "5"},
                {"payer", "P"}, {"feeAtHead", "900"}}}},
            // A private reserve never comes with a public hold.
            {{"ok", true}, {"requestId", 42}, {"feeReview", QJsonObject{
                {"kind", "private"}, {"maxCharge", "1200"}, {"tip", "0"},
                {"payer", "P"}, {"feeAtHead", "900"}, {"reserveAtHead", "1000"}}}},
            {{"ok", true}, {"requestId", 42}, {"feeReview", QJsonObject{
                {"kind", "public"}, {"maxCharge", "1200"}, {"tip", "0"},
                {"payer", "P"}, {"feeAtHead", "900"}, {"reserveAtHead", "01"}}}},
        };
        // A malformed or foreign answer does not prove nothing was sent: it
        // is an unknown outcome, reconciled through the core journal.
        for (const QJsonObject& reply : bad) {
            init();
            FieldWalletBackend backend;
            prepareVerifiedSend(backend);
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
        prepareVerifiedSend(backend);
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
        prepareVerifiedSend(backend);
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
        backend.reviewWalletSend(42);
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
        // Any blocker the core reports keeps confirmation closed.
        account_test::state.executionStatusOverride = QJsonObject{
            {"submissionEnabled", true}, {"blocker", "testnet_isolation_stale"}};
        {
            FieldWalletBackend backend;
            backend.refreshWallet();
            QVERIFY(!backend.walletExecutionAvailable());
            QCOMPARE(backend.walletExecutionBlocker(), QString("testnet_isolation_stale"));
        }
        // Fees are not an availability gate: no fee policy flag is needed.
        account_test::state.executionStatusOverride = QJsonObject{
            {"submissionEnabled", true}, {"blocker", ""}};
        {
            FieldWalletBackend backend;
            backend.refreshWallet();
            QVERIFY(backend.walletExecutionAvailable());
            QVERIFY(backend.walletExecutionBlocker().isEmpty());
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

    // ---- T30-B: owned private -> owned private ----
    void privateSenderUsesOwnedPrivateRouteWithPrivateFee() {
        auto& st = account_test::state;
        st.executionGatesOpen = true;
        const QString recipient(64, 'd');
        st.inventories[st.storage].append(account_test::account(privateId, "private"));
        st.inventories[st.storage].append(account_test::account(recipient, "private"));

        FieldWalletBackend backend;
        backend.refreshWallet();
        backend.selectAccount(privateId);
        QCOMPARE(backend.accountKind(), QString("private"));

        backend.prepareWalletSend(privateId, recipient, "256");
        QCOMPARE(st.privatePrepares, 1);
        QCOMPARE(st.shieldingPrepares, 0);
        QVERIFY(!st.pendingSendPrepares.empty());
        st.pendingSendPrepares.back()();
        st.pendingSendStatus();
        const auto prepared = QJsonDocument::fromJson(backend.sendPreparedJson().toUtf8()).object();
        QCOMPARE(prepared.value("kind").toString(),
                 QString("private_to_owned_private_native_transfer"));

        // A public fee review is never confirmed for the private route.
        backend.reviewWalletSend(42);
        st.pendingReview();
        st.executionStatusOverride = QJsonObject{
            {"submissionEnabled", true}, {"feePolicyApproved", true},
            {"privateTransferSubmissionEnabled", true}, {"blocker", ""}};
        backend.executeWalletSend("private-with-public-fee", 42);
        QCOMPARE(st.walletExecutes, 0);

        // A private fee review with the capability executes once.
        st.reviewReply = account_test::encode({
            {"ok", true}, {"requestId", 42},
            {"feeReview", QJsonObject{{"kind", "private"}, {"maxCharge", "5000"}, {"tip", "0"},
                                      {"payer", "Payer2222"}, {"feeAtHead", "4000"}, {"height", "9"}}}});
        backend.reviewWalletSend(42);
        st.pendingReview();
        backend.executeWalletSend("private-authorized", 42);
        QVERIFY(backend.walletPrivateTransferAvailable());
        QCOMPARE(st.walletExecutes, 1);
    }

    void privateRouteNeedsItsOwnCapability() {
        auto& st = account_test::state;
        st.executionGatesOpen = true;
        const QString recipient(64, 'd');
        st.inventories[st.storage].append(account_test::account(privateId, "private"));
        st.inventories[st.storage].append(account_test::account(recipient, "private"));
        st.reviewReply = account_test::encode({
            {"ok", true}, {"requestId", 42},
            {"feeReview", QJsonObject{{"kind", "private"}, {"maxCharge", "5000"}, {"tip", "0"},
                                      {"payer", "Payer2222"}, {"feeAtHead", "4000"}, {"height", "9"}}}});
        FieldWalletBackend backend;
        backend.refreshWallet();
        backend.selectAccount(privateId);
        backend.prepareWalletSend(privateId, recipient, "256");
        st.pendingSendPrepares.back()();
        st.pendingSendStatus();
        backend.reviewWalletSend(42);
        st.pendingReview();
        // Shielding capability alone, or a non-boolean value, never admits it.
        for (const QJsonValue& capability : {QJsonValue(false), QJsonValue(QString("true")),
                                             QJsonValue(QJsonValue::Null)}) {
            st.executionStatusOverride = QJsonObject{
                {"submissionEnabled", true}, {"feePolicyApproved", true},
                {"shieldingSubmissionEnabled", true},
                {"privateTransferSubmissionEnabled", capability}, {"blocker", ""}};
            backend.executeWalletSend("private-not-enabled", 42);
            QVERIFY(!backend.walletPrivateTransferAvailable());
            QCOMPARE(st.walletExecutes, 0);
            QCOMPARE(executeOutcome(backend).value("code").toString(),
                     QString("execution_route_unsupported"));
        }
    }

    void privateSenderRefusesNonOwnedPrivateRecipients() {
        auto& st = account_test::state;
        st.inventories[st.storage].append(account_test::account(privateId, "private"));
        FieldWalletBackend backend;
        backend.refreshWallet();
        backend.selectAccount(privateId);
        // An unknown (foreign) account and itself. A public account of this
        // wallet is deshielding (T30-C), covered below.
        for (const QString& recipient : {QString(64, 'e'), privateId}) {
            backend.prepareWalletSend(privateId, recipient, "256");
            QCOMPARE(st.privatePrepares, 0);
            QCOMPARE(st.deshieldingPrepares, 0);
            QCOMPARE(st.sendPrepares, 0);
            QVERIFY(!backend.sendError().isEmpty());
        }
    }

    // ---- T30-C: owned private -> owned public (deshielding) ----
    void privateSenderToOwnedPublicUsesDeshieldingWithPrivateFee() {
        auto& st = account_test::state;
        st.executionGatesOpen = true;
        st.inventories[st.storage].append(account_test::account(privateId, "private"));

        FieldWalletBackend backend;
        backend.refreshWallet();
        backend.selectAccount(privateId);
        QCOMPARE(backend.accountKind(), QString("private"));

        backend.prepareWalletSend(privateId, publicId, "256");
        QCOMPARE(st.deshieldingPrepares, 1);
        QCOMPARE(st.privatePrepares, 0);
        QCOMPARE(st.shieldingPrepares, 0);
        QVERIFY(!st.pendingSendPrepares.empty());
        st.pendingSendPrepares.back()();
        st.pendingSendStatus();
        const auto prepared = QJsonDocument::fromJson(backend.sendPreparedJson().toUtf8()).object();
        QCOMPARE(prepared.value("kind").toString(), QString("private_to_public_native_transfer"));
        QCOMPARE(prepared.value("destinationAccountId").toString(), publicId.toLower());

        // A public fee review is never confirmed for deshielding.
        backend.reviewWalletSend(42);
        st.pendingReview();
        st.executionStatusOverride = QJsonObject{
            {"submissionEnabled", true}, {"feePolicyApproved", true},
            {"deshieldingSubmissionEnabled", true}, {"blocker", ""}};
        backend.executeWalletSend("deshielding-with-public-fee", 42);
        QCOMPARE(st.walletExecutes, 0);

        // A private, sender-paid fee review with the route's capability executes once.
        st.reviewReply = account_test::encode({
            {"ok", true}, {"requestId", 42},
            {"feeReview", QJsonObject{{"kind", "private"}, {"maxCharge", "5000"}, {"tip", "0"},
                                      {"payer", "Payer2222"}, {"feeAtHead", "4000"}, {"height", "9"}}}});
        backend.reviewWalletSend(42);
        st.pendingReview();
        backend.executeWalletSend("deshielding-authorized", 42);
        QVERIFY(backend.walletDeshieldingAvailable());
        QCOMPARE(st.walletExecutes, 1);
        QCOMPARE(st.approvalExecutes, 0);
    }

    void deshieldingNeedsItsOwnCapability() {
        auto& st = account_test::state;
        st.executionGatesOpen = true;
        st.inventories[st.storage].append(account_test::account(privateId, "private"));
        st.reviewReply = account_test::encode({
            {"ok", true}, {"requestId", 42},
            {"feeReview", QJsonObject{{"kind", "private"}, {"maxCharge", "5000"}, {"tip", "0"},
                                      {"payer", "Payer2222"}, {"feeAtHead", "4000"}, {"height", "9"}}}});
        FieldWalletBackend backend;
        backend.refreshWallet();
        backend.selectAccount(privateId);
        backend.prepareWalletSend(privateId, publicId, "256");
        st.pendingSendPrepares.back()();
        st.pendingSendStatus();
        backend.reviewWalletSend(42);
        st.pendingReview();
        // The private-transfer or shielding capability alone, or a non-boolean
        // value, never admits deshielding.
        for (const QJsonValue& capability : {QJsonValue(false), QJsonValue(QString("true")),
                                             QJsonValue(QJsonValue::Null)}) {
            st.executionStatusOverride = QJsonObject{
                {"submissionEnabled", true}, {"feePolicyApproved", true},
                {"shieldingSubmissionEnabled", true},
                {"privateTransferSubmissionEnabled", true},
                {"deshieldingSubmissionEnabled", capability}, {"blocker", ""}};
            backend.executeWalletSend("deshielding-not-enabled", 42);
            QVERIFY(!backend.walletDeshieldingAvailable());
            QCOMPARE(st.walletExecutes, 0);
            QCOMPARE(executeOutcome(backend).value("code").toString(),
                     QString("execution_route_unsupported"));
        }
    }

    // A lost review dry run of a private-sender route is restored, not left
    // "ineligible", once the journal shows it Pending (route-aware sender
    // kind in reconcileWalletReview).
    void lostDeshieldingPreviewIsRestoredForThePrivateSender() {
        auto& st = account_test::state;
        st.executionGatesOpen = true;
        st.inventories[st.storage].append(account_test::account(privateId, "private"));
        FieldWalletBackend backend;
        backend.refreshWallet();
        backend.selectAccount(privateId);
        backend.prepareWalletSend(privateId, publicId, "256");
        st.pendingSendPrepares.back()();
        st.pendingSendStatus();
        QVERIFY(!backend.sendPreparedJson().isEmpty());

        st.reviewTransportFailure = true;
        backend.reviewWalletSend(42);
        st.pendingReview();
        QCOMPARE(unresolvedReview(backend).value("state").toString(), QString("checking"));
        backend.executeWalletSend("lost", 42);
        QCOMPARE(executeOutcome(backend).value("code").toString(), QString("request_unresolved"));

        account_test::finishSendStatus();
        QCOMPARE(unresolvedReview(backend).value("state").toString(), QString("restored"));
        const auto prepared = QJsonDocument::fromJson(backend.sendPreparedJson().toUtf8()).object();
        QCOMPARE(prepared.value("kind").toString(), QString("private_to_public_native_transfer"));
        QCOMPARE(st.walletExecutes, 0);
    }

    void deshieldingRefusesInitialKeysAndExplainsAdmission() {
        auto& st = account_test::state;
        st.inventories[st.storage].append(account_test::account(privateId, "private"));
        FieldWalletBackend backend;
        backend.refreshWallet();
        backend.selectAccount(privateId);

        // First-credit deshielding is never prepared.
        backend.prepareWalletSendWithInitialKey(privateId, publicId, QString(66, 'a'), "256");
        QCOMPARE(st.deshieldingPrepares, 0);
        QCOMPARE(st.keyedSendPrepares, 0);
        QCOMPARE(st.sendPrepares, 0);
        QVERIFY(!backend.sendError().isEmpty());

        // The core refuses an unadmitted recipient: nothing is prepared and
        // the reason is shown.
        st.sendPrepareReply = account_test::encode({{"ok", false}, {"code", "recipient_not_admitted"}});
        backend.prepareWalletSend(privateId, publicId, "256");
        QCOMPARE(st.deshieldingPrepares, 1);
        st.pendingSendPrepares.back()();
        QVERIFY(backend.sendPreparedJson().isEmpty());
        QVERIFY(backend.sendError().contains("not received funds on chain"));

        st.sendPrepareReply = account_test::encode({{"ok", false}, {"code", "private_sync_stale"}});
        backend.prepareWalletSend(privateId, publicId, "256");
        st.pendingSendPrepares.back()();
        QVERIFY(backend.sendPreparedJson().isEmpty());
        QVERIFY(backend.sendError().contains("not synchronized"));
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

        backend.reviewWalletSend(42);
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
        QTest::newRow("refusal-not-sent") << enc({{"ok", false}, {"code", "fee_review_stale"}})
            << false << "refused" << "fee_review_stale";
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
        prepareVerifiedSend(backend);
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
        FieldWalletBackend backend;
        prepareVerifiedSend(backend);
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
        QCOMPARE(prepared.value("destinationAccountId").toString(), QString(64, 'd'));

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
        prepareVerifiedSend(backend);
        st.reviewTransportFailure = true;
        auto status = [&st](const QString& value) {
            st.sendStatusReply = account_test::encode({{"ok", true}, {"requestId", 42},
                {"accountId", st.sendSender}, {"destinationAccountId", st.sendRecipient}, {"destinationInitialKey", ""},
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
        prepareVerifiedSend(backend);
        st.reviewTransportFailure = true;
        st.sendStatusReply = account_test::encode({{"ok", true}, {"requestId", 42},
            {"accountId", st.sendSender}, {"destinationAccountId", QString(64, 'e')}, {"destinationInitialKey", ""},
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
        prepareVerifiedSend(backend);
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
        prepareVerifiedSend(backend);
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
        backend.reviewWalletSend(42);
        st.pendingReview();
        backend.executeWalletSend("b", 42);
        QCOMPARE(st.walletExecutes, 1);
    }

    void resumeRefusesRequestsThatAreNotPendingSoftwareTransfers() {
        const QList<QJsonObject> bad = {
            {{"ok", true}, {"requestId", 42}, {"accountId", QString(64, 'a')},
             {"destinationAccountId", QString(64, 'd')}, {"destinationInitialKey", ""},
             {"amountLe16Hex", "00010000000000000000000000000000"},
             {"signingSource", "keycard"}, {"status", "pending"}},
            {{"ok", true}, {"requestId", 42}, {"accountId", QString(64, 'a')},
             {"destinationAccountId", QString(64, 'd')}, {"destinationInitialKey", ""},
             {"amountLe16Hex", "00010000000000000000000000000000"},
             {"signingSource", "software"}, {"status", "indeterminate"}},
            {{"ok", true}, {"requestId", 42}, {"accountId", QString(64, 'c')},
             {"destinationAccountId", QString(64, 'd')}, {"destinationInitialKey", ""},
             {"amountLe16Hex", "00010000000000000000000000000000"},
             {"signingSource", "software"}, {"status", "pending"}},
            {{"ok", true}, {"requestId", 41}, {"accountId", QString(64, 'a')},
             {"destinationAccountId", QString(64, 'd')}, {"destinationInitialKey", ""},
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

    void walletHistoryAcceptsPersistedTokenInitialization() {
        QJsonObject token{
            {"requestId", 8}, {"kind", "token_initialize_holding"},
            {"accountId", QString(64, 'a')},
            {"destinationAccountId", ""}, {"amountLe16Hex", ""},
            {"tokenDefinitionId", QString(64, 'd')},
            {"tokenProgramId", QString(64, 'e')},
            {"outcome", "submitted"}, {"txHash", QString(64, 'c')},
            {"pollable", true}, {"feeReviewed", true},
            {"unverifiedTxHash", ""}};
        account_test::state.transactionsReply = account_test::encode(
            {{"ok", true}, {"requests", QJsonArray{
                history_test::historyEntry("included", QString(64, 'b'), false), token}}});

        // A new backend instance models Activity after a Basecamp restart.
        FieldWalletBackend backend;
        backend.refreshWalletTransactions();
        QVERIFY(backend.walletTransactionsError().isEmpty());
        const auto shown = QJsonDocument::fromJson(
            backend.walletTransactionsJson().toUtf8()).array();
        QCOMPARE(shown.size(), 2);
        QCOMPARE(shown[0].toObject().value("kind").toString(), QString());
        QCOMPARE(shown[0].toObject().value("destinationAccountId").toString(),
                 QString(64, 'b'));
        QCOMPARE(shown[1].toObject().value("kind").toString(),
                 QString("token_initialize_holding"));
        QCOMPARE(shown[1].toObject().value("destinationAccountId").toString(), QString());
        QCOMPARE(shown[1].toObject().value("amountLe16Hex").toString(), QString());
        QCOMPARE(shown[1].toObject().value("tokenDefinitionId").toString(), QString(64, 'd'));
        QCOMPARE(shown[1].toObject().value("txHash").toString(), QString(64, 'c'));
        QVERIFY(shown[1].toObject().value("pollable").toBool());

        token["outcome"] = "indeterminate";
        token["txHash"] = "";
        token["pollable"] = false;
        token["unverifiedTxHash"] = QString(64, 'f');
        account_test::state.transactionsReply = account_test::encode(
            {{"ok", true}, {"requests", QJsonArray{token}}});
        backend.refreshWalletTransactions();
        QVERIFY(backend.walletTransactionsError().isEmpty());
        const auto recovered = QJsonDocument::fromJson(
            backend.walletTransactionsJson().toUtf8()).array();
        QCOMPARE(recovered[0].toObject().value("unverifiedTxHash").toString(),
                 QString(64, 'f'));
        QVERIFY(!recovered[0].toObject().value("pollable").toBool());

        QList<QJsonObject> malformed;
        auto badDefinition = token;
        badDefinition["tokenDefinitionId"] = "bad";
        malformed.append(badDefinition);
        auto badRecipient = token;
        badRecipient["destinationAccountId"] = QString(64, 'b');
        malformed.append(badRecipient);
        auto badAmount = token;
        badAmount["amountLe16Hex"] = "01000000000000000000000000000000";
        malformed.append(badAmount);
        auto badEvidence = token;
        badEvidence["unverifiedTxHash"] = "bad";
        malformed.append(badEvidence);
        auto falsePollable = token;
        falsePollable["pollable"] = true;
        malformed.append(falsePollable);
        for (const auto& entry : malformed) {
            account_test::state.transactionsReply = account_test::encode(
                {{"ok", true}, {"requests", QJsonArray{
                    history_test::historyEntry("pending", "", false), entry}}});
            backend.refreshWalletTransactions();
            QCOMPARE(backend.walletTransactionsJson(), QString("[]"));
            QCOMPARE(backend.walletTransactionsError(),
                     QString("Transaction history failed verification."));
        }
    }

    void walletHistoryAcceptsTokenTransfersAndRejectsMalformedIdentity() {
        const QJsonObject transfer{
            {"requestId", 9}, {"kind", "token_transfer"},
            {"accountId", QString(64, 'a')},
            {"destinationAccountId", QString(64, 'b')},
            {"amountLe16Hex", QString(32, 'f')},
            {"tokenDefinitionId", QString(64, 'd')},
            {"tokenProgramId", QString(64, 'e')},
            {"outcome", "submitted"}, {"txHash", QString(64, 'c')},
            {"pollable", true}, {"feeReviewed", true},
            {"unverifiedTxHash", ""}};
        const auto native = history_test::historyEntry(
            "included", QString(64, 'b'), false);
        account_test::state.transactionsReply = account_test::encode(
            {{"ok", true}, {"requests", QJsonArray{native, transfer}}});
        FieldWalletBackend backend;
        backend.refreshWalletTransactions();
        QVERIFY(backend.walletTransactionsError().isEmpty());
        const auto shown = QJsonDocument::fromJson(
            backend.walletTransactionsJson().toUtf8()).array();
        QCOMPARE(shown.size(), 2);
        QCOMPARE(shown[0].toObject().value("kind"), QJsonValue(""));
        QCOMPARE(shown[1].toObject().value("kind"), QJsonValue("token_transfer"));
        QCOMPARE(shown[1].toObject().value("amountLe16Hex"),
                 QJsonValue(QString(32, 'f')));
        QCOMPARE(shown[1].toObject().value("tokenDefinitionId"),
                 QJsonValue(QString(64, 'd')));

        QList<QJsonObject> malformed;
        auto wrongDefinition = transfer;
        wrongDefinition["tokenDefinitionId"] = "bad";
        malformed.append(wrongDefinition);
        auto missingProgram = transfer;
        missingProgram.remove("tokenProgramId");
        malformed.append(missingProgram);
        auto zeroAmount = transfer;
        zeroAmount["amountLe16Hex"] = QString(32, '0');
        malformed.append(zeroAmount);
        auto changedRecipient = transfer;
        changedRecipient["destinationAccountId"] = QString(64, 'd');
        malformed.append(changedRecipient);
        auto pollableWithoutHash = transfer;
        pollableWithoutHash["txHash"] = "";
        malformed.append(pollableWithoutHash);
        for (const auto& bad : malformed) {
            account_test::state.transactionsReply = account_test::encode(
                {{"ok", true}, {"requests", QJsonArray{native, bad}}});
            backend.refreshWalletTransactions();
            QCOMPARE(backend.walletTransactionsJson(), QString("[]"));
            QCOMPARE(backend.walletTransactionsError(),
                     QString("Transaction history failed verification."));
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

    // A Base58 recipient reaches the core as the internal lowercase hex, so
    // the request and its transfer identity match a hex-entered recipient.
    void nativeSendNormalizesBase58Recipient() {
        FieldWalletBackend backend;
        backend.refreshWallet();

        backend.prepareWalletSend(
            publicId,
            QStringLiteral(" Fw5KdYvFgue4q1HAQ264JTZax6VUr3jDVBJ1szuQ7dHE "),
            "256");

        QCOMPARE(account_test::state.sendPrepares, 1);
        QCOMPARE(account_test::state.sendRecipient, QString(64, 'd'));

        account_test::finishSendPrepare();
        account_test::finishSendStatus();

        QVERIFY(backend.sendError().isEmpty());
        const auto verified = QJsonDocument::fromJson(
            backend.sendPreparedJson().toUtf8()).object();
        QCOMPARE(verified.value("destinationAccountId").toString(),
                 QString(64, 'd'));
    }

    void nativeSendHexAndBase58IdentifySameRecipient() {
        QStringList seen;
        for (const QString& entered : {
                 QString(64, 'D'),
                 QString(64, 'd'),
                 QStringLiteral("Fw5KdYvFgue4q1HAQ264JTZax6VUr3jDVBJ1szuQ7dHE"),
                 QStringLiteral(" Public/Fw5KdYvFgue4q1HAQ264JTZax6VUr3jDVBJ1szuQ7dHE ")}) {
            account_test::state.sendPrepares = 0;
            FieldWalletBackend backend;
            backend.refreshWallet();
            backend.prepareWalletSend(publicId, entered, "1");
            QCOMPARE(account_test::state.sendPrepares, 1);
            seen << account_test::state.sendRecipient;
            account_test::state.pendingSendPrepares.clear();
        }
        QCOMPARE(seen, QStringList({QString(64, 'd'), QString(64, 'd'),
                                    QString(64, 'd'), QString(64, 'd')}));
    }

    void nativeSendRejectsMalformedRecipient() {
        for (const QString& entered : {
                 QStringLiteral("Fw5KdYvFgue4q1HAQ264JTZax6VUr3jDVBJ1szuQ7dH0"),   // '0'
                 QStringLiteral("4PDm6ZcB8EHZ8hqyWEPSfr4kwd8p6DrSV8mduLTpqB2"),    // 31 bytes
                 QStringLiteral("1Fw5KdYvFgue4q1HAQ264JTZax6VUr3jDVBJ1szuQ7dHE"),  // 33 bytes
                 QStringLiteral("Private/Fw5KdYvFgue4q1HAQ264JTZax6VUr3jDVBJ1szuQ7dHE"),
                 QStringLiteral("public/Fw5KdYvFgue4q1HAQ264JTZax6VUr3jDVBJ1szuQ7dHE"),
                 QStringLiteral("Public/") + QString(64, 'd'),
                 QString(63, 'd'),
                 QString(65, 'd'),
                 QString()}) {
            FieldWalletBackend backend;
            backend.refreshWallet();
            backend.prepareWalletSend(publicId, entered, "1");
            QCOMPARE(account_test::state.sendPrepares, 0);
            QCOMPARE(backend.sendError(),
                     QString("Invalid sender, recipient, or amount."));
        }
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

    // ---- Send recipient guidance ----
    QJsonObject recipientReadiness(const FieldWalletBackend& backend) {
        return QJsonDocument::fromJson(backend.recipientReadinessJson().toUtf8()).object();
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

    // ---- Custom token discovery ----
    void tokenDiscoveryNormalizesAddressAndPreservesBalance() {
        useKeyAccounts();
        FieldWalletBackend backend;
        backend.refreshWallet();
        account_test::finishAllReadiness();

        auto& s = account_test::state;
        const QString account = backend.accountId();
        const QString definition =
            "87b129d11b2c21f3a82c9a62b56ab599516a9533e3eb1bc8104d2dff15f731b6";

        const QString address =
            "A8gixPChaXwPbMSoC1Pt54pP53Kk3KiXcJacfELubVzm";

        QCOMPARE(backend.accountKind(), QString("public"));

        const QString balance =
            "340282366920938463463374607431768211455";

        s.tokenDiscoveryReply = account_test::encode({
            {"ok", true},
            {"accountId", account},
            {"definitionId", definition},
            {"zoneId", "52a0e23142834d7fd34215a14622015982d3c0b2e5c0252a74addf9bb6671bcb"},
            {"programId", "bf6d3a49d4fcc1651feedb069e6c79c2254d40f9856be616de422920b7998026"},
            {"name", "VESTTEST"},
            {"totalSupplyRaw", "1000000000000"},
            {"mintable", QJsonValue(QJsonValue::Null)},
            {"executionSupported", false},
            {"holdingStatus", "initialized"},
            {"balanceRaw", balance}
        });

        backend.discoverToken(account, address);

        const QStringList expected{account, definition};
        QCOMPARE(s.tokenDiscoveryRequests, expected);

        QCOMPARE(s.pendingTokenDiscoveries.size(), std::size_t(1));
        auto finish = std::move(s.pendingTokenDiscoveries.front());
        s.pendingTokenDiscoveries.clear();
        finish();

        const auto result = QJsonDocument::fromJson(
            backend.tokenDiscoveryJson().toUtf8()).object();

        QCOMPARE(result.value("state").toString(), QString("ready"));
        QCOMPARE(result.value("name").toString(), QString("VESTTEST"));
        QVERIFY(result.value("mintable").isNull());
        QCOMPARE(result.value("balanceRaw").toString(), balance);
        QCOMPARE(s.sendPrepares, 0);
    }

    void trackedAssetsPersistWithoutCachingBalances() {
        useKeyAccounts();
        readyReply(sevensId, zoneA);
        readyReply(zerosId, zoneA);
        QTemporaryDir profile;
        QVERIFY(profile.isValid());
        account_test::state.displayFile = profile.filePath("assets.ini");
        FieldWalletBackend backend;
        backend.refreshWallet();
        account_test::finishAllReadiness();

        auto& s = account_test::state;
        const QString account = backend.accountId();
        const QString definition(64, 'e');
        const QString program =
            "bf6d3a49d4fcc1651feedb069e6c79c2254d40f9856be616de422920b7998026";

        s.tokenDiscoveryReply = account_test::encode({
            {"ok", true},
            {"accountId", account},
            {"definitionId", definition},
            {"zoneId", zoneA},
            {"programId", program},
            {"name", "VESTTEST"},
            {"totalSupplyRaw", "1000000000000"},
            {"mintable", false},
            {"programVerified", true},
            {"previewSupported", true},
            {"executionSupported", false},
            {"holdingStatus", "initialized"},
            {"balanceRaw", "340282366920938463463374607431768211455"}
        });

        backend.discoverToken(account, definition);
        QCOMPARE(s.pendingTokenDiscoveries.size(), std::size_t(1));
        auto discovery = std::move(s.pendingTokenDiscoveries.front());
        s.pendingTokenDiscoveries.clear();
        discovery();


        const auto assets = [&]() {
            return QJsonDocument::fromJson(
                backend.trackedAssetsJson().toUtf8()).array();
        };

        QCOMPARE(readiness(backend).value("zoneId").toString(), zoneA);
        backend.trackDiscoveredToken();
        QCOMPARE(assets().size(), 1);
        QCOMPARE(assets().at(0).toObject().value("state").toString(),
                 QString("unverified"));

        backend.trackDiscoveredToken();
        QCOMPARE(assets().size(), 1);

        auto pending = std::move(s.pendingTokenDiscoveries);
        s.pendingTokenDiscoveries.clear();

        for (auto& callback : pending)
            callback();

        QCOMPARE(assets().size(), 1);
        QCOMPARE(assets().at(0).toObject().value("state").toString(),
                 QString("ready"));
        QCOMPARE(assets().at(0).toObject().value("balanceRaw").toString(),
                 QString("340282366920938463463374607431768211455"));

        QSettings settings(s.displayFile, QSettings::IniFormat);

        const auto keys = settings.allKeys().filter("trackedAssets/v1/");
        QCOMPARE(keys.size(), 1);
        QCOMPARE(settings.value(keys.front()).toStringList(),
                 QStringList{program + ":" + definition});

        backend.refreshTrackedAssets();
        QCOMPARE(assets().size(), 1);
        QCOMPARE(assets().at(0).toObject().value("state").toString(),
                 QString("unverified"));

        const QString zone =
            assets().at(0).toObject().value("zoneId").toString();

        backend.removeTrackedAsset(account, zone, program, definition);
        QVERIFY(assets().isEmpty());

        pending = std::move(s.pendingTokenDiscoveries);
        s.pendingTokenDiscoveries.clear();

        for (auto& callback : pending)
            callback();

        QVERIFY(assets().isEmpty());
        QCOMPARE(s.walletExecutes, 0);
    }

    void tokenInitializationCorrelatesPreparationAndRejectsStaleReplies() {
        useKeyAccounts();
        FieldWalletBackend backend;
        backend.refreshWallet();
        account_test::finishAllReadiness();

        auto& s = account_test::state;
        const QString account = backend.accountId();
        const QString definition(64, 'e');
        const QString program =
            "bf6d3a49d4fcc1651feedb069e6c79c2254d40f9856be616de422920b7998026";

        s.tokenDiscoveryReply = account_test::encode({
            {"ok", true},
            {"accountId", account},
            {"definitionId", definition},
            {"zoneId", "52a0e23142834d7fd34215a14622015982d3c0b2e5c0252a74addf9bb6671bcb"},
            {"programId", program},
            {"name", "VESTTEST"},
            {"totalSupplyRaw", "1000000000000"},
            {"mintable", false},
            {"programVerified", true},
            {"previewSupported", true},
            {"executionSupported", false},
            {"holdingStatus", "not_initialized"}
        });

        backend.discoverToken(account, definition);
        QCOMPARE(s.pendingTokenDiscoveries.size(), std::size_t(1));
        auto discovery = std::move(s.pendingTokenDiscoveries.front());
        s.pendingTokenDiscoveries.clear();
        discovery();

        const auto result = [&]() {
            return QJsonDocument::fromJson(
                backend.tokenDiscoveryJson().toUtf8()).object();
        };

        QCOMPARE(result().value("state").toString(), QString("ready"));

        s.tokenInitializationReply = account_test::encode({
            {"ok", true},
            {"requestId", 42},
            {"kind", "token_initialize_holding"},
            {"accountId", account},
            {"tokenDefinitionId", QString(64, 'd')},
            {"tokenProgramId", program}
        });

        backend.prepareTokenInitialization();
        backend.prepareTokenInitialization();

        QCOMPARE(s.pendingTokenInitializations.size(), std::size_t(1));

        auto finish = std::move(s.pendingTokenInitializations.front());
        s.pendingTokenInitializations.clear();
        finish();

        QCOMPARE(result().value("initializationState").toString(),
                 QString("preparation_unverified"));
        QVERIFY(!result().contains("requestId"));

        backend.prepareTokenInitialization();
        QVERIFY(s.pendingTokenInitializations.empty());

        backend.discoverToken(account, definition);

        discovery = std::move(s.pendingTokenDiscoveries.front());
        s.pendingTokenDiscoveries.clear();
        discovery();

        QCOMPARE(result().value("state").toString(), QString("ready"));

        s.tokenInitializationReply = account_test::encode({
            {"ok", true},
            {"requestId", 42},
            {"kind", "token_initialize_holding"},
            {"accountId", account},
            {"tokenDefinitionId", definition},
            {"tokenProgramId", program}
        });

        s.sendStatusReply = account_test::encode({
            {"ok", true},
            {"requestId", 42},
            {"kind", "token_initialize_holding"},
            {"status", "pending"},
            {"signingSource", "software"},
            {"accountId", account},
            {"tokenDefinitionId", definition},
            {"tokenProgramId", program}
        });

        backend.prepareTokenInitialization();

        QCOMPARE(s.pendingTokenInitializations.size(), std::size_t(1));

        finish = std::move(s.pendingTokenInitializations.front());
        s.pendingTokenInitializations.clear();
        finish();

        QCOMPARE(result().value("initializationState").toString(),
                 QString("verifying"));

        QVERIFY(bool(s.pendingSendStatus));

        auto finishStatus = std::move(s.pendingSendStatus);
        s.pendingSendStatus = {};
        finishStatus();

        QCOMPARE(result().value("initializationState").toString(),
                 QString("prepared"));
        QCOMPARE(result().value("requestId").toString(), QString("42"));

        // A simulated revert is a plain refusal: nothing was sent, the
        // reason is shown, and the same prepared request can be reviewed
        // again without preparing another.
        s.reviewReply = account_test::encode({
            {"ok", false},
            {"requestId", 42},
            {"code", "fee_review_would_revert"},
            {"reason", "guest panicked: holding account must authorize its initialization"}
        });
        {
            const int reviewsAtRefusal = s.reviews;
            const int preparesAtRefusal = s.pendingTokenInitializations.size();
            backend.reviewTokenInitialization();
            QCOMPARE(s.reviews, reviewsAtRefusal + 1);
            auto refused = std::move(s.pendingReview);
            s.pendingReview = {};
            refused();
            QVERIFY(backend.sendReviewError().contains("fee_review_would_revert"));
            QVERIFY(backend.sendReviewError().contains(
                "holding account must authorize its initialization"));
            QVERIFY(backend.sendFeeReviewJson().isEmpty());
            QVERIFY(backend.sendPreparedJson().isEmpty());
            QVERIFY(backend.sendReviewUnresolvedJson().isEmpty());
            QCOMPARE(result().value("initializationState").toString(), QString("prepared"));
            QCOMPARE(result().value("requestId").toString(), QString("42"));
            QCOMPARE(int(s.pendingTokenInitializations.size()), preparesAtRefusal);
            QCOMPARE(s.walletExecutes, 0);
        }

        // T31.2: even if a reply carried secrets, only allowlisted review
        // fields reach the UI.
        const QString secret(64, '7');
        s.reviewReply = account_test::encode({
            {"ok", true},
            {"requestId", 42},
            {"secrets", QJsonArray{secret}},
            {"feeReview", QJsonObject{
                {"kind", "public"},
                {"maxCharge", "1200"},
                {"tip", "0"},
                {"feeAtHead", "900"},
                {"payer", "Payer1111"},
                {"height", "1667"},
                {"secrets", QJsonArray{secret}}
            }}
        });

        const int reviewsBefore = s.reviews;

        // An invalid tip is refused before anything is prepared or reviewed.
        backend.reviewTokenInitializationWithTip("-1");
        QCOMPARE(s.reviews, reviewsBefore);
        QCOMPARE(backend.sendReviewError(), QString("review: fee_tip_invalid"));
        QVERIFY(backend.sendPreparedJson().isEmpty());

        backend.reviewTokenInitialization();
        backend.reviewTokenInitialization();
        backend.reviewWalletSend(42);

        QCOMPARE(s.reviews, reviewsBefore + 1);
        QCOMPARE(s.lastReviewTip, QString("0"));
        QVERIFY(bool(s.pendingReview));

        auto finishReview = std::move(s.pendingReview);
        s.pendingReview = {};
        finishReview();

        QVERIFY(!backend.sendFeeReviewJson().isEmpty());

        const auto reviewed = QJsonDocument::fromJson(
            backend.sendFeeReviewJson().toUtf8()).object();

        QCOMPARE(reviewed.value("requestId").toString(), QString("42"));
        QCOMPARE(reviewed.value("maxCharge").toString(), QString("1200"));
        QVERIFY(!reviewed.contains("secrets"));
        QVERIFY(!backend.sendFeeReviewJson().contains(secret));
        QCOMPARE(reviewed.value("height").toString(), QString("1667"));
        QCOMPARE(reviewed.value("payer").toString(), QString("Payer1111"));

        // A reviewed holding can be reviewed again with a different (nonzero)
        // tip: the same request, the earlier review withdrawn, no new
        // preparation, never trapped behind the earlier review.
        {
            s.reviewReply.clear();
            const int reviewsBeforeTip = s.reviews;
            const int preparesBeforeTip = s.pendingTokenInitializations.size();
            backend.reviewTokenInitializationWithTip("7");
            QCOMPARE(s.reviews, reviewsBeforeTip + 1);
            QCOMPARE(s.lastReviewId, 42ULL);
            QCOMPARE(s.lastReviewTip, QString("7"));
            QVERIFY(backend.sendFeeReviewJson().isEmpty());
            QVERIFY(!backend.sendPreparedJson().isEmpty());
            auto finishTip = std::move(s.pendingReview);
            s.pendingReview = {};
            finishTip();
            const auto tipped = QJsonDocument::fromJson(
                backend.sendFeeReviewJson().toUtf8()).object();
            QCOMPARE(tipped.value("requestId").toString(), QString("42"));
            QCOMPARE(tipped.value("tip").toString(), QString("7"));
            QCOMPARE(int(s.pendingTokenInitializations.size()), preparesBeforeTip);

            // And back to zero.
            backend.reviewTokenInitializationWithTip("0");
            QCOMPARE(s.lastReviewTip, QString("0"));
            auto finishZero = std::move(s.pendingReview);
            s.pendingReview = {};
            finishZero();
            QCOMPARE(QJsonDocument::fromJson(backend.sendFeeReviewJson().toUtf8())
                         .object().value("tip").toString(), QString("0"));
            QCOMPARE(s.walletExecutes, 0);
        }

        backend.executeWalletSend("native-attempt", 42);
        backend.executeTokenInitialization("token-attempt");

        QCOMPARE(s.walletExecutes, 0);

        backend.clearTokenDiscovery();

        QVERIFY(backend.sendFeeReviewJson().isEmpty());
        QVERIFY(backend.sendPreparedJson().isEmpty());
        QCOMPARE(s.walletExecutes, 0);


        backend.discoverToken(account, definition);

        discovery = std::move(s.pendingTokenDiscoveries.front());
        s.pendingTokenDiscoveries.clear();
        discovery();

        backend.prepareTokenInitialization();

        QCOMPARE(s.pendingTokenInitializations.size(), std::size_t(1));

        finish = std::move(s.pendingTokenInitializations.front());
        s.pendingTokenInitializations.clear();
        finish();

        QCOMPARE(result().value("initializationState").toString(),
                 QString("verifying"));

        QVERIFY(bool(s.pendingSendStatus));

        backend.clearTokenDiscovery();

        finishStatus = std::move(s.pendingSendStatus);
        s.pendingSendStatus = {};
        finishStatus();

        QVERIFY(backend.tokenDiscoveryJson().isEmpty());
        QCOMPARE(s.sendPrepares, 0);
        QCOMPARE(s.walletExecutes, 0);

        backend.discoverToken(account, definition);
        discovery = std::move(s.pendingTokenDiscoveries.front());
        s.pendingTokenDiscoveries.clear();
        discovery();

        auto pending = QJsonDocument::fromJson(
            s.sendStatusReply.toUtf8()).object();

        pending.remove("ok");
        pending.insert("destinationAccountId", "");
        pending.insert("destinationInitialKey", "");
        pending.insert("amountLe16Hex", "");

        s.sendRecoveryReply = account_test::encode({
            {"ok", true}, {"requests", QJsonArray{pending}}
        });

        backend.refreshPendingWalletTransactions();

        const int queries = s.sendStatusQueries;

        backend.resumePendingTokenInitialization(43);
        QCOMPARE(s.sendStatusQueries, queries);

        backend.resumePendingTokenInitialization(42);
        backend.resumePendingTokenInitialization(42);

        QCOMPARE(s.sendStatusQueries, queries + 1);
        QVERIFY(s.pendingTokenInitializations.empty());

        account_test::finishSendStatus();

        QCOMPARE(result().value("initializationState").toString(),
                 QString("prepared"));
        QCOMPARE(result().value("requestId").toString(), QString("42"));
        QVERIFY(backend.sendFeeReviewJson().isEmpty());
        QCOMPARE(s.walletExecutes, 0);

    }


    void tokenTransferPreflightVerifiesResponseAndContext() {
        useKeyAccounts();
        readyReply(sevensId, zoneA);
        readyReply(zerosId, zoneA);

        FieldWalletBackend backend;
        backend.refreshWallet();
        account_test::finishAllReadiness();

        auto& s = account_test::state;

        const QString sender = backend.accountId().toLower();
        const QString recipient =
            sender == zerosId ? sevensId : zerosId;

        const QString definition(64, 'e');
        const QString program(64, 'b');
        const QString amountRaw =
            "340282366920938463463374607431768211455";
        const QString amountHex(32, 'f');

        s.tokenDiscoveryReply = account_test::encode({
            {"ok", true},
            {"accountId", sender},
            {"definitionId", definition},
            {"zoneId", zoneA},
            {"programId", program},
            {"name", "TEST"},
            {"totalSupplyRaw", amountRaw},
            {"mintable", false},
            {"programVerified", true},
            {"previewSupported", false},
            {"executionSupported", false},
            {"holdingStatus", "initialized"},
            {"balanceRaw", amountRaw}
        });

        backend.discoverToken(sender, definition);

        QCOMPARE(s.pendingTokenDiscoveries.size(), std::size_t(1));

        auto discovery =
            std::move(s.pendingTokenDiscoveries.front());

        s.pendingTokenDiscoveries.clear();
        discovery();

        const auto discovered = QJsonDocument::fromJson(
            backend.tokenDiscoveryJson().toUtf8()).object();

        QCOMPARE(discovered.value("state").toString(),
                 QString("ready"));

        QCOMPARE(discovered.value("programVerified"),
                 QJsonValue(true));

        const auto result = [&]() {
            return QJsonDocument::fromJson(
                backend.tokenTransferPreflightJson().toUtf8()).object();
        };

        const QJsonObject valid{
            {"ok", true},
            {"accountId", sender},
            {"destinationAccountId", recipient},
            {"definitionId", definition},
            {"programId", program},
            {"zoneId", zoneA},
            {"amountLe16Hex", amountHex},
            {"previewSupported", true},
            {"executionSupported", true}
        };

        const auto finish = [&]() {
            QVERIFY(!s.pendingTokenPreflights.empty());

            auto callback =
                std::move(s.pendingTokenPreflights.front());

            s.pendingTokenPreflights.erase(
                s.pendingTokenPreflights.begin());

            callback();
        };

        // Invalid inputs never reach the native endpoint.
        backend.preflightTokenTransfer(recipient, "0");
        backend.preflightTokenTransfer(recipient, "-1");
        // No authenticated token precision metadata is available; a
        // decimal-formatted amount must never be interpreted as raw units.
        backend.preflightTokenTransfer(recipient, "1.5");
        backend.preflightTokenTransfer(recipient, "1e3");
        backend.preflightTokenTransfer(
            recipient, "340282366920938463463374607431768211456");
        backend.preflightTokenTransfer(sender, "1");
        backend.preflightTokenTransfer("invalid", "1");

        QVERIFY(s.tokenPreflightRequests.isEmpty());

        // Maximum u128 is preserved exactly.
        s.tokenPreflightReply = account_test::encode(valid);

        backend.preflightTokenTransfer(recipient, amountRaw);

        const QStringList expected{
            sender, recipient, definition,
            program, amountHex, zoneA
        };

        QCOMPARE(s.tokenPreflightRequests, expected);
        QCOMPARE(result().value("state").toString(),
                 QString("checking"));

        finish();

        QCOMPARE(result().value("state").toString(),
                 QString("verified"));
        QCOMPARE(result().value("amountLe16Hex").toString(),
                 amountHex);
        QCOMPARE(result().value("previewSupported"),
                 QJsonValue(true));
        QCOMPARE(result().value("executionSupported"),
                 QJsonValue(true));

        // Native refusal remains a refusal.
        s.tokenPreflightReply = account_test::encode({
            {"ok", false},
            {"code", "token_balance_insufficient"}
        });

        backend.preflightTokenTransfer(recipient, amountRaw);
        finish();

        QCOMPARE(result().value("state").toString(),
                 QString("refused"));
        QCOMPARE(result().value("code").toString(),
                 QString("token_balance_insufficient"));

        // Every returned identity field must match.
        const QStringList identityFields{
            "accountId", "destinationAccountId",
            "definitionId", "programId",
            "zoneId", "amountLe16Hex"
        };

        for (const auto& field : identityFields) {
            auto substituted = valid;
            substituted.insert(field, QString("substituted"));

            s.tokenPreflightReply =
                account_test::encode(substituted);

            backend.preflightTokenTransfer(recipient, amountRaw);
            finish();

            QCOMPARE(result().value("code").toString(),
                     QString("preflight_identity_mismatch"));
        }

        // Preflight must prove both capabilities explicitly.
        for (const auto& capability : QStringList{
                 "previewSupported", "executionSupported"}) {

            auto invalid = valid;
            invalid.insert(capability, false);

            s.tokenPreflightReply =
                account_test::encode(invalid);

            backend.preflightTokenTransfer(recipient, amountRaw);
            finish();

            QCOMPARE(result().value("code").toString(),
                     QString("preflight_invalid"));
        }

        s.tokenPreflightReply = "{invalid";
        backend.preflightTokenTransfer(recipient, amountRaw);
        finish();

        QCOMPARE(result().value("code").toString(),
                 QString("preflight_unavailable"));

        // Transport failure must not produce a verified result.
        s.tokenPreflightTransportFailure = true;
        backend.preflightTokenTransfer(recipient, amountRaw);
        finish();

        QCOMPARE(result().value("code").toString(),
                 QString("preflight_unavailable"));

        s.tokenPreflightTransportFailure = false;
        s.tokenPreflightReply = account_test::encode(valid);

        // Explicit invalidation discards late responses.
        backend.preflightTokenTransfer(recipient, amountRaw);
        backend.clearTokenTransferPreflight();
        finish();

        QVERIFY(backend.tokenTransferPreflightJson().isEmpty());

        // Switching accounts invalidates an outstanding request.
        backend.preflightTokenTransfer(recipient, amountRaw);

        QCOMPARE(s.pendingTokenPreflights.size(), std::size_t(1));

        backend.selectAccount(recipient);
        finish();

        QVERIFY(backend.tokenTransferPreflightJson().isEmpty());

        // Preflight never prepares a transaction.
        QCOMPARE(s.sendPrepares, 0);
    }

    void tokenTransferPreparationReviewAndExecutionRequireCorrelatedConsent() {
        useKeyAccounts();
        readyReply(sevensId, zoneA);
        readyReply(zerosId, zoneA);
        auto& s = account_test::state;
        s.executionGatesOpen = true;
        FieldWalletBackend backend;
        backend.refreshWallet();
        account_test::finishAllReadiness();

        const QString sender = backend.accountId().toLower();
        const QString recipient = sender == zerosId ? sevensId : zerosId;
        const QString definition(64, 'd');
        const QString program(64, 'e');
        const QString amount = "340282366920938463463374607431768211455";
        const QString encoded(32, 'f');
        s.tokenDiscoveryReply = account_test::encode({
            {"ok", true}, {"accountId", sender}, {"definitionId", definition},
            {"zoneId", zoneA}, {"programId", program}, {"name", "TEST"},
            {"totalSupplyRaw", amount}, {"mintable", false},
            {"programVerified", true}, {"previewSupported", true},
            {"executionSupported", true}, {"holdingStatus", "initialized"},
            {"balanceRaw", amount}});
        backend.discoverToken(sender, definition);
        auto discovery = std::move(s.pendingTokenDiscoveries.front());
        s.pendingTokenDiscoveries.clear();
        discovery();

        s.tokenPreflightReply = account_test::encode({
            {"ok", true}, {"accountId", sender},
            {"destinationAccountId", recipient}, {"definitionId", definition},
            {"programId", program}, {"zoneId", zoneA},
            {"amountLe16Hex", encoded}, {"previewSupported", true},
            {"executionSupported", true}});
        backend.preflightTokenTransfer(recipient, amount);
        auto preflight = std::move(s.pendingTokenPreflights.front());
        s.pendingTokenPreflights.clear();
        preflight();
        const auto transfer = [&]() {
            return QJsonDocument::fromJson(
                backend.tokenTransferPreflightJson().toUtf8()).object();
        };
        QCOMPARE(transfer().value("state"), QJsonValue("verified"));

        s.tokenTransferPrepareReply = account_test::encode({
            {"ok", true}, {"requestId", 42}, {"kind", "token_transfer"},
            {"accountId", sender}, {"destinationAccountId", recipient},
            {"tokenDefinitionId", definition}, {"tokenProgramId", program},
            {"amountLe16Hex", encoded}, {"zoneId", zoneA}});
        s.sendStatusReply = account_test::encode({
            {"ok", true}, {"requestId", 42}, {"kind", "token_transfer"},
            {"status", "pending"}, {"signingSource", "software"},
            {"accountId", sender}, {"destinationAccountId", recipient},
            {"destinationInitialKey", ""}, {"tokenDefinitionId", definition},
            {"tokenProgramId", program}, {"amountLe16Hex", encoded}});
        backend.prepareTokenTransfer();
        backend.prepareTokenTransfer();
        QCOMPARE(s.pendingTokenTransferPrepares.size(), std::size_t(1));
        QCOMPARE(transfer().value("state"), QJsonValue("preparing"));
        auto prepared = std::move(s.pendingTokenTransferPrepares.front());
        s.pendingTokenTransferPrepares.clear();
        prepared();
        QCOMPARE(transfer().value("state"), QJsonValue("verifying"));
        account_test::finishSendStatus();
        QCOMPARE(transfer().value("state"), QJsonValue("prepared"));
        QCOMPARE(transfer().value("requestId"), QJsonValue("42"));

        // A malformed tip never reaches the Core. The fee preview is the
        // user's consent boundary; no execution is offered before it.
        backend.executeTokenTransfer("early");
        QCOMPARE(s.walletExecutes, 0);
        backend.reviewTokenTransferWithTip("01");
        QCOMPARE(s.reviews, 0);

        // A lost fee-preview reply cannot be treated as an unsent request.
        // The backend waits for the authoritative journal before offering
        // another review of the same saved request.
        auto executing = QJsonDocument::fromJson(s.sendStatusReply.toUtf8()).object();
        executing["status"] = "executing";
        s.sendStatusReply = account_test::encode(executing);
        s.reviewTransportFailure = true;
        backend.reviewTokenTransferWithTip("7");
        auto lost = std::move(s.pendingReview);
        s.pendingReview = {};
        lost();
        QVERIFY(backend.sendFeeReviewJson().isEmpty());
        backend.executeTokenTransfer("lost-preview");
        QCOMPARE(s.walletExecutes, 0);
        account_test::finishSendStatus();
        backend.reviewTokenTransferWithTip("7");
        QCOMPARE(s.reviews, 1);
        executing["status"] = "pending";
        s.sendStatusReply = account_test::encode(executing);
        backend.reconcileWalletReview(42);
        account_test::finishSendStatus();
        QCOMPARE(transfer().value("state"), QJsonValue("prepared"));
        s.reviewTransportFailure = false;

        s.reviewReply = account_test::encode({
            {"ok", true}, {"requestId", 42},
            {"feeReview", QJsonObject{{"kind", "public"},
                {"maxCharge", "1200"}, {"tip", "7"},
                {"feeAtHead", "900"}, {"payer", "Payer111"},
                {"height", "1667"}}}});
        backend.reviewTokenTransferWithTip("7");
        QCOMPARE(s.reviews, 2);
        QCOMPARE(s.lastReviewTip, QString("7"));
        auto review = std::move(s.pendingReview);
        s.pendingReview = {};
        QVERIFY(bool(review));
        review();
        QCOMPARE(QJsonDocument::fromJson(
            backend.sendFeeReviewJson().toUtf8()).object().value("tip"), QJsonValue("7"));
        backend.executeTokenTransfer("approved-attempt");
        QCOMPARE(s.walletExecutes, 1);
        QCOMPARE(s.lastWalletExecuteId, 42ULL);
        backend.executeTokenTransfer("duplicate-attempt");
        QCOMPARE(s.walletExecutes, 1);
        auto execution = std::move(s.pendingWalletExecute);
        s.pendingWalletExecute = {};
        execution();
        const auto outcome = QJsonDocument::fromJson(
            backend.sendExecuteOutcome().toUtf8()).object();
        QCOMPARE(outcome.value("attempt"), QJsonValue("approved-attempt"));
        QCOMPARE(outcome.value("state"), QJsonValue("submitted"));
    }

    void tokenDiscoveryRejectsStaleAndInvalidRequests() {
        useKeyAccounts();
        FieldWalletBackend backend;
        backend.refreshWallet();

        auto& s = account_test::state;
        const QString account = backend.accountId();
        const QString definition(64, 'e');

        backend.discoverToken(account, "invalid");
        QVERIFY(s.tokenDiscoveryRequests.isEmpty());

        backend.discoverToken(QString(64, 'f'), definition);
        QVERIFY(s.tokenDiscoveryRequests.isEmpty());

        s.tokenDiscoveryReply = account_test::encode({
            {"ok", false}, {"code", "lez_error"}
        });

        backend.discoverToken(account, definition);
        QCOMPARE(s.pendingTokenDiscoveries.size(), std::size_t(1));

        backend.clearTokenDiscovery();
        QVERIFY(backend.tokenDiscoveryJson().isEmpty());

        auto finish = std::move(s.pendingTokenDiscoveries.front());
        s.pendingTokenDiscoveries.clear();
        finish();

        QVERIFY(backend.tokenDiscoveryJson().isEmpty());

        backend.discoverToken(account, definition);
        QCOMPARE(s.pendingTokenDiscoveries.size(), std::size_t(1));

        backend.selectAccount(
            account == zerosId ? sevensId : zerosId);

        QVERIFY(backend.tokenDiscoveryJson().isEmpty());

        finish = std::move(s.pendingTokenDiscoveries.front());
        s.pendingTokenDiscoveries.clear();
        finish();

        QVERIFY(backend.tokenDiscoveryJson().isEmpty());
        QCOMPARE(s.sendPrepares, 0);
    }

    // ---- First-credit (keyed) send ----
    void keyedSendRoutesThroughInitialKeyApiAndVerifiesTheKey() {
        useKeyAccounts();
        FieldWalletBackend backend;
        backend.refreshWallet();
        auto& st = account_test::state;
        // Address-only keeps the ordinary API.
        backend.prepareWalletSend(sevensId, zerosId, "1");
        QCOMPARE(st.sendPrepares, 1);
        QCOMPARE(st.keyedSendPrepares, 0);
        account_test::finishSendPrepare();
        account_test::finishSendStatus();
        QCOMPARE(QJsonDocument::fromJson(backend.sendPreparedJson().toUtf8()).object()
                     .value("destinationInitialKey").toString(), QString());
    }

    void keyedSendPreparesAndVerifiesItsKey() {
        useKeyAccounts();
        FieldWalletBackend backend;
        backend.refreshWallet();   // selected: sevens
        auto& st = account_test::state;
        backend.prepareWalletSendWithInitialKey(sevensId, zerosId, zerosKey, "1");
        QCOMPARE(st.keyedSendPrepares, 1);
        QCOMPARE(st.sendInitialKey, zerosKey);
        QCOMPARE(st.sendRecipient, zerosId);
        account_test::finishSendPrepare();
        account_test::finishSendStatus();
        QVERIFY(backend.sendError().isEmpty());
        const auto verified = QJsonDocument::fromJson(backend.sendPreparedJson().toUtf8()).object();
        QCOMPARE(verified.value("destinationInitialKey").toString(), zerosKey);
    }

    void keyedSendRefusesMismatchedOrMissingKeysWithoutFallback() {
        useKeyAccounts();
        FieldWalletBackend backend;
        backend.refreshWallet();
        auto& st = account_test::state;
        for (const QString& bad : {sevensKey, QString(64, '0'),
                                   QStringLiteral("01") + zerosKey.mid(2), QString()}) {
            backend.prepareWalletSendWithInitialKey(sevensId, zerosId, bad, "1");
            QCOMPARE(st.sendPrepares, 0);   // neither keyed nor address-only
            QVERIFY(!backend.sendError().isEmpty());
        }
    }

    void keyedSendRejectsAStatusWithAnotherKey() {
        useKeyAccounts();
        FieldWalletBackend backend;
        backend.refreshWallet();
        auto& st = account_test::state;
        backend.prepareWalletSendWithInitialKey(sevensId, zerosId, zerosKey, "1");
        st.sendInitialKey.clear();   // core reports the request without the key
        account_test::finishSendPrepare();
        account_test::finishSendStatus();
        QVERIFY(backend.sendPreparedJson().isEmpty());
        QCOMPARE(backend.sendError(), QString("Prepared transaction verification failed."));
    }

    void recoveredKeyedRequestsKeepOnlyVerifiedKeys() {
        useKeyAccounts();
        FieldWalletBackend backend;
        backend.refreshWallet();   // selected: sevens
        const QString amount = "e8030000000000000000000000000000";
        auto pending = [&](const QString& key) {
            return account_test::encode({{"ok", true}, {"requests", QJsonArray{QJsonObject{
                {"requestId", 42}, {"accountId", sevensId}, {"destinationAccountId", zerosId},
                {"kind", "public_native_transfer"}, {"destinationInitialKey", key}, {"amountLe16Hex", amount},
                {"signingSource", "software"}, {"status", "pending"}}}}});
        };
        account_test::state.sendRecoveryReply = pending(zerosKey);
        backend.refreshPendingWalletTransactions();
        QVERIFY(backend.sendPendingTransactionsJson().contains(zerosKey));
        // A saved key that does not derive the recipient is never offered.
        account_test::state.sendRecoveryReply = pending(sevensKey);
        backend.refreshPendingWalletTransactions();
        QVERIFY(!backend.sendPendingTransactionsJson().contains(sevensKey));
        QVERIFY(!backend.sendPendingTransactionsJson().contains("\"requestId\":\"42\""));
    }

    void keyedSendStaleCallbackIsDropped() {
        useKeyAccounts();
        FieldWalletBackend backend;
        backend.refreshWallet();
        backend.prepareWalletSendWithInitialKey(sevensId, zerosId, zerosKey, "1");
        backend.selectAccount(zerosId);   // context change
        account_test::finishSendPrepare();
        QCOMPARE(account_test::state.sendStatusQueries, 0);
        QVERIFY(backend.sendPreparedJson().isEmpty());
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
            {"destinationAccountId", QString(64, 'd')}, {"destinationInitialKey", ""},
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
            {"destinationAccountId", QString(64, 'd')}, {"destinationInitialKey", ""},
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
        return account_test::encode({{"ok", true}, {"sharedWalletState", "available"}, {"wallets", QJsonArray{shared, named}}});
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
            QStringLiteral(R"({"ok":true,"sharedWalletState":"absent","wallets":[{"id":"default","configPath":"/c","storagePath":"/s"}]})")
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


    void onboardingPreferenceRequiresSuccessfulOpen() {
        auto& st = account_test::state;

        QJsonObject wallet{
            {"id", "default"},
            {"kind", "shared_default"},
            {"name", "LEZ Wallet"},
            {"configPath", "/test/vault-a/config.json"},
            {"storagePath", "/test/vault-a/storage.json"},
            {"recoveryPending", false}
        };

        st.savedWalletsReply = account_test::encode({
            {"ok", true},
            {"sharedWalletState", "available"},
            {"wallets", QJsonArray{wallet}}
        });

        st.statusReply = account_test::encode({
            {"ok", true}, {"state", "configured"},
            {"configPath", wallet.value("configPath")},
            {"storagePath", wallet.value("storagePath")}
        });

        FieldWalletBackend backend;
        backend.refreshWallet();
        QVERIFY(backend.preferredWalletKey().isEmpty());

        const QString key = savedWallets(backend)
            .first().toObject().value("walletKey").toString();
        QCOMPARE(key.size(), 64);

        st.statusReply = account_test::encode({
            {"ok", false}, {"code", "wallet_open_failed"}
        });

        backend.openWallet("/test/vault-a/config.json",
                           "/test/vault-a/storage.json", "wrong");

        QVERIFY(backend.preferredWalletKey().isEmpty());

        st.statusReply = account_test::encode({
            {"ok", true}, {"state", "open"},
            {"configPath", wallet.value("configPath")},
            {"storagePath", wallet.value("storagePath")},
            {"syncComplete", true}
        });

        // Pending recovery must not complete onboarding.
        wallet["recoveryPending"] = true;
        st.savedWalletsReply = account_test::encode({
            {"ok", true},
            {"sharedWalletState", "available"},
            {"wallets", QJsonArray{wallet}}
        });

        backend.openWallet("/test/vault-a/config.json",
                           "/test/vault-a/storage.json",
                           "test-unlock-phrase");

        QVERIFY(backend.preferredWalletKey().isEmpty());

        wallet["recoveryPending"] = false;
        st.savedWalletsReply = account_test::encode({
            {"ok", true},
            {"sharedWalletState", "available"},
            {"wallets", QJsonArray{wallet}}
        });

        backend.openWallet("/test/vault-a/config.json",
                           "/test/vault-a/storage.json",
                           "test-unlock-phrase");

        QCOMPARE(backend.preferredWalletKey(), key);

        st.statusReply = account_test::encode({
            {"ok", true}, {"state", "configured"},
            {"configPath", wallet.value("configPath")},
            {"storagePath", wallet.value("storagePath")}
        });

        FieldWalletBackend restarted;
        restarted.refreshWallet();
        QCOMPARE(restarted.preferredWalletKey(), key);

        // Failed authentication must preserve the preference.
        st.statusReply = account_test::encode({
            {"ok", false}, {"code", "wallet_open_failed"}
        });
        restarted.openWallet("/test/vault-a/config.json",
                             "/test/vault-a/storage.json", "wrong");

        QCOMPARE(restarted.preferredWalletKey(), key);

        // Failed discovery hides the preference from navigation.
        st.savedWalletsReply = QStringLiteral(R"({"ok":false})");
        restarted.refreshWallet();
        QVERIFY(restarted.preferredWalletKey().isEmpty());

        // A different profile must not inherit the preference.
        st.displayFile =
            settingsDir.filePath("onboarding-profile-b.ini");

        st.savedWalletsReply = account_test::encode({
            {"ok", true},
            {"sharedWalletState", "available"},
            {"wallets", QJsonArray{wallet}}
        });

        FieldWalletBackend otherProfile;
        otherProfile.refreshWallet();
        QVERIFY(otherProfile.preferredWalletKey().isEmpty());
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
                        {"destinationAccountId", otherId}, {"destinationInitialKey", ""},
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

        QCOMPARE(
            request.value("requestId").toInteger(),
            qint64(41));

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

        backend.rejectTransaction(42);

        QCOMPARE(
            account_test::state.approvalRejects,
            1);

        QCOMPARE(
            account_test::state.approvalExecutes,
            0);

        QCOMPARE(
            account_test::state.approvalKeycardExecutes,
            0);

        QCOMPARE(
            account_test::state.lastApprovalRequestId,
            qulonglong(42));

        QVERIFY(!backend.approvalBusy());

        QVERIFY(
            backend.approvalResult()
                .contains("rejected"));
    }

    void softwareExecutionUsesRegularSignerPath() {
        FieldWalletBackend backend;

        backend.executeTransaction(43);

        QCOMPARE(
            account_test::state.approvalExecutes,
            1);

        QCOMPARE(
            account_test::state.approvalKeycardExecutes,
            0);

        QCOMPARE(
            account_test::state.lastApprovalRequestId,
            qulonglong(43));

        QVERIFY(!backend.approvalBusy());
        QVERIFY(backend.approvalError().isEmpty());

        QVERIFY(
            backend.approvalResult()
                .contains("executed"));
    }

    void keycardExecutionRequiresPinAndUsesHardwarePath() {
        FieldWalletBackend backend;

        backend.executeKeycardTransaction(
            44,
            QString());

        QCOMPARE(
            account_test::state.approvalKeycardExecutes,
            0);

        QVERIFY(!backend.approvalError().isEmpty());

        backend.executeKeycardTransaction(
            44,
            QStringLiteral("123456"));

        QCOMPARE(
            account_test::state.approvalKeycardExecutes,
            1);

        QCOMPARE(
            account_test::state.approvalExecutes,
            0);

        QCOMPARE(
            account_test::state.lastKeycardRequestId,
            qulonglong(44));

        QVERIFY(!backend.approvalBusy());
        QVERIFY(backend.approvalError().isEmpty());

        QVERIFY(
            backend.approvalResult()
                .contains("executed"));
    }

};
QTEST_GUILESS_MAIN(AccountTests)
#include "test_accounts.moc"

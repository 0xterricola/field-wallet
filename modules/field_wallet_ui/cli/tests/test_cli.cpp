// field-wallet-cli command layer, end to end over Qt Remote Objects against
// the real FieldWalletBackend (Field's interface backend) with the account
// test stubs standing in for Field Core. Proves the CLI only drives the
// backend's own slots; the foundation exposes no send/approval commands.

#include "CliSession.h"
#include "JsonStdout.h"
#include "FieldWalletBackend.h"
#include "logos_sdk.h"

#include <QDir>
#include <QJsonArray>
#include <QJsonDocument>
#include <QRemoteObjectHost>
#include <QRemoteObjectNode>
#include <QSettings>
#include <QTemporaryDir>
#include <QTimer>
#include <QtTest/QTest>

#include <QFile>
#include <QProcess>

#include <cstdio>
#include <iostream>
#include <memory>

#include <fcntl.h>
#include <unistd.h>

using field_cli::CliSession;
using field_cli::CommandResult;

class CliTests : public QObject {
    Q_OBJECT
    QTemporaryDir settingsDir;
    const QString publicId = QString(64, 'a');

    std::unique_ptr<FieldWalletBackend> backend;
    std::unique_ptr<QRemoteObjectHost> host;
    std::unique_ptr<QRemoteObjectNode> node;
    std::unique_ptr<FieldWalletBackendReplica> replica;
    QTimer pump;
    int socketCount = 0;

    // Stands in for Field Core answering later, like the real IPC.
    void flushCore() {
        auto& st = account_test::state;
        account_test::finishSendPrepare();
        account_test::finishSendStatus();
        if (auto f = std::move(st.pendingReview)) { st.pendingReview = {}; f(); }
        if (auto f = std::move(st.pendingWalletExecute)) { st.pendingWalletExecute = {}; f(); }
        if (auto f = std::move(st.pendingPoll)) { st.pendingPoll = {}; f(); }
        account_test::finish();
    }

    CommandResult run(CliSession& cli, const QString& line) {
        return cli.run(line.split(QLatin1Char(' '), Qt::SkipEmptyParts));
    }

    void restartBackend() {
        cleanup();
        backend = std::make_unique<FieldWalletBackend>();
        backend->refreshWallet();
        const QUrl url(QStringLiteral("local:field-cli-test-%1-%2")
                           .arg(QCoreApplication::applicationPid()).arg(++socketCount));
        host = std::make_unique<QRemoteObjectHost>(url);
        QVERIFY(host->enableRemoting(backend.get()));
        node = std::make_unique<QRemoteObjectNode>();
        QVERIFY(node->connectToNode(url));
        replica.reset(node->acquire<FieldWalletBackendReplica>());
        QVERIFY(replica->waitForSource(5000));
    }

    void prepareUnsignedReply(const QString& maximum) {
        auto& state = account_test::state;
        state.unsignedReviewReply = account_test::encode({{"ok", true}, {"requestId", 42},
            {"feeReview", QJsonObject{{"kind", "public"}, {"maxCharge", maximum}, {"tip", "0"},
                {"payer", "Payer1111"}, {"limitChosenBy", "network_exact"},
                {"estimatedGas",QJsonObject{{"execution","0"},{"storage","554"}}},
                {"estimateUnavailable", false}, {"height", "12"}, {"feeAtHead", "900"},
                {"reserveAtHead", "900"}, {"nextReserveCeiling", "1013"},
                {"quoteNonce", "1"}, {"quoteZone", QString(64, 'f')}}}});
    }

private slots:
    // Regression for the closed-wallet CI step (jq: one document required):
    // after reserve(), only the result reaches the real stdout; output from
    // C stdio, iostreams, raw descriptor 1 and child processes goes to stderr.
    void jsonStdoutCarriesOnlyTheResultDocument() {
        int out[2], err[2];
        QVERIFY(::pipe(out) == 0 && ::pipe(err) == 0);
        std::fflush(stdout);
        std::fflush(stderr);
        std::cout.flush();
        const int savedOut = ::dup(STDOUT_FILENO), savedErr = ::dup(STDERR_FILENO);
        QVERIFY(savedOut >= 0 && savedErr >= 0);
        ::dup2(out[1], STDOUT_FILENO);
        ::dup2(err[1], STDERR_FILENO);
        ::close(out[1]);
        ::close(err[1]);

        field_cli::JsonStdout json;
        const bool reserved = json.reserve();
        const int reservedFd = json.fd();
        const bool cloexec = reservedFd >= 0 && (::fcntl(reservedFd, F_GETFD) & FD_CLOEXEC);
        std::printf("[2026-12-21 00:51:38.557] [out] [capability_module] stdio\n");
        std::fflush(stdout);
        std::cout << "[2026-12-21 00:51:38.558] [out] [lez_core] iostream" << std::endl;
        (void)!::write(STDOUT_FILENO, "raw-fd-1\n", 9);
        QProcess child;
        child.setProcessChannelMode(QProcess::ForwardedChannels);
        child.start(QStringLiteral("/bin/sh"), {QStringLiteral("-c"), QStringLiteral("echo child-stdout")});
        const bool childRan = child.waitForFinished(10000) && child.exitCode() == 0;
        const bool wrote = json.write("{\"ok\":true,\"executionAvailable\":false}");

        std::fflush(stdout);
        std::cout.flush();
        ::dup2(savedOut, STDOUT_FILENO);
        ::dup2(savedErr, STDERR_FILENO);
        ::close(savedOut);
        ::close(savedErr);
        if (reservedFd >= 0)
            ::close(reservedFd);
        auto drain = [](int fd) {
            QByteArray all;
            char buf[4096];
            for (ssize_t n; (n = ::read(fd, buf, sizeof buf)) > 0;)
                all.append(buf, n);
            ::close(fd);
            return all;
        };
        const QByteArray gotOut = drain(out[0]);
        const QByteArray gotErr = drain(err[0]);

        QVERIFY(reserved);
        QVERIFY(cloexec);
        QVERIFY(childRan);
        QVERIFY(wrote);
        QCOMPARE(gotOut, QByteArray("{\"ok\":true,\"executionAvailable\":false}\n"));
        QVERIFY(QJsonDocument::fromJson(gotOut).isObject());
        for (const char* noise : {"[capability_module] stdio", "[lez_core] iostream", "raw-fd-1", "child-stdout"})
            QVERIFY2(gotErr.contains(noise), noise);
    }

    // The CLI reserves stdout before the host or any module starts, and writes
    // its result only through JsonStdout.
    void cliReservesStdoutBeforeAnyModuleStarts() {
        QFile f(QStringLiteral(FIELD_CLI_SRC "/main.cpp"));
        QVERIFY(f.open(QIODevice::ReadOnly));
        const QString src = QString::fromUtf8(f.readAll());
        const int reserve = src.indexOf(QStringLiteral("jsonStdout.reserve()"));
        const int parsed = src.indexOf(QStringLiteral("parser.process(app);"));
        QVERIFY(parsed > 0 && reserve > parsed);
        for (const char* later : {"LogosCore core(", "core.start()", "viewHost.spawn(", "core.loadModule("})
            QVERIFY2(src.indexOf(QLatin1String(later)) > reserve, later);
        QVERIFY(!src.contains(QStringLiteral("std::cout")));
        QVERIFY(!src.contains(QStringLiteral("printf(")));
        QCOMPARE(src.count(QStringLiteral("jsonStdout.write(")), 1);
    }

    void initTestCase() {
        QVERIFY(settingsDir.isValid());
        QSettings::setPath(QSettings::NativeFormat, QSettings::UserScope, settingsDir.path());
        QCoreApplication::setOrganizationName("FieldCliTests");
        connect(&pump, &QTimer::timeout, this, [this] { flushCore(); });
        pump.start(5);
    }

    void init() {
        QSettings().clear();
        account_test::state = {};
        auto& s = account_test::state;
        s.displayFile = settingsDir.filePath("display-metadata.ini");
        s.inventories[s.storage] = {account_test::account(publicId, "public")};
        s.executionGatesOpen = true;

        restartBackend();
    }

    void receiveReturnsOnlyAnOwnedPublicAddress() {
        auto& state = account_test::state;
        const QString privateId(64, 'b');
        state.inventories[state.storage].append(account_test::account(privateId, "private"));
        restartBackend();
        CliSession cli(replica.get(), 1000);
        const auto explicitAddress = run(cli, "receive " + publicId.toUpper());
        QCOMPARE(explicitAddress.code, 0);
        QCOMPARE(explicitAddress.json.value("address").toString(), publicId);
        QVERIFY(!explicitAddress.json.contains("initialPublicKey"));
        QCOMPARE(run(cli, "receive " + privateId).json.value("error").toString(),
                 QString("public_receive_account_required"));
        QCOMPARE(run(cli, "receive " + QString(64, 'c')).json.value("error").toString(),
                 QString("receive_account_not_owned"));
        QCOMPARE(run(cli, "receive invalid").code, 1);
        const auto selected = replica->accountId();
        const auto inferred = run(cli, "receive");
        QCOMPARE(selected, publicId);
        QCOMPARE(inferred.json.value("address").toString(), publicId);
        QCOMPARE(replica->accountId(), selected);
    }

    void historyDistinguishesVerifiedEmptyUnavailableAndInFlight() {
        auto& st = account_test::state;
        CliSession cli(replica.get(), 1000);
        QCOMPARE(run(cli, "accounts").code, 0);
        const auto empty = run(cli, "history");
        QCOMPARE(empty.code, 0);
        QVERIFY(empty.json.value("requests").isArray());
        QVERIFY(empty.json.value("requests").toArray().isEmpty());

        st.transactionsReply = account_test::encode({{"ok", true}, {"requests",
            QJsonArray{QJsonObject{{"requestId", 42}, {"accountId", publicId},
                {"destinationAccountId", QString(64, 'd')},
                {"amountLe16Hex", "00010000000000000000000000000000"},
                {"outcome", "pending"}, {"txHash", ""}, {"pollable", false},
                {"feeReviewed", true}}}}});
        const auto listed = run(cli, "history");
        QCOMPARE(listed.code, 0);
        const auto row = listed.json.value("requests").toArray().at(0).toObject();
        QCOMPARE(row.value("requestId").toString(), QString("42"));
        QCOMPARE(row.value("outcome").toString(), QString("pending"));
        QCOMPARE(st.polls, 0);
        QCOMPARE(st.approvedExecutes, 0);

        st.transactionsReply = QStringLiteral("{\"ok\":true}");
        const auto malformed = run(cli, "history");
        QCOMPARE(malformed.code, 2);
        QCOMPARE(malformed.json.value("error").toString(), QString("wallet_history_unavailable"));
        QVERIFY(!malformed.json.contains("requests"));

        st.transactionsReply = QStringLiteral("{\"ok\":false}");
        QCOMPARE(run(cli, "history").code, 2);
        QVERIFY(!run(cli, "history").json.contains("requests"));

        st.transactionsReply.clear();
        st.deferTransactionList = true;
        CliSession shortTimeout(replica.get(), 200);
        const auto inFlight = run(shortTimeout, "history");
        QCOMPARE(inFlight.code, 4);
        QCOMPARE(inFlight.json.value("error").toString(), QString("wallet_history_timeout"));
        QVERIFY(!inFlight.json.contains("requests"));
        QVERIFY(st.pendingTransactionList);
        auto completeFirst = std::move(st.pendingTransactionList);
        QTimer::singleShot(20, this, [completeFirst] { completeFirst(); });
        const auto stale = run(shortTimeout, "history");
        QCOMPARE(stale.code, 4);
        QVERIFY(!stale.json.contains("requests"));
    }

    // Parity, read-only: history shows a foreign private send's recipient side
    // apart from the sender outcome. The CLI still has no private send command.
    void historyKeepsRecipientReceiptApartFromInclusion() {
        auto& st = account_test::state;
        CliSession cli(replica.get(), 1000);
        QCOMPARE(run(cli, "accounts").code, 0);
        st.transactionsReply = account_test::encode({{"ok", true}, {"requests",
            QJsonArray{QJsonObject{{"requestId", 42}, {"accountId", publicId},
                {"destinationAccountId", QString(64, '4')},
                {"amountLe16Hex", "00010000000000000000000000000000"},
                {"outcome", "included"}, {"txHash", QString(64, 'c')}, {"pollable", false},
                {"feeReviewed", true}, {"kind", "public_to_foreign_private_native_transfer"},
                {"recipientReceipt", QJsonObject{{"receipt", "pending_recipient_receive"},
                    {"senderCanConfirmCredit", false}, {"recipientActionRequired", true}}}}}}});
        const auto listed = run(cli, "history");
        QCOMPARE(listed.code, 0);
        const auto row = listed.json.value("requests").toArray().at(0).toObject();
        QCOMPARE(row.value("outcome").toString(), QString("included"));
        QCOMPARE(row.value("kind").toString(), QString("public_to_foreign_private_native_transfer"));
        QCOMPARE(row.value("recipientReceipt").toObject().value("receipt").toString(),
                 QString("pending_recipient_receive"));
        QVERIFY(row.value("recipientReceipt").toObject().value("recipientActionRequired").toBool());
        // CK4: the CLI sends every supported native route (below); it still
        // never receives a private payment.
        QVERIFY(CliSession::usage().contains("--to-keys"));
        QVERIFY(CliSession::usage().contains("no receive"));
    }

    void cleanup() {
        replica.reset();
        node.reset();
        host.reset();
        backend.reset();
    }

    void statusAndAccountsComeFromTheBackend() {
        CliSession cli(replica.get(), 5000);
        const auto status = run(cli, "status");
        QCOMPARE(status.code, int(field_cli::kOk));
        QCOMPARE(status.json.value("walletState").toString(), QString("open"));
        const auto accounts = run(cli, "accounts");
        QCOMPARE(accounts.code, int(field_cli::kOk));
        QVERIFY(QJsonDocument(accounts.json).toJson().contains(publicId.toUtf8()));
        QCOMPARE(run(cli, "nonsense").code, int(field_cli::kUsage));
    }

    void walletsListLabelsWithoutCachedAccountAddresses() {
        // The selected account is remembered per wallet for after unlock;
        // the wallet list (shown for locked wallets too) never carries it.
        auto& state = account_test::state;
        state.savedWalletsReply = account_test::encode({{"ok", true}, {"sharedWalletState", "available"},
                                                        {"wallets", QJsonArray{
            QJsonObject{{"id", "default"}, {"kind", "shared_default"},
                        {"configPath", state.storage + ".config"}, {"storagePath", state.storage},
                        {"accountId", QString(64, 'e')}, {"accountKind", "public"}}}}});
        restartBackend();
        QCOMPARE(replica->accountId(), publicId);   // the open wallet keeps its account
        CliSession cli(replica.get(), 5000);
        const auto wallets = run(cli, "wallets");
        QCOMPARE(wallets.code, int(field_cli::kOk));
        const QByteArray raw = QJsonDocument(wallets.json).toJson();
        QCOMPARE(wallets.json.value("wallets").toArray().size(), 1);
        QVERIFY(raw.contains("LEZ Wallet"));
        QVERIFY(!raw.contains("accountId"));
        QVERIFY(!raw.contains(publicId.toUtf8()));
        QVERIFY(!raw.contains(QString(64, 'e').toUtf8()));
        QCOMPARE(wallets.json.value("sharedWalletState").toString(), QString("available"));
    }

    void walletsRefusesAnUnverifiedInventory() {
        // A failed or inconsistent discovery is an error, not "no wallets".
        auto& state = account_test::state;
        for (const QString& reply : {QStringLiteral(R"({"ok":false,"code":"wallet_directory_read_failed"})"),
                                     QStringLiteral(R"({"ok":true,"wallets":[]})"),
                                     QStringLiteral(R"({"ok":true,"sharedWalletState":"available","wallets":[]})")}) {
            state.savedWalletsReply = reply;
            restartBackend();
            CliSession cli(replica.get(), 5000);
            const auto wallets = run(cli, "wallets");
            QCOMPARE(wallets.code, int(field_cli::kRefused));
            QCOMPARE(wallets.json.value("error").toString(), QString("wallet_discovery_failed"));
            QVERIFY(!wallets.json.contains("wallets"));
        }
        state.savedWalletsReply.clear();
    }

    void closedCommandsNeverAskForReviewOrExecution() {
        CliSession cli(replica.get(), 5000);
        for (const char* command : {"send", "approve", "create", "account-new", "reject", "shield", "send-token"})
            QCOMPARE(run(cli, command).code, int(field_cli::kUsage));
        QCOMPARE(run(cli, "zone bind anything").code, int(field_cli::kUsage));
        QCOMPARE(account_test::state.walletExecutes, 0);
    }

    void balanceOfKnownAccountAndUnknownAccountRefusal() {
        CliSession cli(replica.get(), 5000);
        QCOMPARE(run(cli, "accounts").code, int(field_cli::kOk));
        const auto known = run(cli, "balance " + publicId);
        QCOMPARE(known.code, int(field_cli::kOk));
        QCOMPARE(known.json.value("accountId").toString(), publicId);
        const auto unknown = run(cli, "balance " + QString(64, 'f'));
        QCOMPARE(unknown.code, int(field_cli::kRefused));
    }

    void unsignedReviewRequiresSeparateExactApprovalAcrossSessions() {
        QTemporaryDir session;
        QVERIFY(session.isValid());
        prepareUnsignedReply("20001");
        const QString recipient(64, 'd');
        CliSession preview(replica.get(), 5000, session.path());
        QCOMPARE(run(preview, "approve 42 --accept-max-charge 20001").json.value("error").toString(),
                 QString("review_receipt_missing_or_invalid"));
        const auto review = run(preview, "send --from " + publicId + " --to " + recipient +
                                         " --amount 256 --max-fee 20001");
        QCOMPARE(review.code, int(field_cli::kRefused));
        QCOMPARE(review.json.value("error").toString(), QString("approval_required"));
        QCOMPARE(review.json.value("requestId").toString(), QString("42"));
        QCOMPARE(review.json.value("feeReview").toObject().value("maxCharge").toString(), QString("20001"));
        const auto gas=review.json.value("feeReview").toObject().value("estimatedGas").toObject();
        QCOMPARE(gas.value("execution").toString(),QString("0"));
        QCOMPARE(gas.value("storage").toString(),QString("554"));
        QCOMPARE(account_test::state.unsignedReviews, 1);
        QCOMPARE(account_test::state.reviews, 1);
        QCOMPARE(account_test::state.walletExecutes, 0);
        const auto receipts = QDir(session.path()).entryList({"*.review"}, QDir::Files);
        QCOMPARE(receipts.size(), 1);
        const auto mode = QFile::permissions(QDir(session.path()).filePath(receipts.first()));
        QVERIFY(!(mode & (QFileDevice::ReadGroup | QFileDevice::ReadOther)));
        restartBackend();
        CliSession confirm(replica.get(), 5000, session.path());
        const auto mismatch = run(confirm, "approve 42 --accept-max-charge 20002");
        QCOMPARE(mismatch.json.value("error").toString(), QString("accepted_charge_differs_from_review"));
        QCOMPARE(account_test::state.reviews, 1);
        QCOMPARE(account_test::state.walletExecutes, 0);
        const auto submitted = run(confirm, "approve 42 --accept-max-charge 20001");
        QCOMPARE(submitted.code, int(field_cli::kOk));
        QCOMPARE(submitted.json.value("state").toString(), QString("submitted"));
        QCOMPARE(submitted.json.value("txHash").toString(), QString(64, 'e'));
        QCOMPARE(account_test::state.unsignedReviews, 2);
        QCOMPARE(account_test::state.approvedExecutes, 1);
        QCOMPARE(account_test::state.walletExecutes, 1);
        QCOMPARE(account_test::state.lastApprovedMaximum, QString("20001"));
    }

    void approvalRefusesChangedSavedIntent() {
        QTemporaryDir session;
        prepareUnsignedReply("20001");
        CliSession preview(replica.get(), 5000, session.path());
        const auto review = run(preview, "send --from " + publicId + " --to " + QString(64, 'd') +
                                         " --amount 256 --max-fee 20001");
        QCOMPARE(review.json.value("error").toString(), QString("approval_required"));
        account_test::state.sendRecipient = QString(64, 'e');
        restartBackend();
        CliSession confirm(replica.get(), 5000, session.path());
        const auto result = run(confirm, "approve 42 --accept-max-charge 20001");
        QCOMPARE(result.json.value("error").toString(), QString("pending_intent_mismatch"));
        QCOMPARE(account_test::state.unsignedReviews, 1);
        QCOMPARE(account_test::state.walletExecutes, 0);
    }

    void approvalRefusesNoncanonicalSavedFeeHeightAndBufferAsExactMaximum() {
        QTemporaryDir session;
        CliSession cli(replica.get(), 5000, session.path());
        auto result = run(cli, "send --from " + publicId + " --to " + QString(64, 'd') +
                              " --amount 256 --max-fee buffer:25");
        QCOMPARE(result.code, static_cast<int>(field_cli::kUsage));
        QCOMPARE(account_test::state.sendPrepares, 0);
        prepareUnsignedReply("20001");
        result = run(cli, "send --from " + publicId + " --to " + QString(64, 'd') +
                          " --amount 256 --max-fee 20001");
        QCOMPARE(result.json.value("error").toString(), QString("approval_required"));
        const auto receipts = QDir(session.path()).entryList({"*.review"}, QDir::Files);
        QCOMPARE(receipts.size(), 1);
        const QString path = QDir(session.path()).filePath(receipts.first());
        QFile receipt(path);
        QVERIFY(receipt.open(QIODevice::ReadOnly));
        auto record = QJsonDocument::fromJson(receipt.readAll()).object();
        receipt.close();
        for (const auto& bad : {QString("01"), QString("18446744073709551616"), QString("NaN")}) {
            record["quoteHeight"] = bad;
            QVERIFY(receipt.open(QIODevice::WriteOnly | QIODevice::Truncate));
            QVERIFY(receipt.write(QJsonDocument(record).toJson(QJsonDocument::Compact)) > 0);
            receipt.close();
            result = run(cli, "approve 42 --accept-max-charge 20001");
            QCOMPARE(result.json.value("error").toString(), QString("review_receipt_missing_or_invalid"));
            QCOMPARE(account_test::state.unsignedReviews, 1);
            QCOMPARE(account_test::state.walletExecutes, 0);
        }
    }

    void lostExecutionReplyIsUnknownAndRefusesRestartRetry() {
        QTemporaryDir session;
        prepareUnsignedReply("20001");
        CliSession preview(replica.get(), 5000, session.path());
        const auto review = run(preview, "send --from " + publicId + " --to " + QString(64, 'd') +
                                         " --amount 256 --max-fee 20001");
        QCOMPARE(review.json.value("error").toString(), QString("approval_required"));
        account_test::state.walletExecuteTransportFailure = true;
        restartBackend();
        CliSession confirmation(replica.get(), 5000, session.path());
        const auto first = run(confirmation, "approve 42 --accept-max-charge 20001");
        QCOMPARE(first.code, int(field_cli::kUnknownOutcome));
        QCOMPARE(first.json.value("error").toString(), QString("outcome_unknown"));
        QCOMPARE(account_test::state.approvedExecutes, 1);
        restartBackend();
        CliSession restarted(replica.get(), 5000, session.path());
        const auto retry = run(restarted, "approve 42 --accept-max-charge 20001");
        QCOMPARE(retry.code, int(field_cli::kUnknownOutcome));
        QCOMPARE(retry.json.value("code").toString(), QString("approval_already_attempted"));
        QCOMPARE(account_test::state.approvedExecutes, 1);
    }

    void refusesOwnedPrivateRecipientBeforePrepare() {
        QTemporaryDir session;
        const QString privateId(64, 'b');
        account_test::state.inventories[account_test::state.storage].append(
            account_test::account(privateId, "private"));
        restartBackend();
        CliSession cli(replica.get(), 5000, session.path());
        const auto refused = run(cli, "send --from " + publicId + " --to " + privateId +
                                      " --amount 256 --max-fee 20001");
        QCOMPARE(refused.json.value("error").toString(), QString("public_recipient_required"));
        QCOMPARE(account_test::state.sendPrepares, 0);
        QCOMPARE(account_test::state.walletExecutes, 0);
    }

    void dryRunReply(const QString& kind, const QString& charge, const QString& percent = "10") {
        account_test::state.reviewReply = account_test::encode({{"ok", true}, {"requestId", 42},
            {"feeReview", QJsonObject{{"kind", kind}, {"maxCharge", charge}, {"tip", "0"},
                {"payer", "Payer1111"}, {"feeAtHead", "900"}, {"height", "1667"},
                {"chargeIsMaximum", kind == "public"}, {"bufferPercent", percent}, {"reserveAtHead", "960"}, {"gasLimit", "409764"}}}});
    }

    static QString vpkHex() {
        QString hex;
        for (int i = 0; i < 384; ++i)
            hex += QStringLiteral("011000");
        return hex + QString(64, 'a');
    }

    // CK4: public -> owned private (shielding) from the CLI: dry-run review,
    // receipt, explicit approval of exactly the reviewed public maximum.
    void shieldingSendNeedsExactApprovalOfTheReviewedMaximum() {
        QTemporaryDir session;
        auto& st = account_test::state;
        const QString privateId(64, 'b');
        st.inventories[st.storage].append(account_test::account(privateId, "private"));
        st.executionStatusOverride = QJsonObject{{"submissionEnabled", true},
            {"feePolicyApproved", true}, {"blocker", ""}, {"shieldingSubmissionEnabled", true}};
        dryRunReply("public", "1200", "25");
        restartBackend();
        CliSession cli(replica.get(), 5000, session.path());
        const auto review = run(cli, "send --from " + publicId + " --to " + privateId + " --amount 256 --fee-buffer 25");
        QCOMPARE(review.json.value("error").toString(), QString("approval_required"));
        QCOMPARE(review.json.value("kind").toString(), QString("public_to_owned_private_native_transfer"));
        QCOMPARE(review.json.value("approveWith").toString(), QString("--accept-max-charge"));
        QCOMPARE(st.walletExecutes, 0);
        QCOMPARE(run(cli, "approve 42 --accept-reserve 1200").json.value("error").toString(),
                 QString("approval_flag_does_not_match_fee_kind"));
        QCOMPARE(run(cli, "approve 42 --accept-max-charge 1201").json.value("error").toString(),
                 QString("accepted_charge_differs_from_review"));
        QCOMPARE(st.walletExecutes, 0);
        restartBackend();
        CliSession confirm(replica.get(), 5000, session.path());
        const auto sent = run(confirm, "approve 42 --accept-max-charge 1200");
        QCOMPARE(sent.code, int(field_cli::kOk));
        QCOMPARE(sent.json.value("state").toString(), QString("submitted"));
        QCOMPARE(st.walletExecutes, 1);
        // Never a second submission of the same request.
        const auto again = run(confirm, "approve 42 --accept-max-charge 1200");
        QCOMPARE(again.json.value("code").toString(), QString("approval_already_attempted"));
        QCOMPARE(st.walletExecutes, 1);
    }

    // CK4: private -> another user's private account by public receive keys:
    // the reviewed private reserve is approved with --accept-reserve; a
    // changed reserve sends nothing and must be approved again; the result
    // reports pending recipient receipt, never credit.
    void foreignPrivateSendFromAPrivateAccountByReceiveKeys() {
        QTemporaryDir session;
        auto& st = account_test::state;
        const QString privateId(64, 'b');
        const QString npk(64, '4');
        st.inventories[st.storage].append(account_test::account(privateId, "private"));
        st.executionStatusOverride = QJsonObject{{"submissionEnabled", true},
            {"feePolicyApproved", true}, {"blocker", ""},
            {"foreignPrivateSendSubmissionEnabled", true}};
        st.foreignSenderPrivate = true;
        st.statusExtra = QJsonObject{
            {"recipientReceipt", QJsonObject{{"recipient", "foreign_private"},
                {"receipt", "pending_recipient_receive"}, {"senderCanConfirmCredit", false}}},
            {"recipientKeysFingerprint", "0123456789abcdef"}};
        dryRunReply("private", "1200");
        restartBackend();
        const QString keysPath = QDir(session.path()).filePath("recipient.keys");
        {
            QFile f(keysPath);
            QVERIFY(f.open(QIODevice::WriteOnly));
            f.write((npk + "\n" + vpkHex() + "\n").toUtf8());
        }
        CliSession cli(replica.get(), 5000, session.path());
        const auto review = run(cli, "send --from " + privateId + " --to-keys " + keysPath + " --amount 256");
        QCOMPARE(review.json.value("error").toString(), QString("approval_required"));
        QCOMPARE(review.json.value("kind").toString(), QString("private_to_foreign_private_native_transfer"));
        QCOMPARE(review.json.value("approveWith").toString(), QString("--accept-reserve"));
        QCOMPARE(review.json.value("recipientReceipt").toString(), QString("pending_recipient_receive"));
        QCOMPARE(st.lastForeignKeys, npk + "\n" + vpkHex() + "\n");
        QCOMPARE(st.walletExecutes, 0);

        // The reserve moved: nothing is sent; the new terms need approval.
        dryRunReply("private", "1300");
        restartBackend();
        CliSession changed(replica.get(), 5000, session.path());
        const auto moved = run(changed, "approve 42 --accept-reserve 1200");
        QCOMPARE(moved.json.value("error").toString(), QString("fee_changed_review_again"));
        QCOMPARE(st.walletExecutes, 0);
        restartBackend();
        CliSession confirm(replica.get(), 5000, session.path());
        const auto sent = run(confirm, "approve 42 --accept-reserve 1300");
        QCOMPARE(sent.code, int(field_cli::kOk));
        QCOMPARE(sent.json.value("recipientReceipt").toString(), QString("pending_recipient_receive"));
        QCOMPARE(st.walletExecutes, 1);
        QCOMPARE(run(confirm, "approve 42 --accept-reserve 1300").json.value("code").toString(),
                 QString("approval_already_attempted"));
        QCOMPARE(st.walletExecutes, 1);
    }

    // Entry can be idle while the async verified-zone preview is pending.
    // A partial scan then yields to another batch; only complete evidence is
    // eligible for this command's private balance.
    void privateBalanceWaitsForVerifiedZoneAndCompletedScan() {
        auto& st = account_test::state;
        const QString privateId(64, 'b');
        st.inventories[st.storage].append(account_test::account(privateId, "private"));
        st.deferZonePreview = true;
        st.deferAutoSync = true;
        st.autoSyncReply = account_test::encode({{"ok",true},{"syncComplete",false},{"code","sync_partial"},
            {"scanProgress",QJsonObject{{"startBlock",41},{"scannedBlock",42},{"targetBlock",43}}}});
        restartBackend();
        bool zoneReleased=false, partialReleased=false, completeReleased=false;
        QTimer delivery;
        delivery.setInterval(120);
        connect(&delivery,&QTimer::timeout,this,[&]{
            if(!zoneReleased && !st.pendingZonePreviews.empty()){
                zoneReleased=true; st.deferZonePreview=false;
                auto callbacks=std::move(st.pendingZonePreviews); st.pendingZonePreviews.clear();
                for(auto& cb:callbacks) cb();
            }else if(st.pendingAutoSync){
                if(!partialReleased){
                    partialReleased=true;
                    st.autoSyncReply=account_test::encode({{"ok",true},{"syncComplete",true},
                        {"privateSync",QJsonObject{{"state","synced"},{"lastSyncedMs",1700000000001.0},{"lastSyncedBlock",43}}},
                        {"scanProgress",QJsonObject{{"startBlock",42},{"scannedBlock",43},{"targetBlock",43}}}});
                }else{
                    completeReleased=true; st.deferAutoSync=false;
                }
                auto cb=std::move(st.pendingAutoSync); st.pendingAutoSync={}; cb();
            }
        });
        delivery.start();
        CliSession cli(replica.get(),3000);
        const auto result=run(cli,"balance "+privateId);
        delivery.stop();
        QVERIFY(zoneReleased && partialReleased && completeReleased);
        QCOMPARE(result.code,int(field_cli::kOk));
        QCOMPARE(result.json.value("privateStateSynced").toBool(),true);
        QCOMPARE(result.json.value("accountId").toString(),privateId);
        QCOMPARE(result.json.value("balanceBaseUnits").toString(),QString("22"));
        QCOMPARE(st.walletExecutes,0);
    }

    void privateBalanceAndSendRefuseUnverifiedZone() {
        auto& st=account_test::state;
        const QString privateId(64,'b');
        st.inventories[st.storage].append(account_test::account(privateId,"private"));
        st.deferZonePreview=true;
        restartBackend();
        CliSession cli(replica.get(),300);
        const auto result=run(cli,"balance "+privateId);
        QVERIFY(result.code!=field_cli::kOk);
        QVERIFY(!result.json.value("privateStateSynced").toBool());
        QCOMPARE(st.autoSyncs,0);
        const auto prepared=run(cli,"send --from "+privateId+" --to "+publicId+" --amount 1");
        QVERIFY(prepared.json.value("error").toString()!="approval_required");
        QCOMPARE(st.walletExecutes,0);
        QCOMPARE(st.deshieldingPrepares,0);
    }

    void privateBalanceRejectsScopeSwitchDuringZoneWait() {
        auto& st=account_test::state;
        const QString privateId(64,'b');
        st.inventories[st.storage].append(account_test::account(privateId,"private"));
        st.deferZonePreview=true;
        restartBackend();
        QTimer::singleShot(100,this,[&]{ backend->selectAccount(publicId); });
        CliSession cli(replica.get(),1200);
        const auto result=run(cli,"balance "+privateId);
        QCOMPARE(result.json.value("error").toString(),QString("private_sync_scope_changed"));
        QVERIFY(!result.json.value("privateStateSynced").toBool());
        QCOMPARE(st.autoSyncs,0);
        QCOMPARE(st.walletExecutes,0);
    }

    void privateBalanceRefusesMalformedScanEvenWhenIdle() {
        auto& st=account_test::state;
        const QString privateId(64,'b');
        st.inventories[st.storage].append(account_test::account(privateId,"private"));
        st.autoSyncReply=account_test::encode({{"ok",true},{"syncComplete",true}});
        restartBackend();
        CliSession cli(replica.get(),1000);
        const auto result=run(cli,"balance "+privateId);
        QVERIFY(result.code!=field_cli::kOk);
        QVERIFY(!result.json.value("privateStateSynced").toBool());
        QVERIFY(st.autoSyncs>0);
        QCOMPARE(st.walletExecutes,0);
    }

    void incompleteReceiveKeysAreRefusedAndPublicDefaultsToUnsignedQuote() {
        QTemporaryDir session;
        auto& st = account_test::state;
        st.executionStatusOverride = QJsonObject{{"submissionEnabled", true},
            {"feePolicyApproved", true}, {"blocker", ""},
            {"foreignPrivateSendSubmissionEnabled", true}};
        restartBackend();
        const QString keysPath = QDir(session.path()).filePath("incomplete.keys");
        {
            QFile f(keysPath);
            QVERIFY(f.open(QIODevice::WriteOnly));
            f.write((QString(64, '4') + "\n").toUtf8());
        }
        CliSession cli(replica.get(), 5000, session.path());
        const auto refused = run(cli, "send --from " + publicId + " --to-keys " + keysPath + " --amount 256");
        QCOMPARE(refused.json.value("error").toString(), QString("recipient_keys_invalid"));
        QCOMPARE(st.foreignPrivatePrepares, 0);
        const auto noMax = run(cli, "send --from " + publicId + " --to " + QString(64, 'd') + " --amount 256");
        QCOMPARE(noMax.json.value("error").toString(), QString("approval_required"));
        QCOMPARE(noMax.json.value("feeReview").toObject().value("maxCharge").toString(), QString("990"));
        QCOMPARE(st.lastReviewMaximum, QString("buffer:10"));
        QCOMPARE(st.signingReviews, 0);
        QCOMPARE(st.sendPrepares, 1);
        QCOMPARE(st.walletExecutes, 0);
    }

    void pollingReportsInclusionWithoutSubmitting() {
        const QString dest(64, 'd');
        account_test::state.transactionsReply = account_test::encode({{"ok", true}, {"requests",
            QJsonArray{QJsonObject{{"requestId", 42}, {"accountId", publicId},
                {"destinationAccountId", dest}, {"amountLe16Hex", "00010000000000000000000000000000"},
                {"outcome", "included"}, {"txHash", QString(64, 'e')}, {"pollable", false},
                {"feeReviewed", true}}}}});
        CliSession cli(replica.get(), 5000);
        const auto seen = run(cli, "poll 42");
        QCOMPARE(seen.code, int(field_cli::kOk));
        QCOMPARE(seen.json.value("request").toObject().value("outcome").toString(), QString("included"));
        QCOMPARE(account_test::state.polls, 1);
        QCOMPARE(account_test::state.walletExecutes, 0);
    }

    void passwordFileRejectsWorldReadableAndNonRegularPaths() {
        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        const QString pw = dir.filePath("pw");
        QFile f(pw);
        QVERIFY(f.open(QIODevice::WriteOnly));
        f.write("disposable\\n");
        f.close();
        QVERIFY(f.setPermissions(QFileDevice::ReadOwner | QFileDevice::WriteOwner | QFileDevice::ReadOther));
        CliSession cli(replica.get(), 5000);
        const auto file = cli.openForInspection("/x/config.json", "/x/storage.json", pw);
        QCOMPARE(file.json.value("error").toString(), QString("password_file_not_owner_only_regular"));
        const auto folder = cli.openForInspection("/x/config.json", "/x/storage.json", dir.path());
        QCOMPARE(folder.json.value("error").toString(), QString("password_file_not_owner_only_regular"));
    }
};

QTEST_GUILESS_MAIN(CliTests)
#include "test_cli.moc"

// field-wallet-cli command layer, end to end over Qt Remote Objects against
// the real FieldWalletBackend (Field's interface backend) with the account
// test stubs standing in for Field Core. Proves the CLI only drives the
// backend's own slots; the foundation exposes no send/approval commands.

#include "CliSession.h"
#include "FieldWalletBackend.h"
#include "logos_sdk.h"

#include <QJsonArray>
#include <QJsonDocument>
#include <QRemoteObjectHost>
#include <QRemoteObjectNode>
#include <QSettings>
#include <QTemporaryDir>
#include <QTimer>
#include <QtTest/QTest>

#include <memory>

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
        account_test::finish();
    }

    CommandResult run(CliSession& cli, const QString& line) {
        return cli.run(line.split(QLatin1Char(' '), Qt::SkipEmptyParts));
    }

private slots:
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

    void closedCommandsNeverAskForReviewOrExecution() {
        CliSession cli(replica.get(), 5000);
        for (const char* command : {"send", "approve", "create", "account-new", "reject"})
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

// Headless CLI host for the existing Field Wallet UI backend.
// Uses the packaged UI module credential; it defines no extra RPC surface.

#include "CliSession.h"
#include "JsonStdout.h"
#include "ViewModuleHost.h"
#include "logos_api.h"
#include "logos_consumer.h"
#include "logos_host_core.h"
#include "rep_FieldWalletBackend_replica.h"

#include <QCommandLineOption>
#include <QCommandLineParser>
#include <QCoreApplication>
#include <QDir>
#include <QEventLoop>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QRemoteObjectNode>
#include <QTextStream>
#include <QTimer>

#include <cstdio>
#include <iostream>
#include <memory>
#include <string>

#include <cerrno>
#include <sys/stat.h>
#include <unistd.h>

namespace {

QJsonObject readJsonFile(const QString& path)
{
    QFile f(path);
    return f.open(QIODevice::ReadOnly) ? QJsonDocument::fromJson(f.readAll()).object()
                                       : QJsonObject();
}

// The backend library the installed module DECLARES (manifest.json "main",
// by variant, then metadata.json "main" with the platform suffix). Never a
// guess among files in the directory.
QString declaredBackendLib(const QString& dir)
{
    const QJsonObject manifest = readJsonFile(dir + QStringLiteral("/manifest.json"));
    const QJsonObject metadata = readJsonFile(dir + QStringLiteral("/metadata.json"));
    QString variant;
    {
        QFile f(dir + QStringLiteral("/variant"));
        if (f.open(QIODevice::ReadOnly))
            variant = QString::fromUtf8(f.readAll()).trimmed();
    }
    const QJsonValue main = manifest.value(QStringLiteral("main"));
    if (main.isObject()) {
        const QJsonObject byVariant = main.toObject();
        QStringList keys;
        if (!variant.isEmpty() && byVariant.contains(variant))
            keys << variant;
        for (const QString& k : byVariant.keys())
            if (k != variant)
                keys << k;
        for (const QString& k : keys) {
            const QString path = dir + QLatin1Char('/') + byVariant.value(k).toString();
            if (!byVariant.value(k).toString().isEmpty() && QFile::exists(path))
                return path;
        }
        return {};
    }
    if (main.isString() && !main.toString().isEmpty()) {
        const QString path = dir + QLatin1Char('/') + main.toString();
        return QFile::exists(path) ? path : QString();
    }
    // A logical name: spelled out with the platform prefix and suffix, as
    // logos-standalone-app does.
    const QString name = metadata.value(QStringLiteral("main")).toString().trimmed();
    if (name.isEmpty())
        return {};
#if defined(Q_OS_MAC)
    const QStringList candidates{name + ".dylib", "lib" + name + ".dylib"};
#elif defined(Q_OS_WIN)
    const QStringList candidates{name + ".dll", "lib" + name + ".dll"};
#else
    const QStringList candidates{"lib" + name + ".so", name + ".so"};
#endif
    for (const QString& candidate : candidates) {
        const QString path = dir + QLatin1Char('/') + candidate;
        if (QFile::exists(path))
            return path;
    }
    return {};
}

bool prepareSession(const QString& session)
{
    const QByteArray path = QFile::encodeName(session);
    if (::mkdir(path.constData(), 0700) != 0 && errno != EEXIST)
        return false;
    struct stat st {};
    return ::lstat(path.constData(), &st) == 0 && S_ISDIR(st.st_mode) &&
           st.st_uid == ::geteuid() && (st.st_mode & 0777) == 0700;
}

// The single result document of this invocation (see JsonStdout.h).
field_cli::JsonStdout jsonStdout;

void printJson(const QJsonObject& json)
{
    jsonStdout.write(QJsonDocument(json).toJson(QJsonDocument::Compact).toStdString());
}

} // namespace

int main(int argc, char* argv[])
{
    QCoreApplication app(argc, argv);
    QCoreApplication::setApplicationName(QStringLiteral("field-wallet-cli"));

    QCommandLineParser parser;
    parser.setApplicationDescription(QStringLiteral(
        "Field Wallet CLI. Public native sends use unsigned review and explicit approval.\n\n") + field_cli::CliSession::usage());
    parser.addHelpOption();
    QCommandLineOption sessionOpt(QStringLiteral("session"),
        QStringLiteral("Dedicated local owner-only session directory; do not use a Basecamp profile."),
        QStringLiteral("dir"));
    QCommandLineOption modulesOpt(QStringLiteral("modules-dir"),
        QStringLiteral("Directory holding Field Core and required host modules (repeatable); no competing LEZ Core."),
        QStringLiteral("dir"));
    QCommandLineOption uiOpt(QStringLiteral("ui-module"),
        QStringLiteral("Installed field_wallet_ui module directory."), QStringLiteral("dir"));
    QCommandLineOption walletConfigOpt(QStringLiteral("wallet-config"),
        QStringLiteral("Open this wallet config before the command."), QStringLiteral("path"));
    QCommandLineOption walletStorageOpt(QStringLiteral("wallet-storage"),
        QStringLiteral("Open this wallet storage before the command."), QStringLiteral("path"));
    QCommandLineOption passwordFileOpt(QStringLiteral("password-file"),
        QStringLiteral("Owner-only file holding the wallet password."), QStringLiteral("path"));
    QCommandLineOption timeoutOpt(QStringLiteral("timeout"),
        QStringLiteral("Per-step timeout in seconds (default 180)."), QStringLiteral("s"),
        QStringLiteral("180"));
    parser.addOptions({sessionOpt, modulesOpt, uiOpt, walletConfigOpt, walletStorageOpt,
                       passwordFileOpt, timeoutOpt});
    parser.setOptionsAfterPositionalArgumentsMode(QCommandLineParser::ParseAsPositionalArguments);
    parser.addPositionalArgument(QStringLiteral("command"), QStringLiteral("Command and its arguments."));
    parser.process(app);   // --help / --version print to stdout and exit here

    // From here on stdout carries only this invocation's JSON result; module
    // relay output, library logs and children go to stderr.
    if (!jsonStdout.reserve()) {
        printJson({{"ok", false}, {"error", "stdout_unavailable"}});
        return field_cli::kUsage;
    }

    const QStringList command = parser.positionalArguments();
    if (command.isEmpty() || !parser.isSet(sessionOpt) || !parser.isSet(uiOpt)) {
        std::cerr << field_cli::CliSession::usage().toStdString();
        return field_cli::kUsage;
    }
    const QString usageError = field_cli::CliSession::usageError(command);
    if (!usageError.isEmpty()) {
        printJson({{"ok", false}, {"error", usageError}});
        return field_cli::kUsage;
    }
    const int timeoutMs = qBound(5, parser.value(timeoutOpt).toInt(), 3600) * 1000;

    const QString session = QFileInfo(parser.value(sessionOpt)).absoluteFilePath();
    if (!prepareSession(session)) {
        printJson({{"ok", false}, {"error", "session_dir_unusable"}});
        return field_cli::kUsage;
    }

    const QString uiDir = QFileInfo(parser.value(uiOpt)).absoluteFilePath();
    const QJsonObject uiMetadata = readJsonFile(uiDir + QStringLiteral("/metadata.json")).isEmpty()
        ? readJsonFile(uiDir + QStringLiteral("/manifest.json"))
        : readJsonFile(uiDir + QStringLiteral("/metadata.json"));
    const QString backendLib = declaredBackendLib(uiDir);
    if (uiMetadata.value(QStringLiteral("name")).toString() != QStringLiteral("field_wallet_ui") ||
        backendLib.isEmpty()) {
        printJson({{"ok", false}, {"error", "ui_module_not_found"}});
        return field_cli::kUsage;
    }

    logos::host::LogosCore::Config config;
    QStringList modulesDirs = parser.values(modulesOpt);
    if (modulesDirs.isEmpty())
        modulesDirs << QDir::cleanPath(QCoreApplication::applicationDirPath() + "/../modules");
    for (const QString& dir : modulesDirs)
        config.modulesDirs.push_back(QFileInfo(dir).absoluteFilePath().toStdString());
    config.persistenceBasePath = (session + QStringLiteral("/module_data")).toStdString();
    logos::host::LogosCore core(argc, argv, std::move(config));
    core.start();

    for (const QJsonValue& dep : uiMetadata.value(QStringLiteral("dependencies")).toArray()) {
        const QString name = dep.isObject() ? dep.toObject().value(QStringLiteral("name")).toString()
                                            : dep.toString();
        if (!name.isEmpty() && !core.loadModule(name.toStdString(), LOGOS_LOAD_REQUIRED_AND_OPTIONAL)) {
            printJson({{"ok", false}, {"error", "dependency_not_loaded"}, {"module", name}});
            return field_cli::kUsage;
        }
    }

    // field_wallet_ui gets its own credential, exactly as in the standalone
    // app: Field Core then sees its interface module, never this host.
    auto* hostApi = new LogosAPI(QStringLiteral("standalone"), &app);
    const logos::ConsumerIdentity consumer =
        logos::admitConsumer(QStringLiteral("field_wallet_ui"), hostApi, &app);
    if (!consumer) {
        printJson({{"ok", false}, {"error", "ui_module_not_admitted"}});
        return field_cli::kUsage;
    }

    ViewModuleHost viewHost;
    if (!viewHost.spawn(QStringLiteral("field_wallet_ui"), backendLib, consumer.credential)) {
        printJson({{"ok", false}, {"error", "ui_host_spawn_failed"}});
        return field_cli::kUsage;
    }
    {
        QEventLoop wait;
        bool ready = false;
        QObject::connect(&viewHost, &ViewModuleHost::ready, &wait, [&] { ready = true; wait.quit(); });
        QTimer::singleShot(30000, &wait, &QEventLoop::quit);
        wait.exec();
        if (!ready) {
            viewHost.stop();
            printJson({{"ok", false}, {"error", "ui_host_not_ready"}});
            return field_cli::kTimeout;
        }
    }

    QRemoteObjectNode node;
    node.connectToNode(QUrl(QStringLiteral("local:") + viewHost.socketName()));
    std::unique_ptr<FieldWalletBackendReplica> backend(
        // Official pinned logos-view-module-runtime does not expose
        // ViewModuleHost::sourceName(). The typed source name is the class
        // declared in FieldWalletBackend.rep and published by the plugin.
        node.acquire<FieldWalletBackendReplica>(QStringLiteral("FieldWalletBackend")));
    if (!backend || !backend->waitForSource(30000)) {
        viewHost.stop();
        printJson({{"ok", false}, {"error", "backend_unavailable"}});
        return field_cli::kTimeout;
    }

    field_cli::CliSession cli(backend.get(), timeoutMs, session);
    if (parser.isSet(walletConfigOpt) || parser.isSet(walletStorageOpt) ||
        parser.isSet(passwordFileOpt)) {
        const auto opened = cli.openForInspection(parser.value(walletConfigOpt),
                                                 parser.value(walletStorageOpt),
                                                 parser.value(passwordFileOpt));
        if (opened.code != field_cli::kOk) {
            printJson(opened.json);
            viewHost.stop();
            return opened.code;
        }
    }
    const field_cli::CommandResult result = cli.run(command);
    printJson(result.json);

    backend.reset();
    viewHost.stop();
    return result.code;
}

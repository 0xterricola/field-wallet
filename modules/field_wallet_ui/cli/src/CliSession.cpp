#include "CliSession.h"

#include <QCoreApplication>
#include <QElapsedTimer>
#include <QEventLoop>
#include <QFile>
#include <QFileDevice>
#include <QJsonArray>
#include <QJsonDocument>
#include <QRemoteObjectPendingReply>
#include <QThread>

#include <fcntl.h>
#include <sys/stat.h>
#include <unistd.h>

namespace field_cli {

namespace {

QJsonObject parseObject(const QString& text)
{
    const QJsonDocument doc = QJsonDocument::fromJson(text.toUtf8());
    return doc.isObject() ? doc.object() : QJsonObject();
}

QJsonValue parseValue(const QString& text)
{
    if (text.isEmpty())
        return QJsonValue();
    const QJsonDocument doc = QJsonDocument::fromJson(text.toUtf8());
    if (doc.isObject())
        return doc.object();
    if (doc.isArray())
        return doc.array();
    return QJsonValue();
}

CommandResult fail(int code, const QString& error, QJsonObject extra = {})
{
    extra.insert(QStringLiteral("ok"), false);
    extra.insert(QStringLiteral("error"), error);
    return {code, extra};
}

CommandResult ok(QJsonObject json = {})
{
    json.insert(QStringLiteral("ok"), true);
    return {kOk, json};
}

// Open once, without following a final symlink or blocking on a FIFO. Check
// the descriptor we actually read, not a path that can change after checking.
bool readSecretFile(const QString& path, QString& out, QString& error)
{
    const QByteArray native = QFile::encodeName(path);
    const int fd = ::open(native.constData(), O_RDONLY | O_NOFOLLOW | O_CLOEXEC | O_NONBLOCK);
    if (fd < 0) {
        error = QStringLiteral("password_file_unreadable");
        return false;
    }
    struct stat st {};
    if (::fstat(fd, &st) != 0 || !S_ISREG(st.st_mode) ||
        st.st_uid != ::geteuid() || (st.st_mode & 077) != 0 ||
        st.st_size <= 0 || st.st_size > 4096) {
        ::close(fd);
        error = QStringLiteral("password_file_not_owner_only_regular");
        return false;
    }
    QFile f;
    if (!f.open(fd, QIODevice::ReadOnly, QFileDevice::AutoCloseHandle)) {
        ::close(fd);
        error = QStringLiteral("password_file_unreadable");
        return false;
    }
    QByteArray bytes = f.read(4097);
    if (f.error() != QFileDevice::NoError || bytes.size() > 4096 || bytes.contains('\0')) {
        bytes.fill('\0');
        error = QStringLiteral("password_file_invalid");
        return false;
    }
    out = QString::fromUtf8(bytes);
    bytes.fill('\0');
    while (out.endsWith(QLatin1Char('\n')) || out.endsWith(QLatin1Char('\r')))
        out.chop(1);
    if (out.isEmpty()) {
        error = QStringLiteral("password_empty");
        return false;
    }
    return true;
}

} // namespace

CliSession::CliSession(FieldWalletBackendReplica* backend, int timeoutMs)
    : m_backend(backend), m_timeoutMs(timeoutMs)
{
}

QString CliSession::usage()
{
    return QStringLiteral(
        "field-wallet-cli --session DIR [host options] <command> [args]\n"
        "Inspection only: status | wallets | accounts | balance [ACCOUNT_ID] | zone\n"
        "An existing disposable wallet can be opened locally with the host options.\n"
        "No wallet creation, send, approval, account creation or zone binding commands.\n"
        "Exit codes: 0 ok, 1 usage, 2 refused, 4 timeout.\n");
}

bool CliSession::waitUntil(const std::function<bool()>& done, int timeoutMs)
{
    QElapsedTimer timer;
    timer.start();
    while (!done()) {
        if (timer.elapsed() > timeoutMs)
            return false;
        QCoreApplication::processEvents(QEventLoop::AllEvents, 20);
        QThread::msleep(5);
    }
    return true;
}

bool CliSession::barrier()
{
    // Slot calls and this ping travel in order over the one connection, and
    // the source answers the ping only after it ran every earlier slot, with
    // their property updates sent first.
    QRemoteObjectPendingReply<QString> reply = m_backend->ping();
    return reply.waitForFinished(m_timeoutMs) && !reply.error();
}

bool CliSession::waitIdle()
{
    return waitUntil([this] {
        return !m_backend->walletBusy() && !m_backend->walletSwitchBusy() &&
               !m_backend->accountBusy();
    }, m_timeoutMs);
}

CommandResult CliSession::run(const QStringList& args)
{
    if (args.isEmpty())
        return fail(kUsage, QStringLiteral("no_command"));
    const QString command = args.first();
    const QStringList rest = args.mid(1);
    if (command != QStringLiteral("status") && command != QStringLiteral("wallets") &&
        command != QStringLiteral("accounts") && command != QStringLiteral("balance") &&
        command != QStringLiteral("zone"))
        return fail(kUsage, QStringLiteral("unknown_command"));
    if ((command != QStringLiteral("balance") && !rest.isEmpty()) ||
        (command == QStringLiteral("balance") && rest.size() > 1))
        return fail(kUsage, QStringLiteral("unexpected_arguments"));
    if (!waitUntil([this] { return m_backend->ready(); }, m_timeoutMs))
        return fail(kTimeout, QStringLiteral("backend_not_ready"));
    if (command == QStringLiteral("status")) return status();
    if (command == QStringLiteral("wallets")) return wallets();
    if (command == QStringLiteral("accounts")) return accounts();
    if (command == QStringLiteral("balance")) return balance(rest);
    return zone();
}

CommandResult CliSession::status()
{
    m_backend->refreshWallet();
    m_backend->refreshExecutionAvailability();
    if (!barrier() || !waitIdle())
        return fail(kTimeout, QStringLiteral("status_timeout"));
    return ok({
        {"walletState", m_backend->walletState()},
        {"syncIncomplete", m_backend->syncIncomplete()},
        {"accountId", m_backend->accountId()},
        {"accountKind", m_backend->accountKind()},
        {"accounts", parseValue(m_backend->accountsJson())},
        {"executionAvailable", m_backend->walletExecutionAvailable()},
        {"executionBlocker", m_backend->walletExecutionBlocker()},
        {"walletError", m_backend->walletError()},
    });
}

CommandResult CliSession::wallets()
{
    m_backend->refreshWallet();
    if (!barrier() || !waitIdle())
        return fail(kTimeout, QStringLiteral("wallets_timeout"));
    const QJsonValue wallets = parseValue(m_backend->savedWalletsJson());
    if (!wallets.isArray())
        return fail(kRefused, QStringLiteral("wallet_list_unavailable"));
    return ok({{"wallets", wallets}});
}

CommandResult CliSession::openForInspection(const QString& config, const QString& storage,
                                            const QString& passwordFile)
{
    if (config.isEmpty() || storage.isEmpty() || passwordFile.isEmpty())
        return fail(kUsage, QStringLiteral("all_wallet_open_options_required"));
    if (!waitUntil([this] { return m_backend->ready(); }, m_timeoutMs))
        return fail(kTimeout, QStringLiteral("backend_not_ready"));
    QString password, error;
    if (!readSecretFile(passwordFile, password, error))
        return fail(kRefused, error);

    const QString attempt = QStringLiteral("cli-open-%1-%2")
        .arg(QCoreApplication::applicationPid()).arg(++m_attempt);
    m_backend->openWalletAttempt(attempt, config, storage, password);
    password.fill(QLatin1Char('\0'));
    if (!barrier() || !waitUntil([this, &attempt] {
            return parseObject(m_backend->walletOpenOutcome())
                       .value(QStringLiteral("attempt")).toString() == attempt;
        }, m_timeoutMs))
        return fail(kTimeout, QStringLiteral("open_timeout"));
    const QJsonObject outcome = parseObject(m_backend->walletOpenOutcome());
    if (!outcome.value(QStringLiteral("ok")).toBool())
        return fail(kRefused, QStringLiteral("open_failed"),
                    {{"code", outcome.value(QStringLiteral("code"))},
                     {"walletError", m_backend->walletError()}});
    if (!waitUntil([this] { return m_backend->accountsLoaded(); }, m_timeoutMs) || !waitIdle())
        return fail(kTimeout, QStringLiteral("open_inventory_timeout"));
    return ok({{"walletState", m_backend->walletState()},
               {"syncIncomplete", m_backend->syncIncomplete()},
               {"accounts", parseValue(m_backend->accountsJson())}});
}

CommandResult CliSession::accounts()
{
    if (m_backend->walletState() != QStringLiteral("open"))
        return fail(kRefused, QStringLiteral("wallet_not_open"));
    if (!waitUntil([this] { return m_backend->accountsLoaded(); }, m_timeoutMs))
        return fail(kTimeout, QStringLiteral("account_inventory_timeout"));
    return ok({{"accounts", parseValue(m_backend->accountsJson())},
               {"selected", m_backend->accountId()}});
}

bool CliSession::selectAccountId(const QString& id, CommandResult& failure)
{
    if (m_backend->walletState() != QStringLiteral("open")) {
        failure = fail(kRefused, QStringLiteral("wallet_not_open"));
        return false;
    }
    if (m_backend->accountId().compare(id, Qt::CaseInsensitive) == 0 && !m_backend->accountBusy())
        return true;
    m_backend->selectAccount(id);
    if (!barrier() || !waitIdle() ||
        m_backend->accountId().compare(id, Qt::CaseInsensitive) != 0) {
        failure = fail(kRefused, QStringLiteral("account_not_selectable"), {{"accountId", id}});
        return false;
    }
    return true;
}

CommandResult CliSession::balance(const QStringList& args)
{
    if (m_backend->walletState() != QStringLiteral("open"))
        return fail(kRefused, QStringLiteral("wallet_not_open"));
    if (!waitUntil([this] { return m_backend->accountsLoaded(); }, m_timeoutMs))
        return fail(kTimeout, QStringLiteral("account_inventory_timeout"));
    CommandResult failure;
    if (!args.isEmpty() && !selectAccountId(args[0].toLower(), failure))
        return failure;
    if (m_backend->accountId().isEmpty())
        return fail(kRefused, QStringLiteral("no_account_selected"));
    return ok({{"accountId", m_backend->accountId()},
               {"accountKind", m_backend->accountKind()},
               {"balanceBaseUnits", m_backend->balanceRaw()},
               {"syncIncomplete", m_backend->syncIncomplete()}});
}

CommandResult CliSession::zone()
{
    m_backend->refreshZoneBinding();
    if (!barrier() || !waitUntil([this] {
            return !m_backend->zoneBindingJson().isEmpty() ||
                   !m_backend->zoneBindingError().isEmpty();
        }, m_timeoutMs))
        return fail(kTimeout, QStringLiteral("zone_timeout"));
    const QJsonObject zone = parseObject(m_backend->zoneBindingJson());
    if (!m_backend->zoneBindingError().isEmpty() || zone.isEmpty())
        return fail(kRefused, QStringLiteral("zone_unavailable"));
    return ok({{"zoneBinding", zone}});
}

} // namespace field_cli

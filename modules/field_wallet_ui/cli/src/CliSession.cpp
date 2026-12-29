#include "CliSession.h"

#include <QCoreApplication>
#include <QCryptographicHash>
#include <QDir>
#include <QFileInfo>
#include <QUuid>
#include <QElapsedTimer>
#include <QEventLoop>
#include <QFile>
#include <QFileDevice>
#include <QJsonArray>
#include <QJsonDocument>
#include <QRemoteObjectPendingReply>
#include <QThread>
#include <QScopeGuard>
#include <QVector>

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

bool isHexId(const QString& value)
{
    if (value.size() != 64)
        return false;
    for (const QChar c : value) {
        const QChar lower = c.toLower();
        if ((lower < QLatin1Char('0') || lower > QLatin1Char('9')) &&
            (lower < QLatin1Char('a') || lower > QLatin1Char('f')))
            return false;
    }
    return true;
}

QString nativeAmountHex(const QString& value)
{
    if (value.isEmpty() || value.size() > 39 || value.startsWith(QLatin1Char('0')))
        return {};
    using Wide = unsigned __int128;
    constexpr Wide largest = ~Wide(0);
    Wide n = 0;
    for (const QChar c : value) {
        if (c < QLatin1Char('0') || c > QLatin1Char('9'))
            return {};
        const unsigned digit = c.unicode() - '0';
        if (n > (largest - digit) / 10)
            return {};
        n = n * 10 + digit;
    }
    QByteArray littleEndian(16, '\0');
    for (int i = 0; i < 16; ++i) {
        littleEndian[i] = static_cast<char>(n & 0xff);
        n >>= 8;
    }
    return QString::fromLatin1(littleEndian.toHex());
}

bool canonicalFeeHeight(const QJsonValue& field, qulonglong& height)
{
    if (!field.isString())
        return false;
    bool valid = false;
    const QString text = field.toString();
    height = text.toULongLong(&valid);
    return valid && QString::number(height) == text;
}

qulonglong parseRequestId(const QString& id)
{
    bool valid = false;
    const qulonglong number = id.toULongLong(&valid);
    return valid && number != 0 && number <= 9007199254740991ULL &&
                   QString::number(number) == id ? number : 0;
}

bool matchesIntent(const QJsonObject& prepared, const QJsonObject& intent)
{
    return prepared.value("requestId") == intent.value("requestId") &&
           prepared.value("accountId") == intent.value("accountId") &&
           prepared.value("destinationAccountId") == intent.value("destinationAccountId") &&
           prepared.value("amountLe16Hex") == intent.value("amountLe16Hex") &&
           prepared.value("kind").toString() == QStringLiteral("public_native_transfer") &&
           prepared.value("status").toString() == QStringLiteral("pending") &&
           prepared.value("signingSource").toString() == QStringLiteral("software");
}

QJsonObject readReceipt(const QString& path)
{
    const QByteArray native = QFile::encodeName(path);
    const int fd = ::open(native.constData(), O_RDONLY | O_NOFOLLOW | O_CLOEXEC | O_NONBLOCK);
    if (fd < 0)
        return {};
    struct stat st {};
    if (::fstat(fd, &st) != 0 || !S_ISREG(st.st_mode) || st.st_uid != ::geteuid() ||
        (st.st_mode & 077) != 0 || st.st_size <= 0 || st.st_size > 4096) {
        ::close(fd);
        return {};
    }
    QFile f;
    if (!f.open(fd, QIODevice::ReadOnly, QFileDevice::AutoCloseHandle)) {
        ::close(fd);
        return {};
    }
    const QByteArray data = f.read(4097);
    if (data.size() > 4096 || f.error() != QFileDevice::NoError)
        return {};
    return QJsonDocument::fromJson(data).object();
}

bool writeExclusive(const QString& path, const QByteArray& value)
{
    const QByteArray native = QFile::encodeName(path);
    const int fd = ::open(native.constData(), O_WRONLY | O_CREAT | O_EXCL | O_NOFOLLOW | O_CLOEXEC, 0600);
    if (fd < 0)
        return false;
    QFile f;
    if (!f.open(fd, QIODevice::WriteOnly, QFileDevice::AutoCloseHandle)) {
        ::close(fd);
        return false;
    }
    return f.write(value) == value.size() && f.flush() && ::fsync(fd) == 0;
}

CommandResult unknownApproval(const QString& id, const QString& code)
{
    return fail(kUnknownOutcome, QStringLiteral("outcome_unknown"),
                {{"requestId", id}, {"state", "indeterminate"}, {"code", code},
                 {"note", "Do not resend. Use poll to inspect the saved request."}});
}

} // namespace

CliSession::CliSession(FieldWalletBackendReplica* backend, int timeoutMs, QString sessionDir)
    : m_backend(backend), m_timeoutMs(timeoutMs), m_sessionDir(std::move(sessionDir))
{
}

QString CliSession::usage()
{
    return QStringLiteral(
        "field-wallet-cli --session DIR [host options] <command> [args]\n"
        "Inspect: status | wallets | accounts | balance [ACCOUNT_ID] | receive [ACCOUNT_ID] | history | zone\n"
        "Native TestToken transfers (every supported route):\n"
        "  send --from PUBLIC_ID --to PUBLIC_ID --amount BASE_UNITS [--fee-buffer PERCENT | --max-fee BASE_UNITS]\n"
        "       Public Send: verified unsigned network fee; 10% buffer by default; returns approval_required.\n"
        "  send --from ACCOUNT_ID --to ACCOUNT_ID --amount BASE_UNITS\n"
        "       Public -> own private, own private -> own private, own private -> own or\n"
        "       admitted public: unsigned, unproven dry-run fee review; returns approval_required.\n"
        "  send --from ACCOUNT_ID --to-keys FILE --amount BASE_UNITS\n"
        "       To another user's private account by its PUBLIC receive keys (two lines:\n"
        "       nullifier public key, viewing public key). Their wallet must receive it.\n"
        "  approve REQUEST_ID --accept-max-charge BASE_UNITS | --accept-reserve BASE_UNITS\n"
        "       Explicit one-shot approval at exactly the reviewed public maximum, or the\n"
        "       reviewed private fee reserve for a private sender.\n"
        "  poll REQUEST_ID\n"
        "Use the same --session and wallet for send and approve. Never resend an unknown outcome.\n"
        "An existing disposable wallet can be opened locally with the host options.\n"
        "No wallet/account creation, token, program, SDK or zone-binding commands; no receive\n"
        "of private payments (official Core 0.8.1 has no pending-receive call).\n"
        "Exit codes: 0 ok, 1 usage, 2 review/refused, 3 unknown outcome, 4 timeout.\n");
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
               !m_backend->accountBusy() && !m_backend->executionStatusPending() &&
               !m_backend->backgroundSyncInFlight();
    }, m_timeoutMs);
}

// A yielded private-entry scan can be between RPCs (all ordinary busy flags
// false), and initial zone preview is asynchronous. Neither implies fresh
// private state. Keep the CLI's explicit sync bounded and scoped to the
// selected account, wallet and exact verified zone. No approval is attempted
// here, and the only sync requested is the backend's ordinary read-side scan.
bool CliSession::syncVerifiedPrivate(CommandResult& failure)
{
    const QString storage = m_backend->storagePath(), account = m_backend->accountId();
    const auto scopeMatches = [&] {
        return m_backend->walletState() == QStringLiteral("open") &&
            m_backend->accountKind() == QStringLiteral("private") &&
            m_backend->storagePath() == storage && m_backend->accountId() == account &&
            !storage.isEmpty() && isHexId(account);
    };
    const auto zoneVerified = [&] {
        const auto zone = parseObject(m_backend->zoneBindingJson());
        // The backend already validates and projects this object (no raw ok flag).
        return zone.value("code") == QJsonValue(QStringLiteral("zone_already_bound")) &&
            zone.value("pendingReopen") == QJsonValue(false) &&
            isHexId(zone.value("zoneId").toString());
    };
    QElapsedTimer timer; timer.start();
    const auto remaining = [&] { return qMax(0, m_timeoutMs - int(timer.elapsed())); };
    const auto boundedBarrier = [&] {
        const int ms = remaining();
        if (ms <= 0) return false;
        auto reply = m_backend->ping();
        return reply.waitForFinished(ms) && !reply.error();
    };
    const auto idle = [&] {
        return !m_backend->walletBusy() && !m_backend->walletSwitchBusy() &&
            !m_backend->accountBusy() && !m_backend->executionStatusPending() &&
            !m_backend->backgroundSyncInFlight() && !m_backend->privateScanInFlight() &&
            !m_backend->assetsRefreshInFlight();
    };
    bool changed = !scopeMatches();
    QString verifiedZone = zoneVerified() ? m_backend->zoneBindingJson() : QString();
    bool requested = false, sawScan = false;
    const auto observe = [&] {
        if (!scopeMatches() || (!verifiedZone.isEmpty() && m_backend->zoneBindingJson() != verifiedZone))
            changed = true;
        else if (verifiedZone.isEmpty() && zoneVerified())
            verifiedZone = m_backend->zoneBindingJson(); // first verified scope, never replace it
        if (requested && m_backend->privateScanInFlight()) sawScan = true;
    };
    QVector<QMetaObject::Connection> guards;
    guards << QObject::connect(m_backend, &FieldWalletBackendReplica::storagePathChanged, m_backend, observe)
           << QObject::connect(m_backend, &FieldWalletBackendReplica::accountIdChanged, m_backend, observe)
           << QObject::connect(m_backend, &FieldWalletBackendReplica::accountKindChanged, m_backend, observe)
           << QObject::connect(m_backend, &FieldWalletBackendReplica::walletStateChanged, m_backend, observe)
           << QObject::connect(m_backend, &FieldWalletBackendReplica::zoneBindingJsonChanged, m_backend, observe)
           << QObject::connect(m_backend, &FieldWalletBackendReplica::privateScanInFlightChanged, m_backend, observe);
    const auto disconnect = qScopeGuard([&] { for (const auto& guard : guards) QObject::disconnect(guard); });
    const auto failSync = [&](int code, const QString& reason) {
        failure = fail(code, reason, {{"accountId", account}});
        return false;
    };
    if (changed)
        return failSync(kRefused, QStringLiteral("private_sync_scope_changed"));
    if (!zoneVerified()) {
        m_backend->refreshZoneBinding();
        if (!boundedBarrier() || !waitUntil([&] { return changed || zoneVerified(); }, remaining()))
            return failSync(kTimeout, QStringLiteral("private_zone_unverified"));
    }
    if (changed || !zoneVerified())
        return failSync(kRefused, QStringLiteral("private_sync_scope_changed"));
    observe();
    if (changed)
        return failSync(kRefused, QStringLiteral("private_sync_scope_changed"));
    // Let an already-started entry scan finish or yield before requesting
    // one explicit scan. Do not send a second sync into an active lease.
    if (!waitUntil([&] { return changed || idle(); }, remaining()))
        return failSync(kTimeout, QStringLiteral("private_sync_timeout"));
    if (changed)
        return failSync(kRefused, QStringLiteral("private_sync_scope_changed"));
    const double beforeSync = m_backend->privateLastSyncedMs();
    requested = true;
    m_backend->syncPrivateBalance();
    if (!boundedBarrier())
        return failSync(kTimeout, QStringLiteral("private_sync_timeout"));
    const auto verifiedComplete = [&] {
        // A no-op sync, stale persisted timestamp, or yielded partial must
        // not be treated as this command's completed synchronization.
        return idle() && m_backend->privateSyncState() == QStringLiteral("synced") &&
            m_backend->privateLastSyncedMs() > 0 &&
            (sawScan || m_backend->privateLastSyncedMs() > beforeSync) &&
            !m_backend->syncIncomplete() && m_backend->walletError().isEmpty();
    };
    if (!waitUntil([&] {
            return changed || verifiedComplete() ||
                (idle() && m_backend->privateSyncState() == QStringLiteral("failed"));
        }, remaining()))
        return failSync(kTimeout, QStringLiteral("private_sync_timeout"));
    if (changed)
        return failSync(kRefused, QStringLiteral("private_sync_scope_changed"));
    if (!verifiedComplete())
        return failSync(kRefused, QStringLiteral("private_sync_unverified"));
    return true;
}

QString CliSession::usageError(const QStringList& args)
{
    if (args.isEmpty()) return QStringLiteral("no_command");
    const QString command = args.first();
    const auto count = args.size();
    if (command == QStringLiteral("send")) {
        const bool publicSend = count == 9 && args[7] == QStringLiteral("--max-fee") &&
                                args[3] == QStringLiteral("--to");
        const bool reviewed = (count == 7 || (count == 9 && args[7] == QStringLiteral("--fee-buffer"))) &&
            (args[3] == QStringLiteral("--to") || args[3] == QStringLiteral("--to-keys"));
        if ((!publicSend && !reviewed) || (publicSend && nativeAmountHex(args[8]).isEmpty()) ||
            args[1] != QStringLiteral("--from") ||
            args[5] != QStringLiteral("--amount"))
            return QStringLiteral("send_requires_from_to_amount_and_max_fee");
    } else if (command == QStringLiteral("approve")) {
        if (count != 4 || (args[2] != QStringLiteral("--accept-max-charge") &&
                           args[2] != QStringLiteral("--accept-reserve")))
            return QStringLiteral("approve_requires_request_and_accepted_maximum");
    } else if (command == QStringLiteral("poll")) {
        if (count != 2) return QStringLiteral("poll_requires_request_id");
    } else if (command == QStringLiteral("balance") || command == QStringLiteral("receive")) {
        if (count > 2) return QStringLiteral("unexpected_arguments");
    } else if (command == QStringLiteral("status") || command == QStringLiteral("wallets") ||
               command == QStringLiteral("accounts") || command == QStringLiteral("zone") ||
               command == QStringLiteral("history")) {
        if (count != 1) return QStringLiteral("unexpected_arguments");
    } else {
        return QStringLiteral("unknown_command");
    }
    return {};
}

CommandResult CliSession::run(const QStringList& args)
{
    const QString error = usageError(args);
    if (!error.isEmpty())
        return fail(kUsage, error);
    const QString command = args.first();
    const QStringList rest = args.mid(1);
    if (!waitUntil([this] { return m_backend->ready(); }, m_timeoutMs))
        return fail(kTimeout, QStringLiteral("backend_not_ready"));
    if (command == QStringLiteral("status")) return status();
    if (command == QStringLiteral("wallets")) return wallets();
    if (command == QStringLiteral("accounts")) return accounts();
    if (command == QStringLiteral("balance")) return balance(rest);
    if (command == QStringLiteral("receive")) return receive(rest);
    if (command == QStringLiteral("history")) return history();
    if (command == QStringLiteral("send")) return send(rest);
    if (command == QStringLiteral("approve")) return approve(rest);
    if (command == QStringLiteral("poll")) return poll(rest);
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
    // An unverified inventory is refused, never shown as "no wallets".
    if (m_backend->walletDiscoveryState() != QStringLiteral("ready"))
        return fail(kRefused, QStringLiteral("wallet_discovery_failed"));
    const QJsonValue wallets = parseValue(m_backend->savedWalletsJson());
    if (!wallets.isArray())
        return fail(kRefused, QStringLiteral("wallet_list_unavailable"));
    return ok({{"wallets", wallets}, {"sharedWalletState", m_backend->sharedWalletState()}});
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
    // A private balance is read after synchronizing private state.
    bool privateSynced = false;
    if (m_backend->accountKind() == QStringLiteral("private")) {
        if (!syncVerifiedPrivate(failure))
            return failure;
        const QString value = m_backend->balanceRaw();
        if (!m_backend->assetsRefreshError().isEmpty() ||
            (value != QStringLiteral("0") && nativeAmountHex(value).isEmpty()))
            return fail(kRefused, QStringLiteral("private_balance_unverified"));
        privateSynced = true;
    }
    return ok({{"accountId", m_backend->accountId()},
               {"privateStateSynced", privateSynced},
               {"accountKind", m_backend->accountKind()},
               {"balanceBaseUnits", m_backend->balanceRaw()},
               {"syncIncomplete", m_backend->syncIncomplete()}});
}

CommandResult CliSession::receive(const QStringList& args)
{
    if (m_backend->walletState() != QStringLiteral("open"))
        return fail(kRefused, QStringLiteral("wallet_not_open"));
    if (!waitUntil([this] { return m_backend->accountsLoaded(); }, m_timeoutMs))
        return fail(kTimeout, QStringLiteral("account_inventory_timeout"));

    const auto requested = args.isEmpty() ? m_backend->accountId().toLower()
                                          : args.first().toLower();
    if (!isHexId(requested))
        return fail(args.isEmpty() ? kRefused : kUsage, QStringLiteral("invalid_receive_account"));
    for (const auto& value : parseValue(m_backend->accountsJson()).toArray()) {
        const auto account = value.toObject();
        if (account.value("accountId").toString().compare(requested, Qt::CaseInsensitive) != 0)
            continue;
        if (account.value("accountKind").toString() != QStringLiteral("public"))
            return fail(kRefused, QStringLiteral("public_receive_account_required"));
        return ok({{"address", requested}, {"accountKind", "public"}});
    }
    return fail(kRefused, QStringLiteral("receive_account_not_owned"));
}

CommandResult CliSession::history()
{
    if (m_backend->walletState() != QStringLiteral("open"))
        return fail(kRefused, QStringLiteral("wallet_not_open"));
    const auto attempt = QUuid::createUuid().toString(QUuid::WithoutBraces);
    m_backend->inspectWalletHistory(attempt);
    QJsonObject snapshot;
    if (!barrier() || !waitUntil([this, &snapshot, &attempt] {
            snapshot = parseObject(m_backend->walletHistoryInspection());
            return snapshot.value("attempt").toString() == attempt;
        }, m_timeoutMs))
        return fail(kTimeout, QStringLiteral("wallet_history_timeout"));
    if (!snapshot.value("ok").toBool() || !snapshot.value("requests").isArray())
        return fail(kRefused, QStringLiteral("wallet_history_unavailable"));
    return ok({{"requests", snapshot.value("requests")}});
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

CommandResult CliSession::send(const QStringList& args)
{
    if (args.size() == 6 || args[6] == QStringLiteral("--fee-buffer"))
        return sendReviewed(args);
    const QString from = args[1].toLower();
    const QString to = args[3].toLower();
    const QString amount = args[5];
    const QString quoteInput = args[7];
    const bool modeled = quoteInput.startsWith(QStringLiteral("buffer:"));
    const QString amountHex = nativeAmountHex(amount);
    if (!isHexId(from) || !isHexId(to) || from == to ||
        amountHex.isEmpty() || (!modeled && nativeAmountHex(quoteInput).isEmpty()))
        return fail(kUsage, QStringLiteral("invalid_public_send_terms"));
    if (m_sessionDir.isEmpty() || m_backend->storagePath().isEmpty())
        return fail(kRefused, QStringLiteral("review_receipt_session_required"));
    CommandResult failure;
    if (!publicSender(from, failure))
        return failure;
    for (const QJsonValue& v : parseValue(m_backend->accountsJson()).toArray()) {
        const QJsonObject account = v.toObject();
        if (account.value("accountId").toString().compare(to, Qt::CaseInsensitive) == 0 &&
            account.value("accountKind").toString() != QStringLiteral("public"))
            return fail(kRefused, QStringLiteral("public_recipient_required"));
    }

    m_backend->prepareWalletSend(from, to, amount);
    if (!barrier() || !waitUntil([this] { return !m_backend->sendBusy(); }, m_timeoutMs))
        return fail(kTimeout, QStringLiteral("prepare_timeout"));
    const auto prepared = parseObject(m_backend->sendPreparedJson());
    const QString id = prepared.value("requestId").toString();
    const auto requestId = parseRequestId(id);
    QJsonObject intent{{"requestId", id}, {"accountId", from},
                       {"destinationAccountId", to}, {"amountLe16Hex", amountHex},
                       {"quoteInput", quoteInput}, {"version", 1}};
    if (!requestId || !matchesIntent(prepared, intent))
        return fail(kRefused, QStringLiteral("prepare_refused"), {{"requestId", id}});

    QJsonObject review;
    if (!reviewPublic(requestId, quoteInput, {}, review, failure))
        return failure;

    // Core verifies the payer derives from the request sender. Its display
    // uses Base58 whereas the saved sender is the hex account ID.
    intent.insert("reviewPayer", review.value("payer"));
    intent.insert("maxCharge", review.value("maxCharge"));
    {
        intent.insert("quoteNonce", review.value("quoteNonce"));
        intent.insert("quoteZone", review.value("quoteZone"));
        intent.insert("quoteHeight", review.value("height"));
    }
    if (!writeExclusive(receiptPath(id), QJsonDocument(intent).toJson(QJsonDocument::Compact)))
        return fail(kRefused, QStringLiteral("review_receipt_write_failed"), {{"requestId", id}});

    return fail(kRefused, QStringLiteral("approval_required"),
                {{"requestId", id}, {"feeReview", review}, {"from", from},
                 {"to", to}, {"amountBaseUnits", amount}});
}

CommandResult CliSession::approve(const QStringList& args)
{
    const QString id = args[0];
    const auto requestId = parseRequestId(id);
    if (requestId && !m_sessionDir.isEmpty() && !m_backend->storagePath().isEmpty() &&
        readReceipt(receiptPath(id)).value("version").toInt() == 2)
        return approveReviewed(args);
    if (args[1] != QStringLiteral("--accept-max-charge"))
        return fail(kUsage, QStringLiteral("invalid_public_approval_terms"));
    const QString maximum = args[2];
    if (!requestId || nativeAmountHex(maximum).isEmpty())
        return fail(kUsage, QStringLiteral("invalid_public_approval_terms"));
    if (m_sessionDir.isEmpty() || m_backend->storagePath().isEmpty())
        return fail(kRefused, QStringLiteral("review_receipt_session_required"));

    const QString receipt = receiptPath(id);
    const QString attempted = receipt + QStringLiteral(".attempted");
    const QJsonObject intent = readReceipt(receipt);
    if (intent.value("version").toInt() != 1 ||
        intent.value("requestId").toString() != id ||
        !isHexId(intent.value("accountId").toString()) ||
        !isHexId(intent.value("destinationAccountId").toString()) ||
        intent.value("reviewPayer").toString().isEmpty() ||
        intent.value("amountLe16Hex").toString().size() != 32)
        return fail(kRefused, QStringLiteral("review_receipt_missing_or_invalid"), {{"requestId", id}});
    qulonglong originalHeight = 0;
    if (!canonicalFeeHeight(intent.value("quoteHeight"), originalHeight))
        return fail(kRefused, QStringLiteral("review_receipt_missing_or_invalid"), {{"requestId", id}});
    if (intent.value("maxCharge").toString() != maximum)
        return fail(kRefused, QStringLiteral("accepted_charge_differs_from_review"),
                    {{"requestId", id}});
    if (QFileInfo::exists(attempted) || QFileInfo(attempted).isSymLink())
        return unknownApproval(id, QStringLiteral("approval_already_attempted"));

    const QString payer = intent.value("accountId").toString();
    CommandResult failure;
    if (!publicSender(payer, failure))
        return failure;

    // Re-read the saved request through the backend. It checks wallet scope,
    // pending status and signer; local receipt alone never grants authority.
    m_backend->resumePendingWalletSend(requestId);
    if (!barrier() || !waitUntil([this] { return !m_backend->sendBusy(); }, m_timeoutMs))
        return fail(kTimeout, QStringLiteral("resume_timeout"), {{"requestId", id}});
    if (!matchesIntent(parseObject(m_backend->sendPreparedJson()), intent))
        return fail(kRefused, QStringLiteral("pending_intent_mismatch"), {{"requestId", id}});

    // Resuming clears backend review context. Re-establish it unsigned at
    // the *recorded* maximum. Any caller-provided change was refused above.
    QJsonObject review;
    // Re-read the network state against the cap already approved (not a
    // newly calculated buffer): a fee change within the cap is allowed.
    if (!reviewPublic(requestId, maximum, intent.value("reviewPayer").toString(), review, failure))
        return failure;
    qulonglong freshHeight = 0;
    if (!canonicalFeeHeight(review.value("height"), freshHeight) ||
        review.value("maxCharge").toString() != maximum ||
        (review.value("quoteNonce") != intent.value("quoteNonce") ||
          review.value("quoteZone") != intent.value("quoteZone") ||
          freshHeight < originalHeight))
        return fail(kRefused, QStringLiteral("fee_changed_review_again"),
                    {{"requestId", id}, {"feeReview", review}});

    // Keep a conservative local one-shot marker across CLI restarts. The
    // backend also writes its own authoritative barrier before broadcasting.
    // Do not remove this marker on a lost reply or resend automatically.
    if (!writeExclusive(attempted, QByteArrayLiteral("approval-dispatched-or-unknown\n")))
        return unknownApproval(id, QStringLiteral("approval_marker_unavailable_or_exists"));

    const QString attempt = QUuid::createUuid().toString(QUuid::WithoutBraces);
    m_backend->executeWalletSend(attempt, requestId);
    if (!barrier() || !waitUntil([this, &attempt] {
            return parseObject(m_backend->sendExecuteOutcome()).value("attempt").toString() == attempt;
        }, m_timeoutMs))
        return unknownApproval(id, QStringLiteral("execution_reply_unavailable"));

    const QJsonObject outcome = parseObject(m_backend->sendExecuteOutcome());
    if (outcome.value("requestId").toString() != id)
        return unknownApproval(id, QStringLiteral("execution_reply_uncorrelated"));
    const QString state = outcome.value("state").toString();
    const QString hash = outcome.value("txHash").toString();
    QJsonObject shown{{"requestId", id}, {"state", state}, {"code", outcome.value("code")}};
    if (state == QStringLiteral("submitted") && isHexId(hash))
        return ok({{"requestId", id}, {"state", state}, {"txHash", hash}});
    if (state == QStringLiteral("refused") || state == QStringLiteral("rejected"))
        return fail(kRefused, state, shown);
    return unknownApproval(id, outcome.value("code").toString());
}

CommandResult CliSession::poll(const QStringList& args)
{
    const QString id = args[0];
    const auto request = parseRequestId(id);
    if (!request)
        return fail(kUsage, QStringLiteral("invalid_request_id"));
    m_backend->pollWalletTransaction(request);
    if (!barrier() || !waitUntil([this] { return !m_backend->walletPollBusy(); }, m_timeoutMs))
        return fail(kTimeout, QStringLiteral("poll_timeout"), {{"requestId", id}});
    // Poll completion is durable in Core; request a fresh correlated history
    // snapshot rather than waiting on the UI's opportunistic shared cache.
    // Auto-sync can temporarily defer these read-only requests. Never retry
    // an approval or submission here.
    const auto attempt=QUuid::createUuid().toString(QUuid::WithoutBraces);
    QElapsedTimer refreshClock;refreshClock.start();
    m_backend->inspectWalletHistory(attempt);
    QJsonObject snapshot;
    if(!waitUntil([this,&snapshot,&attempt,&refreshClock]{
        snapshot=parseObject(m_backend->walletHistoryInspection());
        if(snapshot.value("attempt").toString()==attempt)return true;
        if(!m_backend->backgroundSyncInFlight()&&refreshClock.elapsed()>=1000){
            refreshClock.restart();m_backend->inspectWalletHistory(attempt);
        }
        return false;
    },qMin(m_timeoutMs,30000)))
        return fail(kTimeout,QStringLiteral("poll_status_unavailable"),{{"requestId",id}});
    if(!snapshot.value("ok").toBool()||!snapshot.value("requests").isArray())
        return fail(kRefused,QStringLiteral("poll_status_unavailable"),{{"requestId",id}});
    for(const auto& row:snapshot.value("requests").toArray())
        if(row.toObject().value("requestId").toString()==id)
            return ok({{"request",row.toObject()}});
    return fail(kRefused,QStringLiteral("poll_status_unavailable"),{{"requestId",id}});
}

namespace {

bool matchesReviewedIntent(const QJsonObject& prepared, const QJsonObject& intent)
{
    return prepared.value("requestId") == intent.value("requestId") &&
           prepared.value("accountId") == intent.value("accountId") &&
           prepared.value("destinationAccountId") == intent.value("destinationAccountId") &&
           prepared.value("amountLe16Hex") == intent.value("amountLe16Hex") &&
           prepared.value("kind") == intent.value("kind") &&
           prepared.value("kind").toString() != QStringLiteral("public_native_transfer") &&
           prepared.value("status").toString() == QStringLiteral("pending") &&
           prepared.value("signingSource").toString() == QStringLiteral("software") &&
           prepared.value("recipientKeysFingerprint").toString() ==
               intent.value("recipientKeysFingerprint").toString();
}

bool foreignPrivateKind(const QString& kind)
{
    return kind == QStringLiteral("public_to_foreign_private_native_transfer") ||
           kind == QStringLiteral("private_to_foreign_private_native_transfer");
}

// The receive-keys file: a small regular file owned by this user. Its
// content is public keys only; Field Core checks them again.
QString readKeysFile(const QString& path)
{
    const QByteArray native = QFile::encodeName(path);
    const int fd = ::open(native.constData(), O_RDONLY | O_NOFOLLOW | O_CLOEXEC | O_NONBLOCK);
    if (fd < 0)
        return {};
    struct stat st {};
    if (::fstat(fd, &st) != 0 || !S_ISREG(st.st_mode) || st.st_size <= 0 || st.st_size > 8192) {
        ::close(fd);
        return {};
    }
    QFile f;
    if (!f.open(fd, QIODevice::ReadOnly, QFileDevice::AutoCloseHandle)) {
        ::close(fd);
        return {};
    }
    return QString::fromUtf8(f.read(8193));
}

bool replaceReceipt(const QString& path, const QByteArray& value)
{
    const QString temp = path + QStringLiteral(".next");
    QFile::remove(temp);
    return writeExclusive(temp, value) &&
           ::rename(QFile::encodeName(temp).constData(), QFile::encodeName(path).constData()) == 0;
}

} // namespace

// Every supported route other than Public Send: an unsigned, unproven dry-run
// fee review of the prepared request, recorded as a local review receipt
// (version 2). Nothing is signed or sent here.
CommandResult CliSession::sendReviewed(const QStringList& args)
{
    const QString from = args[1].toLower();
    // args: --from ID (--to ID | --to-keys FILE) --amount N
    const bool keys = args[2] == QStringLiteral("--to-keys");
    const QString to = keys ? QString() : args[3].toLower();
    const QString amount = args[5];
    const QString amountHex = nativeAmountHex(amount);
    if (!isHexId(from) || amountHex.isEmpty() || (!keys && (!isHexId(to) || from == to)))
        return fail(kUsage, QStringLiteral("invalid_send_terms"));
    if (m_sessionDir.isEmpty() || m_backend->storagePath().isEmpty())
        return fail(kRefused, QStringLiteral("review_receipt_session_required"));
    QString keysText;
    if (keys) {
        keysText = readKeysFile(args[3]);
        if (keysText.isEmpty())
            return fail(kUsage, QStringLiteral("recipient_keys_file_unreadable"));
    }
    if (!waitUntil([this] {
            return m_backend->walletState() != QStringLiteral("open") || m_backend->accountsLoaded();
        }, m_timeoutMs))
        return fail(kTimeout, QStringLiteral("account_inventory_timeout"));
    CommandResult failure;
    if (!selectAccountId(from, failure))
        return failure;
    const QString senderKind = m_backend->accountKind();
    QString recipientKind;
    for (const QJsonValue& v : parseValue(m_backend->accountsJson()).toArray())
        if (!keys && v.toObject().value("accountId").toString().compare(to, Qt::CaseInsensitive) == 0)
            recipientKind = v.toObject().value("accountKind").toString();
    if (!keys && senderKind == QStringLiteral("public") && recipientKind != QStringLiteral("private")) {
        QStringList quoted = args.mid(0, 6);
        quoted << QStringLiteral("--max-fee") <<
            (QStringLiteral("buffer:") + (args.size() == 8 ? args[7] : QStringLiteral("10")));
        return send(quoted);
    }
    bool validBuffer = true;
    const quint32 buffer = args.size() == 8 ? args[7].toUInt(&validBuffer) : 10;
    if (!validBuffer || (args.size() == 8 && (senderKind == QStringLiteral("private") ||
                                             args[7] != QString::number(buffer))))
        return fail(kUsage, QStringLiteral("invalid_shielding_fee_buffer"));
    if (senderKind == QStringLiteral("private")) {
        // Private routes need synchronized private state (Field Core checks).
        if (!syncVerifiedPrivate(failure))
            return failure;
    }

    if (keys)
        m_backend->prepareForeignPrivateSend(from, keysText, amount);
    else
        m_backend->prepareWalletSend(from, to, amount);
    if (!barrier() || !waitUntil([this] { return !m_backend->sendBusy(); }, m_timeoutMs))
        return fail(kTimeout, QStringLiteral("prepare_timeout"));
    if (!m_backend->sendRecipientKeysError().isEmpty())
        return fail(kRefused, QStringLiteral("recipient_keys_invalid"));
    const auto prepared = parseObject(m_backend->sendPreparedJson());
    const QString id = prepared.value("requestId").toString();
    const auto requestId = parseRequestId(id);
    const QString kind = prepared.value("kind").toString();
    if (!requestId || prepared.value("accountId").toString() != from ||
        (!keys && prepared.value("destinationAccountId").toString() != to) ||
        prepared.value("amountLe16Hex").toString() != amountHex ||
        kind.isEmpty() || kind == QStringLiteral("public_native_transfer") ||
        foreignPrivateKind(kind) != keys)
        return fail(kRefused, QStringLiteral("prepare_refused"),
                    {{"requestId", id}, {"error", m_backend->sendError()}});

    QJsonObject review;
    if (!reviewDryRun(requestId, senderKind, {}, buffer, {}, review, failure))
        return failure;
    const QString feeKind = review.value("kind").toString();
    QJsonObject intent{{"version", 2}, {"requestId", id}, {"kind", kind},
                       {"accountId", from},
                       {"destinationAccountId", prepared.value("destinationAccountId")},
                       {"amountLe16Hex", amountHex}, {"feeKind", feeKind},
                       {"charge", review.value("maxCharge")}, {"bufferPercent", QString::number(buffer)},
                       {"gasLimit", review.value("gasLimit")},
                       {"reviewPayer", review.value("payer")},
                       {"recipientKeysFingerprint", prepared.value("recipientKeysFingerprint").toString()}};
    if (!writeExclusive(receiptPath(id), QJsonDocument(intent).toJson(QJsonDocument::Compact)))
        return fail(kRefused, QStringLiteral("review_receipt_write_failed"), {{"requestId", id}});
    QJsonObject details{{"requestId", id}, {"kind", kind}, {"feeReview", review},
                        {"from", from}, {"amountBaseUnits", amount},
                        {"approveWith", feeKind == QStringLiteral("private")
                            ? QStringLiteral("--accept-reserve") : QStringLiteral("--accept-max-charge")}};
    if (keys) {
        details.insert("recipientKeysFingerprint", prepared.value("recipientKeysFingerprint"));
        details.insert("recipientReceipt", QStringLiteral("pending_recipient_receive"));
        details.insert("note", QStringLiteral(
            "The recipient's wallet must receive this payment; submission is not receipt."));
    } else {
        details.insert("to", to);
    }
    return fail(kRefused, QStringLiteral("approval_required"), details);
}

bool CliSession::reviewDryRun(qulonglong requestId, const QString& senderKind,
                              const QString& expectedPayer, quint32 buffer, const QString& maximum, QJsonObject& review,
                              CommandResult& failure)
{
    const QString id = QString::number(requestId);
    if (senderKind == QStringLiteral("private"))
        m_backend->reviewWalletSendWithTip(requestId, QStringLiteral("0"));
    else
        m_backend->reviewShieldingAtMaximum(requestId, buffer, maximum);
    if (!barrier() || !waitUntil([this] { return !m_backend->sendReviewBusy(); },
                                 senderKind == QStringLiteral("private")
                                     ? std::max(m_timeoutMs, 15 * 60 * 1000) : m_timeoutMs)) {
        failure = unknownApproval(id, QStringLiteral("fee_review_reply_unavailable"));
        return false;
    }
    review = parseObject(m_backend->sendFeeReviewJson());
    const QString wantKind = senderKind == QStringLiteral("private")
        ? QStringLiteral("private") : QStringLiteral("public");
    if (review.value("requestId").toString() != id ||
        review.value("kind").toString() != wantKind ||
        review.value("payer").toString().isEmpty() ||
        (!expectedPayer.isEmpty() && review.value("payer").toString() != expectedPayer) ||
        nativeAmountHex(review.value("maxCharge").toString()).isEmpty() ||
        review.value("tip").toString() != QStringLiteral("0")) {
        const QString error = m_backend->sendReviewError();
        failure = fail(kRefused, QStringLiteral("fee_review_refused"),
                       {{"requestId", id},
                        {"code", error.startsWith(QStringLiteral("review: ")) ? error.mid(8) : error}});
        return false;
    }
    if (wantKind == QStringLiteral("private")) {
        review.insert("chargeIsMaximum", false);
        review.insert("reserveDisclosure", QStringLiteral(
            "Nothing is held during review. LEZ reprices at submission, so the "
            "actual charge may be higher. Any refund depends on protocol settlement."));
    }
    return true;
}

CommandResult CliSession::approveReviewed(const QStringList& args)
{
    const QString id = args[0];
    const auto requestId = parseRequestId(id);
    const QString accepted = args[2];
    const QString receipt = receiptPath(id);
    const QString attempted = receipt + QStringLiteral(".attempted");
    QJsonObject intent = readReceipt(receipt);
    const QString feeKind = intent.value("feeKind").toString();
    if (!requestId || nativeAmountHex(accepted).isEmpty() ||
        intent.value("requestId").toString() != id ||
        !isHexId(intent.value("accountId").toString()) ||
        intent.value("destinationAccountId").toString().size() != 64 ||
        intent.value("reviewPayer").toString().isEmpty() ||
        intent.value("amountLe16Hex").toString().size() != 32 ||
        (feeKind != QStringLiteral("public") && feeKind != QStringLiteral("private")))
        return fail(kRefused, QStringLiteral("review_receipt_missing_or_invalid"), {{"requestId", id}});
    // The flag names what is being accepted: a public maximum, or a private
    // fee reserve (repriced by LEZ at submission; never a maximum).
    if (args[1] != (feeKind == QStringLiteral("private") ? QStringLiteral("--accept-reserve")
                                                       : QStringLiteral("--accept-max-charge")))
        return fail(kUsage, QStringLiteral("approval_flag_does_not_match_fee_kind"),
                    {{"requestId", id}, {"feeKind", feeKind}});
    if (intent.value("charge").toString() != accepted)
        return fail(kRefused, QStringLiteral("accepted_charge_differs_from_review"), {{"requestId", id}});
    if (QFileInfo::exists(attempted) || QFileInfo(attempted).isSymLink())
        return unknownApproval(id, QStringLiteral("approval_already_attempted"));

    CommandResult failure;
    if (!selectAccountId(intent.value("accountId").toString(), failure))
        return failure;
    const QString senderKind = m_backend->accountKind();
    if (senderKind == QStringLiteral("private")) {
        if (!syncVerifiedPrivate(failure))
            return failure;
    }
    m_backend->resumePendingWalletSend(requestId);
    if (!barrier() || !waitUntil([this] { return !m_backend->sendBusy(); }, m_timeoutMs))
        return fail(kTimeout, QStringLiteral("resume_timeout"), {{"requestId", id}});
    if (!matchesReviewedIntent(parseObject(m_backend->sendPreparedJson()), intent))
        return fail(kRefused, QStringLiteral("pending_intent_mismatch"), {{"requestId", id}});

    // A fresh dry run re-establishes the review context. A different fee
    // sends nothing: the new terms are recorded and must be approved again.
    QJsonObject review;
    bool bufferOk = false;
    const quint32 buffer = intent.value("bufferPercent").toString().toUInt(&bufferOk);
    if (!bufferOk)
        return fail(kRefused, QStringLiteral("review_fee_buffer_missing"), {{"requestId", id}});
    if (!reviewDryRun(requestId, senderKind, intent.value("reviewPayer").toString(), buffer,
                      feeKind == QStringLiteral("public") ? accepted : QString(), review, failure))
        return failure;
    if (review.value("maxCharge").toString() != accepted ||
        (feeKind == QStringLiteral("public") && (intent.value("gasLimit").toString().isEmpty() ||
         review.value("gasLimit") != intent.value("gasLimit")))) {
        intent.insert("charge", review.value("maxCharge"));
        intent.insert("gasLimit", review.value("gasLimit"));
        if (!replaceReceipt(receipt, QJsonDocument(intent).toJson(QJsonDocument::Compact)))
            return fail(kRefused, QStringLiteral("review_receipt_write_failed"), {{"requestId", id}});
        return fail(kRefused, QStringLiteral("fee_changed_review_again"),
                    {{"requestId", id}, {"feeReview", review},
                     {"note", "Nothing was sent. Approve again only if you accept the new fee."}});
    }

    if (!writeExclusive(attempted, QByteArrayLiteral("approval-dispatched-or-unknown\n")))
        return unknownApproval(id, QStringLiteral("approval_marker_unavailable_or_exists"));
    const QString attempt = QUuid::createUuid().toString(QUuid::WithoutBraces);
    m_backend->executeWalletSend(attempt, requestId);
    const int timeout = senderKind == QStringLiteral("private") ||
            foreignPrivateKind(intent.value("kind").toString()) ||
            intent.value("kind").toString() == QStringLiteral("public_to_owned_private_native_transfer")
        ? std::max(m_timeoutMs, 16 * 60 * 1000) : m_timeoutMs;   // proving
    if (!barrier() || !waitUntil([this, &attempt] {
            return parseObject(m_backend->sendExecuteOutcome()).value("attempt").toString() == attempt;
        }, timeout))
        return unknownApproval(id, QStringLiteral("execution_reply_unavailable"));
    const QJsonObject outcome = parseObject(m_backend->sendExecuteOutcome());
    if (outcome.value("requestId").toString() != id)
        return unknownApproval(id, QStringLiteral("execution_reply_uncorrelated"));
    const QString state = outcome.value("state").toString();
    const QString hash = outcome.value("txHash").toString();
    QJsonObject shown{{"requestId", id}, {"state", state}, {"code", outcome.value("code")}};
    if (state == QStringLiteral("submitted") && isHexId(hash)) {
        QJsonObject result{{"requestId", id}, {"state", state}, {"txHash", hash},
                           {"kind", intent.value("kind")}};
        if (foreignPrivateKind(intent.value("kind").toString()))
            result.insert("recipientReceipt", QStringLiteral("pending_recipient_receive"));
        return ok(result);
    }
    if (state == QStringLiteral("refused") || state == QStringLiteral("rejected"))
        return fail(kRefused, state, shown);
    return unknownApproval(id, outcome.value("code").toString());
}

bool CliSession::publicSender(const QString& id, CommandResult& failure)
{
    if (!waitUntil([this] {
            return m_backend->walletState() != QStringLiteral("open") ||
                   m_backend->accountsLoaded();
        }, m_timeoutMs)) {
        failure = fail(kTimeout, QStringLiteral("account_inventory_timeout"));
        return false;
    }
    if (!selectAccountId(id, failure))
        return false;
    if (m_backend->accountKind() != QStringLiteral("public")) {
        failure = fail(kRefused, QStringLiteral("public_sender_required"));
        return false;
    }
    return true;
}

bool CliSession::reviewPublic(qulonglong requestId, const QString& maximum,
                              const QString& expectedPayer, QJsonObject& review,
                              CommandResult& failure)
{
    const QString id = QString::number(requestId);
    m_backend->reviewWalletSendWithMaximum(requestId, maximum);
    if (!barrier() || !waitUntil([this] { return !m_backend->sendReviewBusy(); }, m_timeoutMs)) {
        failure = fail(kTimeout, QStringLiteral("unsigned_review_timeout"), {{"requestId", id}});
        return false;
    }
    review = parseObject(m_backend->sendFeeReviewJson());
    const bool modeled = maximum.startsWith(QStringLiteral("buffer:"));
    const bool quoteMatches =
        review.value("limitChosenBy").toString() == (modeled ? QStringLiteral("network_buffer") : QStringLiteral("network_exact"))
        && review.value("estimateUnavailable") == QJsonValue(false)
        && (modeled ? review.value("bufferPercent").toString() == maximum.mid(7)
                    : review.value("maxCharge").toString() == maximum)
        && !nativeAmountHex(review.value("maxCharge").toString()).isEmpty()
        && !review.value("quoteNonce").toString().isEmpty()
        && !review.value("quoteZone").toString().isEmpty();
    qulonglong verifiedHeight = 0;
    if (!canonicalFeeHeight(review.value("height"), verifiedHeight) || !quoteMatches || review.value("requestId").toString() != id ||
        review.value("kind").toString() != QStringLiteral("public") ||
        review.value("payer").toString().isEmpty() ||
        (!expectedPayer.isEmpty() && review.value("payer").toString() != expectedPayer) ||
        review.value("tip").toString() != QStringLiteral("0")) {
        failure = fail(kRefused, QStringLiteral("unsigned_review_refused"), {{"requestId", id}});
        return false;
    }
    return true;
}

QString CliSession::receiptPath(const QString& id) const
{
    // Use the wallet authority's scope path only locally; never emit it in JSON.
    const QByteArray scope = QCryptographicHash::hash(m_backend->storagePath().toUtf8(),
                                                     QCryptographicHash::Sha256).toHex();
    return QDir(m_sessionDir).filePath(
        QStringLiteral("public-send-%1-%2.review").arg(QString::fromLatin1(scope), id));
}

} // namespace field_cli

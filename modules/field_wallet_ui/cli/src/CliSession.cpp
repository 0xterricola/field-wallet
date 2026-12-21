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
        "Public native TestToken only:\n"
        "  send --from PUBLIC_ID --to PUBLIC_ID --amount BASE_UNITS --max-fee BASE_UNITS\n"
        "       Prepare and review without signing; returns approval_required.\n"
        "  approve REQUEST_ID --accept-max-charge BASE_UNITS\n"
        "       Explicit one-shot approval at the exact previously reviewed maximum.\n"
        "  poll REQUEST_ID\n"
        "Use the same --session and wallet for send and approve. Never resend an unknown outcome.\n"
        "An existing disposable wallet can be opened locally with the host options.\n"
        "No wallet/account creation, shielding, private, token, SDK or zone-binding commands.\n"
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
               !m_backend->accountBusy();
    }, m_timeoutMs);
}

QString CliSession::usageError(const QStringList& args)
{
    if (args.isEmpty()) return QStringLiteral("no_command");
    const QString command = args.first();
    const auto count = args.size();
    if (command == QStringLiteral("send")) {
        if (count != 9 || args[1] != QStringLiteral("--from") ||
            args[3] != QStringLiteral("--to") || args[5] != QStringLiteral("--amount") ||
            args[7] != QStringLiteral("--max-fee"))
            return QStringLiteral("send_requires_from_to_amount_and_max_fee");
    } else if (command == QStringLiteral("approve")) {
        if (count != 4 || args[2] != QStringLiteral("--accept-max-charge"))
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
    return ok({{"accountId", m_backend->accountId()},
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
    const QString from = args[1].toLower();
    const QString to = args[3].toLower();
    const QString amount = args[5];
    const QString maximum = args[7];
    const QString amountHex = nativeAmountHex(amount);
    if (!isHexId(from) || !isHexId(to) || from == to ||
        amountHex.isEmpty() || nativeAmountHex(maximum).isEmpty())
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
                       {"maxCharge", maximum}, {"version", 1}};
    if (!requestId || !matchesIntent(prepared, intent))
        return fail(kRefused, QStringLiteral("prepare_refused"), {{"requestId", id}});

    QJsonObject review;
    if (!reviewPublic(requestId, maximum, {}, review, failure))
        return failure;

    // Core verifies the payer derives from the request sender. Its display
    // uses Base58 whereas the saved sender is the hex account ID.
    intent.insert("reviewPayer", review.value("payer"));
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
    if (!reviewPublic(requestId, maximum, intent.value("reviewPayer").toString(), review, failure))
        return failure;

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
    QJsonObject found;
    if (!waitUntil([this, &found, &id] {
            for (const auto& row : parseValue(m_backend->walletTransactionsJson()).toArray()) {
                if (row.toObject().value("requestId").toString() == id) {
                    found = row.toObject();
                    return true;
                }
            }
            return !m_backend->walletTransactionsError().isEmpty();
        }, m_timeoutMs))
        return fail(kTimeout, QStringLiteral("poll_status_unavailable"), {{"requestId", id}});
    if (found.isEmpty() || !m_backend->walletTransactionsError().isEmpty())
        return fail(kRefused, QStringLiteral("poll_status_unavailable"), {{"requestId", id}});
    return ok({{"request", found}});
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
    if (review.value("requestId").toString() != id ||
        review.value("kind").toString() != QStringLiteral("public") ||
        review.value("payer").toString().isEmpty() ||
        (!expectedPayer.isEmpty() && review.value("payer").toString() != expectedPayer) ||
        review.value("maxCharge").toString() != maximum ||
        review.value("tip").toString() != QStringLiteral("0") ||
        review.value("estimateUnavailable") != QJsonValue(true) ||
        review.value("limitChosenBy").toString() != QStringLiteral("user") ||
        review.contains(QStringLiteral("feeAtHead"))) {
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

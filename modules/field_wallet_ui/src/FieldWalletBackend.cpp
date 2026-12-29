#include "ActivityRemoteView.h"
#include "FieldWalletBackend.h"

#include "AccountAddressCodec.h"
#include "InitialKeyCodec.h"
#include "PrivateReceiveKeysCodec.h"
#include "ReleaseRoutes.h"
#include "SendAmountCodec.h"

#include "logos_api.h"
#include "logos_sdk.h"

#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QJsonParseError>
#include <QRegularExpression>
#include <QProcess>
#include <QFileInfo>
#include <QDir>
#include <QSet>
#include <QCryptographicHash>
#include <QSettings>
#include <QUuid>
#include <QDebug>
#include <algorithm>
#include <memory>
#include <optional>
#include <QStringList>

namespace {

bool isHex64(const QString& value);

// Field Core refused the recipient's receive keys (recipient_keys_invalid)
// or they did not parse: say what to do, at the input.
const QString kRecipientKeysInvalidMessage = QStringLiteral(
    "These receive keys are not valid. Ask the recipient to share their public "
    "receive keys again (nullifier public key, then viewing public key) and paste "
    "both lines exactly. Nothing was prepared or sent.");


bool parseObject(
    const QString& raw,
    QJsonObject& object)
{
    QJsonParseError error;

    const QJsonDocument document =
        QJsonDocument::fromJson(
            raw.toUtf8(),
            &error);

    if (error.error != QJsonParseError::NoError ||
        !document.isObject()) {
        return false;
    }

    object = document.object();
    return true;
}

// Opt-in wallet result diagnostics, matching the core module's policy
// (diagnostic_log.h). FIELD_WALLET_DIAGNOSTICS: unset/"0"/unknown = off,
// "1"/"basic" = outcome codes only, "metadata" = also wallet name, balance
// and account count. Paths, account IDs, mnemonics and passwords are never
// logged: create/restore responses can carry a mnemonic.
void logWalletResult(
    const char* operation,
    const QJsonObject& result)
{
    const QByteArray setting = qgetenv("FIELD_WALLET_DIAGNOSTICS");
    const bool metadata = setting == "metadata";

    if (!metadata && setting != "1" && setting != "basic")
        return;

    static const char* const kBasicKeys[] = {
        "ok", "code", "state", "lifecycleMode",
        "restartRequired", "syncComplete", "ffiCode", "walletOpen"};
    static const char* const kMetadataKeys[] = {"walletId", "balance"};

    QStringList parts;

    const auto append = [&](const char* key) {
        const QJsonValue value = result.value(QLatin1String(key));
        QString text;

        if (value.isBool())
            text = value.toBool() ? QStringLiteral("true") : QStringLiteral("false");
        else if (value.isDouble())
            text = QString::number(value.toDouble(), 'g', 20);
        else if (value.isString())
            text = value.toString().left(64).simplified().replace(QLatin1Char(' '), QLatin1Char('_'));
        else
            return;

        parts << QStringLiteral("%1=%2").arg(QLatin1String(key), text);
    };

    for (const char* key : kBasicKeys)
        append(key);

    if (metadata) {
        for (const char* key : kMetadataKeys)
            append(key);

        const QJsonValue accounts = result.value(QStringLiteral("accounts"));
        if (accounts.isArray())
            parts << QStringLiteral("accounts=%1").arg(accounts.toArray().size());
    }

    qInfo().noquote()
        << "field_wallet_ui result:"
        << operation
        << parts.join(QLatin1Char(' '));
}

bool parseLogged(
    const char* operation,
    const QString& raw,
    QJsonObject& object)
{
    const bool parsed = parseObject(raw, object);

    logWalletResult(
        operation,
        parsed
            ? object
            : QJsonObject{{QStringLiteral("code"), QStringLiteral("invalid_response")}});

    return parsed;
}

QString walletMetadataKey(
    const QString& storagePath)
{
    const QByteArray digest =
        QCryptographicHash::hash(
            storagePath.toUtf8(),
            QCryptographicHash::Sha256)
            .toHex();

    return QStringLiteral(
        "walletDisplay/%1/")
        .arg(
            QString::fromLatin1(digest));
}

QString accountNameKey(const QString& storagePath, const QString& accountId)
{
    return walletMetadataKey(storagePath) + QStringLiteral("accountNames/") +
        QString::fromLatin1(QCryptographicHash::hash(
            accountId.toUtf8(), QCryptographicHash::Sha256).toHex());
}

void rememberWalletAccount(
    QSettings* displaySettings,
    const QString& storagePath,
    const QString& accountId,
    const QString& accountKind)
{
    if (!displaySettings ||
        storagePath.isEmpty() ||
        accountId.isEmpty()) {
        return;
    }

    QSettings& settings = *displaySettings;

    const QString prefix =
        walletMetadataKey(storagePath);

    settings.setValue(
        prefix + QStringLiteral("accountId"),
        accountId);

    settings.setValue(
        prefix + QStringLiteral("accountKind"),
        accountKind);
}

// True only when LEZ Core's account inventory, as last loaded, lists
// `accountId` as one of this wallet's private accounts.
// The kind of one of this wallet's own accounts, or empty.
QString ownedAccountKind(const QString& accountsJson, const QString& accountId)
{
    const QJsonDocument inventory = QJsonDocument::fromJson(accountsJson.toUtf8());
    if (!inventory.isArray())
        return QString();
    for (const QJsonValue& value : inventory.array()) {
        const QJsonObject account = value.toObject();
        if (account.value(QStringLiteral("accountId")).toString().toLower() ==
                accountId.toLower()) {
            const QString kind = account.value(QStringLiteral("accountKind")).toString();
            if (kind == QStringLiteral("public") || kind == QStringLiteral("private"))
                return kind;
        }
    }
    return QString();
}

// The wallet send route from a sender of `senderKind` to `recipient`, as the
// core names it, or empty when this build does not offer that send:
//   public sender:  owned private recipient -> shielding; else Public Send;
//   private sender: owned private recipient -> owned private transfer;
//                   owned public recipient  -> deshielding; else none.
// The core re-checks every account kind from its own inventory.
QString walletSendRoute(const QString& senderKind, const QString& accountsJson,
                        const QString& sender, const QString& recipient)
{
    const QString recipientKind = ownedAccountKind(accountsJson, recipient);
    if (senderKind == QStringLiteral("public"))
        return recipientKind == QStringLiteral("private")
            ? QStringLiteral("public_to_owned_private_native_transfer")
            : QStringLiteral("public_native_transfer");
    if (senderKind != QStringLiteral("private") ||
        sender.compare(recipient, Qt::CaseInsensitive) == 0)
        return QString();
    if (recipientKind == QStringLiteral("private"))
        return QStringLiteral("private_to_owned_private_native_transfer");
    if (recipientKind == QStringLiteral("public"))
        return QStringLiteral("private_to_public_native_transfer");
    // Not an account of this wallet: another user's public account, which
    // Field Core requires to be in the public state already (foreign
    // deshielding). Foreign private recipients are named by receive keys
    // and take their own route (sendRouteConsistent).
    if (recipientKind.isEmpty())
        return QStringLiteral("private_to_foreign_public_native_transfer");
    return QString();
}

bool isForeignPrivateRoute(const QString& kind)
{
    return kind == QStringLiteral("public_to_foreign_private_native_transfer") ||
           kind == QStringLiteral("private_to_foreign_private_native_transfer");
}

// Whether a prepared or journaled request still has the route the selected
// account and recipient give. A foreign private recipient is its receive
// keys (the recorded recipient is their nullifier public key), never one of
// this wallet's accounts; its route follows the sender's kind.
bool sendRouteConsistent(const QString& kind, const QString& senderKind,
                         const QString& accountsJson, const QString& sender,
                         const QString& recipient)
{
    if (isForeignPrivateRoute(kind))
        return ownedAccountKind(accountsJson, recipient).isEmpty() &&
               kind == (senderKind == QStringLiteral("public")
                            ? QStringLiteral("public_to_foreign_private_native_transfer")
                            : senderKind == QStringLiteral("private")
                            ? QStringLiteral("private_to_foreign_private_native_transfer")
                            : QString());
    return !kind.isEmpty() && walletSendRoute(senderKind, accountsJson, sender, recipient) == kind;
}

// Routes reviewed by an unsigned dry run before confirmation (everything but
// Public Send, which is reviewed only with the user's maximum fee).
bool isDryRunReviewedRoute(const QString& kind)
{
    return kind == QStringLiteral("public_to_owned_private_native_transfer") ||
           kind == QStringLiteral("private_to_owned_private_native_transfer") ||
           kind == QStringLiteral("private_to_public_native_transfer") ||
           kind == QStringLiteral("public_to_foreign_private_native_transfer") ||
           kind == QStringLiteral("private_to_foreign_private_native_transfer") ||
           kind == QStringLiteral("private_to_foreign_public_native_transfer");
}

// Routes whose fee is a private reserve paid inside the proof by the sender.
bool isPrivateSenderRoute(const QString& kind)
{
    return kind == QStringLiteral("private_to_owned_private_native_transfer") ||
           kind == QStringLiteral("private_to_public_native_transfer") ||
           kind == QStringLiteral("private_to_foreign_private_native_transfer") ||
           kind == QStringLiteral("private_to_foreign_public_native_transfer");
}

bool isSendingAccountKind(const QString& kind)
{
    return kind == QStringLiteral("public") || kind == QStringLiteral("private");
}

QString resultCode(
    const QJsonObject& object,
    const QString& fallback)
{
    const QString code =
        object.value(
            QStringLiteral("code"))
            .toString();

    return code.isEmpty()
        ? fallback
        : code;
}

}

FieldWalletBackend::FieldWalletBackend(
    LogosAPI* logosAPI,
    QObject* parent)
    : FieldWalletBackendSimpleSource(parent),
      m_logosAPI(
          logosAPI
              ? logosAPI
              : new LogosAPI(
                    "field_wallet_ui",
                    this)),
      m_logos(new LogosModules(m_logosAPI))
{
    setReady(true);
    setWalletExecutionAvailable(false);
    setWalletExecutionBlocker(QStringLiteral("wallet_not_open"));
    setBuildLabel(
        QStringLiteral("live-core"));

    setWalletState(
        QStringLiteral("loading"));

    setConfigPath(QString());
    setStoragePath(QString());
    setRecoveryPhrase(QString());
    setSavedWalletsJson(QStringLiteral("[]"));
    setWalletDiscoveryState(QStringLiteral("loading"));
    setSharedWalletState(QStringLiteral("error"));
    setPreferredWalletKey(QString());

    clearAccountData();
    setAccountBusy(false);
    setWalletError(QString());
    setWalletBusy(false);
    setWalletSwitchBusy(false);

    setKeycardAvailable(false);
    setKeycardBusy(false);
    setKeycardAccountId(QString());
    setKeycardError(QString());

    setSendBusy(false);
    setSendError(QString());
    setSendPreparedJson(QString());

    setApprovalTransactionsJson(QStringLiteral("[]"));
    setApprovalSubmitting(false);
    m_uncertainAssociatedRequest.clear();
    setApprovalStatusUncertain(false);
    setApprovalBusy(false);
    setApprovalError(QString());
    setApprovalResult(QString());
    setTrackedAssetsJson(QStringLiteral("[]"));
    setConnectionSnapshotJson(QStringLiteral("{}"));
    setConnectionResult(QString());
    // A per-process identifier for reviewed connection snapshots.
    {
        const QByteArray seed = QUuid::createUuid().toRfc4122();
        m_connectionSession = QString::fromLatin1(seed.toHex());
    }
    connect(this, &FieldWalletBackend::walletStateChanged,
            this, [this] { invalidateConnections(); });
    connect(this, &FieldWalletBackend::storagePathChanged,
            this, [this] { invalidateConnections(); });
    connect(this, &FieldWalletBackend::walletBusyChanged,
            this, [this] { invalidateConnections(); });
    connect(this, &FieldWalletBackend::walletSwitchBusyChanged,
            this, [this] { invalidateConnections(); });
    connect(this, &FieldWalletBackend::zoneBindingBusyChanged,
            this, [this] { invalidateConnections(); });
    connect(this, &FieldWalletBackend::zoneBindingJsonChanged,
            this, [this] {
                invalidateConnections();
                ++m_receivePrivateKeysGeneration;
                setReceivePrivateKeysJson(QString());
            });
    setReleaseRoutesJson(field_wallet_ui::releaseRoutesJson());
    setTokenPendingTransactionsJson(QStringLiteral("[]"));
    setWalletExternalFirstCreditAvailable(false);
    setWalletProviderTransferAvailable(false);
    setConnectionBusy(false);
    setConnectionError(QString());

    setWalletFolderSelection(QString());
    setWalletFolderHasConfig(false);
    setWalletFolderHasStorage(false);

    // Bounded background sync of the open wallet's private state.
    setPrivateSyncState(QString());
    setPrivateScanProgressJson(QString());
    setPrivateLastSyncedMs(0);
    setPrivateSyncFailureCode(QString());
    setExplorerTransactionPrefix(QString());
    setPrivateInboxJson(QString());
    setPrivateInboxBusy(false);
    setPrivateInboxRefreshPending(false);
    setPrivateReceiptReviewJson(QString());
    setPrivateReceiptOutcomeJson(QString());
    setPrivateReceiptBusy(false);
    connect(this, &FieldWalletBackend::zoneBindingJsonChanged, this, [this] { privateZoneChanged(); });
    connect(this, &FieldWalletBackend::accountIdChanged, this, [this] { invalidatePrivateInboxSyncRefresh(); invalidatePrivateInbox(); });
    connect(this, &FieldWalletBackend::accountKindChanged, this, [this] { invalidatePrivateInboxSyncRefresh(); invalidatePrivateInbox(); });
    connect(this, &FieldWalletBackend::storagePathChanged, this, [this] { invalidatePrivateInboxSyncRefresh(); invalidatePrivateInbox(); });
    connect(this, &FieldWalletBackend::walletStateChanged, this, [this] { invalidatePrivateInboxSyncRefresh(); invalidatePrivateInbox(); });
    connect(this, &FieldWalletBackend::zoneBindingJsonChanged, this, [this] { invalidatePrivateInboxSyncRefresh(); invalidatePrivateInbox(); });
    connect(this, &FieldWalletBackend::releaseRoutesJsonChanged, this, [this] { invalidatePrivateInbox(); });
    m_autoSyncTimer = new QTimer(this);
    m_autoSyncTimer->setSingleShot(true);
    connect(m_autoSyncTimer, &QTimer::timeout, this, [this] { runAutoSync(); });
    connect(this, &FieldWalletBackend::walletStateChanged, this, [this] { resetAutoSync(); });
    connect(this, &FieldWalletBackend::storagePathChanged, this, [this] { resetAutoSync(); });
    connect(this, &FieldWalletBackend::sendReviewBusyChanged, this, [this] {
        if (!sendReviewBusy() && m_sendRecoveryRefreshQueued) {
            const auto generation = m_sendContextGeneration;
            QTimer::singleShot(0, this, [this, generation] {
                if (generation == m_sendContextGeneration && m_sendRecoveryRefreshQueued)
                    refreshPendingWalletTransactions();
            });
        }
    });
    for(auto signal : {&FieldWalletBackend::accountBusyChanged,
                       &FieldWalletBackend::walletBusyChanged,
                       &FieldWalletBackend::walletSwitchBusyChanged,
                       &FieldWalletBackend::privateInboxBusyChanged})
        connect(this,signal,this,[this]{maybeStartAccountDisplay();});
    connect(this,&FieldWalletBackend::trackedAssetsLoadedChanged,this,
            [this]{
                if(trackedAssetsLoaded() && assetsRefreshInFlight()) setAssetsRefreshInFlight(false);
                maybeStartDashboardReadiness();
            });
    connect(this, &FieldWalletBackend::accountIdChanged, this, [this] {
        ++m_executionStatusGeneration;
        resetPrivateCatchup();
        if (!m_autoSyncInFlight && !m_foregroundActive)
            scheduleAutoSync(20 * 1000);
    });
}

// A wallet open, close or switch ends every earlier auto-sync: its result is
// ignored (generation) and the schedule restarts for the new context.
void FieldWalletBackend::resetAutoSync()
{
    setAssetsRefreshInFlight(false);
    setAssetsRefreshError(QString());
    ++m_autoSyncGeneration;
    m_autoSyncFailures = 0;
    resetPrivateCatchup();
    ++m_executionStatusGeneration;
    if (m_autoSyncTimer)
        m_autoSyncTimer->stop();
    setPrivateSyncState(QString());
    setPrivateLastSyncedMs(0);
    setPrivateSyncFailureCode(QString());
    setExplorerTransactionPrefix(QString());
    if (walletState() == QStringLiteral("open") && !storagePath().isEmpty())
        scheduleAutoSync(20 * 1000);
}

void FieldWalletBackend::resetPrivateCatchup()
{
    m_privateCatchupCursor = -1;
    m_privateScanUnverified = false;
    setPrivateScanProgressJson(QString());
}

bool FieldWalletBackend::privateZoneVerified() const
{
    QJsonObject zone;
    return parseObject(zoneBindingJson(),zone) &&
        zone.value("code")==QJsonValue("zone_already_bound") &&
        zone.value("pendingReopen")==QJsonValue(false) &&
        isHex64(zone.value("zoneId").toString());
}

// Public readiness is advisory and can be unavailable even for a bound,
// synchronized private account. Never require that extra lookup to succeed
// before a private token operation; require the independently verified bound
// zone instead. A contradictory readiness answer still fails closed.
bool FieldWalletBackend::tokenReviewZoneMatches(const QString& zone) const
{
    if (!isHex64(zone)) return false;
    if (accountKind() != QStringLiteral("private")) return m_readinessZone == zone;
    QJsonObject binding;
    return privateZoneVerified() && parseObject(zoneBindingJson(), binding)
        && binding.value("zoneId") == zone
        && (m_readinessZone.isEmpty() || m_readinessZone == zone);
}

void FieldWalletBackend::privateZoneChanged()
{
    // Also distinguish A→B→A transitions from an uninterrupted A scan.
    ++m_autoSyncGeneration;
    resetPrivateCatchup();
    if(walletState()!=QStringLiteral("open")||accountKind()!=QStringLiteral("private")||
       !accountsLoaded()||accountId().isEmpty())return;
    // The UI's verified zone presentation is part of scan/Inbox scope.
    // A late preview must not promote an old scan into a newly known or
    // changed zone. Recheck only after the current operation has finished.
    m_privateScanUnverified=true;
    m_privateEntryPending=true;
    m_accountDisplayPending=true;
    m_dashboardReadinessPending=false;
    if(!m_dashboardLoadTimer.isValid())m_dashboardLoadTimer.start();
    setBalanceRaw(QString());
    // Cancel only ordinary scoped asset projections here, not a distinct
    // account/asset-refresh operation that still owns its completion gate.
    if(!assetsRefreshInFlight()&&(!accountBusy()||privateScanInFlight())){
        ++m_assetRefreshGeneration;++m_autoTrackGeneration;
        m_autoTrackInFlight=false;
        setTrackedAssetsJson(QStringLiteral("[]"));
        setTrackedAssetsLoaded(false);
    }
    setPrivateSyncState(QStringLiteral("syncing"));
    const auto generation=m_autoSyncGeneration;
    const auto account=accountId(),storage=storagePath(),zone=zoneBindingJson();
    QTimer::singleShot(0,this,[this,generation,account,storage,zone]{
        if(generation!=m_autoSyncGeneration||account!=accountId()||
           storage!=storagePath()||zone!=zoneBindingJson()||!m_privateEntryPending)return;
        maybeStartAccountDisplay();
        if(m_privateEntryPending)scheduleAutoSync(5000);
    });
}

void FieldWalletBackend::scheduleAutoSync(int delay_ms)
{
    if (m_autoSyncTimer && (!m_foregroundActive || m_autoSyncAwaitingStatus) && walletState() == QStringLiteral("open"))
        m_autoSyncTimer->start(delay_ms);
}

// Core's privateSync object (wallet_status, wallet_sync, wallet_auto_sync).
void FieldWalletBackend::applyPrivateSync(const QJsonValue& value)
{
    const QJsonObject sync = value.toObject();
    static const QSet<QString> states{QStringLiteral("never"), QStringLiteral("synced"),
                                      QStringLiteral("stale"), QStringLiteral("failed")};
    const QString state = sync.value(QStringLiteral("state")).toString();
    if (!value.isObject() || !states.contains(state))
        return;
    if (privateSyncState() != QStringLiteral("syncing") || !m_autoSyncInFlight)
        setPrivateSyncState(state);
    const double last = sync.value(QStringLiteral("lastSyncedMs")).toDouble(0);
    setPrivateLastSyncedMs(last > 0 ? last : 0);
    setPrivateSyncFailureCode(sync.value(QStringLiteral("lastFailureCode")).toString().left(64));
}

// Only report a cursor returned after a verified save. Reject malformed,
// regressing or non-advancing partial responses before scheduling more work.
bool FieldWalletBackend::applyPrivateScanProgress(const QJsonObject& result, qint64 previous)
{
    const QJsonObject p = result.value(QStringLiteral("scanProgress")).toObject();
    const qint64 start = p.value(QStringLiteral("startBlock")).toInteger(-1);
    const qint64 scanned = p.value(QStringLiteral("scannedBlock")).toInteger(-1);
    const qint64 tip = p.value(QStringLiteral("targetBlock")).toInteger(-1);
    const bool complete = result.value(QStringLiteral("syncComplete")) == QJsonValue(true);
    if (start < 0 || scanned < start || tip <= 0 || scanned > tip ||
        tip > 9007199254740991LL || (previous >= 0 && start != previous) ||
        (complete ? scanned != tip : scanned <= start || scanned >= tip))
        return false;
    setPrivateScanProgressJson(QString::fromUtf8(QJsonDocument(p).toJson(QJsonDocument::Compact)));
    return true;
}

// Never alongside restore, wallet changes, preparation, fee review,
// submission or a prepared Send (a sync could change what was reviewed).
bool FieldWalletBackend::autoSyncAllowed() const
{
    if (walletState() != QStringLiteral("open") || storagePath().isEmpty() ||
        accountKind() != QStringLiteral("private") || m_foregroundActive || privateScanInFlight() ||
        (m_zonePreviewInFlight && m_zonePreviewGeneration==m_dashboardContextGeneration) ||
        m_executionStatusInFlight || m_autoSyncAwaitingStatus || walletPollBusy() || !accountsLoaded() || syncIncomplete() ||
        walletBusy() || walletSwitchBusy() || accountBusy() || zoneBindingBusy() ||
        sendBusy() || sendReviewBusy() || sendCancelBusy() || sendRecoveryBusy() ||
        sendExecuteBusy() || approvalBusy() || approvalSubmitting() || approvalStatusUncertain() || privateReceiptBusy() || privateInboxBusy() ||
        m_sendPreparedForContext || !sendFeeReviewJson().isEmpty() || m_autoSyncInFlight)
        return false;
    // Only wallets with a private account need private state.
    const QJsonArray accounts = QJsonDocument::fromJson(accountsJson().toUtf8()).array();
    for (const auto& a : accounts)
        if (a.toObject().value(QStringLiteral("accountKind")).toString() == QStringLiteral("private"))
            return true;
    return false;
}

void FieldWalletBackend::runAutoSync()
{
    if (walletState() != QStringLiteral("open"))
        return;
    if(m_privateEntryPending&&!m_autoSyncAwaitingStatus){
        maybeStartAccountDisplay();
        if(m_privateEntryPending)scheduleAutoSync(60*1000);
        return;
    }
    if (m_autoSyncAwaitingStatus) {
        // Only a nonblocking status check is allowed after a lost sync
        // response, even if a foreground dialog is now waiting.
        refreshExecutionAvailability();
        scheduleAutoSync(60 * 1000);
        return;
    }
    if (!autoSyncAllowed()) {
        if (!m_autoSyncInFlight)
            scheduleAutoSync(60 * 1000);   // try again later; not a failure
        return;
    }
    if(!privateZoneVerified()){
        m_privateEntryPending=true;m_accountDisplayPending=true;
        m_privateScanUnverified=true;setPrivateSyncState(QStringLiteral("syncing"));
        maybeStartAccountDisplay();
        if(m_privateEntryPending)scheduleAutoSync(5000);
        return;
    }
    const quint64 generation = m_autoSyncGeneration;
    const QString expectedStorage = storagePath();
    const QString expectedAccount = accountId(), expectedZone = zoneBindingJson();
    const qint64 previous = m_privateCatchupCursor;
    m_autoSyncInFlight = true;
    invalidatePrivateInboxSyncRefresh();
    setPrivateInboxJson(QString());
    setBackgroundSyncInFlight(true);
    const QString stateBefore = privateSyncState();
    setPrivateSyncState(QStringLiteral("syncing"));
    m_logos->field_wallet.wallet_auto_syncAsyncResult(
        expectedStorage,
        [this, generation, expectedStorage, expectedAccount, expectedZone, previous, stateBefore](logos::AsyncResult<QString> outcome) {
            // A closed or switched wallet: nothing from this sync applies.
            m_autoSyncInFlight = false;
            if (!outcome.ok()) {
                // A transport failure is not proof the remote sync stopped.
                // Withdraw displayed authorization and do not launch another
                // sync until a fresh, explicitly available status is observed.
                m_autoSyncAwaitingStatus = true;
                applyExecutionAvailability(QString());
            }
            setBackgroundSyncInFlight(m_autoSyncAwaitingStatus);
            if (generation != m_autoSyncGeneration || storagePath() != expectedStorage ||
                accountId() != expectedAccount || zoneBindingJson() != expectedZone || !privateZoneVerified()) {
                refreshExecutionAvailability();
                if(m_privateEntryPending)scheduleAutoSync(5000);
                return;
            }
            // Async status is recovered after every completion, never while
            // the exclusive synchronization operation is in flight.
            QTimer::singleShot(0, this, [this] { refreshExecutionAvailability(); });
            QJsonObject result;
            const bool parsed = outcome.ok() && parseObject(outcome.value, result);
            const QString code = result.value(QStringLiteral("code")).toString();
            if (parsed && result.value(QStringLiteral("ok")) == QJsonValue(true)) {
                const auto p = result.value(QStringLiteral("scanProgress")).toObject();
                const auto start = p.value(QStringLiteral("startBlock")).toInteger(-1);
                const bool complete = result.value(QStringLiteral("syncComplete")) == QJsonValue(true);
                const bool partial = result.value(QStringLiteral("syncComplete")) == QJsonValue(false)
                    && code == QStringLiteral("sync_partial");
                // An intervening verified wallet operation may advance the saved
                // cursor; never accept a regressed start across idle batches.
                const bool verified = (complete || partial) && start >= previous
                    && applyPrivateScanProgress(result);
                const auto sync = result.value(QStringLiteral("privateSync")).toObject();
                if (verified && complete && sync.value(QStringLiteral("state")) == QJsonValue(QStringLiteral("synced"))
                    && sync.value(QStringLiteral("lastSyncedMs")).toDouble(0) > 0) {
                    if (!autoSyncAllowed()) {
                        // A foreground operation opened after the bounded call
                        // started. The saved cursor is valid, but dashboard
                        // reads cannot safely run now. Do not call old assets
                        // fresh: a prompt idle tip check will finish display.
                        m_privateCatchupCursor = p.value(QStringLiteral("scannedBlock")).toInteger(-1);
                        m_privateScanUnverified = true;
                        setPrivateSyncState(QStringLiteral("syncing"));
                        scheduleAutoSync(5000);
                        return;
                    }
                    resetPrivateCatchup();
                    m_autoSyncFailures = 0;
                    applyPrivateSync(sync);
                    // Only a complete, durably verified scan may publish fresh
                    // private assets or trigger the one scoped Inbox refresh.
                    setWalletError(QString());
                    if (autoSyncAllowed()) {
                        const QString account = accountId();
                        QJsonObject balance;
                        if (parseObject(m_logos->field_wallet.wallet_get_balance(account), balance) &&
                            balance.value(QStringLiteral("ok")).toBool(false) &&
                            accountId() == account && storagePath() == expectedStorage)
                            setBalanceRaw(balance.value(QStringLiteral("balance")).toString());
                    }
                    if(accountKind()=="private"&&!m_foregroundActive){
                        QTimer::singleShot(0,this,[this,generation,expectedStorage,expectedAccount,expectedZone]{
                            if(generation==m_autoSyncGeneration&&storagePath()==expectedStorage&&
                               accountId()==expectedAccount&&zoneBindingJson()==expectedZone&&
                               accountKind()=="private"&&!m_foregroundActive){
                                refreshTrackedAssets();
                                refreshWalletTransactions();
                            }
                        });
                    }
                    queuePrivateInboxAfterSync();
                    scheduleAutoSync(5 * 60 * 1000);
                    return;
                }
                if (verified && partial) {
                    m_autoSyncFailures = 0;
                    m_privateCatchupCursor = p.value(QStringLiteral("scannedBlock")).toInteger(-1);
                    m_privateScanUnverified = true;
                    setPrivateSyncState(QStringLiteral("syncing"));
                    scheduleAutoSync(5 * 1000);
                    return;
                }
                // An ok envelope without exact progress/freshness is not a
                // completed scan and must not enter the ordinary success path.
                m_privateScanUnverified = true;
                setPrivateSyncState(QStringLiteral("failed"));
                setPrivateSyncFailureCode(QStringLiteral("sync_unverified"));
                ++m_autoSyncFailures;
                const int exponent = std::min(m_autoSyncFailures - 1, 5);
                scheduleAutoSync(std::min(60, 2 << exponent) * 60 * 1000);
                return;
            }
            // Busy or context refusals are not sync failures.
            if (code == QStringLiteral("operation_in_progress") ||
                code == QStringLiteral("wallet_context_changed") ||
                code == QStringLiteral("wallet_sync_incomplete") ||
                code == QStringLiteral("restore_in_progress")) {
                setPrivateSyncState(stateBefore);
                refreshExecutionAvailability();
                scheduleAutoSync(60 * 1000);
                return;
            }
            // A real failure: the last good time stays; back off (2, 4, 8 …
            // up to 60 minutes) so a broken sequencer is never hammered.
            ++m_autoSyncFailures;
            if (parsed && result.contains(QStringLiteral("privateSync")))
                applyPrivateSync(result.value(QStringLiteral("privateSync")));
            else {
                setPrivateSyncState(QStringLiteral("failed"));
                setPrivateSyncFailureCode(parsed ? code.left(64) : QStringLiteral("sync_unverified"));
            }
            const int exponent = std::min(m_autoSyncFailures - 1, 5);
            scheduleAutoSync(std::min(60, 2 << exponent) * 60 * 1000);
        },
        Timeout(150 * 1000));
}

FieldWalletBackend::~FieldWalletBackend()
{
    delete m_logos;
}

QString FieldWalletBackend::ping()
{
    return QStringLiteral(
        "field-wallet-ui");
}

void FieldWalletBackend::clearAccountData()
{
    setAssetsRefreshInFlight(false);
    setAssetsRefreshError(QString());
    m_accountDisplayPending=false;
    m_privateEntryPending=false;
    m_dashboardReadinessPending=false;
    m_dashboardLoadTimer.invalidate();
    ++m_requestContextGeneration;
    setApprovalTransactionsJson(QStringLiteral("[]"));
    setApprovalSubmitting(false);
    m_uncertainAssociatedRequest.clear();
    setApprovalStatusUncertain(false);
    setApprovalBusy(false);
    setApprovalError(QString());
    invalidateConnections();
    setConnectionBusy(false);
    clearTokenViews();
    invalidateReceiveInitialKey();
    setReleaseRoutesJson(field_wallet_ui::releaseRoutesJson());
    invalidateAccountReadiness();
    ++m_recipientReadinessGeneration;
    setRecipientReadinessJson(QString());
    invalidateSendPreparation();
    setWalletExecutionAvailable(false);
    setWalletExecutionBlocker(QStringLiteral("wallet_not_open"));
    setAccountsLoaded(false);
    setAccountsJson(QStringLiteral("[]"));
    setAccountId(QString());
    setAccountKind(QString());
    setBalanceRaw(QString());
}

void FieldWalletBackend::chooseWalletFolder()
{
    // Clear the previous value so choosing the same folder twice
    // still produces a property update.
    setWalletFolderSelection(QString());
    setWalletFolderHasConfig(false);
    setWalletFolderHasStorage(false);

#ifdef Q_OS_MACOS
    auto* process = new QProcess(this);

    connect(
        process,
        qOverload<int, QProcess::ExitStatus>(
            &QProcess::finished),
        this,
        [this, process](
            int exitCode,
            QProcess::ExitStatus exitStatus) {
            if (exitStatus == QProcess::NormalExit &&
                exitCode == 0) {
                QString path =
                    QString::fromUtf8(
                        process->readAllStandardOutput())
                        .trimmed();

                while (path.length() > 1 &&
                       path.endsWith('/')) {
                    path.chop(1);
                }

                if (!path.isEmpty()) {
                    const QDir folder(path);

                    const QFileInfo configFile(
                        folder.filePath(
                            QStringLiteral("config.json")));

                    const QFileInfo storageFile(
                        folder.filePath(
                            QStringLiteral("storage.json")));

                    setWalletFolderSelection(path);

                    setWalletFolderHasConfig(
                        configFile.exists() &&
                        configFile.isFile());

                    setWalletFolderHasStorage(
                        storageFile.exists() &&
                        storageFile.isFile());
                }
            }

            process->deleteLater();
        });

    process->start(
        QStringLiteral("/usr/bin/osascript"),
        {
            QStringLiteral("-e"),
            QStringLiteral(
                "POSIX path of "
                "(choose folder with prompt "
                "\"Choose Field wallet folder\")")
        });
#else
    setWalletError(
        QStringLiteral(
            "folder picker: unsupported platform"));
#endif
}

bool FieldWalletBackend::applyExternalWalletRefusal(
    const QJsonObject& result)
{
    if (result.value(QStringLiteral("ok")).toBool() ||
        resultCode(result, QString()) != QStringLiteral("wallet_open_elsewhere"))
        return false;

    setWalletState(QStringLiteral("error"));
    clearAccountData();
    setWalletError(QStringLiteral(
        "Another application has a wallet open in LEZ Core. "
        "Restart Field Wallet (in Basecamp, restart Basecamp) "
        "before opening, creating or importing a wallet."));
    return true;
}

void FieldWalletBackend::refreshWallet()
{
    if (m_autoSyncInFlight || m_autoSyncAwaitingStatus || sendExecuteBusy() || privateReceiptBusy() || approvalSubmitting())
        return;
    invalidateSendPreparation();
    if (accountBusy())
        return;

    setWalletError(QString());

    loadSavedWallets();

    const QString statusRaw =
        m_logos
            ->field_wallet
            .wallet_status();

    QJsonObject status;

    if (!parseLogged("status", 
            statusRaw,
            status)) {
        setWalletState(
            QStringLiteral("error"));

        setWalletError(
            QStringLiteral(
                "wallet status: invalid response"));
        return;
    }

    if (!status
             .value(QStringLiteral("ok"))
             .toBool()) {
        if (applyExternalWalletRefusal(status))
            return;

        setWalletState(
            QStringLiteral("error"));

        const QString code = resultCode(
            status, QStringLiteral("unknown error"));
        if (code == QStringLiteral("account_persistence_unverified"))
            setWalletError(QStringLiteral("Account persistence could not be verified. Restart Field Wallet and check which accounts survived before using an address to receive funds."));
        else if (code == QStringLiteral("wallet_restore_unfinished"))
            setWalletError(QStringLiteral("A wallet restore did not finish. Restart Field Wallet. The unfinished restore is kept unchanged and listed with its state; nothing is deleted. Restore again under a new name."));
        else if (code == QStringLiteral("wallet_sync_incomplete"))
            setWalletError(QStringLiteral("Chain sync is incomplete for this wallet. Restart Field Wallet and reopen it to retry."));
        else if (code == QStringLiteral("restore_in_progress"))
            setWalletError(QStringLiteral("A wallet restore is still running. Keep Field Wallet open until it finishes."));
        else
            setWalletError(QStringLiteral("wallet status: ") + code);

        clearAccountData();
        return;
    }

    const QString state =
        status.value(
            QStringLiteral("state"))
            .toString();

    setWalletState(
        state.isEmpty()
            ? QStringLiteral("error")
            : state);

    setConfigPath(
        status.value(
            QStringLiteral("configPath"))
            .toString());

    setStoragePath(
        status.value(
            QStringLiteral("storagePath"))
            .toString());

    if (state != QStringLiteral("open")) {
        setSyncIncomplete(false);
        clearAccountData();
        return;
    }

    applySyncState(status);
    loadAccountsAndBalance(QString(),true);
}

// A restored wallet whose chain sync is not proven: balances may be stale
// and the module refuses transaction preparation until a sync succeeds.
// Only an explicit boolean true counts as complete; an absent or malformed
// field is treated as unverified.
void FieldWalletBackend::applySyncState(const QJsonObject& result)
{
    const QJsonValue complete = result.value(QStringLiteral("syncComplete"));
    setSyncIncomplete(!(complete.isBool() && complete.toBool()));
}

// The wallet last opened successfully in this profile, as a SHA-256 of its
// storage path: kept only in this profile's display settings, read only
// after a verified discovery, and never anything about accounts.
void FieldWalletBackend::loadWalletPreference()
{
    setPreferredWalletKey(QString());

    const auto settings = openDisplaySettings();
    if (!settings ||
        settings->value(QStringLiteral("onboarding/version")).toInt() != 1)
        return;

    const QString key =
        settings->value(QStringLiteral("onboarding/preferredWalletKey")).toString();
    if (key.size() != 64)
        return;
    for (const QChar ch : key) {
        if (!((ch >= QLatin1Char('0') && ch <= QLatin1Char('9')) ||
              (ch >= QLatin1Char('a') && ch <= QLatin1Char('f'))))
            return;
    }
    if (settings->status() == QSettings::NoError)
        setPreferredWalletKey(key);
}

// Records the open wallet as this profile's preference, only after it
// opened, its backup is confirmed, and discovery listed it as an ordinary
// wallet (not a pending recovery or a quarantined restore).
void FieldWalletBackend::rememberOpenedWallet()
{
    if (walletState() != QStringLiteral("open") ||
        !recoveryPhrase().isEmpty() ||
        walletDiscoveryState() != QStringLiteral("ready") ||
        storagePath().isEmpty())
        return;

    const auto wallets =
        QJsonDocument::fromJson(savedWalletsJson().toUtf8()).array();
    for (const auto& value : wallets) {
        const auto wallet = value.toObject();
        if (wallet.value(QStringLiteral("storagePath")).toString() != storagePath() ||
            wallet.value(QStringLiteral("configPath")).toString() != configPath() ||
            !wallet.value(QStringLiteral("recoveryPending")).isBool() ||
            wallet.value(QStringLiteral("recoveryPending")).toBool() ||
            wallet.contains(QStringLiteral("restoreState")))
            continue;

        const QString key = QString::fromLatin1(QCryptographicHash::hash(
            storagePath().toUtf8(), QCryptographicHash::Sha256).toHex());
        const auto settings = openDisplaySettings();
        if (!settings)
            return;
        settings->setValue(QStringLiteral("onboarding/version"), 1);
        settings->setValue(QStringLiteral("onboarding/preferredWalletKey"), key);
        settings->sync();
        if (settings->status() == QSettings::NoError)
            setPreferredWalletKey(key);
        return;
    }
}

void FieldWalletBackend::loadSavedWallets()
{
    // Discovery is "ready" only for an inventory the core verified and that
    // is consistent with itself; anything else is an "error", never an empty
    // list that would read as "no wallet here".
    setWalletDiscoveryState(QStringLiteral("loading"));
    setPreferredWalletKey(QString());
    setSharedWalletState(QStringLiteral("error"));
    const auto discoveryFailed = [this] {
        setSavedWalletsJson(QStringLiteral("[]"));
        setSharedWalletState(QStringLiteral("error"));
        setWalletDiscoveryState(QStringLiteral("error"));
    };

    const QString raw =
        m_logos
            ->field_wallet
            .wallet_list_saved();

    QJsonObject result;

    if (!parseObject(raw, result) ||
        !result.value(QStringLiteral("ok")).toBool() ||
        !result.value(QStringLiteral("wallets")).isArray()) {
        discoveryFailed();
        return;
    }

    const QJsonArray sourceWallets =
        result.value(
            QStringLiteral("wallets"))
            .toArray();

    const QString sharedState =
        result.value(QStringLiteral("sharedWalletState")).toString();
    if (sharedState != QStringLiteral("absent") &&
        sharedState != QStringLiteral("available") &&
        sharedState != QStringLiteral("incomplete")) {
        discoveryFailed();
        return;
    }

    QSet<QString> walletIds;
    QSet<QString> storagePaths;
    int sharedCount = 0;
    for (const QJsonValue& value : sourceWallets) {
        const QJsonObject wallet = value.toObject();
        const QString id = wallet.value(QStringLiteral("id")).toString();
        const QString config = wallet.value(QStringLiteral("configPath")).toString();
        const QString storage = wallet.value(QStringLiteral("storagePath")).toString();
        const QString kind = wallet.value(QStringLiteral("kind")).toString();
        const bool isDefault = id == QStringLiteral("default");
        if (!value.isObject() || id.isEmpty() ||
            !QDir::isAbsolutePath(config) || !QDir::isAbsolutePath(storage) ||
            walletIds.contains(id) || storagePaths.contains(QDir::cleanPath(storage)) ||
            (!kind.isEmpty() && kind != QStringLiteral("shared_default") &&
             kind != QStringLiteral("named")) ||
            (!kind.isEmpty() && (kind == QStringLiteral("shared_default")) != isDefault)) {
            discoveryFailed();
            return;
        }
        walletIds.insert(id);
        storagePaths.insert(QDir::cleanPath(storage));
        if (isDefault)
            ++sharedCount;
    }
    // The shared wallet is listed exactly when the core found it available.
    if (sharedCount != (sharedState == QStringLiteral("available") ? 1 : 0)) {
        discoveryFailed();
        return;
    }

    QJsonArray wallets;
    // Without a profile-local location nothing is read or written; wallets
    // still list with their default names.
    const auto displaySettings = openDisplaySettings();
    const auto stored = [&](const QString& key) {
        return displaySettings ? displaySettings->value(key).toString() : QString();
    };

    for (const QJsonValue& value :
         sourceWallets) {
        QJsonObject wallet =
            value.toObject();

        const QString storagePath =
            wallet.value(
                QStringLiteral("storagePath"))
                .toString();

        if (!storagePath.isEmpty()) {
            wallet[QStringLiteral("walletKey")] =
                QString::fromLatin1(QCryptographicHash::hash(
                    storagePath.toUtf8(), QCryptographicHash::Sha256).toHex());

            const QString prefix =
                walletMetadataKey(
                    storagePath);

            // The account last selected in each wallet stays in the display
            // metadata only to reselect it after that wallet is unlocked; it
            // is never listed here. The wallet list is shown before unlock
            // and for wallets that are not open, so it carries labels only.
            const QString walletId =
                wallet.value(
                    QStringLiteral("id"))
                    .toString();

            // Field-owned default versus named wallets. Preserve the
            // historical shared_default wire marker for compatibility.
            const QString kind =
                wallet.value(QStringLiteral("kind")).toString();
            const bool shared = kind.isEmpty()
                ? walletId == QStringLiteral("default")
                : kind == QStringLiteral("shared_default");
            wallet[QStringLiteral("shared")] = shared;

            QString displayName =
                stored(prefix + QStringLiteral("displayName"))
                    .trimmed();

            // A user's own label is kept. Otherwise the shared wallet reads
            // "LEZ Wallet", and the internal "default" label never shows.
            if (shared &&
                (displayName.isEmpty() ||
                 displayName == QStringLiteral("default") ||
                 displayName == QStringLiteral("Default"))) {
                displayName = QStringLiteral("LEZ Wallet");
            } else if (displayName.isEmpty()) {
                displayName =
                    wallet.value(QStringLiteral("name"))
                        .toString()
                        .trimmed();

                if (displayName.isEmpty())
                    displayName = walletId;
            }

            if (displaySettings && !displayName.isEmpty()) {
                displaySettings->setValue(
                    prefix +
                        QStringLiteral("displayName"),
                    displayName);
            }

            if (!walletId.isEmpty()) {
                wallet[
                    QStringLiteral(
                        "walletId")] =
                    walletId;
            }

            if (!displayName.isEmpty()) {
                wallet[
                    QStringLiteral(
                        "name")] =
                    displayName;
            }

        }

        // Whatever the core sends, no account identity leaves this list.
        wallet.remove(QStringLiteral("accountId"));
        wallet.remove(QStringLiteral("accountKind"));

        wallets.append(wallet);
    }

    setSavedWalletsJson(
        QString::fromUtf8(
            QJsonDocument(wallets)
                .toJson(
                    QJsonDocument::Compact)));
    setSharedWalletState(sharedState);
    loadWalletPreference();
    setWalletDiscoveryState(QStringLiteral("ready"));
}

void FieldWalletBackend::loadAccountsAndBalance(
    const QString& preferredAccountId,bool privateEntry)
{
    clearAccountData();
    m_dashboardLoadTimer.start();
    refreshExecutionAvailability();

    const QString accountsRaw =
        m_logos
            ->field_wallet
            .wallet_list_accounts();

    QJsonObject accountsResult;

    if (!parseLogged("accounts", 
            accountsRaw,
            accountsResult)) {
        setWalletError(
            QStringLiteral(
                "accounts: invalid response"));
        return;
    }

    if (!accountsResult
             .value(QStringLiteral("ok"))
             .toBool()) {
        setWalletError(
            QStringLiteral("accounts: ") +
            resultCode(
                accountsResult,
                QStringLiteral(
                    "unknown error")));
        return;
    }

    if (!accountsResult.value(QStringLiteral("accounts")).isArray()) {
        setWalletError(QStringLiteral("accounts: invalid inventory"));
        return;
    }

    const QJsonArray accounts =
        accountsResult.value(QStringLiteral("accounts")).toArray();

    // Validate the entire inventory before allowing selection or creation.
    for (const QJsonValue& value : accounts) {
        const QJsonObject account = value.toObject();
        const QString id = account.value(QStringLiteral("accountId")).toString();
        const QString kind = account.value(QStringLiteral("accountKind")).toString();
        if (id.isEmpty() || (kind != QStringLiteral("public") &&
                             kind != QStringLiteral("private"))) {
            setWalletError(QStringLiteral("accounts: malformed account"));
            return;
        }
    }

    const auto displaySettings = openDisplaySettings();
    QJsonArray namedAccounts;
    int publicCount = 0;
    int privateCount = 0;
    for (const QJsonValue& value : accounts) {
        QJsonObject account = value.toObject();
        const QString id = account.value(QStringLiteral("accountId")).toString();
        const bool isPrivate = account.value(QStringLiteral("accountKind")).toString() == QStringLiteral("private");
        const int number = isPrivate ? ++privateCount : ++publicCount;
        const QString key = accountNameKey(storagePath(), id);
        QString name = displaySettings ? displaySettings->value(key).toString().trimmed() : QString();
        if (name.isEmpty()) {
            name = (isPrivate ? QStringLiteral("Private account %1") : QStringLiteral("Public account %1")).arg(number);
            if (displaySettings)
                displaySettings->setValue(key, name);
        }
        account[QStringLiteral("name")] = name;
        namedAccounts.append(account);
    }
    setAccountsJson(QString::fromUtf8(
        QJsonDocument(namedAccounts).toJson(QJsonDocument::Compact)));
    setAccountsLoaded(true);

    if (accounts.isEmpty()) {
        setWalletError(preferredAccountId.isEmpty()
            ? QString()
            : QStringLiteral("Created account is not in the wallet inventory yet. Refresh accounts before trying again."));
        return;
    }

    const QString rememberedId = displaySettings
        ? displaySettings->value(walletMetadataKey(storagePath()) + QStringLiteral("accountId")).toString()
        : QString();
    const QString wantedId = preferredAccountId.isEmpty()
        ? rememberedId : preferredAccountId;

    QJsonObject account = accounts.first().toObject();
    bool preferredFound = false;
    for (const QJsonValue& value : accounts) {
        if (value.toObject().value(QStringLiteral("accountId")).toString() == wantedId) {
            account = value.toObject();
            preferredFound = true;
            break;
        }
    }

    // Do not silently display another account after an explicit selection/create.
    if (!preferredAccountId.isEmpty() && !preferredFound) {
        setWalletError(QStringLiteral("Requested account is not in the wallet inventory. Refresh accounts before trying again."));
        return;
    }

    const QString accountId = account.value(QStringLiteral("accountId")).toString();
    const QString accountKind = account.value(QStringLiteral("accountKind")).toString();

    if (accountId.compare(this->accountId(), Qt::CaseInsensitive) != 0 ||
        accountKind != this->accountKind())
        clearReceiveDetails();

    m_privateEntryPending=privateEntry&&accountKind==QStringLiteral("private");
    setAccountId(accountId);
    setAccountKind(accountKind);

    rememberWalletAccount(
        openDisplaySettings().get(),
        storagePath(),
        accountId,
        accountKind);

    loadSavedWallets();

    if(m_privateEntryPending){
        m_accountDisplayPending=true;
        maybeStartAccountDisplay();
        return;
    }
    loadSelectedBalance();
}

void FieldWalletBackend::loadSelectedBalance()
{
    const QString accountId=this->accountId();
    const QString balanceRaw =
        m_logos
            ->field_wallet
            .wallet_get_balance(
                accountId);

    QJsonObject balanceResult;

    if (!parseLogged("balance", 
            balanceRaw,
            balanceResult)) {
        setWalletError(
            QStringLiteral(
                "balance: invalid response"));
        return;
    }

    if (!balanceResult
             .value(QStringLiteral("ok"))
             .toBool()) {
        setWalletError(
            QStringLiteral("balance: ") +
            resultCode(
                balanceResult,
                QStringLiteral(
                    "unknown error")));
        return;
    }

    setBalanceRaw(
        balanceResult.value(
            QStringLiteral("balance"))
            .toString());

    setWalletError(QString());

    // The selected account's fresh token reads are dashboard-critical.
    // Other public accounts' first-credit/readiness checks are not. Queue
    // those only after the selected account has a terminal display outcome.
    qInfo()<<"FIELD-DASHBOARD-PERF native/inventory ms"<<m_dashboardLoadTimer.elapsed();
    m_accountDisplayPending=true;
    maybeStartAccountDisplay();
}

void FieldWalletBackend::refreshSelectedAssets()
{
    // Never clear the known inventory merely to repaint the selected account.
    // Keep the SDK call asynchronous so the inline Assets spinner remains live.
    if(!assetsRefreshInFlight()) return;
    const auto generation=m_assetRefreshGeneration;
    const auto account=accountId(),kind=accountKind(),storage=storagePath();
    m_logos->field_wallet.wallet_get_balanceAsyncResult(account,
        [this,generation,account,kind,storage](logos::AsyncResult<QString> outcome){
            if(generation!=m_assetRefreshGeneration || account!=accountId() ||
               kind!=accountKind() || storage!=storagePath() || walletState()!="open" ||
               !assetsRefreshInFlight()) return;
            QJsonObject result;
            const bool parsed=outcome.ok()&&parseLogged("balance",outcome.value,result);
            const auto raw=result.value("balance").toString();
            const bool exact=parsed&&result.value("ok")==QJsonValue(true)&&
                result.value("accountId")==account&&result.value("accountKind")==kind&&
                !raw.isEmpty()&&std::all_of(raw.begin(),raw.end(),[](QChar c){return c>='0'&&c<='9';});
            if(exact){
                setBalanceRaw(raw);
                setWalletError(QString());
                setAssetsRefreshError(QString());
                setAccountBusy(false);
                const auto beforeTokens=m_assetRefreshGeneration;
                refreshTrackedAssets();
                if(assetsRefreshInFlight()&&beforeTokens==m_assetRefreshGeneration){
                    setAssetsRefreshError(QStringLiteral("Token refresh delayed · retry Refresh."));
                    setAssetsRefreshInFlight(false);
                }
                return;
            }
            const auto code=parsed?resultCode(result,QStringLiteral("invalid_response"))
                                  :QStringLiteral("invalid_response");
            if(parsed&&applyExternalWalletRefusal(result)){
                setAccountBusy(false);
                return;
            }
            if(code=="wallet_not_open"||code=="account_not_owned"){
                clearAccountData();
                setWalletError(QStringLiteral("The selected account is no longer verified in this wallet. Refresh the wallet to recover."));
            } else {
                // A temporary RPC failure is not evidence that the account
                // disappeared. Retain same-scope values, clearly marked stale.
                setAssetsRefreshError(QStringLiteral("Refresh failed · last known balances may be out of date. Retry Refresh. (")+code+QStringLiteral(")"));
                setTrackedAssetsLoaded(true);
            }
            setAccountBusy(false);
            setAssetsRefreshInFlight(false);
        },Timeout(20000));
}

void FieldWalletBackend::maybeStartAccountDisplay()
{
    if(!m_accountDisplayPending||walletBusy()||accountBusy()||walletSwitchBusy()||
        m_autoSyncInFlight||m_autoSyncAwaitingStatus||walletState()!="open"||
        !accountsLoaded()||accountId().isEmpty())return;
    if(m_privateEntryPending){
        // Wait for actual foreground transitions and status reads to finish.
        // A single wallet-wide bounded sync checks the real tip and cursor;
        // a current wallet scans zero blocks. Wall-clock freshness isn't a
        // statement about current chain state. Never overlap a reviewed send.
        if(!autoSyncAllowed())return;
        if(!privateZoneVerified()){
            // Initial wallet/account entry may precede the asynchronous
            // zone preview. Never assume its empty scope is verified.
            m_privateScanUnverified=true;
            setPrivateSyncState(QStringLiteral("syncing"));
            refreshZoneBinding();
            if(!privateZoneVerified()){
                scheduleAutoSync(20000);
                return;
            }
            if(!m_privateEntryPending||!autoSyncAllowed())return;
        }
        m_privateEntryPending=false;
        beginPrivateScan(true);
        return;
    }
    m_accountDisplayPending=false;
    m_dashboardReadinessPending=true;
    refreshTrackedAssets();
    maybeStartDashboardReadiness();
}

void FieldWalletBackend::maybeStartDashboardReadiness()
{
    if(!m_dashboardReadinessPending||!trackedAssetsLoaded())return;
    m_dashboardReadinessPending=false;
    if(m_dashboardLoadTimer.isValid()){
        qInfo()<<"FIELD-DASHBOARD-PERF selected assets ms"<<m_dashboardLoadTimer.elapsed();
        m_dashboardLoadTimer.invalidate();
    }
    refreshAccountReadiness();
}

// Display metadata is per profile. Its file is the one the core module
// reports inside its instance persistence folder, which the Logos runtime
// derives from the active profile (ui-host itself has no profile identity:
// its native settings are shared by every profile). FIELD_WALLET_SETTINGS_FILE
// overrides it for tests. There is no fallback to the host's shared
// preferences and no import of them: without a location nothing is stored.
std::unique_ptr<QSettings> FieldWalletBackend::openDisplaySettings()
{
    const QString overrideFile = qEnvironmentVariable("FIELD_WALLET_SETTINGS_FILE");
    if (!overrideFile.isEmpty())
        return std::make_unique<QSettings>(overrideFile, QSettings::IniFormat);

    if (m_displaySettingsFile.isEmpty() && m_logos) {
        QJsonObject reply;
        if (parseObject(m_logos->field_wallet.wallet_display_metadata_location(), reply) &&
            reply.value(QStringLiteral("ok")).toBool(false)) {
            const QString path = reply.value(QStringLiteral("path")).toString();
            if (QDir::isAbsolutePath(path))
                m_displaySettingsFile = QDir::cleanPath(path);
        }
    }
    if (m_displaySettingsFile.isEmpty())
        return nullptr;
    return std::make_unique<QSettings>(m_displaySettingsFile, QSettings::IniFormat);
}

bool FieldWalletBackend::confirmNoWalletOpen(const QString& operation)
{
    QJsonObject status;
    const bool parsed = parseLogged("status",
        m_logos->field_wallet.wallet_status(), status);

    if (parsed && applyExternalWalletRefusal(status))
        return false;

    if (!parsed ||
        !status.value(QStringLiteral("ok")).toBool() ||
        !status.contains(QStringLiteral("state"))) {
        setWalletError(operation +
            QStringLiteral(": wallet state could not be confirmed; nothing was changed."));
        return false;
    }
    if (status.value(QStringLiteral("state")).toString() == QStringLiteral("open")) {
        setWalletError(operation +
            QStringLiteral(": a wallet is already open in this session, and LEZ cannot close it. "
                           "Restart Field Wallet (in Basecamp, restart Basecamp), then try again."));
        return false;
    }
    return true;
}

void FieldWalletBackend::createWallet(
    QString password,
    QString sequencerAddr)
{
    if (m_autoSyncInFlight || m_autoSyncAwaitingStatus)
        return;
    if (accountBusy())
        return;

    setWalletError(QString());
    if (!confirmNoWalletOpen(QStringLiteral("create wallet")))
        return;
    setWalletBusy(true);

    m_logos
        ->field_wallet
        .wallet_createAsyncResult(
            password,
            sequencerAddr.trimmed(),
            [this](logos::AsyncResult<QString> outcome) {
                if (!outcome.ok()) {
                    setWalletError(
                        QStringLiteral("create transport: ") +
                        QString::fromStdString(
                            outcome.error.message));
                    setWalletBusy(false);
                    return;
                }

                QJsonObject result;

                if (!parseLogged("create", 
                        outcome.value,
                        result)) {
                    setWalletError(
                        QStringLiteral(
                            "create: invalid response"));
                    setWalletBusy(false);
                    return;
                }

                const QString mnemonic =
                    result.value(
                        QStringLiteral("mnemonic"))
                        .toString();

                if (!result
                         .value(QStringLiteral("ok"))
                         .toBool()) {
                    if (applyExternalWalletRefusal(result)) {
                        setWalletBusy(false);
                        return;
                    }

                    if (!mnemonic.isEmpty())
                        setRecoveryPhrase(mnemonic);

                    setWalletError(
                        QStringLiteral("create: ") +
                        resultCode(
                            result,
                            QStringLiteral(
                                "unknown error")));

                    setWalletBusy(false);
                    return;
                }

                setWalletState(
                    QStringLiteral("open"));
                applySyncState(result);

                setConfigPath(
                    result.value(
                        QStringLiteral("configPath"))
                        .toString());

                setStoragePath(
                    result.value(
                        QStringLiteral("storagePath"))
                        .toString());

                setRecoveryPhrase(mnemonic);

                loadSavedWallets();
                clearAccountData();

                setWalletBusy(false);
            },
            Timeout(120000));
}

void FieldWalletBackend::createNamedWallet(
    QString walletName,
    QString password,
    QString sequencerAddr)
{
    if (m_autoSyncInFlight || m_autoSyncAwaitingStatus)
        return;
    if (accountBusy())
        return;

    setWalletError(QString());
    if (!confirmNoWalletOpen(QStringLiteral("create wallet")))
        return;
    setWalletBusy(true);

    m_logos
        ->field_wallet
        .wallet_create_namedAsyncResult(
            walletName.trimmed(),
            password,
            sequencerAddr.trimmed(),
            [this](logos::AsyncResult<QString> outcome) {
                if (!outcome.ok()) {
                    setWalletError(
                        QStringLiteral("create transport: ") +
                        QString::fromStdString(
                            outcome.error.message));
                    setWalletBusy(false);
                    return;
                }

                QJsonObject result;

                if (!parseLogged("create_named", 
                        outcome.value,
                        result)) {
                    setWalletError(
                        QStringLiteral(
                            "create: invalid response"));
                    setWalletBusy(false);
                    return;
                }

                const QString mnemonic =
                    result.value(
                        QStringLiteral("mnemonic"))
                        .toString();

                if (!result
                         .value(QStringLiteral("ok"))
                         .toBool()) {
                    if (applyExternalWalletRefusal(result)) {
                        setWalletBusy(false);
                        return;
                    }

                    if (!mnemonic.isEmpty())
                        setRecoveryPhrase(mnemonic);

                    setWalletError(
                        QStringLiteral("create: ") +
                        resultCode(
                            result,
                            QStringLiteral(
                                "unknown error")));

                    setWalletBusy(false);
                    return;
                }

                setWalletState(
                    QStringLiteral("open"));
                applySyncState(result);

                setConfigPath(
                    result.value(
                        QStringLiteral("configPath"))
                        .toString());

                setStoragePath(
                    result.value(
                        QStringLiteral("storagePath"))
                        .toString());

                setRecoveryPhrase(mnemonic);

                loadSavedWallets();
                clearAccountData();

                setWalletBusy(false);
            },
            Timeout(120000));
}



void FieldWalletBackend::restoreNamedWallet(
    QString walletName,
    QString mnemonic,
    QString password,
    QString sequencerAddr)
{
    if (m_autoSyncInFlight || m_autoSyncAwaitingStatus)
        return;
    if (accountBusy() ||
        walletBusy() ||
        walletSwitchBusy()) {
        return;
    }

    walletName = walletName.trimmed();
    mnemonic = mnemonic.simplified();

    if (walletName.isEmpty() ||
        mnemonic.isEmpty() ||
        password.isEmpty()) {
        return;
    }

    setWalletError(QString());
    if (!confirmNoWalletOpen(QStringLiteral("import wallet")))
        return;
    setWalletBusy(true);

    m_logos
        ->field_wallet
        .wallet_restore_namedAsyncResult(
            walletName,
            mnemonic,
            password,
            sequencerAddr.trimmed(),
            [this](logos::AsyncResult<QString> outcome) {
                if (!outcome.ok()) {
                    // The restore may still be running in the module.
                    setWalletError(
                        QStringLiteral("Restore outcome unknown (") +
                        QString::fromStdString(outcome.error.message) +
                        QStringLiteral("). Restart Field Wallet. The unfinished restore is kept unchanged and listed with its state; nothing is deleted. Restore again under a new name."));
                    setWalletBusy(false);
                    return;
                }

                QJsonObject result;

                if (!parseLogged("restore_named", 
                        outcome.value,
                        result)) {
                    setWalletError(
                        QStringLiteral(
                            "restore: invalid response"));
                    setWalletBusy(false);
                    return;
                }

                if (!result
                         .value(QStringLiteral("ok"))
                         .toBool()) {
                    if (applyExternalWalletRefusal(result)) {
                        setWalletBusy(false);
                        return;
                    }

                    const QString restoreCode = resultCode(
                        result, QStringLiteral("unknown error"));
                    QString message =
                        restoreCode == QStringLiteral("wallet_restore_chain_scan_failed")
                        ? QStringLiteral(
                              "Recovery stopped while LEZ Core was scanning the chain for this "
                              "wallet's accounts. This does not mean the recovery phrase is wrong. "
                              "Nothing was sent, and no funds are affected.")
                        : QStringLiteral("restore: ") + restoreCode;

                    if (result
                            .value(
                                QStringLiteral(
                                    "restartRequired"))
                            .toBool()) {
                        message +=
                            QStringLiteral(
                                " — Restart Field Wallet. The unfinished restore is kept unchanged and listed with its state; nothing is deleted. Restore again under a new name.");
                    }

                    setWalletError(message);
                    setWalletBusy(false);
                    return;
                }

                setWalletState(
                    QStringLiteral("open"));
                applySyncState(result);

                setConfigPath(
                    result.value(
                        QStringLiteral("configPath"))
                        .toString());

                setStoragePath(
                    result.value(
                        QStringLiteral("storagePath"))
                        .toString());

                // Imported recovery material already belongs to the user.
                // Do not enter the new-wallet backup acknowledgement flow.
                setRecoveryPhrase(QString());

                loadSavedWallets();
                clearAccountData();
                loadAccountsAndBalance(QString(),true);
                rememberOpenedWallet();

                setWalletBusy(false);
            },
            Timeout(40 * 60 * 1000));
}


void FieldWalletBackend::renameWallet(
    QString storagePath,
    QString displayName)
{
    storagePath = storagePath.trimmed();
    displayName = displayName.trimmed();

    if (storagePath.isEmpty() ||
        displayName.isEmpty() ||
        displayName.size() > 64) {
        return;
    }

    const auto displaySettings = openDisplaySettings();
    if (!displaySettings) {
        setWalletError(QStringLiteral(
            "Wallet names cannot be saved: this profile's Field data folder is not available."));
        return;
    }

    const QString prefix =
        walletMetadataKey(storagePath);

    displaySettings->setValue(
        prefix + QStringLiteral("displayName"),
        displayName);

    displaySettings->sync();
    if (displaySettings->status() != QSettings::NoError) {
        setWalletError(QStringLiteral("Could not save the wallet name."));
        return;
    }

    loadSavedWallets();
}

void FieldWalletBackend::openWallet(
    QString configPath,
    QString storagePath,
    QString password)
{
    openWalletWithOutcome(configPath, storagePath, std::move(password));
}

void FieldWalletBackend::openWalletAttempt(
    QString attemptId,
    QString configPath,
    QString storagePath,
    QString password)
{
    if (m_autoSyncInFlight || m_autoSyncAwaitingStatus)
        return;
    const QString code =
        openWalletWithOutcome(configPath, storagePath, std::move(password));
    // Published last, after walletState and walletError: the caller's id
    // makes every attempt's outcome a distinct value, even when two attempts
    // fail with the same code.
    const QJsonObject outcome{
        {QStringLiteral("attempt"), attemptId},
        {QStringLiteral("ok"), code.isEmpty()},
        {QStringLiteral("code"), code}};
    setWalletOpenOutcome(QString::fromUtf8(
        QJsonDocument(outcome).toJson(QJsonDocument::Compact)));
}

QString FieldWalletBackend::openWalletWithOutcome(
    const QString& configPath,
    const QString& storagePath,
    QString password)
{
    invalidateSendPreparation();
    if (accountBusy()) {
        password.fill(QChar(0));
        password.clear();
        return QStringLiteral("account_busy");
    }

    setWalletError(QString());

    const QString raw =
        m_logos
            ->field_wallet
            .wallet_open(
                configPath.trimmed(),
                storagePath.trimmed(),
                password);

    password.fill(QChar(0));
    password.clear();

    QJsonObject result;

    if (!parseLogged("open", raw, result)) {
        setWalletError(
            QStringLiteral(
                "open: invalid response"));
        return QStringLiteral("invalid_response");
    }

    if (!result
             .value(QStringLiteral("ok"))
             .toBool()) {
        if (applyExternalWalletRefusal(result)) {
            return QStringLiteral("wallet_open_elsewhere");
        }

        const QString code = resultCode(
            result,
            QStringLiteral(
                "unknown error"));
        setWalletError(
            QStringLiteral("open: ") + code);
        return code.isEmpty() ? QStringLiteral("unknown error") : code;
    }

    setWalletState(
        QStringLiteral("open"));
    applySyncState(result);

    setConfigPath(
        result.value(
            QStringLiteral("configPath"))
            .toString());

    setStoragePath(
        result.value(
            QStringLiteral("storagePath"))
            .toString());

    loadSavedWallets();
    loadAccountsAndBalance(QString(),true);
    rememberOpenedWallet();
    return QString();
}

void FieldWalletBackend::switchWallet(
    QString configPath,
    QString storagePath,
    QString password)
{
    if (m_autoSyncInFlight || m_autoSyncAwaitingStatus)
        return;
    invalidateSendPreparation();
    if (accountBusy())
        return;

    setWalletError(QString());
    setWalletSwitchBusy(true);

    m_logos
        ->field_wallet
        .wallet_switchAsyncResult(
            configPath,
            storagePath,
            password,
            [this](logos::AsyncResult<QString> outcome) {
                if (!outcome.ok()) {
                    refreshWallet();

                    setWalletError(
                        QStringLiteral("switch transport: ") +
                        QString::fromStdString(
                            outcome.error.message));

                    setWalletSwitchBusy(false);
                    return;
                }

                QJsonObject result;

                if (!parseLogged("switch", 
                        outcome.value,
                        result)) {
                    refreshWallet();

                    setWalletError(
                        QStringLiteral(
                            "switch: invalid response"));

                    setWalletSwitchBusy(false);
                    return;
                }

                if (!result
                         .value(QStringLiteral("ok"))
                         .toBool()) {
                    if (applyExternalWalletRefusal(result)) {
                        setWalletSwitchBusy(false);
                        return;
                    }

                    refreshWallet();

                    setWalletError(
                        QStringLiteral("switch: ") +
                        resultCode(
                            result,
                            QStringLiteral(
                                "unknown error")));

                    setWalletSwitchBusy(false);
                    return;
                }

                setWalletState(
                    QStringLiteral("open"));
                applySyncState(result);

                setConfigPath(
                    result.value(
                        QStringLiteral("configPath"))
                        .toString());

                setStoragePath(
                    result.value(
                        QStringLiteral("storagePath"))
                        .toString());

                clearAccountData();

                // Keep the loader visible through all wallet-specific
                // data refreshes so the old wallet never flashes through.
                loadSavedWallets();
                loadAccountsAndBalance(QString(),true);
                rememberOpenedWallet();

                setWalletSwitchBusy(false);
            },
            Timeout(120000));

    password.fill(QChar(0));
    password.clear();
}

namespace {

// One confirmation call for one named wallet. An empty path means the live
// wallet, which is only valid right after creation while it is open.
bool confirmBackupFor(LogosModules* logos, const QString& storagePath, QString& error)
{
    const QString raw =
        logos->field_wallet.wallet_confirm_recovery_backup(storagePath);
    QJsonObject result;
    if (!parseObject(raw, result)) {
        error = QStringLiteral("recovery backup: invalid response");
        return false;
    }
    if (!result.value(QStringLiteral("ok")).toBool()) {
        error = QStringLiteral("recovery backup: ") +
            resultCode(result, QStringLiteral("unknown error"));
        return false;
    }
    return true;
}

} // namespace

void FieldWalletBackend::clearRecoveryPhrase()
{
    setWalletError(QString());

    QString error;
    if (!confirmBackupFor(m_logos, QString(), error)) {
        setWalletError(error);
        return;
    }

    setRecoveryPhrase(QString());
    refreshWallet();
    rememberOpenedWallet();
}

void FieldWalletBackend::confirmWalletBackup(QString storagePath)
{
    if (m_autoSyncInFlight || m_autoSyncAwaitingStatus)
        return;
    setWalletError(QString());

    // After a restart the phrase cannot be shown again; this records the
    // user's acknowledgement for exactly the wallet they picked.
    if (storagePath.isEmpty()) {
        setWalletError(QStringLiteral("recovery backup: wallet_required"));
        return;
    }

    QString error;
    if (!confirmBackupFor(m_logos, storagePath, error)) {
        setWalletError(error);
        return;
    }

    refreshWallet();
}

void FieldWalletBackend::selectAccount(QString selectedAccountId)
{
    if (m_autoSyncInFlight || m_autoSyncAwaitingStatus || sendExecuteBusy() ||
        approvalSubmitting() || approvalStatusUncertain() || privateReceiptBusy() || walletPollBusy())
        return;
    // Private entry adds a wallet-wide synchronization. Do not invalidate an
    // active prepared/reviewed operation merely to start that new scan.
    const auto inventory=QJsonDocument::fromJson(accountsJson().toUtf8()).array();
    const bool privateSelection=std::any_of(inventory.begin(),inventory.end(),[&](const QJsonValue& v){
        const auto a=v.toObject();return a.value("accountId")==selectedAccountId&&a.value("accountKind")==QStringLiteral("private");});
    if(privateSelection&&(sendReviewBusy()||sendBusy()||approvalBusy()||m_sendPreparedForContext||!sendFeeReviewJson().isEmpty()))return;
    // A refused selection still invalidates reviewed send terms (fail closed),
    // but it did not change the dashboard's actual wallet/account scope.
    if (accountBusy() || walletBusy() || walletSwitchBusy() ||
        walletState() != QStringLiteral("open") || !accountsLoaded()) {
        invalidateSendPreparation(false);
        return;
    }

    const QJsonArray accounts = QJsonDocument::fromJson(
        accountsJson().toUtf8()).array();
    bool owned = false;
    for (const QJsonValue& value : accounts) {
        if (value.toObject().value(QStringLiteral("accountId")).toString() == selectedAccountId) {
            owned = true;
            break;
        }
    }
    if (!owned) {
        invalidateSendPreparation(false);
        setWalletError(QStringLiteral("Account is not in the current wallet."));
        return;
    }

    invalidateSendPreparation();
    setAccountBusy(true);
    setWalletError(QString());
    loadAccountsAndBalance(selectedAccountId,true);
    setAccountBusy(false);
}

void FieldWalletBackend::renameAccount(QString selectedAccountId, QString displayName)
{
    if (accountBusy() || walletBusy() || walletSwitchBusy() ||
        walletState() != QStringLiteral("open") || !accountsLoaded()) {
        return;
    }
    displayName = displayName.trimmed();
    if (displayName.isEmpty() || displayName.size() > 64) {
        setWalletError(QStringLiteral("Account names must contain 1 to 64 characters."));
        return;
    }
    QJsonArray accounts = QJsonDocument::fromJson(accountsJson().toUtf8()).array();
    for (qsizetype i = 0; i < accounts.size(); ++i) {
        QJsonObject account = accounts.at(i).toObject();
        if (account.value(QStringLiteral("accountId")).toString() != selectedAccountId)
            continue;
        const auto displaySettings = openDisplaySettings();
        if (!displaySettings) {
            setWalletError(QStringLiteral(
                "Account names cannot be saved: this profile's Field data folder is not available."));
            return;
        }
        displaySettings->setValue(accountNameKey(storagePath(), selectedAccountId), displayName);
        displaySettings->sync();
        if (displaySettings->status() != QSettings::NoError) {
            setWalletError(QStringLiteral("Could not save the account name."));
            return;
        }
        account[QStringLiteral("name")] = displayName;
        accounts.replace(i, account);
        setAccountsJson(QString::fromUtf8(QJsonDocument(accounts).toJson(QJsonDocument::Compact)));
        setWalletError(QString());
        return;
    }
    setWalletError(QStringLiteral("Account is not in the current wallet."));
}

void FieldWalletBackend::createPublicAccount()
{
    createAccount(false);
}

void FieldWalletBackend::createPrivateAccount()
{
    createAccount(true);
}

void FieldWalletBackend::createAccount(bool isPrivate)
{
    if (m_autoSyncInFlight || m_autoSyncAwaitingStatus)
        return;
    if (accountBusy() || walletBusy() || walletSwitchBusy() ||
        walletState() != QStringLiteral("open") || !accountsLoaded()) {
        return;
    }

    setWalletError(QString());
    setAccountBusy(true);
    const QString expectedStorage = storagePath();
    const QString kind = isPrivate ? QStringLiteral("private") : QStringLiteral("public");

    auto completed = [this, expectedStorage, kind](logos::AsyncResult<QString> outcome) {
        if (storagePath() != expectedStorage) {
            clearAccountData();
            setWalletError(QStringLiteral("Wallet changed during account creation. Refresh accounts before continuing."));
            setAccountBusy(false);
            return;
        }
        if (!outcome.ok()) {
            clearAccountData();
            setWalletState(QStringLiteral("error"));
            setWalletError(kind + QStringLiteral(" account: request outcome is unknown. Restart Field Wallet and check which accounts survived before using an address to receive funds. ") +
                QString::fromStdString(outcome.error.message));
            setAccountBusy(false);
            return;
        }

        QJsonObject result;
        if (!parseObject(outcome.value, result)) {
            clearAccountData();
            setWalletState(QStringLiteral("error"));
            setWalletError(QStringLiteral("Account creation returned an invalid response. Restart Field Wallet and check which accounts survived before using an address to receive funds."));
        } else if (!result.value(QStringLiteral("ok")).toBool()) {
            const QString code = resultCode(result, QStringLiteral("unknown error"));
            if (code == QStringLiteral("account_persistence_unverified") ||
                result.value(QStringLiteral("restartRequired")).toBool()) {
                clearAccountData();
                setWalletState(QStringLiteral("error"));
                setWalletError(QStringLiteral("Account persistence could not be verified. Restart Field Wallet and check which accounts survived before using an address to receive funds."));
            } else if (code == QStringLiteral("account_persistence_busy")) {
                setWalletError(QStringLiteral("Another wallet account operation is in progress. Wait and retry."));
            } else {
                setWalletError(kind + QStringLiteral(" account: ") + code);
            }
        } else {
            const QString createdId = result.value(QStringLiteral("accountId")).toString();
            if (createdId.isEmpty() || result.value(QStringLiteral("accountKind")).toString() != kind) {
                clearAccountData();
                setWalletState(QStringLiteral("error"));
                setWalletError(QStringLiteral("Account creation returned an invalid account. Restart Field Wallet and check which accounts survived before using an address to receive funds."));
            } else {
                // Remember success even if the following inventory refresh fails.
                rememberWalletAccount(openDisplaySettings().get(), storagePath(), createdId, kind);
                // Select the returned account, not the first pre-existing public account.
                loadAccountsAndBalance(createdId);
            }
        }
        setAccountBusy(false);
    };

    if (isPrivate) {
        m_logos->field_wallet.wallet_create_private_accountAsyncResult(
            completed, Timeout(120000));
    } else {
        m_logos->field_wallet.wallet_create_public_accountAsyncResult(
            completed, Timeout(120000));
    }
}

void FieldWalletBackend::refreshKeycard()
{
    if (m_autoSyncInFlight || m_autoSyncAwaitingStatus)
        return;
    if (keycardBusy())
        return;

    setKeycardBusy(true);
    setKeycardError(QString());

    m_logos
        ->field_wallet
        .keycard_availableAsyncResult(
            [this](logos::AsyncResult<bool> outcome) {
                if (!outcome.ok()) {
                    setKeycardAvailable(false);
                    setKeycardAccountId(QString());
                    setKeycardError(
                        QStringLiteral("Keycard detection failed: ") +
                        QString::fromStdString(
                            outcome.error.message));
                    setKeycardBusy(false);
                    return;
                }

                setKeycardAvailable(outcome.value);

                if (!outcome.value) {
                    setKeycardAccountId(QString());
                    setKeycardError(
                        QStringLiteral(
                            "No compatible Keycard detected."));
                } else {
                    setKeycardError(QString());
                }

                setKeycardBusy(false);
            },
            Timeout(10000));
}

void FieldWalletBackend::connectKeycard(QString pin)
{
    if (m_autoSyncInFlight || m_autoSyncAwaitingStatus)
        return;
    if (keycardBusy())
        return;

    if (pin.isEmpty()) {
        setKeycardError(
            QStringLiteral("Enter the Keycard PIN."));
        return;
    }

    setKeycardBusy(true);
    setKeycardError(QString());
    setKeycardAccountId(QString());

    QString pinForCall = pin;

    m_logos
        ->field_wallet
        .keycard_get_public_accountAsyncResult(
            pinForCall,
            QStringLiteral("m/44'/60'/0'/0/0"),
            [this](logos::AsyncResult<QString> outcome) {
                if (!outcome.ok()) {
                    setKeycardError(
                        QStringLiteral(
                            "Keycard request failed: ") +
                        QString::fromStdString(
                            outcome.error.message));
                    setKeycardBusy(false);
                    return;
                }

                const QString accountId =
                    outcome.value.trimmed();

                if (accountId.size() != 64) {
                    setKeycardError(
                        QStringLiteral(
                            "PIN verification or Keycard "
                            "account derivation failed."));
                    setKeycardBusy(false);
                    return;
                }

                setKeycardAvailable(true);
                setKeycardAccountId(accountId);
                setKeycardError(QString());
                setKeycardBusy(false);
            },
            Timeout(30000));

    // Minimize lifetime of the local PIN copies.
    pin.fill(QChar('\0'));
    pinForCall.fill(QChar('\0'));
}



namespace {

// The candidate's request shape: string request IDs, and a generic
// program review request presented as a public program proposal for the
// program (the same program ID), with its instruction size. Field Core keeps
// its own review-only model underneath.
QJsonArray candidateApprovalShape(const QJsonArray& requests)
{
    QJsonArray out;
    for (const auto& value : requests) {
        QJsonObject request = value.toObject();
        const QJsonValue id = request.value(QStringLiteral("requestId"));
        if (id.isDouble())
            request.insert(QStringLiteral("requestId"),
                QString::number(static_cast<qulonglong>(id.toDouble())));
        out.append(request);
    }
    return out;
}

// The core preview always carries the exact raw bytes. Decoded fields are
// forwarded only as Field Core reports them for a registry-verified IDL: status
// "decoded", idlVerified, the same IDL hash as the FRESH registry entry shown
// beside it, and bounded rows. Anything else is reduced to the raw bytes and a
// known reason; a purported decoded effect is never passed on.
bool canonicalTokenTrust(const QJsonObject& t,const QJsonObject& registry,
                         const QString& zone,const QString& program)
{
    static const QRegularExpression sha(QStringLiteral("^[0-9a-f]{64}$"));
    const bool mut=t.value("category")==QJsonValue("canonical_testnet_mutable_public_v1");
    if ((!mut&&t.value("category")!=QJsonValue("registered_immutable_v1"))||
        t.value("mutable")!=QJsonValue(mut)||t.value("zone")!=QJsonValue(zone)||
        !sha.match(zone).hasMatch()||!sha.match(program).hasMatch()||
        (mut&&(zone!="52a0e23142834d7fd34215a14622015982d3c0b2e5c0252a74addf9bb6671bcb"||
        program!="d7938095a321baf0b3acfd5837434c0694e32afeb3a948f1725fe3215997d6c9"))||
        t.value("program")!=QJsonValue(program)||
        t.value("image")!=QJsonValue("f55beffbaebed497c90ad487eab990d9d975987f37e215ec42418aa096536170")||
        t.value("elfSha256")!=QJsonValue("543b39e2c967ba5b92356933c9e9864e4315e4f19fb177b72491e2d2a597d313")||
        t.value("idlSha256")!=QJsonValue("11e6c3044095d33bf6d3ad47b215664e9a8a64b4b02a6a6af5ead405cd8c25a4")||
        t.value("idlSize").toInt()!=3888||t.value("sourceCommit")!=QJsonValue("1a549ea9ef0044ca08f8b4926b85b28bdaf93010")||
        (mut?t.value("headerSha256")!=QJsonValue("904486403cb7f9903d24bda330f506cb6265e4c141373c9e74324bc9f58730ce"):!sha.match(t.value("headerSha256").toString()).hasMatch())||
        !sha.match(t.value("registrySnapshotSha256").toString()).hasMatch()||
        registry.value("liveImage")!=t.value("image")||registry.value("loaderImmutable")!=QJsonValue(!mut)||
        registry.value("claimVerified")!=QJsonValue(false)||
        registry.value("status")!=QJsonValue(mut?"not_registered":"fresh")||
        t.value("registryStatus")!=registry.value("status")) return false;
    return mut ? registry.value("claim").isNull() :
        registry.value("claim").toObject().value("idl").toObject().value("sha256")==t.value("idlSha256") &&
        registry.value("claim").toObject().value("idl").toObject().value("size")==t.value("idlSize");
}
std::optional<QJsonObject> reviewedEffectPreview(const QJsonObject& preview,
                                                 const QJsonObject& registry,
                                                 const QJsonObject& trust={})
{
    static const QRegularExpression hex(QStringLiteral("^(?:[0-9a-f]{2})+$"));
    static const QRegularExpression sha(QStringLiteral("^[0-9a-f]{64}$"));
    static const QStringList statuses{
        QStringLiteral("decoded"), QStringLiteral("registry_not_fresh"),
        QStringLiteral("idl_not_attached"), QStringLiteral("idl_too_large"),
        QStringLiteral("idl_size_mismatch"), QStringLiteral("idl_hash_mismatch"),
        QStringLiteral("idl_malformed"), QStringLiteral("idl_format_unsupported"),
        QStringLiteral("idl_type_unsupported"), QStringLiteral("instruction_unknown_message"),
        QStringLiteral("instruction_malformed"), QStringLiteral("instruction_too_complex")};
    const QString bytes = preview.value(QStringLiteral("instructionHex")).toString();
    if (preview.value(QStringLiteral("kind")).toString() != QStringLiteral("raw_instruction") ||
        bytes.size() > 4096 || !hex.match(bytes).hasMatch() ||
        preview.value(QStringLiteral("instructionBytes")).toInteger(-1) != bytes.size() / 2)
        return std::nullopt;
    QJsonObject out{
        {QStringLiteral("kind"), QStringLiteral("raw_instruction")},
        {QStringLiteral("instructionHex"), bytes},
        {QStringLiteral("instructionBytes"), bytes.size() / 2},
        {QStringLiteral("adapter"), QJsonValue::Null},
        {QStringLiteral("decoder"), QJsonValue::Null},
        {QStringLiteral("decodeStatus"), QStringLiteral("no_adapter")},
        {QStringLiteral("idlVerified"), false},
        {QStringLiteral("idlSha256"), QJsonValue::Null},
        {QStringLiteral("decoded"), QJsonValue::Null},
    };
    const QString status = preview.value(QStringLiteral("decodeStatus")).toString();
    const bool fieldIdl=trust.value("category")==QJsonValue("canonical_testnet_mutable_public_v1");
    const QString decoder=fieldIdl?"field_token_idl":"registry_idl";
    if (preview.value(QStringLiteral("decoder")).toString() != decoder ||
        !preview.value(QStringLiteral("adapter")).isNull() ||
        preview.value(QStringLiteral("executionAuthorized")) != QJsonValue(false) ||
        !statuses.contains(status))
        return out;
    out.insert(QStringLiteral("decoder"), decoder);
    out.insert(QStringLiteral("decodeStatus"), status);
    if (status != QStringLiteral("decoded"))
        return out;

    // A decoded preview must be bound to the fresh registry entry beside it.
    const QJsonObject idl = preview.value(QStringLiteral("idl")).toObject();
    const QString idlSha = idl.value(QStringLiteral("sha256")).toString();
    const QJsonObject claimIdl = registry.value(QStringLiteral("claim")).toObject()
        .value(QStringLiteral("idl")).toObject();
    const QJsonObject decoded = preview.value(QStringLiteral("decoded")).toObject();
    const QJsonArray fields = decoded.value(QStringLiteral("fields")).toArray();
    const auto refuse = [&out]() {
        out.insert(QStringLiteral("decodeStatus"), QStringLiteral("idl_malformed"));
        return out;
    };
    if (preview.value(QStringLiteral("idlVerified")) != QJsonValue(true) ||
        !sha.match(idlSha).hasMatch() ||
        (fieldIdl ? (trust.value("idlSha256")!=QJsonValue(idlSha)||trust.value("idlSize")!=idl.value("size")) :
         (registry.value(QStringLiteral("status")).toString() != QStringLiteral("fresh") ||
          claimIdl.value(QStringLiteral("sha256")).toString() != idlSha ||
          idl.value(QStringLiteral("size")).toInteger(-1) != claimIdl.value(QStringLiteral("size")).toInteger(-2))) ||
        !decoded.value(QStringLiteral("message")).isString() ||
        decoded.value(QStringLiteral("message")).toString().size() > 128 ||
        decoded.value(QStringLiteral("tag")).toInteger(-1) < 0 ||
        decoded.value(QStringLiteral("tag")).toInteger(-1) > 255 ||
        !decoded.value(QStringLiteral("fields")).isArray() || fields.size() > 128)
        return refuse();
    QJsonArray rows;
    for (const auto& value : fields) {
        const QJsonObject r = value.toObject();
        if (!r.value(QStringLiteral("path")).isString() || !r.value(QStringLiteral("type")).isString() ||
            !r.value(QStringLiteral("value")).isString() || !r.value(QStringLiteral("escaped")).isBool() ||
            r.value(QStringLiteral("path")).toString().size() > 1024 ||
            r.value(QStringLiteral("type")).toString().size() > 256 ||
            r.value(QStringLiteral("value")).toString().toUtf8().size() > 4096)
            return refuse();
        rows.append(QJsonObject{{QStringLiteral("path"), r.value(QStringLiteral("path"))},
            {QStringLiteral("type"), r.value(QStringLiteral("type"))},
            {QStringLiteral("value"), r.value(QStringLiteral("value"))},
            {QStringLiteral("escaped"), r.value(QStringLiteral("escaped"))}});
    }
    out.insert(QStringLiteral("idlVerified"), true);
    out.insert(QStringLiteral("idlSha256"), idlSha);
    out.insert(QStringLiteral("decoded"), QJsonObject{
        {QStringLiteral("message"), decoded.value(QStringLiteral("message"))},
        {QStringLiteral("tag"), decoded.value(QStringLiteral("tag"))},
        {QStringLiteral("fields"), rows}});
    return out;
}

QString adoptionRefusalMessage(const QString& code)
{
    if (code == QStringLiteral("app_authority_revoked"))
        return QStringLiteral("The app no longer has permission to propose transfers from this account.");
    if (code == QStringLiteral("request_terms_mismatch"))
        return QStringLiteral("The request changed. Review it again.");
    if (code == QStringLiteral("request_not_pending") || code == QStringLiteral("request_not_found"))
        return QStringLiteral("This app request is no longer open.");
    if (code == QStringLiteral("app_context_changed") || code == QStringLiteral("wallet_not_ready"))
        return QStringLiteral("The wallet or network changed since the app made this request.");
    if (code == QStringLiteral("equivalent_transfer_unresolved"))
        return QStringLiteral("An identical transfer is still unresolved. Check its outcome first.");
    if (code == QStringLiteral("keycard_execution_unsupported"))
        return QStringLiteral("App requests can only be sent from a software account.");
    if (code == QStringLiteral("private_sync_stale"))
        return QStringLiteral("This wallet's private state is not synchronized. Refresh balances, then review the request again.");
    if (code == QStringLiteral("recipient_not_admitted"))
        return QStringLiteral("The recipient's public account has not received funds on chain yet, so it cannot receive from a private account.");
    if (code == QStringLiteral("recipient_route_mismatch") || code == QStringLiteral("app_route_unsupported"))
        return QStringLiteral("The accounts in this request no longer match its route in this wallet.");
    if (code == QStringLiteral("route_disabled"))
        return QStringLiteral("This kind of transfer is not available in this build.");
    return QStringLiteral("The app request could not be reviewed.");
}

std::optional<qulonglong> approvalRequestId(const QString& text)
{
    bool ok = false;
    const qulonglong id = text.toULongLong(&ok);
    if (!ok || id == 0 || QString::number(id) != text)
        return std::nullopt;
    return id;
}

} // namespace

void FieldWalletBackend::refreshApprovals() { refreshApprovalsImpl(approvalStatusUncertain()); }

void FieldWalletBackend::refreshApprovalsImpl(bool preserveOutcome, qulonglong autoPollId)
{
    if (m_autoSyncInFlight || m_autoSyncAwaitingStatus || approvalProgramVerificationBusy())
        return;
    if (approvalBusy())
        return;

    const auto generation = m_requestContextGeneration;
    const auto wallet = storagePath();

    setApprovalBusy(true);
    if (!preserveOutcome) setApprovalError(QString());

    m_logos
        ->field_wallet
        .approval_list_transaction_requestsAsyncResult(
            [this, generation, wallet, preserveOutcome, autoPollId](logos::AsyncResult<QString> outcome) {
                if (generation != m_requestContextGeneration || wallet != storagePath())
                    return;
                const auto refreshOutcome=[&] {
                    if(!preserveOutcome || generation!=m_requestContextGeneration ||
                       wallet!=storagePath() || walletState()!=QStringLiteral("open"))return;
                    refreshWalletTransactionsAndPoll(autoPollId);
                };
                if (!outcome.ok()) {
                    if (!preserveOutcome || approvalError().isEmpty()) setApprovalError(
                        QStringLiteral(
                            "Approval refresh failed: ") +
                        QString::fromStdString(
                            outcome.error.message));
                    setApprovalBusy(false);
                    refreshOutcome();
                    return;
                }

                QJsonObject result;

                if (!parseObject(
                        outcome.value,
                        result)) {
                    if (!preserveOutcome || approvalError().isEmpty()) setApprovalError(
                        QStringLiteral(
                            "Approval list returned an "
                            "invalid response."));
                    setApprovalBusy(false);
                    refreshOutcome();
                    return;
                }

                if (!result
                         .value(QStringLiteral("ok"))
                         .toBool()) {
                    if (!preserveOutcome || approvalError().isEmpty()) setApprovalError(
                        resultCode(
                            result,
                            QStringLiteral(
                                "approval_list_failed")));
                    setApprovalBusy(false);
                    refreshOutcome();
                    return;
                }

                const QJsonValue requests =
                    result.value(
                        QStringLiteral("requests"));

                if (!requests.isArray()) {
                    if (!preserveOutcome || approvalError().isEmpty()) setApprovalError(
                        QStringLiteral(
                            "Approval list did not "
                            "contain a requests array."));
                    setApprovalBusy(false);
                    refreshOutcome();
                    return;
                }

                const auto shaped=candidateApprovalShape(requests.toArray());
                setApprovalTransactionsJson(QString::fromUtf8(QJsonDocument(shaped).toJson(QJsonDocument::Compact)));
                if(!m_uncertainAssociatedRequest.isEmpty()){
                    for(const auto& value:shaped){
                        const auto row=value.toObject();
                        if(row.value("requestId").toString()==m_uncertainAssociatedRequest&&
                           row.value("tokenRoute")==QJsonValue("public_associated_to_foreign_private_token_v1")&&
                           row.value("walletToken")==QJsonValue(true)&&row.value("unsignedRetryCertified")==QJsonValue(true)){
                            m_uncertainAssociatedRequest.clear();
                            setApprovalError(QStringLiteral("Not sent. The saved draft is verified unsigned. Review the fee again."));
                            setApprovalStatusUncertain(false);
                            break;
                        }
                    }
                    // A successful list alone is not evidence about the
                    // exact uncertain operation. Activity reconciliation
                    // may independently prove a durable non-pending record.
                }else setApprovalStatusUncertain(false);
                setApprovalBusy(false);
                refreshOutcome();
            },
            Timeout(30000));
}

void FieldWalletBackend::rejectTransaction(QString requestText)
{
    if (approvalStatusUncertain() || m_autoSyncInFlight || m_autoSyncAwaitingStatus)
        return;
    const auto id = approvalRequestId(requestText);
    if (!id)
        return;
    const qulonglong requestId = *id;
    if (approvalBusy())
        return;

    setApprovalBusy(true);
    setApprovalError(QString());
    setApprovalResult(QString());

    m_logos
        ->field_wallet
        .approval_reject_transactionAsyncResult(
            requestId,
            [this](logos::AsyncResult<QString> outcome) {
                if (!outcome.ok()) {
                    setApprovalError(
                        QStringLiteral(
                            "Reject failed: ") +
                        QString::fromStdString(
                            outcome.error.message));
                    setApprovalBusy(false);
                    return;
                }

                QJsonObject result;

                if (!parseObject(
                        outcome.value,
                        result) ||
                    !result
                         .value(QStringLiteral("ok"))
                         .toBool()) {
                    setApprovalError(
                        QStringLiteral(
                            "Transaction rejection failed."));
                    setApprovalBusy(false);
                    return;
                }

                setApprovalResult(outcome.value);
                setApprovalBusy(false);
                refreshApprovals();
            },
            Timeout(30000));
}




void FieldWalletBackend::cancelPendingWalletTransaction(
    qulonglong requestId)
{
    if (m_autoSyncInFlight || m_autoSyncAwaitingStatus)
        return;
    if (sendCancelBusy() || sendExecuteBusy())
        return;

    if (m_unresolvedReviews.contains(
            storagePath() + QLatin1Char('#') + QString::number(requestId))) {
        setSendCancelResult(QString());
        setSendCancelError(QStringLiteral(
            "This request's fee preview has an unknown outcome. It cannot be "
            "cancelled until Field Wallet confirms that nothing was sent."));
        return;
    }

    setSendCancelError(QString());
    setSendCancelResult(QString());

    if (requestId == 0 ||
        requestId > 9007199254740991ULL ||
        walletState() != QStringLiteral("open") ||
        walletBusy() ||
        walletSwitchBusy() ||
        accountBusy() ||
        sendRecoveryBusy() ||
        sendBusy() ||
        !accountsLoaded() ||
        !isSendingAccountKind(accountKind())) {
        setSendCancelError(QStringLiteral(
            "Wallet is not ready to cancel this request."));
        return;
    }

    const QString expectedAccount = accountId().toLower();
    const QString expectedStorage = storagePath();
    const quint64 generation = m_sendContextGeneration;

    // Only permit cancellation of a request already recovered
    // and associated with the currently selected account.
    QJsonParseError parseError;
    const QJsonDocument document = QJsonDocument::fromJson(
        sendPendingTransactionsJson().toUtf8(), &parseError);

    if (parseError.error != QJsonParseError::NoError ||
        !document.isArray()) {
        setSendCancelError(QStringLiteral(
            "Pending requests have not been verified."));
        return;
    }

    bool listed = false;
    QJsonObject listedEntry;
    for (const QJsonValue& value : document.array()) {
        if (!value.isObject())
            continue;

        const QJsonObject entry = value.toObject();
        if (entry.value(QStringLiteral("requestId")).toString()
                == QString::number(requestId) &&
            entry.value(QStringLiteral("accountId"))
                .toString().toLower() == expectedAccount &&
            entry.value(QStringLiteral("status"))
                .toString() == QStringLiteral("pending")) {
            listed = true;
            listedEntry = entry;
            break;
        }
    }

    if (!listed) {
        setSendCancelError(QStringLiteral(
            "Request is not in this account's recovered pending list."));
        return;
    }

    const QString expectedRecipient = listedEntry.value(
        QStringLiteral("destinationAccountId")).toString().toLower();
    const QString expectedAmount = listedEntry.value(
        QStringLiteral("amountLe16Hex")).toString().toLower();
    const QString expectedKind = listedEntry.value(
        QStringLiteral("kind")).toString();
    const QString expectedSigner = listedEntry.value(
        QStringLiteral("signingSource")).toString();

    auto contextValid = [this, generation,
                         expectedAccount, expectedStorage]() {
        return generation == m_sendContextGeneration &&
               storagePath() == expectedStorage &&
               accountId().toLower() == expectedAccount &&
               walletState() == QStringLiteral("open") &&
               !walletSwitchBusy();
    };

    setSendCancelBusy(true);

    // Confirm the request still exists, is pending, and belongs
    // to the selected account before invoking cancellation.
    m_logos->field_wallet
        .wallet_get_transaction_statusAsyncResult(
            requestId,
            [this, requestId, contextValid, expectedAccount,
             expectedRecipient, expectedAmount, expectedSigner, expectedKind](
                logos::AsyncResult<QString> outcome) {

                if (!contextValid())
                    return;

                QJsonObject status;
                const bool valid =
                    outcome.ok() &&
                    parseObject(outcome.value, status) &&
                    status.value(QStringLiteral("ok")).toBool() &&
                    status.value(QStringLiteral("requestId")).isDouble() &&
                    status.value(QStringLiteral("requestId")).toDouble()
                        == static_cast<double>(requestId) &&
                    status.value(QStringLiteral("accountId"))
                        .toString().toLower() == expectedAccount &&
                    status.value(QStringLiteral("status"))
                        .toString() == QStringLiteral("pending") &&
                    status.value(QStringLiteral("destinationAccountId"))
                        .toString().toLower() == expectedRecipient &&
                    status.value(QStringLiteral("amountLe16Hex"))
                        .toString().toLower() == expectedAmount &&
                    status.value(QStringLiteral("signingSource"))
                        .toString() == expectedSigner &&
                    status.value(QStringLiteral("kind")).toString() == expectedKind;

                if (!valid) {
                    setSendCancelError(QStringLiteral(
                        "Request is no longer a verified pending "
                        "transaction for this account."));
                    setSendCancelBusy(false);
                    return;
                }

                m_logos->field_wallet
                    .wallet_cancel_pending_transactionAsyncResult(
                        requestId,
                        [this, requestId, contextValid](
                            logos::AsyncResult<QString> response) {

                            if (!contextValid())
                                return;

                            QJsonObject result;
                            const bool validResult =
                                response.ok() &&
                                parseObject(response.value, result) &&
                                result.value(
                                    QStringLiteral("ok")).toBool() &&
                                result.value(
                                    QStringLiteral("requestId"))
                                    .isDouble() &&
                                result.value(
                                    QStringLiteral("requestId")).toDouble()
                                    == static_cast<double>(requestId) &&
                                result.value(
                                    QStringLiteral("status")).toString()
                                    == QStringLiteral("rejected");

                            if (!validResult) {
                                setSendCancelError(QStringLiteral(
                                    "Cancellation was not confirmed. "
                                    "Refresh the request status."));
                                setSendCancelBusy(false);
                                return;
                            }

                            setSendCancelResult(
                                QStringLiteral("Request %1 canceled.")
                                    .arg(requestId));
                            // Field Core confirmed this exact request Rejected:
                            // nothing can be sent for it. If it is the prepared
                            // one, drop that preparation so a new Send can be
                            // prepared. Only this definitive answer clears it;
                            // an unconfirmed cancellation, an unresolved review
                            // or any submitted or unknown outcome never does.
                            clearCanceledPreparation(requestId);

                            setSendCancelBusy(false);
                            refreshPendingWalletTransactions();
                        },
                        Timeout(30000));
            },
            Timeout(30000));
}

void FieldWalletBackend::clearCanceledPreparation(qulonglong requestId)
{
    QJsonObject prepared;
    if (!m_sendPreparedForContext ||
        !parseObject(sendPreparedJson(), prepared) ||
        prepared.value(QStringLiteral("requestId")).toString() !=
            QString::number(requestId))
        return;
    const QString key = storagePath() + QLatin1Char('#') + QString::number(requestId);
    if (m_unresolvedReviews.contains(key) ||
        m_sendAttemptedRequests.contains(key) ||
        sendExecuteBusy() || sendReviewBusy())
        return;
    m_sendPreparedForContext = false;
    setSendPreparedJson(QString());
    setSendFeeReviewJson(QString());
    setSendReviewError(QString());
}

// Refresh assets (candidate behavior): a public account reloads its balance
// and re-resolves tracked tokens; a private account synchronizes first.
void FieldWalletBackend::refreshAssets()
{
    if (m_autoSyncInFlight || m_autoSyncAwaitingStatus || assetsRefreshInFlight())
        return;
    if (walletState() != QStringLiteral("open") || !accountsLoaded() ||
        walletBusy() || walletSwitchBusy() || accountBusy() ||
        sendBusy() || sendReviewBusy() || sendCancelBusy() || sendRecoveryBusy() ||
        sendExecuteBusy() || accountId().isEmpty() || storagePath().isEmpty())
        return;
    if (accountKind() == QStringLiteral("private")) {
        syncPrivateBalance();
        return;
    }
    if (accountKind() != QStringLiteral("public"))
        return;
    invalidateSendPreparation(false);
    setWalletError(QString());
    setAssetsRefreshInFlight(true);
    ++m_assetRefreshGeneration;
    ++m_autoTrackGeneration;
    m_autoTrackInFlight=false;
    setAccountBusy(true);
    refreshSelectedAssets();
}

void FieldWalletBackend::syncPrivateBalance()
{
    if (walletState() != QStringLiteral("open") || !accountsLoaded() ||
        walletBusy() || walletSwitchBusy() || accountBusy() ||
        sendBusy() || sendReviewBusy() || sendCancelBusy() || sendRecoveryBusy() ||
        sendExecuteBusy() || approvalBusy() || privateReceiptBusy() || privateInboxBusy() ||
        accountKind() != QStringLiteral("private") ||
        accountId().isEmpty() || storagePath().isEmpty() ||
        m_autoSyncInFlight || m_autoSyncAwaitingStatus || m_executionStatusInFlight)
        return;

    invalidateSendPreparation(false);
    if(!privateZoneVerified()){
        m_privateEntryPending=true;m_accountDisplayPending=true;
        m_privateScanUnverified=true;setPrivateSyncState(QStringLiteral("syncing"));
        maybeStartAccountDisplay();
        if(m_privateEntryPending)scheduleAutoSync(5000);
        return;
    }
    m_privateEntryPending=false;
    setAssetsRefreshInFlight(true);
    ++m_assetRefreshGeneration;
    ++m_autoTrackGeneration;
    m_autoTrackInFlight=false;
    beginPrivateScan(false);
}

void FieldWalletBackend::beginPrivateScan(bool entry)
{
    setWalletError(QString());
    if (m_autoSyncTimer) m_autoSyncTimer->stop();
    setPrivateScanProgressJson(QString());
    setPrivateScanInFlight(true);
    invalidatePrivateInboxSyncRefresh();
    setPrivateInboxJson(QString());
    m_autoSyncInFlight = true; // same wallet runtime and serialization as auto-sync
    setBackgroundSyncInFlight(true);
    setAccountBusy(true);
    setPrivateSyncState(QStringLiteral("syncing"));
    continuePrivateScan(m_autoSyncGeneration, accountId(), storagePath(), -1,entry);
}

void FieldWalletBackend::continuePrivateScan(quint64 generation, QString account,
                                             QString storage, qint64 previous,bool entry,unsigned batches)
{
    // The UI yields after each persisted bounded scan. Closing Basecamp can
    // interrupt only the unfinished batch, never erase the last saved cursor.
    const QString zone = zoneBindingJson();
    m_logos->field_wallet.wallet_auto_syncAsyncResult(storage,
        [this, generation, account, storage, zone, previous,entry,batches](logos::AsyncResult<QString> outcome) {
            const bool matches = generation == m_autoSyncGeneration &&
                storagePath() == storage && accountId() == account && zoneBindingJson() == zone &&
                privateZoneVerified() && walletState() == QStringLiteral("open");
            QJsonObject result;
            const bool parsed = outcome.ok() && parseObject(outcome.value, result);
            const bool ok = parsed && result.value(QStringLiteral("ok")) == QJsonValue(true);
            const bool complete = ok && result.value(QStringLiteral("syncComplete")) == QJsonValue(true);
            const bool partial = ok && result.value(QStringLiteral("syncComplete")) == QJsonValue(false)
                && result.value(QStringLiteral("code")) == QJsonValue(QStringLiteral("sync_partial"));
            const qint64 start = result.value(QStringLiteral("scanProgress")).toObject()
                .value(QStringLiteral("startBlock")).toInteger(-1);
            const bool sameCursor = start >= m_privateCatchupCursor;
            const bool verifiedPartial=matches&&partial&&sameCursor&&applyPrivateScanProgress(result,previous);
            if (verifiedPartial) {
                m_privateCatchupCursor = result.value(QStringLiteral("scanProgress")).toObject()
                    .value(QStringLiteral("scannedBlock")).toInteger(-1);
                m_privateScanUnverified = true;
            }
            if (verifiedPartial && (!entry||batches<2)) {
                const qint64 reached = result.value(QStringLiteral("scanProgress")).toObject()
                    .value(QStringLiteral("scannedBlock")).toInteger(-1);
                QTimer::singleShot(0, this, [this,generation,account,storage,zone,reached,entry,batches] {
                    if (!privateScanInFlight()) return;
                    if (generation == m_autoSyncGeneration && storagePath() == storage &&
                        accountId() == account && zoneBindingJson() == zone) {
                        continuePrivateScan(generation, account, storage, reached,entry,batches+1);
                        return;
                    }
                    // No RPC is active between saved batches. If scope changed
                    // during this yield, release the local scan gate; never
                    // continue an old scan in the new scope.
                    m_autoSyncInFlight = false;
                    setBackgroundSyncInFlight(m_autoSyncAwaitingStatus);
                    setPrivateScanInFlight(false);
                    setAccountBusy(false);
                    setAssetsRefreshInFlight(false);
                    refreshExecutionAvailability();
                    scheduleAutoSync(5000);
                });
                return;
            }

            // A lost response does not prove the runtime stopped. Reuse the
            // existing execution-status recovery before allowing another RPC.
            m_autoSyncInFlight = false;
            if (!outcome.ok()) {
                m_autoSyncAwaitingStatus = true;
                applyExecutionAvailability(QString());
            }
            setBackgroundSyncInFlight(m_autoSyncAwaitingStatus);
            const auto sync = result.value(QStringLiteral("privateSync")).toObject();
            const bool verifiedComplete = matches && complete && sameCursor && applyPrivateScanProgress(result, previous) &&
                sync.value(QStringLiteral("state")) == QJsonValue(QStringLiteral("synced")) &&
                sync.value(QStringLiteral("lastSyncedMs")).toDouble(0) > 0;
            const bool retryEntry=entry&&matches&&parsed&&!ok&&
                result.value("code")==QJsonValue("operation_in_progress");
            if (matches) {
                if (retryEntry) {
                    m_privateEntryPending=true;m_accountDisplayPending=true;
                    m_privateScanUnverified=true;setPrivateSyncState(QStringLiteral("syncing"));
                } else if (verifiedComplete) {
                    resetPrivateCatchup();
                    applyPrivateSync(result.value(QStringLiteral("privateSync")));
                    if(entry){
                        m_accountDisplayPending=false;
                        loadSelectedBalance();
                    } else refreshSelectedAssets();
                } else if (entry && verifiedPartial) {
                    // Entry yields after its foreground budget; a normal
                    // idle timer resumes exactly this scoped saved scan.
                    setPrivateSyncState(QStringLiteral("syncing"));
                    setBalanceRaw(QString());
                    m_accountDisplayPending=false;
                    m_dashboardReadinessPending=false;
                    setTrackedAssetsLoaded(true);
                } else {
                    if (!ok && parsed && result.contains(QStringLiteral("privateSync")))
                        applyPrivateSync(result.value(QStringLiteral("privateSync")));
                    if (ok) {
                        m_privateScanUnverified = true;
                        setPrivateSyncFailureCode(QStringLiteral("sync_unverified"));
                    }
                    setPrivateSyncState(QStringLiteral("failed"));
                    setWalletError(QStringLiteral(
                        "Private synchronization could not finish. Your last saved scan is retained; sync to continue. ") +
                        resultCode(result, QStringLiteral("sync_unverified")));
                    if(!entry){
                        setAssetsRefreshError(QStringLiteral("Sync failed · last known balances may be out of date. Retry Sync."));
                        setAssetsRefreshInFlight(false);
                        setTrackedAssetsLoaded(true);
                    }
                    if(entry){
                        // No stale private balance is published. Release the
                        // loading state with unavailable assets and preserved
                        // saved scan; a manual Sync can resume from it.
                        setBalanceRaw(QString());
                        m_accountDisplayPending=false;
                        m_dashboardReadinessPending=false;
                        setTrackedAssetsError(QStringLiteral("Private holdings not synchronized. Sync to continue."));
                        setTrackedAssetsLoaded(true);
                    }
                }
            }
            if(!assetsRefreshInFlight()||entry) setAccountBusy(false);
            setPrivateScanInFlight(false);
            if (!(entry && verifiedPartial)) setPrivateScanProgressJson(QString());
            if(entry&&matches&&!m_autoSyncAwaitingStatus)refreshWalletTransactions();
            QTimer::singleShot(0, this, [this] { refreshExecutionAvailability(); });
            if (verifiedComplete && !m_autoSyncAwaitingStatus) queuePrivateInboxAfterSync();
            scheduleAutoSync(m_autoSyncAwaitingStatus ? 60000 :
                (m_privateEntryPending || (entry && verifiedPartial)) ? 5000 : 5 * 60 * 1000);
        }, Timeout(150 * 1000));
}

void FieldWalletBackend::refreshPendingWalletTransactions()
{
    if (m_autoSyncInFlight || m_autoSyncAwaitingStatus)
        return;
    if (sendRecoveryBusy() || sendReviewBusy()) {
        m_sendRecoveryRefreshQueued = true;
        return;
    }
    m_sendRecoveryRefreshQueued = false;

    setSendRecoveryError(QString());
    setSendPendingTransactionsJson(QStringLiteral("[]"));

    if (walletState() != QStringLiteral("open") ||
        walletBusy() ||
        walletSwitchBusy() ||
        accountBusy() ||
        !accountsLoaded() ||
        !isSendingAccountKind(accountKind()) ||
        accountId().isEmpty()) {
        setSendRecoveryError(QStringLiteral(
            "Select an available account to view pending requests."));
        return;
    }

    const quint64 generation = m_sendContextGeneration;
    const QString expectedStorage = storagePath();
    const QString expectedAccount = accountId().toLower();

    setSendRecoveryBusy(true);

    m_logos->field_wallet
        .wallet_list_pending_transactionsAsyncResult(
            [this, generation, expectedStorage, expectedAccount](
                logos::AsyncResult<QString> outcome) {

                if (generation != m_sendContextGeneration)
                    return;

                if (storagePath() != expectedStorage ||
                    accountId().toLower() != expectedAccount ||
                    walletState() != QStringLiteral("open")) {
                    setSendRecoveryBusy(false);
                    return;
                }

                // A Save/cancel/execute while the first list was in flight
                // could invalidate its snapshot. Discard it and issue one
                // fresh list for the same verified context.
                if (m_sendRecoveryRefreshQueued) {
                    setSendRecoveryBusy(false);
                    refreshPendingWalletTransactions();
                    return;
                }
                QJsonObject response;

                if (!outcome.ok() ||
                    !parseObject(outcome.value, response) ||
                    !response.value(QStringLiteral("ok")).toBool() ||
                    !response.value(
                        QStringLiteral("requests")).isArray()) {
                    setSendRecoveryError(QStringLiteral(
                        "Could not retrieve pending wallet transactions."));
                    setSendRecoveryBusy(false);
                    return;
                }

                const QJsonArray requests =
                    response.value(
                        QStringLiteral("requests")).toArray();

                QJsonArray selected;

                for (const QJsonValue& value : requests) {
                    if (!value.isObject())
                        continue;

                    const QJsonObject request = value.toObject();

                    const QString sender = request.value(
                        QStringLiteral("accountId")).toString().toLower();

                    const QString recipient = request.value(
                        QStringLiteral("destinationAccountId"))
                        .toString().toLower();

                    const QString amount = request.value(
                        QStringLiteral("amountLe16Hex"))
                        .toString().toLower();

                    const QString signer = request.value(
                        QStringLiteral("signingSource")).toString();

                    const QJsonValue id = request.value(
                        QStringLiteral("requestId"));

                    const QString kind = request.value(
                        QStringLiteral("kind")).toString();
                    // Only the routes a sender of the selected kind may use.
                    const bool privateSender =
                        accountKind() == QStringLiteral("private");
                    const bool shielding =
                        kind == QStringLiteral("public_to_owned_private_native_transfer") ||
                        kind == QStringLiteral("public_to_foreign_private_native_transfer");
                    if (privateSender != isPrivateSenderRoute(kind) ||
                        (!privateSender && !shielding &&
                         kind != QStringLiteral("public_native_transfer")))
                        continue;
                    const bool dryRunRoute = isDryRunReviewedRoute(kind);

                    auto isHex = [](const QString& text, int length) {
                        if (text.size() != length)
                            return false;

                        for (const QChar character : text) {
                            const ushort x = character.unicode();
                            if (!((x >= '0' && x <= '9') ||
                                  (x >= 'a' && x <= 'f')))
                                return false;
                        }
                        return true;
                    };

                    if (sender != expectedAccount ||
                        !isHex(sender, 64) ||
                        !isHex(recipient, 64) ||
                        (dryRunRoute && (sender == recipient ||
                            signer != QStringLiteral("software"))) ||
                        !isHex(amount, 32) ||
                        amount == QString(32, QChar('0')) ||
                        (signer != QStringLiteral("software") &&
                         signer != QStringLiteral("keycard")) ||
                        request.value(QStringLiteral("status"))
                            .toString() != QStringLiteral("pending") ||
                        !id.isDouble() ||
                        id.toDouble() < 1 ||
                        id.toDouble() > 9007199254740991.0)
                        continue;

                    const qulonglong requestId =
                        static_cast<qulonglong>(id.toDouble());

                    if (static_cast<double>(requestId) != id.toDouble())
                        continue;

                    QJsonObject display = request;
                    display.insert(QStringLiteral("requestId"),
                                   QString::number(requestId));
                    // Keep a request whose recipient no longer matches its
                    // route visible for cancellation, but never for review.
                    display.insert(QStringLiteral("routeMismatch"),
                        !sendRouteConsistent(kind, accountKind(), accountsJson(), sender, recipient));
                    selected.append(display);
                }

                setSendPendingTransactionsJson(
                    QString::fromUtf8(
                        QJsonDocument(selected).toJson(
                            QJsonDocument::Compact)));

                setSendRecoveryBusy(false);
            },
            Timeout(30000));
}

void FieldWalletBackend::invalidateSendPreparation(bool scopeChanged)
{
    // A balance refresh invalidates reviewed send terms, not the current
    // wallet/account's existing Activity or verified zone presentation.
    clearReceiveDetails();
    ++m_sendContextGeneration;
    m_sendRecoveryRefreshQueued = false;
    m_sendPreparedForContext = false;
    setSendRecipientKeysError(QString());
    setSendCancelBusy(false);
    setSendCancelError(QString());
    setSendCancelResult(QString());
    setSendRecoveryBusy(false);
    setSendRecoveryError(QString());
    setSendPendingTransactionsJson(QStringLiteral("[]"));
    setSendBusy(false);
    setSendError(QString());
    setSendPreparedJson(QString());
    setSendReviewBusy(false);
    setSendReviewError(QString());
    setSendFeeReviewJson(QString());
    setSendReviewUnresolvedJson(QString());
    if(scopeChanged){
        ++m_dashboardContextGeneration;
        clearRemoteActivity();
        setWalletHistoryInspection(QString());
        setWalletTransactionsJson(QStringLiteral("[]"));
        setWalletTransactionsError(QString());
        setWalletActivityLoaded(false);
        setWalletExecutionUnsafe(false);
        setWalletUnmatchedQuarantine(0);
        setZoneBindingJson(QString());
        setZoneBindingError(QString());
        setZoneBindingResult(QString());
        setZoneBindingBusy(false);
    }
}

namespace {

// The core refused a transfer equivalent to one that is executing or
// quarantined (deliberate repeats of submitted or unknown outcomes are new,
// separately approved payments; these conflicts are never bypassed).
QString equivalentTransferMessage(const QJsonValue& blockingId)
{
    const QString request = blockingId.isDouble() && blockingId.toDouble() >= 1
        ? QStringLiteral(" (request %1)").arg(
              static_cast<qulonglong>(blockingId.toDouble()))
        : QString();
    return QStringLiteral(
        "An identical transfer from this wallet (same sender, recipient and amount)%1 "
        "has an active or quarantined conflict. Sending it again could pay twice. "
        "This request stays blocked; check its status in Activity. Unrelated payments "
        "remain available.").arg(request);
}

} // namespace

void FieldWalletBackend::prepareWalletSend(
    QString sender,
    QString recipient,
    QString amountBaseUnits)
{
    if (m_autoSyncInFlight || m_autoSyncAwaitingStatus)
        return;
    if (sendBusy() || sendExecuteBusy())
        return;

    if (syncIncomplete()) {
        setSendError(QString());   // a new attempt: always a change for replicas
        setSendError(QStringLiteral(
            "Chain sync is incomplete for this wallet, so balances may be out of date. "
            "Restart Field Wallet and reopen the wallet to retry before sending."));
        return;
    }

    if (m_sendPreparedForContext) {
        setSendError(QString());   // a new attempt: always a change for replicas
        setSendError(QStringLiteral(
            "A transaction is already prepared for this account. "
            "Switch or refresh the account before preparing another."));
        return;
    }

    setSendReviewError(QString());
    setSendFeeReviewJson(QString());
    setSendError(QString());
    setSendRecipientKeysError(QString());
    setSendPreparedJson(QString());

    auto validId = [](const QString& value) {
        if (value.size() != 64)
            return false;

        for (const QChar character : value) {
            const ushort c = character.unicode();

            if (!((c >= '0' && c <= '9') ||
                  (c >= 'a' && c <= 'f') ||
                  (c >= 'A' && c <= 'F')))
                return false;
        }

        return true;
    };

    const QString senderId = sender.trimmed();
    const QString recipientId = recipient.trimmed();

    const auto amount =
        field_wallet_ui::decimalToLe16Hex(
            amountBaseUnits.trimmed());

    if (!validId(senderId)) {
        setSendError(QStringLiteral("Invalid sending account."));
        return;
    }
    if (!validId(recipientId)) {
        setSendError(QStringLiteral(
            "The recipient is not a valid account address. Enter a Base58 address "
            "(optionally Public/<address>) or a 64-character hex account ID."));
        return;
    }
    if (!amount.has_value()) {
        setSendError(QStringLiteral("The amount is not valid."));
        return;
    }

    if (walletState() != QStringLiteral("open") ||
        walletBusy() ||
        walletSwitchBusy() ||
        accountBusy() ||
        !accountsLoaded() ||
        !isSendingAccountKind(accountKind()) ||
        senderId.compare(
            accountId(),
            Qt::CaseInsensitive) != 0) {
        setSendError(QStringLiteral(
            "Select an available software account."));
        return;
    }

    const QString expectedSender = senderId.toLower();
    const QString expectedRecipient = recipientId.toLower();
    const QString expectedAmount = *amount;

    // From a public account: to one of this wallet's own private accounts is
    // shielding, anything else a Public Send. From a private account: only to
    // this wallet's own accounts (owned private transfer or deshielding).
    // The core re-checks both account kinds itself.
    // Set only while prepareForeignPrivateSend() runs this preparation: the
    // recipient's public receive keys (the recipient id is their npk).
    const std::optional<field_wallet_ui::PrivateReceiveKeys> foreignKeys = m_foreignRecipientKeys;
    const QString expectedKind = foreignKeys
        ? (accountKind() == QStringLiteral("public")
               ? QStringLiteral("public_to_foreign_private_native_transfer")
               : QStringLiteral("private_to_foreign_private_native_transfer"))
        : walletSendRoute(accountKind(), accountsJson(), expectedSender, expectedRecipient);
    if (expectedKind.isEmpty()) {
        setSendError(QStringLiteral(
            "A private account can send only to another of this wallet's own accounts."));
        return;
    }
    if (foreignKeys && (foreignKeys->npkHex != expectedRecipient ||
                        !ownedAccountKind(accountsJson(), expectedRecipient).isEmpty())) {
        setSendError(QStringLiteral("The recipient's receive keys are not valid."));
        return;
    }
    // Routes to another user's account need their own explicit availability.
    if ((isForeignPrivateRoute(expectedKind) && !walletForeignPrivateSendAvailable()) ||
        (expectedKind == QStringLiteral("private_to_foreign_public_native_transfer") &&
         !walletForeignDeshieldingAvailable())) {
        setSendError(expectedKind == QStringLiteral("private_to_foreign_public_native_transfer")
            ? QStringLiteral("A private account can send only to another of this wallet's own accounts.")
            : QStringLiteral("Sending to another user's private account is not available."));
        return;
    }
    const bool shielding =
        expectedKind == QStringLiteral("public_to_owned_private_native_transfer");

    const QString expectedStorage = storagePath();
    const quint64 expectedGeneration = m_sendContextGeneration;
    // Set only while adoptProviderTransfer() runs this preparation: the app
    // proposal this Send adopts.
    const qulonglong adoptedFrom = m_adoptingProviderRequest.value_or(0);
    // CK4: an app may propose any supported native route; Field Core
    // adopts it only with exactly its terms, and the route it decides from
    // the wallet's own inventory must be the one verified below.

    setSendBusy(true);

    const std::function<void(logos::AsyncResult<QString>)> onPrepared =
            [this, expectedSender, expectedRecipient,
             expectedAmount, expectedKind, expectedStorage,
             expectedGeneration, adoptedFrom](
                logos::AsyncResult<QString> outcome) {

                if (m_sendContextGeneration != expectedGeneration)
                    return;

                auto fail = [this](const QString& error) {
                    setSendPreparedJson(QString());
                    setSendError(error);
                    setSendBusy(false);
                };

                if (m_sendContextGeneration != expectedGeneration ||
                    storagePath() != expectedStorage ||
                    accountId().compare(
                        expectedSender,
                        Qt::CaseInsensitive) != 0 ||
                    walletSwitchBusy()) {
                    fail(QStringLiteral(
                        "Wallet or account changed during preparation."));
                    return;
                }

                QJsonObject prepared;

                if (outcome.ok() &&
                    parseObject(outcome.value, prepared) &&
                    !prepared.value(QStringLiteral("ok")).toBool() &&
                    prepared.value(QStringLiteral("code")).toString() ==
                        QStringLiteral("equivalent_transfer_unresolved")) {
                    fail(equivalentTransferMessage(
                        prepared.value(QStringLiteral("equivalentRequestId"))));
                    return;
                }

                // Field Core refused the receive keys: nothing was created.
                // Reported at the key input with what to do, not as a
                // generic preparation failure.
                if (outcome.ok() && parseObject(outcome.value, prepared) &&
                    !prepared.value(QStringLiteral("ok")).toBool() &&
                    prepared.value(QStringLiteral("code")).toString() ==
                        QStringLiteral("recipient_keys_invalid")) {
                    setSendPreparedJson(QString());
                    setSendRecipientKeysError(kRecipientKeysInvalidMessage);
                    setSendBusy(false);
                    return;
                }

                // A private-source freshness refusal is returned before a
                // request is created. Do not retry, sync or sign here; tell
                // the user how to refresh from the wallet's Assets panel.
                if (adoptedFrom == 0 && outcome.ok() &&
                    parseObject(outcome.value, prepared) &&
                    prepared.value(QStringLiteral("ok")) == QJsonValue(false) &&
                    prepared.value(QStringLiteral("code")).toString() ==
                        QStringLiteral("private_sync_stale")) {
                    setPrivateSyncState(QStringLiteral("stale"));
                    fail(QStringLiteral(
                        "Private balance needs syncing. Close this review, select Sync, then try again."));
                    return;
                }

                if (adoptedFrom != 0 && outcome.ok() &&
                    parseObject(outcome.value, prepared) &&
                    !prepared.value(QStringLiteral("ok")).toBool()) {
                    fail(adoptionRefusalMessage(
                        prepared.value(QStringLiteral("code")).toString()));
                    return;
                }

                if (!outcome.ok() ||
                    !parseObject(outcome.value, prepared) ||
                    !prepared.value(
                        QStringLiteral("ok")).toBool()) {
                    fail(QStringLiteral(
                        "Transaction preparation failed."));
                    return;
                }

                // The adopted Send must name the proposal it came from.
                if (adoptedFrom != 0 &&
                    prepared.value(QStringLiteral("sourceRequestId")).toDouble(-1) !=
                        static_cast<double>(adoptedFrom)) {
                    fail(QStringLiteral("Transaction preparation failed."));
                    return;
                }

                const QJsonValue id =
                    prepared.value(QStringLiteral("requestId"));

                if (!id.isDouble() ||
                    id.toDouble() < 1 ||
                    id.toDouble() > 9007199254740991.0) {
                    fail(QStringLiteral(
                        "Invalid transaction request ID."));
                    return;
                }

                const qulonglong requestId =
                    static_cast<qulonglong>(id.toDouble());

                if (static_cast<double>(requestId) != id.toDouble()) {
                    fail(QStringLiteral("Noninteger transaction request ID."));
                    return;
                }

                m_logos->field_wallet
                    .wallet_get_transaction_statusAsyncResult(
                        requestId,
                        [this, expectedSender,
                         expectedRecipient, expectedAmount,
                         expectedKind, expectedStorage, requestId,
                         expectedGeneration, adoptedFrom](
                            logos::AsyncResult<QString> response) {

                            if (m_sendContextGeneration != expectedGeneration)
                                return;

                            auto failStatus = [this](
                                const QString& message) {
                                setSendPreparedJson(QString());
                                setSendError(message);
                                setSendBusy(false);
                            };

                            if (m_sendContextGeneration != expectedGeneration ||
                    storagePath() != expectedStorage ||
                                accountId().compare(
                                    expectedSender,
                                    Qt::CaseInsensitive) != 0 ||
                                walletSwitchBusy()) {
                                failStatus(QStringLiteral(
                                    "Wallet context changed."));
                                return;
                            }

                            QJsonObject status;

                            if (!response.ok() ||
                                !parseObject(response.value, status) ||
                                !status.value(
                                    QStringLiteral("ok")).toBool()) {
                                failStatus(QStringLiteral(
                                    "Could not verify transaction."));
                                return;
                            }

                            const QJsonValue statusId =
                                status.value(QStringLiteral("requestId"));

                            if (status.value(QStringLiteral("kind")).toString()
                                    != expectedKind ||
                                !statusId.isDouble() ||
                                statusId.toDouble() !=
                                    static_cast<double>(requestId) ||
                                status.value(
                                    QStringLiteral("accountId"))
                                    .toString().toLower() != expectedSender ||
                                status.value(
                                    QStringLiteral("destinationAccountId"))
                                    .toString().toLower() != expectedRecipient ||
                                status.value(
                                    QStringLiteral("amountLe16Hex"))
                                    .toString().toLower() != expectedAmount ||
                                status.value(
                                    QStringLiteral("signingSource"))
                                    .toString() != QStringLiteral("software") ||
                                status.value(
                                    QStringLiteral("status"))
                                    .toString() != QStringLiteral("pending")) {
                                failStatus(QStringLiteral(
                                    "Prepared transaction verification failed."));
                                return;
                            }

                            QJsonObject verified;
                            verified.insert(
                                QStringLiteral("requestId"),
                                QString::number(requestId));
                            verified.insert(
                                QStringLiteral("accountId"),
                                expectedSender);
                            verified.insert(
                                QStringLiteral("destinationAccountId"),
                                expectedRecipient);
                            verified.insert(
                                QStringLiteral("amountLe16Hex"),
                                expectedAmount);
                            verified.insert(
                                QStringLiteral("signingSource"),
                                QStringLiteral("software"));
                            verified.insert(
                                QStringLiteral("status"),
                                QStringLiteral("pending"));
                            verified.insert(
                                QStringLiteral("kind"), expectedKind);
                            if (adoptedFrom != 0)
                                verified.insert(QStringLiteral("sourceRequestId"),
                                                QString::number(adoptedFrom));
                            // The recipient side as Field Core reports it; a
                            // foreign private credit is never confirmed here.
                            const QJsonObject receipt =
                                status.value(QStringLiteral("recipientReceipt")).toObject();
                            if (!receipt.isEmpty())
                                verified.insert(QStringLiteral("recipientReceipt"), receipt);
                            const QString fingerprint =
                                status.value(QStringLiteral("recipientKeysFingerprint")).toString();
                            if (isForeignPrivateRoute(expectedKind)) {
                                if (fingerprint.size() != 16 ||
                                    receipt.value(QStringLiteral("receipt")).toString() !=
                                        QStringLiteral("pending_recipient_receive")) {
                                    failStatus(QStringLiteral(
                                        "Prepared transaction verification failed."));
                                    return;
                                }
                                verified.insert(QStringLiteral("recipientKeysFingerprint"), fingerprint);
                            }

                            m_sendPreparedForContext = true;

                            setSendPreparedJson(
                                QString::fromUtf8(
                                    QJsonDocument(verified).toJson(
                                        QJsonDocument::Compact)));

                            setSendError(QString());
                            setSendBusy(false);
                        },
                        Timeout(30000));
            };

    if (adoptedFrom != 0)
        m_logos->field_wallet.approval_adopt_provider_transferAsyncResult(
            adoptedFrom, expectedSender, expectedRecipient, expectedAmount,
            onPrepared, Timeout(60000));
    else if (shielding)
        m_logos->field_wallet.wallet_prepare_shielding_transferAsyncResult(
            expectedSender, expectedRecipient, expectedAmount,
            onPrepared, Timeout(30000));
    else if (expectedKind == QStringLiteral("private_to_owned_private_native_transfer"))
        m_logos->field_wallet.wallet_prepare_private_transferAsyncResult(
            expectedSender, expectedRecipient, expectedAmount,
            onPrepared, Timeout(60000));
    else if (foreignKeys)
        m_logos->field_wallet.wallet_prepare_foreign_private_transferAsyncResult(
            expectedSender, field_wallet_ui::privateReceiveKeysShareText(*foreignKeys),
            expectedAmount, onPrepared, Timeout(60000));
    else if (expectedKind == QStringLiteral("private_to_public_native_transfer") ||
             expectedKind == QStringLiteral("private_to_foreign_public_native_transfer"))
        m_logos->field_wallet.wallet_prepare_deshielding_transferAsyncResult(
            expectedSender, expectedRecipient, expectedAmount,
            onPrepared, Timeout(60000));
    else
        m_logos->field_wallet.wallet_prepare_public_transferAsyncResult(
            expectedSender, expectedRecipient, expectedAmount,
            onPrepared, Timeout(30000));
}

// A send to another user's private account by its public receive keys (LEZ
// CLI share text or LEZ Core keys JSON). Both keys are required; Field Core
// checks them again, including the viewing key's ML-KEM-768 form. The
// prepared request is then reviewed and confirmed like any Send.
void FieldWalletBackend::clearRecipientKeysError()
{
    setSendRecipientKeysError(QString());
}

void FieldWalletBackend::prepareForeignPrivateSend(
    QString sender, QString recipientKeys, QString amountBaseUnits)
{
    if (m_autoSyncInFlight || m_autoSyncAwaitingStatus)
        return;
    const auto keys = field_wallet_ui::parsePrivateReceiveKeys(recipientKeys);
    if (!keys) {
        // At the key input, not as a preparation or review failure.
        setSendRecipientKeysError(kRecipientKeysInvalidMessage);
        return;
    }
    m_foreignRecipientKeys = *keys;
    prepareWalletSend(sender, keys->npkHex, amountBaseUnits);
    m_foreignRecipientKeys.reset();
}

// An app's transfer proposal, reviewed in Send: Field Core adopts the exact
// proposal into a wallet Send (refusing any other terms), which is then
// reviewed, approved and sent like any Send. The app never sends it.
void FieldWalletBackend::adoptProviderTransfer(
    QString requestId, QString sender, QString recipient, QString amountBaseUnits)
{
    if (m_autoSyncInFlight || m_autoSyncAwaitingStatus)
        return;
    const auto parsed = approvalRequestId(requestId);
    if (!parsed) {
        setSendError(QStringLiteral("Invalid app request."));
        return;
    }
    // A foreign private recipient arrives as its public receive keys (the
    // proposal's own); every other route as an account ID.
    if (recipient.contains(QLatin1Char('\n'))) {
        const auto keys = field_wallet_ui::parsePrivateReceiveKeys(recipient);
        if (!keys) {
            setSendRecipientKeysError(kRecipientKeysInvalidMessage);
            return;
        }
        m_foreignRecipientKeys = *keys;
        recipient = keys->npkHex;
    }
    m_adoptingProviderRequest = *parsed;
    prepareWalletSend(sender, recipient, amountBaseUnits);
    m_adoptingProviderRequest.reset();
    m_foreignRecipientKeys.reset();
}

namespace {

bool isCanonicalDecimal(const QJsonValue& value, int maxDigits)
{
    if (!value.isString())
        return false;
    const QString text = value.toString();
    if (text.isEmpty() || text.size() > maxDigits ||
        (text.size() > 1 && text.startsWith(QLatin1Char('0'))))
        return false;
    for (const QChar c : text) {
        if (c < QLatin1Char('0') || c > QLatin1Char('9'))
            return false;
    }
    return true;
}

// Never convert gas through a double. Only expose the two canonical counters.
QJsonObject gasPair(const QJsonValue& execution, const QJsonValue& storage)
{
    const auto valid=[](const QJsonValue& v) {
        return isCanonicalDecimal(v,20)
            && QString::number(v.toString().toULongLong()) == v.toString();
    };
    if (!valid(execution) || !valid(storage)) return {};
    return {{"execution",execution},{"storage",storage}};
}

QJsonObject gasEstimate(const QJsonObject& review)
{
    const auto pair=review.value("estimatedGas").toObject();
    return gasPair(pair.value("execution"), pair.value("storage"));
}

// Core validates the complete receipt against the current zone and journal.
// Recheck identity and settlement before extracting display-only counters.
void appendGasUsed(QJsonObject& shown, const QJsonObject& receipt)
{
    if (receipt.size()!=14 || !isCanonicalDecimal(receipt.value("block"),20) ||
        receipt.value("block").toString().toULongLong()==0 ||
        receipt.value("ok") != true || receipt.value("status") != "found" ||
        receipt.value("format") != "field-sequencer-receipt/1" ||
        receipt.value("hash") != shown.value("txHash") ||
        receipt.value("charged") != shown.value("actualFee") ||
        receipt.value("refund") != shown.value("reportedRefund") ||
        receipt.value("success") != QJsonValue(shown.value("outcome") == "applied") ||
        receipt.value("endpoint") != "https://testnet.lez.logos.co" ||
        receipt.value("zone") != "52a0e23142834d7fd34215a14622015982d3c0b2e5c0252a74addf9bb6671bcb")
        return;
    const auto gas=gasPair(receipt.value("gas_exec"),receipt.value("gas_stor"));
    if (!gas.isEmpty()) shown.insert("gasUsed",gas);
}

} // namespace

void FieldWalletBackend::reviewWalletSend(
    qulonglong requestId)
{
    reviewWalletSendWithBuffer(requestId, 10);
}

void FieldWalletBackend::reviewWalletSendWithBuffer(qulonglong requestId, quint32 percent)
{
    reviewShieldingAtMaximum(requestId, percent, {});
}

void FieldWalletBackend::reviewShieldingAtMaximum(qulonglong requestId, quint32 percent, QString maximum)
{
    if (m_autoSyncInFlight || m_autoSyncAwaitingStatus)
        return;
    if (sendReviewBusy() || sendExecuteBusy() || !m_sendPreparedForContext)
        return;

    // A request whose earlier preview has no verified answer is never
    // previewed again until the core journal shows it was not sent.
    const QString key = storagePath() + QLatin1Char('#') + QString::number(requestId);
    if (m_unresolvedReviews.contains(key))
        return;

    QJsonObject prepared;
    if (!parseObject(sendPreparedJson(), prepared) ||
        prepared.value(QStringLiteral("requestId")).toString() !=
            QString::number(requestId)) {
        setSendReviewError(QStringLiteral(
            "review: the request is not the prepared transaction"));
        return;
    }

    // Public Send is never dry run before approval (official Core's public
    // dry run signs): it is reviewed only with the user's maximum fee. The
    // other routes' dry runs are unproven and unsigned.
    const QString preparedKind = prepared.value(QStringLiteral("kind")).toString();
    if (!isDryRunReviewedRoute(preparedKind)) {
        setSendReviewError(QStringLiteral("review: public_review_requires_user_maximum"));
        return;
    }

    setSendReviewBusy(true);
    setSendReviewError(QString());
    setSendFeeReviewJson(QString());
    setSendReviewUnresolvedJson(QString());

    const quint64 generation = m_sendContextGeneration;

    m_logos
        ->field_wallet
        .wallet_review_transfer_with_bufferAsyncResult(
            requestId, percent, maximum,
            [this, generation, requestId, key, prepared, percent, maximum](
                logos::AsyncResult<QString> outcome) {
                QJsonObject result;
                const bool answered = outcome.ok() &&
                    parseLogged("review_transfer", outcome.value, result);
                const QJsonValue id = result.value(QStringLiteral("requestId"));
                const QString status = result.value(QStringLiteral("status")).toString();
                // A reply that names another request is not this preview's.
                const bool foreign = id.isDouble() &&
                    id.toDouble() != static_cast<double>(requestId);

                // Only two answers prove nothing was sent: a plain refusal
                // (ok false, no status) and a verified review of this exact
                // request. Everything else is an unknown outcome.
                if (generation != m_sendContextGeneration) {
                    // Superseded, but the dispatched dry run may still have
                    // broadcast: keep the request blocked until reconciled.
                    const bool refusal = answered && !foreign &&
                        !result.value(QStringLiteral("ok")).toBool() && status.isEmpty();
                    const bool reviewed = answered && !foreign &&
                        result.value(QStringLiteral("ok")).toBool() && id.isDouble();
                    if (!refusal && !reviewed)
                        m_unresolvedReviews.insert(key, prepared);
                    return;
                }

                setSendReviewBusy(false);

                if (!answered) {
                    markReviewUnresolved(requestId, key, prepared,
                        QStringLiteral("fee_review_response_lost"));
                    return;
                }

                if (foreign) {
                    markReviewUnresolved(requestId, key, prepared,
                        QStringLiteral("fee_review_response_uncorrelated"));
                    return;
                }

                if (!result.value(QStringLiteral("ok")).toBool()) {
                    const QString code =
                        resultCode(result, QStringLiteral("unknown error"));
                    if (status == QStringLiteral("indeterminate")) {
                        // The simulation may have been broadcast. The request
                        // is blocked in the core and is never offered for
                        // review or confirmation again; the preparation stays
                        // in use so nothing new is prepared until a refresh.
                        m_unresolvedReviews.insert(key, prepared);
                        setSendPreparedJson(QString());
                        setSendReviewError(
                            QStringLiteral("review: indeterminate: ") + code);
                        refreshWalletTransactions();
                        refreshPendingWalletTransactions();
                        return;
                    }
                    if (!status.isEmpty()) {
                        markReviewUnresolved(requestId, key, prepared,
                            QStringLiteral("fee_review_response_malformed"));
                        return;
                    }
                    setSendReviewError(QStringLiteral("review: ") + code);
                    return;
                }

                const QJsonObject review =
                    result.value(QStringLiteral("feeReview")).toObject();
                const QString kind = review.value(QStringLiteral("kind")).toString();
                const QString payer = review.value(QStringLiteral("payer")).toString();

                // A private-sender route pays a private reserve, which the
                // core marks as not a maximum; every other route a public cap.
                const bool privateFee = isPrivateSenderRoute(
                    prepared.value(QStringLiteral("kind")).toString());
                if (!privateFee && (review.value(QStringLiteral("bufferPercent")).toString() != QString::number(percent)
                        || !isCanonicalDecimal(review.value(QStringLiteral("reserveAtHead")), 39)
                        || !isCanonicalDecimal(review.value(QStringLiteral("gasLimit")), 20)
                        || (!maximum.isEmpty() && review.value(QStringLiteral("maxCharge")).toString() != maximum))) {
                    markReviewUnresolved(requestId, key, prepared,
                        QStringLiteral("fee_review_response_malformed"));
                    return;
                }
                const QJsonValue isMaximum = review.value(QStringLiteral("chargeIsMaximum"));
                if (!id.isDouble() ||
                    kind != (privateFee ? QStringLiteral("private") : QStringLiteral("public")) ||
                    !isMaximum.isBool() || isMaximum.toBool() == privateFee ||
                    !isCanonicalDecimal(review.value(QStringLiteral("maxCharge")), 39) ||
                    !isCanonicalDecimal(review.value(QStringLiteral("tip")), 20) ||
                    !isCanonicalDecimal(review.value(QStringLiteral("feeAtHead")), 39) ||
                    payer.isEmpty() || payer.size() > 64) {
                    markReviewUnresolved(requestId, key, prepared,
                        QStringLiteral("fee_review_response_malformed"));
                    return;
                }

                QJsonObject shown;
                shown.insert(QStringLiteral("requestId"), QString::number(requestId));
                shown.insert(QStringLiteral("kind"), kind);
                shown.insert(QStringLiteral("maxCharge"), review.value(QStringLiteral("maxCharge")));
                shown.insert(QStringLiteral("tip"), review.value(QStringLiteral("tip")));
                shown.insert(QStringLiteral("feeAtHead"), review.value(QStringLiteral("feeAtHead")));
                shown.insert(QStringLiteral("payer"), payer);
                if (!privateFee) {
                    shown.insert(QStringLiteral("bufferPercent"), review.value(QStringLiteral("bufferPercent")));
                    shown.insert(QStringLiteral("reserveAtHead"), review.value(QStringLiteral("reserveAtHead")));
                    shown.insert(QStringLiteral("gasLimit"), review.value(QStringLiteral("gasLimit")));
                    const auto next = review.value(QStringLiteral("nextReserveCeiling"));
                    if (isCanonicalDecimal(next, 39))
                        shown.insert(QStringLiteral("nextReserveCeiling"), next);
                    else
                        shown.insert(QStringLiteral("nextReserveCeilingUnavailable"), true);
                }
                shown.insert(QStringLiteral("height"), review.value(QStringLiteral("height")).toString());
                shown.insert(QStringLiteral("chargeIsMaximum"), !privateFee);
                shown.insert("estimatedGas",gasEstimate(review));
                shown.insert(QStringLiteral("equivalentUnresolved"),
                             review.value(QStringLiteral("equivalentUnresolved")).toBool());

                setSendFeeReviewJson(QString::fromUtf8(
                    QJsonDocument(shown).toJson(QJsonDocument::Compact)));
            },
            // A private-sender dry run executes the circuit unproven, which
            // can take minutes.
            Timeout(isPrivateSenderRoute(preparedKind) ? 15 * 60 * 1000 : 120000));
}

void FieldWalletBackend::reviewWalletSendWithMaximum(
    qulonglong requestId,
    QString maxFee)
{
    if (m_autoSyncInFlight || m_autoSyncAwaitingStatus)
        return;
    if (sendReviewBusy() || sendExecuteBusy() || !m_sendPreparedForContext)
        return;

    QJsonObject prepared;
    if (!parseObject(sendPreparedJson(), prepared) ||
        prepared.value(QStringLiteral("requestId")).toString() !=
            QString::number(requestId) ||
        prepared.value(QStringLiteral("kind")).toString() !=
            QStringLiteral("public_native_transfer")) {
        setSendReviewError(QStringLiteral(
            "review: the request is not the prepared transaction"));
        return;
    }

    const bool modeled = maxFee.startsWith(QStringLiteral("buffer:"));
    const QString buffer = modeled ? maxFee.mid(7) : QString();
    bool bufferOk = false;
    const quint32 percent = buffer.toUInt(&bufferOk);
    if (modeled ? (!bufferOk || buffer != QString::number(percent))
                : (!isCanonicalDecimal(QJsonValue(maxFee), 39) || maxFee == QStringLiteral("0"))) {
        setSendReviewError(QStringLiteral("review: fee_maximum_invalid"));
        return;
    }

    setSendReviewBusy(true);
    setSendReviewError(QString());
    setSendFeeReviewJson(QString());
    setSendReviewUnresolvedJson(QString());

    const quint64 generation = m_sendContextGeneration;

    // Nothing is signed or sent: the core reads only the balance and the
    // fee-state height and records the maximum the user approves.
    m_logos
        ->field_wallet
        .wallet_review_transfer_unsignedAsyncResult(
            requestId,
            maxFee,
            [this, generation, requestId, maxFee, modeled, buffer](logos::AsyncResult<QString> outcome) {
                if (generation != m_sendContextGeneration)
                    return;
                setSendReviewBusy(false);

                QJsonObject result;
                if (!outcome.ok() ||
                    !parseLogged("review_transfer_unsigned", outcome.value, result)) {
                    setSendReviewError(QStringLiteral("review: fee_review_response_lost"));
                    return;
                }
                const QJsonValue id = result.value(QStringLiteral("requestId"));
                if (!id.isDouble() || id.toDouble() != static_cast<double>(requestId)) {
                    setSendReviewError(QStringLiteral("review: fee_review_response_uncorrelated"));
                    return;
                }
                if (!result.value(QStringLiteral("ok")).toBool()) {
                    setSendReviewError(QStringLiteral("review: ") +
                        resultCode(result, QStringLiteral("unknown error")));
                    return;
                }

                const QJsonObject review =
                    result.value(QStringLiteral("feeReview")).toObject();
                const QString payer = review.value(QStringLiteral("payer")).toString();
                const QString cap = review.value(QStringLiteral("maxCharge")).toString();
                const bool validTerms = review.value(QStringLiteral("limitChosenBy")).toString() ==
                        (modeled ? QStringLiteral("network_buffer") : QStringLiteral("network_exact"))
                    && (modeled ? review.value(QStringLiteral("bufferPercent")).toString() == buffer : cap == maxFee)
                    && review.value(QStringLiteral("estimateUnavailable")) == QJsonValue(false)
                    && isCanonicalDecimal(QJsonValue(cap), 39) && cap != QStringLiteral("0")
                    && isCanonicalDecimal(review.value(QStringLiteral("reserveAtHead")), 39)
                    && isCanonicalDecimal(review.value(QStringLiteral("nextReserveCeiling")), 39)
                    && isCanonicalDecimal(review.value(QStringLiteral("quoteNonce")), 39)
                    && !review.value(QStringLiteral("quoteZone")).toString().isEmpty()
                    && review.value(QStringLiteral("feeAtHead")) == review.value(QStringLiteral("reserveAtHead"));
                if (!validTerms || review.value(QStringLiteral("kind")).toString() != QStringLiteral("public") ||
                    review.value(QStringLiteral("tip")).toString() != QStringLiteral("0") ||
                    payer.isEmpty() || payer.size() > 64) {
                    setSendReviewError(QStringLiteral("review: fee_review_response_malformed"));
                    return;
                }

                QJsonObject shown;
                shown.insert(QStringLiteral("requestId"), QString::number(requestId));
                shown.insert(QStringLiteral("kind"), QStringLiteral("public"));
                shown.insert(QStringLiteral("maxCharge"), cap);
                shown.insert(QStringLiteral("tip"), QStringLiteral("0"));
                shown.insert(QStringLiteral("payer"), payer);
                shown.insert(QStringLiteral("estimateUnavailable"), false);
                shown.insert("estimatedGas",gasEstimate(review));
                shown.insert(QStringLiteral("limitChosenBy"), review.value(QStringLiteral("limitChosenBy")));
                {
                    for (const QString& name : {QStringLiteral("bufferPercent"), QStringLiteral("reserveAtHead"),
                                               QStringLiteral("nextReserveCeiling"), QStringLiteral("feeAtHead"),
                                               QStringLiteral("quoteNonce"), QStringLiteral("quoteZone")})
                        shown.insert(name, review.value(name));
                }
                shown.insert(QStringLiteral("height"),
                    review.value(QStringLiteral("height")).toString());
                shown.insert(QStringLiteral("equivalentUnresolved"),
                             review.value(QStringLiteral("equivalentUnresolved")).toBool());
                setSendFeeReviewJson(QString::fromUtf8(
                    QJsonDocument(shown).toJson(QJsonDocument::Compact)));
            },
            Timeout(30000));
}

void FieldWalletBackend::publishReviewUnresolved(
    qulonglong requestId,
    const QString& state,
    const QString& code)
{
    QJsonObject shown;
    shown.insert(QStringLiteral("requestId"), QString::number(requestId));
    shown.insert(QStringLiteral("state"), state);
    shown.insert(QStringLiteral("code"), code);
    setSendReviewUnresolvedJson(QString::fromUtf8(
        QJsonDocument(shown).toJson(QJsonDocument::Compact)));
}

void FieldWalletBackend::markReviewUnresolved(
    qulonglong requestId,
    const QString& key,
    const QJsonObject& prepared,
    const QString& code)
{
    // The dispatched dry run may have been broadcast. Its confirmation state
    // is withdrawn and the request is blocked for review, confirmation and
    // cancellation; the preparation stays in use so nothing new is prepared.
    m_unresolvedReviews.insert(key, prepared);
    setSendPreparedJson(QString());
    setSendFeeReviewJson(QString());
    setSendReviewError(QString());
    publishReviewUnresolved(requestId, QStringLiteral("checking"), code);
    reconcileWalletReview(requestId);
}

void FieldWalletBackend::reconcileWalletReview(
    qulonglong requestId)
{
    if (m_autoSyncInFlight || m_autoSyncAwaitingStatus)
        return;
    const QString key = storagePath() + QLatin1Char('#') + QString::number(requestId);
    if (!m_unresolvedReviews.contains(key))
        return;

    // At most one status read per request at a time.
    if (m_reconcilingReviews.contains(key))
        return;

    const QJsonObject expected = m_unresolvedReviews.value(key);
    QJsonObject shown;
    parseObject(sendReviewUnresolvedJson(), shown);
    const QString code = shown.value(QStringLiteral("code")).toString();

    if (walletState() != QStringLiteral("open") || walletSwitchBusy() ||
        accountId().compare(expected.value(QStringLiteral("accountId")).toString(),
                            Qt::CaseInsensitive) != 0) {
        publishReviewUnresolved(requestId, QStringLiteral("unresolved"), code);
        return;
    }

    m_reconcilingReviews.insert(key);
    publishReviewUnresolved(requestId, QStringLiteral("checking"), code);

    const quint64 generation = m_sendContextGeneration;

    // The core's journal is the authority: a request returns to Pending only
    // when the core proved its dry run sent nothing.
    m_logos->field_wallet
        .wallet_get_transaction_statusAsyncResult(
            requestId,
            [this, requestId, key, expected, code, generation](
                logos::AsyncResult<QString> response) {
                m_reconcilingReviews.remove(key);
                if (generation != m_sendContextGeneration ||
                    !m_unresolvedReviews.contains(key))
                    return;

                QJsonObject status;
                if (!response.ok() || !parseObject(response.value, status) ||
                    !status.value(QStringLiteral("ok")).toBool()) {
                    publishReviewUnresolved(requestId, QStringLiteral("unresolved"), code);
                    return;
                }

                const QJsonValue id = status.value(QStringLiteral("requestId"));
                const QString state = status.value(QStringLiteral("status")).toString();
                if (!id.isDouble() || id.toDouble() != static_cast<double>(requestId)) {
                    publishReviewUnresolved(requestId, QStringLiteral("unresolved"), code);
                    return;
                }

                if (state == QStringLiteral("executing")) {
                    // The core may still be running the dry run.
                    publishReviewUnresolved(requestId, QStringLiteral("executing"), code);
                    return;
                }

                if (state != QStringLiteral("pending")) {
                    // Indeterminate, or any recorded outcome: final here.
                    publishReviewUnresolved(requestId,
                        state == QStringLiteral("indeterminate")
                            ? QStringLiteral("indeterminate")
                            : QStringLiteral("closed"),
                        code);
                    refreshWalletTransactions();
                    refreshPendingWalletTransactions();
                    return;
                }

                // Pending: nothing was sent. Review controls come back only
                // for the same eligible request in the same context.
                const bool eligible =
                    status.value(QStringLiteral("kind")) ==
                        expected.value(QStringLiteral("kind")) &&
                    status.value(QStringLiteral("signingSource")).toString() ==
                        QStringLiteral("software") &&
                    status.value(QStringLiteral("accountId")).toString().toLower() ==
                        expected.value(QStringLiteral("accountId")).toString() &&
                    status.value(QStringLiteral("destinationAccountId")).toString().toLower() ==
                        expected.value(QStringLiteral("destinationAccountId")).toString() &&
                    status.value(QStringLiteral("amountLe16Hex")).toString().toLower() ==
                        expected.value(QStringLiteral("amountLe16Hex")).toString() &&
                    accountId().compare(expected.value(QStringLiteral("accountId")).toString(),
                                        Qt::CaseInsensitive) == 0 &&
                    accountKind() == QStringLiteral("public") &&
                    walletState() == QStringLiteral("open");

                // Not sent either way, so it may be cancelled from the list.
                m_unresolvedReviews.remove(key);

                if (!eligible) {
                    publishReviewUnresolved(requestId, QStringLiteral("ineligible"), code);
                    refreshPendingWalletTransactions();
                    return;
                }

                m_sendPreparedForContext = true;
                setSendPreparedJson(QString::fromUtf8(
                    QJsonDocument(expected).toJson(QJsonDocument::Compact)));
                publishReviewUnresolved(requestId, QStringLiteral("restored"), code);
            },
            Timeout(30000));
}

void FieldWalletBackend::setForegroundActive(bool active)
{
    m_foregroundActive = active;
    if (active && m_autoSyncTimer && !m_autoSyncAwaitingStatus)
        m_autoSyncTimer->stop();
    else if (!active && !m_autoSyncInFlight){
        scheduleAutoSync(m_privateCatchupCursor >= 0 && privateSyncState() == QStringLiteral("syncing") ? 5000 : 20 * 1000);
        maybeStartAccountDisplay();
    }
}

void FieldWalletBackend::refreshExecutionAvailability()
{
    if (m_autoSyncInFlight || m_executionStatusInFlight || sendExecuteBusy() || privateReceiptBusy())
        return;
    m_executionStatusInFlight = true;
    setExecutionStatusPending(true);
    const quint64 generation = ++m_executionStatusGeneration;
    const QString scope = storagePath(), account = accountId();
    m_logos->field_wallet.wallet_statusAsyncResult(
        [this, generation, scope, account](logos::AsyncResult<QString> outcome) {
            m_executionStatusInFlight = false;
            setExecutionStatusPending(false);
            if (generation != m_executionStatusGeneration || scope != storagePath() || account != accountId()) {
                if (walletState() == QStringLiteral("open"))
                    refreshExecutionAvailability();
                return;
            }
            applyExecutionAvailability(outcome.ok() ? outcome.value : QString());
            maybeStartAccountDisplay();
        }, Timeout(30000));
}

void FieldWalletBackend::applyExecutionAvailability(const QString& raw)
{
    QJsonObject status;
    const bool statusParsed = parseObject(raw, status);
    const auto inbox = status.value(QStringLiteral("privateInbox")).toObject();
    const bool privateInboxAvailable = statusParsed &&
        status.value(QStringLiteral("ok")) == QJsonValue(true) &&
        status.value(QStringLiteral("state")).toString() == QStringLiteral("open") &&
        status.value(QStringLiteral("storagePath")).toString() == storagePath() &&
        status.value(QStringLiteral("zoneBinding")).toString() == QStringLiteral("verified") &&
        inbox.value(QStringLiteral("available")) == QJsonValue(true) &&
        inbox.value(QStringLiteral("receiveKeysExport")) == QJsonValue(true);
    const auto routes = field_wallet_ui::releaseRoutesJson(privateInboxAvailable);
    if (releaseRoutesJson() != routes && !privateInboxAvailable) {
        ++m_receivePrivateKeysGeneration;
        setReceivePrivateKeysJson(QString());
    }
    setReleaseRoutesJson(routes);
    if (statusParsed && status.value(QStringLiteral("ok")) == QJsonValue(true)) {
        // Read only: never changes the last synced time.
        if (!m_privateScanUnverified && status.contains(QStringLiteral("privateSync")))
            applyPrivateSync(status.value(QStringLiteral("privateSync")));
        const QString prefix = status.value(QStringLiteral("explorerTransactionPrefix")).toString();
        setExplorerTransactionPrefix(
            prefix == QStringLiteral("https://explorer.testnet.lez.logos.co/transaction/")
                ? prefix : QString());
    }
    if (!statusParsed) {
        setWalletShieldingAvailable(false);
        setWalletPrivateTransferAvailable(false);
        setWalletDeshieldingAvailable(false);
        setWalletForeignPrivateSendAvailable(false);
        setWalletForeignDeshieldingAvailable(false);
        setWalletExecutionAvailable(false);
        setWalletExecutionBlocker(QStringLiteral("execution_status_unavailable"));
        return;
    }

    const QJsonValue value = status.value(QStringLiteral("execution"));
    const QJsonObject execution = value.toObject();
    const QJsonValue submission = execution.value(QStringLiteral("submissionEnabled"));
    const QJsonValue policy = execution.value(QStringLiteral("feePolicyApproved"));
    const QJsonValue blockerValue = execution.value(QStringLiteral("blocker"));
    const QString blocker = blockerValue.toString();

    if (status.value(QStringLiteral("ok")) != QJsonValue(true) ||
        !value.isObject() || !submission.isBool() || !policy.isBool() ||
        !blockerValue.isString()) {
        setWalletShieldingAvailable(false);
        setWalletPrivateTransferAvailable(false);
        setWalletDeshieldingAvailable(false);
        setWalletForeignPrivateSendAvailable(false);
        setWalletForeignDeshieldingAvailable(false);
        setWalletExecutionAvailable(false);
        setWalletExecutionBlocker(QStringLiteral("execution_status_unavailable"));
        return;
    }

    const bool available = submission.toBool() && policy.toBool() && blocker.isEmpty();
    // Shielding and each private-sender route need their own explicit true
    // on top of general availability.
    setWalletShieldingAvailable(
        available &&
        execution.value(QStringLiteral("shieldingSubmissionEnabled")) == QJsonValue(true));
    setWalletPrivateTransferAvailable(
        available &&
        execution.value(QStringLiteral("privateTransferSubmissionEnabled")) == QJsonValue(true));
    setWalletDeshieldingAvailable(
        available &&
        execution.value(QStringLiteral("deshieldingSubmissionEnabled")) == QJsonValue(true));
    setWalletForeignPrivateSendAvailable(
        available && field_wallet_ui::kReleaseForeignPrivateSend &&
        execution.value(QStringLiteral("foreignPrivateSendSubmissionEnabled")) == QJsonValue(true));
    setWalletForeignDeshieldingAvailable(
        available && field_wallet_ui::kReleaseForeignDeshielding &&
        execution.value(QStringLiteral("foreignDeshieldingSubmissionEnabled")) == QJsonValue(true));
    setWalletExecutionAvailable(available);
    if (available && m_autoSyncAwaitingStatus) {
        m_autoSyncAwaitingStatus = false;
        setBackgroundSyncInFlight(m_autoSyncInFlight);
    }
    if (available)
        setWalletExecutionBlocker(QString());
    else if (!submission.toBool())
        // The testnet-only build reports which environment condition is
        // unmet; any other closed switch is submission_disabled.
        setWalletExecutionBlocker(blocker.startsWith(QStringLiteral("testnet_"))
            ? blocker.left(64) : QStringLiteral("submission_disabled"));
    else if (!policy.toBool())
        setWalletExecutionBlocker(QStringLiteral("fee_policy_unapproved"));
    else
        setWalletExecutionBlocker(blocker.left(64));
}

void FieldWalletBackend::publishExecuteOutcome(
    const QString& attemptId,
    qulonglong requestId,
    const QString& state,
    const QString& code,
    const QString& reason,
    const QString& txHash)
{
    QJsonObject outcome;
    outcome.insert(QStringLiteral("attempt"), attemptId);
    outcome.insert(QStringLiteral("requestId"), QString::number(requestId));
    outcome.insert(QStringLiteral("state"), state);
    outcome.insert(QStringLiteral("code"), code);
    outcome.insert(QStringLiteral("reason"), reason);
    outcome.insert(QStringLiteral("txHash"), txHash);
    setSendExecuteOutcome(QString::fromUtf8(
        QJsonDocument(outcome).toJson(QJsonDocument::Compact)));
}

void FieldWalletBackend::executeWalletSend(
    QString attemptId,
    qulonglong requestId)
{
    executeWalletSendImpl(attemptId, requestId, false);
}

void FieldWalletBackend::executeWalletSendImpl(QString attemptId, qulonglong requestId, bool freshStatus)
{
    if (attemptId.isEmpty() || attemptId.size() > 64)
        return;

    auto refuse = [this, &attemptId, requestId](const QString& code) {
        publishExecuteOutcome(attemptId, requestId, QStringLiteral("refused"), code);
    };

    // One execution at a time; a second confirmation is answered under its
    // own attempt id and never reaches the core.
    if (sendExecuteBusy()) {
        refuse(QStringLiteral("execution_in_progress"));
        return;
    }

    const QString attemptKey =
        storagePath() + QLatin1Char('#') + QString::number(requestId);
    if (m_sendAttemptedRequests.contains(attemptKey)) {
        refuse(QStringLiteral("request_already_attempted"));
        return;
    }

    if (m_unresolvedReviews.contains(attemptKey)) {
        refuse(QStringLiteral("request_unresolved"));
        return;
    }

    // The isolation checkpoint may have been revoked since the last
    // UI refresh. Read current availability before dispatching either
    // wallet Send or token holding initialization.
    if (m_autoSyncInFlight || m_autoSyncAwaitingStatus || m_executionStatusInFlight) {
        refuse(QStringLiteral("wallet_sync_or_status_pending"));
        return;
    }
    // A distinct, fresh asynchronous check is consumed by exactly this
    // attempt. Neither a cached positive display nor an unrelated poll may
    // authorize the send. Context changes discard the pending attempt.
    if (!freshStatus) {
        m_executionStatusInFlight = true;
        setExecutionStatusPending(true);
        const auto generation = ++m_executionStatusGeneration;
        const auto sendGeneration = m_sendContextGeneration;
        const auto scope = storagePath(), account = accountId();
        m_logos->field_wallet.wallet_statusAsyncResult(
            [this, generation, sendGeneration, scope, account, requestId, attemptId](logos::AsyncResult<QString> outcome) {
                m_executionStatusInFlight = false;
                setExecutionStatusPending(false);
                if (generation != m_executionStatusGeneration || sendGeneration != m_sendContextGeneration ||
                    scope != storagePath() || account != accountId() || m_autoSyncInFlight) {
                    publishExecuteOutcome(attemptId, requestId, QStringLiteral("refused"),
                                          QStringLiteral("wallet_context_changed"));
                    return;
                }
                applyExecutionAvailability(outcome.ok() ? outcome.value : QString());
                executeWalletSendImpl(attemptId, requestId, true);
            }, Timeout(30000));
        return;
    }

    if (!walletExecutionAvailable()) {
        refuse(walletExecutionBlocker().isEmpty()
            ? QStringLiteral("submission_disabled")
            : walletExecutionBlocker());
        return;
    }

    if (walletExecutionUnsafe()) {
        refuse(QStringLiteral("request_quarantined"));
        return;
    }

    if (syncIncomplete()) {
        refuse(QStringLiteral("wallet_sync_incomplete"));
        return;
    }

    if (walletState() != QStringLiteral("open") || walletBusy() ||
        walletSwitchBusy() || accountBusy() || !accountsLoaded() ||
        !isSendingAccountKind(accountKind())) {
        refuse(QStringLiteral("wallet_not_ready"));
        return;
    }

    if (sendBusy() || sendReviewBusy() || sendCancelBusy() || sendRecoveryBusy()) {
        refuse(QStringLiteral("operation_in_progress"));
        return;
    }

    QJsonObject prepared;
    if (!m_sendPreparedForContext ||
        !parseObject(sendPreparedJson(), prepared) ||
        prepared.value(QStringLiteral("requestId")).toString() !=
            QString::number(requestId) ||
        prepared.value(QStringLiteral("status")).toString() != QStringLiteral("pending") ||
        prepared.value(QStringLiteral("signingSource")).toString() !=
            QStringLiteral("software") ||
        prepared.value(QStringLiteral("accountId")).toString().compare(
            accountId(), Qt::CaseInsensitive) != 0) {
        refuse(QStringLiteral("request_not_prepared"));
        return;
    }

    const QString route = prepared.value(QStringLiteral("kind")).toString();
    const bool shieldingRoute =
        route == QStringLiteral("public_to_owned_private_native_transfer");
    const bool privateRoute = isPrivateSenderRoute(route);
    const bool routeAvailable =
        route == QStringLiteral("public_native_transfer") ||
        (shieldingRoute && walletShieldingAvailable()) ||
        (route == QStringLiteral("private_to_owned_private_native_transfer") &&
         walletPrivateTransferAvailable()) ||
        (route == QStringLiteral("private_to_public_native_transfer") &&
         walletDeshieldingAvailable()) ||
        (isForeignPrivateRoute(route) && walletForeignPrivateSendAvailable()) ||
        (route == QStringLiteral("private_to_foreign_public_native_transfer") &&
         walletForeignDeshieldingAvailable());

    // The selected account and recipient must still give the prepared route.
    if (!routeAvailable ||
        !sendRouteConsistent(route, accountKind(), accountsJson(),
            prepared.value(QStringLiteral("accountId")).toString(),
            prepared.value(QStringLiteral("destinationAccountId")).toString())) {
        refuse(QStringLiteral("execution_route_unsupported"));
        return;
    }

    QJsonObject review;
    if (!parseObject(sendFeeReviewJson(), review) ||
        review.value(QStringLiteral("requestId")).toString() !=
            QString::number(requestId) ||
        review.value(QStringLiteral("kind")).toString() !=
            (privateRoute ? QStringLiteral("private") : QStringLiteral("public"))) {
        refuse(QStringLiteral("fee_review_required"));
        return;
    }

    // Public Send: only a review without signing, executed at exactly the
    // maximum the user approved.
    const QString approvedMaximum = review.value(QStringLiteral("maxCharge")).toString();
    if (!isDryRunReviewedRoute(route) &&
        ((review.value(QStringLiteral("limitChosenBy")).toString() != QStringLiteral("network_buffer") &&
          review.value(QStringLiteral("limitChosenBy")).toString() != QStringLiteral("network_exact")) ||
         !isCanonicalDecimal(QJsonValue(approvedMaximum), 39) ||
         approvedMaximum == QStringLiteral("0"))) {
        refuse(QStringLiteral("fee_review_required"));
        return;
    }

    setSendExecuteBusy(true);
    setSendExecuteOutcome(QString());

    const quint64 generation = m_sendContextGeneration;
    const QString expectedStorage = storagePath();

    const std::function<void(logos::AsyncResult<QString>)> onExecuted =
            [this, attemptId, requestId, attemptKey, generation, expectedStorage](
                logos::AsyncResult<QString> outcome) {
                // Never dropped, even after a wallet or account change: the
                // core may have broadcast, so the result is always shown.
                setSendExecuteBusy(false);

                // A fee review is consumed by any execution attempt; a new
                // confirmation always needs a new review.
                setSendFeeReviewJson(QString());

                QString state;
                QString code;
                QString reason;
                QString txHash;

                QJsonObject result;
                if (!outcome.ok() ||
                    !parseLogged("execute_transaction", outcome.value, result)) {
                    // No answer is not a refusal: the core may have sent it.
                    state = QStringLiteral("indeterminate");
                    code = QStringLiteral("execution_response_lost");
                } else {
                    const QJsonValue id = result.value(QStringLiteral("requestId"));
                    const qint64 returnedId = id.toInteger(-1);
                    const bool correlated =
                        id.isDouble() && returnedId > 0 &&
                        static_cast<qulonglong>(returnedId) == requestId;
                    const QString status = result.value(QStringLiteral("status")).toString();
                    const QJsonValue ok = result.value(QStringLiteral("ok"));
                    const bool terminal =
                        status == QStringLiteral("submitted") ||
                        status == QStringLiteral("failed");

                    code = resultCode(result, QString());
                    reason = result.value(QStringLiteral("reason")).toString().left(120);
                    const QString hash = result.value(QStringLiteral("txHash")).toString();

                    // Never associate another or unidentified request's hash
                    // with this execution attempt.
                    const bool exactHash=isHex64(hash)&&hash==hash.toLower();
                    if (correlated && exactHash)
                        txHash = hash;

                    if ((!id.isUndefined() || terminal) && !correlated) {
                        state = QStringLiteral("indeterminate");
                        code = QStringLiteral("execution_response_mismatch");
                        reason.clear();
                    } else if (status == QStringLiteral("submitted") && ok.isBool()) {
                        state = exactHash?QStringLiteral("submitted"):QStringLiteral("indeterminate");
                        if(!exactHash)code=QStringLiteral("execution_indeterminate");
                    } else if (status == QStringLiteral("failed") &&
                               ok == QJsonValue(false)) {
                        state = QStringLiteral("rejected");
                    } else if (result.contains(QStringLiteral("status")) ||
                               ok != QJsonValue(false)) {
                        // Anything else that is not a plain refusal is unknown.
                        state = QStringLiteral("indeterminate");
                        if (code.isEmpty())
                            code = QStringLiteral("execution_indeterminate");
                    } else {
                        // A refusal without a status: nothing was sent and the
                        // request is still Pending in the core.
                        state = QStringLiteral("refused");
                        if (code.isEmpty())
                            code = QStringLiteral("unknown_error");
                    }
                }

                if (state != QStringLiteral("refused")) {
                    m_sendAttemptedRequests.insert(attemptKey);
                    // The prepared request is no longer Pending; it cannot be
                    // confirmed again from this dialog.
                    if (generation == m_sendContextGeneration) {
                        m_sendPreparedForContext = false;
                        setSendPreparedJson(QString());
                    }
                }

                publishExecuteOutcome(attemptId, requestId, state, code, reason, txHash);

                if (generation == m_sendContextGeneration &&
                    storagePath() == expectedStorage &&
                    walletState() == QStringLiteral("open")) {
                    // Match program submission: publish the journal entry
                    // first, then one bounded read-only status poll, only
                    // when the exact submitted hash was recorded.
                    if(state==QStringLiteral("submitted")&&code!=QStringLiteral("persistence_failed"))
                        refreshWalletTransactionsAndPoll(requestId);
                    else refreshWalletTransactions();
                    refreshPendingWalletTransactions();
                }
            };

    if (isDryRunReviewedRoute(route))
        // Shielding and the private-sender routes prove inside LEZ Core,
        // which can take minutes.
        m_logos->field_wallet.wallet_execute_transactionAsyncResult(
            requestId, onExecuted, Timeout(20 * 60 * 1000));
    else
        m_logos->field_wallet.wallet_execute_transfer_approvedAsyncResult(
            requestId, approvedMaximum, onExecuted, Timeout(180000));
}

void FieldWalletBackend::resumePendingWalletSend(
    qulonglong requestId)
{
    if (m_autoSyncInFlight || m_autoSyncAwaitingStatus)
        return;
    if (sendBusy() || sendExecuteBusy() || sendReviewBusy() || sendCancelBusy())
        return;

    if (syncIncomplete()) {
        setSendError(QString());   // a new attempt: always a change for replicas
        setSendError(QStringLiteral(
            "Chain sync is incomplete for this wallet, so balances may be out of date. "
            "Restart Field Wallet and reopen the wallet to retry before sending."));
        return;
    }

    if (m_sendPreparedForContext) {
        QJsonObject previous;
        const QString key = storagePath() + QLatin1Char('#') + QString::number(requestId);
        // Save for later leaves the prepared draft in memory. Reopening the
        // very same unsent request must not require an account switch.
        if (!parseObject(sendPreparedJson(), previous) ||
            previous.value(QStringLiteral("requestId")).toString() != QString::number(requestId) ||
            m_sendAttemptedRequests.contains(key) || m_unresolvedReviews.contains(key)) {
            setSendError(QString());
            setSendError(QStringLiteral(
                "A transaction is already prepared for this account. "
                "Switch or refresh the account before preparing another."));
            return;
        }
    }

    if (walletState() != QStringLiteral("open") || walletBusy() ||
        walletSwitchBusy() || accountBusy() || !accountsLoaded() ||
        !isSendingAccountKind(accountKind()) || accountId().isEmpty()) {
        setSendError(QStringLiteral("Select an available software account."));
        return;
    }

    m_sendPreparedForContext = false; // discard the previous quote before rereading
    setSendError(QString());
    setSendPreparedJson(QString());
    setSendReviewError(QString());
    setSendFeeReviewJson(QString());
    setSendBusy(true);

    const quint64 generation = m_sendContextGeneration;
    const QString expectedStorage = storagePath();
    const QString expectedSender = accountId().toLower();

    // The saved request is re-read from the core and verified, never taken
    // from the list the UI shows.
    m_logos->field_wallet
        .wallet_get_transaction_statusAsyncResult(
            requestId,
            [this, requestId, generation, expectedStorage, expectedSender](
                logos::AsyncResult<QString> response) {
                if (generation != m_sendContextGeneration)
                    return;

                auto fail = [this](const QString& message) {
                    setSendPreparedJson(QString());
                    setSendError(message);
                    setSendBusy(false);
                };

                if (storagePath() != expectedStorage ||
                    accountId().toLower() != expectedSender ||
                    walletSwitchBusy()) {
                    fail(QStringLiteral("Wallet context changed."));
                    return;
                }

                QJsonObject status;
                if (!response.ok() || !parseObject(response.value, status) ||
                    !status.value(QStringLiteral("ok")).toBool()) {
                    fail(QStringLiteral("Could not verify the saved request."));
                    return;
                }

                const QJsonValue id = status.value(QStringLiteral("requestId"));
                const QString sender =
                    status.value(QStringLiteral("accountId")).toString().toLower();
                const QString recipient =
                    status.value(QStringLiteral("destinationAccountId")).toString().toLower();
                const QString amount =
                    status.value(QStringLiteral("amountLe16Hex")).toString().toLower();

                auto isLowerHex = [](const QString& text, int length) {
                    if (text.size() != length)
                        return false;
                    for (const QChar c : text) {
                        const ushort u = c.unicode();
                        if (!((u >= '0' && u <= '9') || (u >= 'a' && u <= 'f')))
                            return false;
                    }
                    return true;
                };

                const QString kind = status.value(QStringLiteral("kind")).toString();
                // A send to another user's private account names the
                // recipient by its nullifier key: no account of this wallet,
                // and Field Core still reports it as pending recipient receipt.
                const QJsonObject receipt =
                    status.value(QStringLiteral("recipientReceipt")).toObject();
                const QString fingerprint =
                    status.value(QStringLiteral("recipientKeysFingerprint")).toString();
                const bool foreignPrivate = isForeignPrivateRoute(kind);
                const bool foreignOk = foreignPrivate &&
                    kind == (accountKind() == QStringLiteral("private")
                        ? QStringLiteral("private_to_foreign_private_native_transfer")
                        : QStringLiteral("public_to_foreign_private_native_transfer")) &&
                    ownedAccountKind(accountsJson(), recipient).isEmpty() &&
                    walletForeignPrivateSendAvailable() &&
                    isLowerHex(fingerprint, 16) &&
                    receipt.value(QStringLiteral("receipt")).toString() ==
                        QStringLiteral("pending_recipient_receive");

                if (kind.isEmpty() ||
                    (foreignPrivate ? !foreignOk
                        : !sendRouteConsistent(kind, accountKind(), accountsJson(), sender, recipient)) ||
                    !id.isDouble() || id.toDouble() != static_cast<double>(requestId) ||
                    status.value(QStringLiteral("outcomeUnknown")).toBool() ||
                    sender != expectedSender || !isLowerHex(recipient, 64) ||
                    !isLowerHex(amount, 32) || amount == QString(32, QLatin1Char('0')) ||
                    status.value(QStringLiteral("signingSource")).toString() !=
                        QStringLiteral("software") ||
                    status.value(QStringLiteral("status")).toString() !=
                        QStringLiteral("pending")) {
                    fail(QStringLiteral("The saved request cannot be resumed."));
                    return;
                }

                QJsonObject verified;
                verified.insert(QStringLiteral("requestId"), QString::number(requestId));
                verified.insert(QStringLiteral("accountId"), sender);
                verified.insert(QStringLiteral("destinationAccountId"), recipient);
                verified.insert(QStringLiteral("amountLe16Hex"), amount);
                verified.insert(QStringLiteral("signingSource"), QStringLiteral("software"));
                verified.insert(QStringLiteral("status"), QStringLiteral("pending"));
                verified.insert(QStringLiteral("kind"), kind);
                verified.insert(QStringLiteral("resumed"), true);
                // Attribution is display-only. Never treat this as a new app
                // proposal/adoption or as execution authority.
                const auto sourceId = status.value(QStringLiteral("adoptedSourceRequestId"));
                if (sourceId.isDouble() && sourceId.toDouble() >= 1 &&
                    sourceId.toDouble() <= 9007199254740991.0 &&
                    static_cast<double>(static_cast<qulonglong>(sourceId.toDouble())) == sourceId.toDouble()) {
                    verified.insert(QStringLiteral("adoptedSourceRequestId"),
                                    QString::number(static_cast<qulonglong>(sourceId.toDouble())));
                    verified.insert(QStringLiteral("adoptedSourceApp"),
                                    status.value(QStringLiteral("adoptedSourceApp")).toString());
                    verified.insert(QStringLiteral("adoptedSourceInstance"),
                                    status.value(QStringLiteral("adoptedSourceInstance")).toString());
                }

                if (foreignPrivate) {
                    verified.insert(QStringLiteral("recipientReceipt"), receipt);
                    verified.insert(QStringLiteral("recipientKeysFingerprint"), fingerprint);
                }

                // The journal shows it Pending: any earlier unanswered
                // preview of it provably sent nothing.
                m_unresolvedReviews.remove(
                    expectedStorage + QLatin1Char('#') + QString::number(requestId));

                m_sendPreparedForContext = true;
                setSendPreparedJson(QString::fromUtf8(
                    QJsonDocument(verified).toJson(QJsonDocument::Compact)));
                setSendError(QString());
                setSendBusy(false);
            },
            Timeout(30000));
}

namespace {

bool isHex64(const QString& value)
{
    if (value.size() != 64)
        return false;
    for (const QChar c : value) {
        const ushort u = c.unicode();
        if (!((u >= '0' && u <= '9') || (u >= 'a' && u <= 'f') || (u >= 'A' && u <= 'F')))
            return false;
    }
    return true;
}

bool associatedTerms(const QJsonObject& r,const QString& owner,const QString& program);

// Validated copy of wallet_list_transactions, or an empty optional if any
// entry is malformed (nothing is shown partially).
std::optional<QJsonArray> verifiedWalletTransactions(const QJsonArray& requests)
{
    static const QStringList kOutcomes = {
        QStringLiteral("pending"), QStringLiteral("executing"),
        QStringLiteral("submitted"), QStringLiteral("included"),
        QStringLiteral("applied"), QStringLiteral("reverted"), QStringLiteral("failed"), QStringLiteral("rejected"),
        QStringLiteral("indeterminate")};

    QJsonArray out;
    for (const QJsonValue& value : requests) {
        const QJsonObject r = value.toObject();
        const QJsonValue id = r.value(QStringLiteral("requestId"));
        const QString outcome = r.value(QStringLiteral("outcome")).toString();
        const QString hash = r.value(QStringLiteral("txHash")).toString();
        const QString amount = r.value(QStringLiteral("amountLe16Hex")).toString();
        const bool program = r.value(QStringLiteral("kind")) == QStringLiteral("public_program_call_review");
        const QString destination = r.value(QStringLiteral("destinationAccountId")).toString();
        const QString module = r.value(QStringLiteral("moduleName")).toString();
        const QString programId = r.value(QStringLiteral("programId")).toString();
        // Program calls are not transfers; empty destination/amount is real,
        // not a fabricated self-transfer. Limit the displayed module name.
        if(program && (!r.value("destinationAccountId").isString()||!destination.isEmpty()||
            !r.value("amountLe16Hex").isString()||!amount.isEmpty()||
            !r.value("moduleName").isString()||module.isEmpty()||module.size()>128||
            !isHex64(programId)))return std::nullopt;

        if (!value.isObject() || !id.isDouble() || id.toDouble() < 1 ||
            !kOutcomes.contains(outcome) ||
            !isHex64(r.value(QStringLiteral("accountId")).toString()) ||
            (!program && (!isHex64(destination) || amount.size() != 32)) ||
            !r.value(QStringLiteral("txHash")).isString() ||
            (!hash.isEmpty() && !isHex64(hash)) ||
            !r.value(QStringLiteral("pollable")).isBool() ||
            (r.value(QStringLiteral("pollable")).toBool() && hash.isEmpty()))
            return std::nullopt;

        QJsonObject shown;
        shown.insert(QStringLiteral("requestId"), QString::number(static_cast<qulonglong>(id.toDouble())));
        shown.insert(QStringLiteral("outcome"), outcome);
        shown.insert(QStringLiteral("accountId"), r.value(QStringLiteral("accountId")).toString().toLower());
        shown.insert(QStringLiteral("destinationAccountId"),
                     r.value(QStringLiteral("destinationAccountId")).toString().toLower());
        shown.insert(QStringLiteral("amountLe16Hex"), amount.toLower());
        shown.insert(QStringLiteral("txHash"), hash.toLower());
        shown.insert(QStringLiteral("pollable"), r.value(QStringLiteral("pollable")).toBool());
        shown.insert(QStringLiteral("feeReviewed"), r.value(QStringLiteral("feeReviewed")).toBool());
        if(program) {
            shown.insert(QStringLiteral("moduleName"),module);
            shown.insert(QStringLiteral("programId"),programId.toLower());
            if (r.contains("tokenAction")) {
                const auto action = r.value("tokenAction").toString();
                const auto actor = r.value("tokenActor").toString();
                const auto definition = r.value("tokenDefinition").toString();
                const auto units = r.value("tokenAmountLe16").toString();
                const auto route=r.value("tokenRoute").toString();
                const bool link=route=="private_token_receive_link_v1";
                if(link&&(programId!="d7938095a321baf0b3acfd5837434c0694e32afeb3a948f1725fe3215997d6c9"||
                   module!="Field Wallet"||action!="token_initialize"||!units.isEmpty()||
                   actor==r.value("accountId")||actor==definition||actor==programId))return std::nullopt;
                if (!isHex64(actor) || !isHex64(definition) ||
                    !((action == "token_initialize" && (actor == definition || (link && actor!=r.value("accountId"))) && units.isEmpty()) ||
                      (action == "token_transfer" && units.size() == 32 && isHex64(units + units))))
                    return std::nullopt;
                for (const auto key : {"tokenAction","tokenActor","tokenDefinition","tokenAmountLe16"})
                    shown.insert(key,r.value(key));
                if(!route.isEmpty())shown.insert("tokenRoute",route);
                if(r.value("tokenRoute")=="public_associated_to_owned_private_token_v1" ||
                   r.value("tokenRoute")=="public_associated_to_foreign_private_token_v1"){
                    const bool foreign=r.value("tokenRoute")=="public_associated_to_foreign_private_token_v1";
                    if(action!="token_transfer"||r.value("sourceKind")!="associated"||
                       programId!="b1299858809b9be2983f9bb716da31c376bcc5057fb3b6ff22a30ea6e79a5541"||
                       !isHex64(r.value("sourceHolding").toString())||r.value("sourceHolding")==r.value("accountId")||
                       r.value("sourceHolding")==actor||r.value("destinationHolding")!=actor||
                       r.value("tokenPrivateRecipient")!=actor||r.value("destinationInput")!=actor||
                       r.value("destinationKind")!=(foreign?"foreign_private":"owned_private")||
                       r.value("destinationOwner")!=""||r.value("ataImageBound")!=false||
                       r.value("tokenImageBound")!=!foreign||r.value("asyncDeliveryRisk")!=foreign||
                       r.value("deliveryMode")!=(foreign?"clear":"atomic"))return std::nullopt;
                    for(const auto* key:{"tokenRoute","sourceKind","destinationKind","sourceHolding","destinationHolding","destinationOwner","destinationInput","asyncDeliveryRisk","deliveryMode"})
                        shown.insert(key,r.value(key));
                }
                if(r.value("tokenRoute")=="public_associated_token_v1"){
                    auto terms=r;
                    terms.insert("associatedOperation",action=="token_initialize"?"initialize":"transfer");
                    terms.insert("tokenProgramId","d7938095a321baf0b3acfd5837434c0694e32afeb3a948f1725fe3215997d6c9");
                    terms.insert("ataProgramId","b1299858809b9be2983f9bb716da31c376bcc5057fb3b6ff22a30ea6e79a5541");
                    if(r.value("destinationHolding")!=actor||!associatedTerms(terms,r.value("accountId").toString(),programId))
                        return std::nullopt;
                    for(const auto* key:{"tokenRoute","sourceKind","destinationKind","sourceHolding","destinationHolding","destinationOwner","destinationInput"})
                        shown.insert(key,r.value(key));
                }

            }
        }
        // New outcomes require positive, hash-matched execution evidence.
        if (outcome==QStringLiteral("applied") || outcome==QStringLiteral("reverted")) {
            const auto rv=r.value(QStringLiteral("executionReceipt"));
            const auto receipt=rv.toObject();
            const auto decimal=[](const QJsonValue& v){
                if(!v.isString())return false;
                const auto x=v.toString();
                const QString maximum=QStringLiteral("340282366920938463463374607431768211455");
                if(x.isEmpty()||x.size()>maximum.size()||(x.size()>1&&x[0]=='0'))return false;
                for(const auto c:x)if(c<'0'||c>'9')return false;
                return x.size()<maximum.size()||x<=maximum;
            };
            if(!rv.isObject()||hash.isEmpty()||receipt.value(QStringLiteral("hash")).toString()!=hash||
               receipt.value(QStringLiteral("format")).toString()!=QStringLiteral("field-sequencer-receipt/1")||
               receipt.value(QStringLiteral("status")).toString()!=QStringLiteral("found")||
               !receipt.value(QStringLiteral("success")).isBool()||
               receipt.value(QStringLiteral("success")).toBool()!=(outcome==QStringLiteral("applied"))||
               !decimal(receipt.value(QStringLiteral("charged")))||!decimal(receipt.value(QStringLiteral("refund")))||
               r.value(QStringLiteral("pollable")).toBool())return std::nullopt;
            if(isHex64(receipt.value("zone").toString()))shown.insert("receiptZone",receipt.value("zone"));
            bool blockOk=false;
            const auto block=receipt.value("block").toString();
            const auto height=block.toULongLong(&blockOk);
            if(blockOk&&height&&QString::number(height)==block) shown.insert("receiptBlock",block);
            shown.insert(QStringLiteral("actualFee"),receipt.value(QStringLiteral("charged")));
            shown.insert(QStringLiteral("reportedRefund"),receipt.value(QStringLiteral("refund")));
            appendGasUsed(shown,receipt);
        }

        const QJsonValue phase = r.value(QStringLiteral("initialFeeCheckUnverified"));
        if (!phase.isUndefined() && (!phase.isBool() ||
            (phase.toBool() && (outcome != QStringLiteral("indeterminate") || !hash.isEmpty()))))
            return std::nullopt;
        shown.insert(QStringLiteral("initialFeeCheckUnverified"), phase.toBool());
        static const QStringList kPreviewRecoveryBlockers={
            QStringLiteral("preview_scope_unverified"),QStringLiteral("preview_quarantine"),
            QStringLiteral("preview_phase_unverified"),QStringLiteral("preview_result_unverified"),
            QStringLiteral("preview_attempt_unverified"),QStringLiteral("preview_recovery_pending")};
        const auto previewBlocker=r.value(QStringLiteral("previewRecoveryBlocker")).toString();
        if(phase.toBool()&&kPreviewRecoveryBlockers.contains(previewBlocker))
            shown.insert(QStringLiteral("previewRecoveryBlocker"),previewBlocker);
        const QJsonValue payer = r.value(QStringLiteral("feePayer"));
        if (!payer.isUndefined()) {
            const QString text = payer.toString();
            if (!payer.isString()) {
                shown.insert(QStringLiteral("feePayerScopeUnknown"), true);
            } else if (!text.isEmpty()) {
                auto canonical = isHex64(text) ? std::optional<QString>(text.toLower())
                    : field_wallet_ui::accountIdHexFromBase58(text);
                if (canonical)
                    shown.insert(QStringLiteral("feePayerId"), *canonical);
                else
                    shown.insert(QStringLiteral("feePayerScopeUnknown"), true);
            }
        }
        // Route and recipient side (absent on older cores). A present but
        // malformed recipient receipt fails the whole history; a foreign
        // private credit is never reported as confirmable by the sender.
        const QJsonValue kind = r.value(QStringLiteral("kind"));
        if (!kind.isUndefined()) {
            if (!kind.isString() || kind.toString().size() > 64)
                return std::nullopt;
            shown.insert(QStringLiteral("kind"), kind.toString());
        }
        const QJsonValue receiptValue = r.value(QStringLiteral("recipientReceipt"));
        if (!receiptValue.isUndefined()) {
            static const QStringList kReceipts = {
                QStringLiteral("pending_recipient_receive"), QStringLiteral("public_recipient"),
                QStringLiteral("owned"), QStringLiteral("none")};
            const QJsonObject receipt = receiptValue.toObject();
            const QString state = receipt.value(QStringLiteral("receipt")).toString();
            const bool pending = state == QStringLiteral("pending_recipient_receive");
            if (!receiptValue.isObject() || !kReceipts.contains(state) ||
                !receipt.value(QStringLiteral("senderCanConfirmCredit")).isBool() ||
                !receipt.value(QStringLiteral("recipientActionRequired")).isBool() ||
                receipt.value(QStringLiteral("recipientActionRequired")).toBool() != pending ||
                (pending && receipt.value(QStringLiteral("senderCanConfirmCredit")).toBool()))
                return std::nullopt;
            shown.insert(QStringLiteral("recipientReceipt"), QJsonObject{
                {QStringLiteral("receipt"), state},
                {QStringLiteral("recipientActionRequired"), pending},
                {QStringLiteral("senderCanConfirmCredit"),
                 receipt.value(QStringLiteral("senderCanConfirmCredit")).toBool()}});
        }
        out.append(shown);
    }
    return out;
}

// Completed claim records are a separate wallet/zone-scoped journal from
// send requests. They are never pollable as send IDs.
bool validReceiptTokenIdentity(const QJsonObject& r)
{
    return r.value("tokenProgram")==QJsonValue("d7938095a321baf0b3acfd5837434c0694e32afeb3a948f1725fe3215997d6c9") &&
        isHex64(r.value("tokenDefinition").toString()) && r.value("tokenDefinition")!=QJsonValue(QString(64,'0'));
}
bool validReceiptTokenTrust(const QJsonObject& r)
{
    if(!validReceiptTokenIdentity(r)||!isHex64(r.value("publicationCommitment").toString()))return false;
    const auto t=r.value("tokenTrust").toObject();
    QJsonObject registry{{"claimVerified",false},{"liveImage",t.value("image")},{"status",t.value("registryStatus")}};
    if(t.value("mutable")==QJsonValue(true)) {
        registry.insert("loaderImmutable",false);registry.insert("claim",QJsonValue(QJsonValue::Null));
    }else{
        registry.insert("loaderImmutable",true);
        registry.insert("claim",QJsonObject{{"idl",QJsonObject{{"sha256",t.value("idlSha256")},{"size",t.value("idlSize")}}}});
    }
    // The trusted Core reply supplies the actual observation; the locally
    // constructed object only validates consistency, never claims registry provenance.
    return canonicalTokenTrust(t,registry,QStringLiteral("52a0e23142834d7fd34215a14622015982d3c0b2e5c0252a74addf9bb6671bcb"),
        r.value("tokenProgram").toString());
}
std::optional<QJsonArray> verifiedPrivateReceiptActivity(const QJsonValue& value)
{
    if (value.isUndefined()) return QJsonArray{};
    if (!value.isArray()) return std::nullopt;
    QJsonArray out;
    QSet<QString> positions, hashes;
    const auto decimal=[](const QJsonValue& v) {
        if (!v.isString()) return false;
        const auto x=v.toString();
        const QString max=QStringLiteral("340282366920938463463374607431768211455");
        if(x.isEmpty()||x.size()>max.size()||(x.size()>1&&x[0]=='0')) return false;
        for(const auto c:x) if(c<'0'||c>'9') return false;
        return x.size()<max.size()||x<=max;
    };
    for (const auto& v:value.toArray()) {
        if(!v.isObject()) return std::nullopt;
        const auto r=v.toObject();
        const auto position=r.value("position").toString(), hash=r.value("txHash").toString();
        const auto recipient=r.value("receivingAccount").toString(), payer=r.value("payerId").toString();
        const auto status=r.value("status").toString();
        const auto kind=r.value("creditKind").toString("payment");
        if(kind!="payment"&&kind!="fee_refund"&&(kind!="token"||!validReceiptTokenIdentity(r)))return std::nullopt;
        const bool submitted=status=="submitted";
        bool posOk=false; const auto pos=position.toULongLong(&posOk);
        if(!posOk||QString::number(pos)!=position||positions.contains(position)||hashes.contains(hash)
           ||!isHex64(hash)||hash!=hash.toLower()||!isHex64(recipient)||!isHex64(payer)||
           (!submitted&&status!="included"&&status!="reverted")||
           !decimal(r.value("amountBaseUnits"))||r.value("amountBaseUnits")=="0"||
           (submitted?(!r.value("actualFee").isString()||!r.value("actualFee").toString().isEmpty()||
                       !r.value("reportedRefund").isString()||!r.value("reportedRefund").toString().isEmpty()||r.contains("executionReceipt")):
                      (!decimal(r.value("actualFee"))||!decimal(r.value("reportedRefund"))))) return std::nullopt;
        positions.insert(position); hashes.insert(hash);
        QJsonObject shown{{"requestId","receipt:"+position},{"kind","private_receipt"},
            {"outcome",submitted?"submitted":status=="included"?"applied":"reverted"},{"accountId",recipient.toLower()},
            {"destinationAccountId",recipient.toLower()},{"feePayerId",payer.toLower()},
            {"amountBaseUnits",r.value("amountBaseUnits")},{"txHash",hash},{"pollable",false},
            {"receiptPollable",submitted},{"receiptPosition",position},{"creditKind",kind}};
        // Never imply a charged fee or gas for a pending claim. The payer
        // and recipient views share the one exact position/hash identity.
        if(!submitted){shown.insert("actualFee",r.value("actualFee"));shown.insert("reportedRefund",r.value("reportedRefund"));}
        if(kind=="token"){
            shown.insert("tokenDefinition",r.value("tokenDefinition"));
            shown.insert("tokenProgram",r.value("tokenProgram"));
        }
        const auto receipt=r.value("executionReceipt").toObject();
        bool blockOk=false;
        const auto block=receipt.value("block").toString();
        const auto height=block.toULongLong(&blockOk);
        if(blockOk&&height&&QString::number(height)==block&&receipt.value("hash")==hash&&
           receipt.value("status")==QStringLiteral("found")&&
           receipt.value("success")==QJsonValue(status=="included")) shown.insert("receiptBlock",block);
        appendGasUsed(shown,receipt);
        out.append(shown);
    }
    return out;
}

} // namespace

void FieldWalletBackend::inspectWalletHistory(QString attempt)
{
    if (m_autoSyncInFlight || m_autoSyncAwaitingStatus)
        return;
    if (attempt.isEmpty() || attempt.size() > 64 || walletState() != QStringLiteral("open"))
        return;

    const quint64 generation = m_dashboardContextGeneration;
    m_logos->field_wallet.wallet_list_transactionsAsyncResult(
        [this, generation, attempt](logos::AsyncResult<QString> outcome) {
            if (generation != m_dashboardContextGeneration || walletState() != QStringLiteral("open"))
                return;

            QJsonObject result;
            const bool readable = outcome.ok() &&
                parseLogged("inspect_wallet_history", outcome.value, result) &&
                result.value(QStringLiteral("ok")).isBool() &&
                result.value(QStringLiteral("ok")).toBool() &&
                result.value(QStringLiteral("requests")).isArray();
            const auto verified = readable
                ? verifiedWalletTransactions(result.value(QStringLiteral("requests")).toArray())
                : std::nullopt;
            QJsonObject snapshot{{QStringLiteral("attempt"), attempt},
                                 {QStringLiteral("ok"), verified.has_value()}};
            if (verified)
                snapshot.insert(QStringLiteral("requests"), *verified);
            setWalletHistoryInspection(QString::fromUtf8(
                QJsonDocument(snapshot).toJson(QJsonDocument::Compact)));
        },
        Timeout(30000));
}

namespace {

// Older pinned/generated SDKs remain buildable and fail closed.
template<class Core, class Callback>
bool requestRemoteActivity(
    Core& core, const QString* first,
    bool rescan, Callback callback)
{
    if constexpr (requires {
        core.wallet_list_activityAsyncResult(
            callback, Timeout(30000));
        core.wallet_sync_activityAsyncResult(
            QString{}, callback, Timeout(180000));
    }) {
        if (first) {
            if (rescan) {
                if constexpr (requires {
                    core.wallet_rescan_activity_batchAsyncResult(
                        QString{}, QString{}, callback, Timeout(180000));
                }) {
                    core.wallet_rescan_activity_batchAsyncResult(
                        *first, QStringLiteral("32"),
                        callback, Timeout(180000));

                    return true;
                }

                return false;
            }

            if constexpr (requires {
                core.wallet_sync_activity_batchAsyncResult(
                    QString{}, QString{}, callback, Timeout(180000));
            }) {
                core.wallet_sync_activity_batchAsyncResult(
                    *first, QStringLiteral("32"),
                    callback, Timeout(180000));
            } else {
                core.wallet_sync_activityAsyncResult(
                    *first, callback, Timeout(180000));
            }
        } else {
            core.wallet_list_activityAsyncResult(
                callback, Timeout(30000));
        }

        return true;
    }

    return false;
}

} // namespace

void FieldWalletBackend::clearRemoteActivity()
{
    setRemoteActivityJson(QString());
    setRemoteActivityError(QString());
    setRemoteActivitySyncStatus(QString());
    setRemoteActivityBusy(false);
}

void FieldWalletBackend::refreshRemoteActivity()
{
    if (m_autoSyncInFlight || m_autoSyncAwaitingStatus)
        return;
    if (remoteActivityBusy())
        return;

    const quint64 generation = m_dashboardContextGeneration;

    setRemoteActivityBusy(true);

    const bool dispatched = requestRemoteActivity(
        m_logos->field_wallet, nullptr, false,
        [this, generation](logos::AsyncResult<QString> reply) {
            if (generation != m_dashboardContextGeneration)
                return;

            setRemoteActivityBusy(false);

            const auto result = reply.ok()
                ? field_activity_ui::validatedView(reply.value)
                : std::nullopt;

            if (!result) {
                setRemoteActivityJson(QString());
                setRemoteActivityError(QStringLiteral(
                    "Network Activity unavailable."));
                return;
            }

            setRemoteActivityError(QString());

            setRemoteActivityJson(QString::fromUtf8(
                QJsonDocument(*result).toJson(
                    QJsonDocument::Compact)));
        });

    if (!dispatched) {
        setRemoteActivityBusy(false);
        setRemoteActivityJson(QString());
        setRemoteActivityError(QStringLiteral(
            "Network discovery requires a newer LEZ SDK."));
    }
}

void FieldWalletBackend::syncRemoteActivity(QString firstBlock)
{
    syncRemoteActivityImpl(firstBlock, false);
}

void FieldWalletBackend::rescanRemoteActivity(QString firstBlock)
{
    syncRemoteActivityImpl(firstBlock, true);
}

void FieldWalletBackend::syncRemoteActivityImpl(
    QString firstBlock, bool rescan)
{
    if (m_autoSyncInFlight || m_autoSyncAwaitingStatus)
        return;
    if (remoteActivityBusy())
        return;

    if (!field_activity_ui::u64(QJsonValue(firstBlock)) ||
        firstBlock == QStringLiteral("0")) {
        setRemoteActivitySyncStatus(QStringLiteral(
            "Enter a valid starting block."));
        return;
    }

    const quint64 generation = m_dashboardContextGeneration;

    setRemoteActivityBusy(true);
    setRemoteActivitySyncStatus(QStringLiteral("Synchronizing network history..."));

    const bool dispatched = requestRemoteActivity(
        m_logos->field_wallet, &firstBlock, rescan,
        [this, generation, firstBlock, rescan](logos::AsyncResult<QString> reply) {
            if (generation != m_dashboardContextGeneration)
                return;

            setRemoteActivityBusy(false);

            QJsonObject result;

            if (reply.ok() && reply.value.size() <= 65536)
                result = QJsonDocument::fromJson(
                    reply.value.toUtf8()).object();

            if (field_activity_ui::validatedSyncReport(
                    result, firstBlock) &&
                (!rescan ||
                    (result.value("rescan") == QJsonValue(true) &&
                     result.value("rescanPending").isBool()))) {

                setRemoteActivitySyncStatus(
                    (rescan
                        ? (result.value("rescanPending").toBool()
                            ? QStringLiteral("Staged rescan through block ")
                            : QStringLiteral("Rescan promoted through block "))
                        : QStringLiteral("Scanned through block ")) +
                    result.value("scannedThrough").toString());

            } else if (result.value("code") ==
                       "activity_rescan_required") {

                setRemoteActivitySyncStatus(QStringLiteral(
                    "Account or network context changed. Rescan required."));

            } else if (result.value("code") ==
                       "activity_chain_discontinuity") {

                setRemoteActivitySyncStatus(QStringLiteral(
                    "Chain continuity check failed."));

            } else {
                setRemoteActivitySyncStatus(QStringLiteral(
                    "Synchronization not confirmed. Refresh to check saved coverage."));
            }

            // Also reload after failure: a durable write may have
            // published before its acknowledgement failed.
            refreshRemoteActivity();
        });

    if (!dispatched) {
        setRemoteActivityBusy(false);
        setRemoteActivitySyncStatus(QStringLiteral(
            "Network discovery unavailable in this SDK."));
    }
}

namespace {
// A typed transfer may target a raw ATA PDA rather than an owner account.
// Resolve only exact canonical PDAs of already-known owned public accounts.
// This is presentation-only, does not claim a recipient balance or alter
// the reviewed raw destination, and is never used to sign or send.
void attributeOwnedAssociatedRecipients(QJsonArray& entries,const QJsonArray& accounts,
                                        const QJsonObject& zone)
{
    const QString tokenProgram="d7938095a321baf0b3acfd5837434c0694e32afeb3a948f1725fe3215997d6c9";
    const QString ataProgram="b1299858809b9be2983f9bb716da31c376bcc5057fb3b6ff22a30ea6e79a5541";
    if(zone.value("zoneId")!=QJsonValue("52a0e23142834d7fd34215a14622015982d3c0b2e5c0252a74addf9bb6671bcb")
        ||zone.value("pendingReopen")!=QJsonValue(false))return;
    const auto sha=[](const QByteArray& b){return QCryptographicHash::hash(b,QCryptographicHash::Sha256);};
    const auto bytes=[](const QString& h){return QByteArray::fromHex(h.toLatin1());};
    QByteArray domain("/LEE/v0.2/AccountId/PDA/");
    domain.append(QByteArray(32-domain.size(), '\0'));
    for(int i=0;i<entries.size();++i){
        auto e=entries.at(i).toObject();
        const auto route=e.value("tokenRoute").toString(), program=e.value("programId").toString();
        if(e.value("tokenAction")!=QJsonValue("token_transfer")||
            !((route=="private_to_public_token_v1"&&program==tokenProgram)||
              (route=="public_associated_token_v1"&&(program==tokenProgram||program==ataProgram))))
            continue;
        const auto definition=e.value("tokenDefinition").toString(),target=e.value("tokenActor").toString();
        if(!isHex64(definition)||!isHex64(target)||!e.value("destinationOwner").toString().isEmpty())continue;
        QString matched;
        for(const auto& item:accounts){
            const auto account=item.toObject();
            const auto owner=account.value("accountId").toString();
            if(account.value("accountKind")!=QJsonValue("public")||!isHex64(owner))continue;
            const auto seed=sha(bytes(tokenProgram)+bytes(owner)+bytes(definition));
            const auto pda=QString::fromLatin1(sha(domain+bytes(ataProgram)+seed).toHex());
            if(pda==target){
                if(!matched.isEmpty()&&matched!=owner){matched.clear();break;}
                matched=owner;
            }
        }
        if(!matched.isEmpty()){
            e.insert("activityAssociatedOwner",matched);
            entries.replace(i,e);
        }
    }
}
}
void FieldWalletBackend::refreshWalletTransactions()
{
    refreshWalletTransactionsAndPoll(0);
}

void FieldWalletBackend::refreshWalletTransactionsAndPoll(qulonglong autoPollId)
{
    const auto series=++m_historyRefreshGeneration;
    setWalletActivityLoaded(false);
    setWalletTransactionsError(QString());
    refreshWalletTransactionsAttempt(m_dashboardContextGeneration,series,0,autoPollId);
}

void FieldWalletBackend::refreshWalletTransactionsAttempt(
    quint64 generation, quint64 series, unsigned retry, qulonglong autoPollId)
{
    const auto current=[this,generation,series]{
        return generation==m_dashboardContextGeneration&&series==m_historyRefreshGeneration;
    };
    if(!current())return;
    const auto finish=[this,current,autoPollId]{
        if(!current())return;
        setWalletActivityLoaded(true);
        // Never race receipt polling against the journal read. The exact
        // submitted request is visible before the one automatic status poll.
        if(autoPollId)pollWalletTransaction(autoPollId);
        else if(!m_privateEntryPending&&!m_autoSyncInFlight&&!m_autoSyncAwaitingStatus) refreshRemoteActivity();
    };
    const auto retryBusy=[this,current,generation,series,retry,autoPollId]{
        if(!current()||retry>=6)return false;
        const int delay=qMin(4000,250<<retry);
        QTimer::singleShot(delay,this,[this,generation,series,retry,autoPollId]{
            refreshWalletTransactionsAttempt(generation,series,retry+1,autoPollId);
        });
        return true;
    };
    if(m_privateEntryPending||m_autoSyncInFlight||m_autoSyncAwaitingStatus){
        if(!retryBusy()){
            setWalletTransactionsError(QStringLiteral("Activity refresh is waiting for wallet sync. Showing last recorded activity."));
            finish();
        }
        return;
    }

    m_logos
        ->field_wallet
        .wallet_list_transactionsAsyncResult(
            [this, current, finish, retryBusy](logos::AsyncResult<QString> outcome) {
                if (!current())
                    return;

                QJsonObject result;
                const bool readable=outcome.ok()&&parseLogged("list_transactions",outcome.value,result);
                if (!readable || !result.value(QStringLiteral("ok")).toBool()) {
                    const bool busy=readable&&result.value(QStringLiteral("code"))==QJsonValue("operation_in_progress");
                    if(busy&&retryBusy())return;
                    setWalletTransactionsError(busy
                        ? QStringLiteral("Activity refresh delayed. Showing last recorded activity.")
                        : QStringLiteral("Transaction history unavailable."));
                    finish();
                    return;
                }

                const auto verified = verifiedWalletTransactions(
                    result.value(QStringLiteral("requests")).toArray());

                // Safety signals: absent on older cores (treated as clear);
                // present but malformed fails toward the warning.
                const QJsonValue unsafeValue =
                    result.value(QStringLiteral("executionUnsafe"));
                const QJsonValue unmatchedValue =
                    result.value(QStringLiteral("unmatchedQuarantine"));
                const bool unsafeOk =
                    unsafeValue.isUndefined() || unsafeValue.isBool();
                const bool unmatchedOk =
                    unmatchedValue.isUndefined() ||
                    (unmatchedValue.isDouble() && unmatchedValue.toDouble() >= 0 &&
                     unmatchedValue.toDouble() == static_cast<double>(unmatchedValue.toInt()));

                setWalletExecutionUnsafe(!unsafeOk || unsafeValue.toBool());
                setWalletUnmatchedQuarantine(unmatchedOk ? unmatchedValue.toInt() : 1);

                if (!verified.has_value() ||
                    !result.value(QStringLiteral("requests")).isArray() ||
                    !unsafeOk || !unmatchedOk) {
                    setWalletTransactionsJson(QStringLiteral("[]"));
                    setWalletTransactionsError(QStringLiteral(
                        "Transaction history failed verification."));
                    finish();
                    return;
                }

                auto shown=*verified;
                attributeOwnedAssociatedRecipients(shown,
                    QJsonDocument::fromJson(accountsJson().toUtf8()).array(),
                    QJsonDocument::fromJson(zoneBindingJson().toUtf8()).object());
                const auto receipts=verifiedPrivateReceiptActivity(result.value("privateReceiptActivity"));
                if(receipts) for(const auto& entry:*receipts) shown.append(entry);
                setWalletTransactionsError(receipts ? QString() : QStringLiteral("Private receipt history failed verification."));
                setWalletTransactionsJson(QString::fromUtf8(
                    QJsonDocument(shown).toJson(QJsonDocument::Compact)));
                if(!m_uncertainAssociatedRequest.isEmpty()&&!walletExecutionUnsafe()&&!walletUnmatchedQuarantine()){
                    for(const auto& value:*verified){
                        const auto row=value.toObject();
                        const auto id=row.value("requestId").toVariant().toString();
                        const auto status=row.value("outcome").toString();
                        if(id==m_uncertainAssociatedRequest&&row.value("tokenRoute")==QJsonValue("public_associated_to_foreign_private_token_v1")&&
                           QStringList{"submitted","included","applied","reverted","indeterminate","executing"}.contains(status)){
                            // A non-draft durable row prevents reopening the
                            // uncertain send; its Activity status is authoritative.
                            m_uncertainAssociatedRequest.clear();setApprovalStatusUncertain(false);break;
                        }
                    }
                }
                autoTrackCreatedHoldings(*verified);
                finish();
            },
            Timeout(30000));
}

void FieldWalletBackend::pollWalletTransaction(
    qulonglong requestId)
{
    if (m_autoSyncInFlight || m_autoSyncAwaitingStatus)
        return;
    if (walletPollBusy())
        return;

    setWalletPollBusy(true);
    const auto expectedStorage=storagePath();
    const auto generation=m_dashboardContextGeneration;

    // A bounded, one-shot observation. Absence or an unavailable receipt
    // never marks anything failed.
    m_logos
        ->field_wallet
        .wallet_poll_transactionAsyncResult(
            requestId,
            [this,expectedStorage,generation](logos::AsyncResult<QString> outcome) {
                setWalletPollBusy(false);
                if(expectedStorage!=storagePath()||generation!=m_dashboardContextGeneration)return;
                QJsonObject result;
                if (outcome.ok())
                    parseLogged("poll_transaction", outcome.value, result);
                // Receipt does not itself change any balance. Refresh the
                // selected account only through existing guarded operations.
                if(result.value(QStringLiteral("ok"))==QJsonValue(true)&&
                   result.value(QStringLiteral("receiptOutcome")).toString()==QStringLiteral("applied")) {
                    if(accountKind()==QStringLiteral("private"))scheduleAutoSync(1000);
                    else if(accountKind()==QStringLiteral("public")&&!m_foregroundActive)refreshAssets();
                }
                refreshWalletTransactions();
            },
            Timeout(300000));
}

namespace {

// The preview is shown to the user as the basis of a trust decision, so it
// is rejected whole unless every field has the expected shape.
std::optional<QJsonObject> verifiedZoneBindingPreview(const QJsonObject& r)
{
    static const QStringList kCodes = {
        QStringLiteral("zone_bindable"), QStringLiteral("zone_already_bound"),
        QStringLiteral("wallet_zone_conflict"), QStringLiteral("zone_pin_missing"),
        QStringLiteral("legacy_wallet_unsupported"),
        QStringLiteral("wallet_config_unreadable")};
    static const QStringList kWithPin = {
        QStringLiteral("zone_bindable"), QStringLiteral("zone_already_bound"),
        QStringLiteral("wallet_zone_conflict")};

    const QString code = r.value(QStringLiteral("code")).toString();
    if (!r.value(QStringLiteral("ok")).toBool() || !kCodes.contains(code) ||
        !r.value(QStringLiteral("pendingReopen")).isBool())
        return std::nullopt;

    QJsonObject shown;
    shown.insert(QStringLiteral("code"), code);
    shown.insert(QStringLiteral("pendingReopen"),
                 r.value(QStringLiteral("pendingReopen")).toBool());

    if (kWithPin.contains(code)) {
        for (const char* key : {"zoneId", "channelId", "genesisHash"}) {
            const QString value = r.value(QLatin1String(key)).toString();
            if (!isHex64(value) || value != value.toLower())
                return std::nullopt;
            shown.insert(QLatin1String(key), value);
        }
        for (const char* key : {"network", "sequencer", "source"}) {
            const QString value = r.value(QLatin1String(key)).toString();
            if (value.isEmpty() || value.size() > 512)
                return std::nullopt;
            shown.insert(QLatin1String(key), value);
        }
    }
    return shown;
}

} // namespace

namespace {

bool isLowerHex64(const QString& value)
{
    if (value.size() != 64)
        return false;
    for (const QChar c : value) {
        const ushort u = c.unicode();
        if (!((u >= '0' && u <= '9') || (u >= 'a' && u <= 'f')))
            return false;
    }
    return true;
}

bool isCanonicalU128(const QString& value)
{
    static const QString kMax = QStringLiteral("340282366920938463463374607431768211455");
    if (value.isEmpty() || value.size() > kMax.size())
        return false;
    for (const QChar c : value) {
        if (c < QLatin1Char('0') || c > QLatin1Char('9'))
            return false;
    }
    if (value.size() > 1 && value.at(0) == QLatin1Char('0'))
        return false;
    return value.size() < kMax.size() || value <= kMax;
}

bool isReceiveCode(const QString& code)
{
    if (code.isEmpty() || code.size() > 64)
        return false;
    for (const QChar c : code) {
        if (!((c >= QLatin1Char('a') && c <= QLatin1Char('z')) || c == QLatin1Char('_')))
            return false;
    }
    return true;
}

// The core's receive details, accepted whole only if they name the requested
// account and a verified zone and are internally consistent; the initial key
// is kept only if it derives the account here too. Anything else: nullopt.
std::optional<QJsonObject> verifiedReceiveDetails(
    const QJsonObject& r, const QString& accountId)
{
    if (!r.value(QStringLiteral("ok")).toBool() ||
        r.value(QStringLiteral("accountId")).toString() != accountId ||
        !r.value(QStringLiteral("exists")).isBool())
        return std::nullopt;

    const QString state = r.value(QStringLiteral("state")).toString();
    const QString zone = r.value(QStringLiteral("zoneId")).toString();
    const bool exists = r.value(QStringLiteral("exists")).toBool();
    const QString code = r.value(QStringLiteral("code")).toString();
    const bool hasBalance = r.contains(QStringLiteral("balance"));
    const QString balance = r.value(QStringLiteral("balance")).toString();

    if (hasBalance && !isCanonicalU128(balance))
        return std::nullopt;
    if (!code.isEmpty() && !isReceiveCode(code))
        return std::nullopt;
    if (!zone.isEmpty() && !isLowerHex64(zone))
        return std::nullopt;

    QJsonObject shown{{QStringLiteral("accountId"), accountId}};
    if (zone.isEmpty()) {
        // Without a verified zone nothing about the account is shown.
        shown.insert(QStringLiteral("state"), QStringLiteral("unknown"));
        shown.insert(QStringLiteral("code"), QStringLiteral("zone_unverified"));
        return shown;
    }
    if (state == QStringLiteral("funded")) {
        if (!exists || !hasBalance || balance == QStringLiteral("0") || !code.isEmpty())
            return std::nullopt;
    } else if (state == QStringLiteral("known_zero")) {
        if (!exists || balance != QStringLiteral("0") || !code.isEmpty())
            return std::nullopt;
    } else if (state == QStringLiteral("unknown")) {
        if (code.isEmpty())
            return std::nullopt;
    } else {
        return std::nullopt;
    }

    shown.insert(QStringLiteral("state"), state);
    shown.insert(QStringLiteral("zoneId"), zone);
    shown.insert(QStringLiteral("exists"), exists);
    if (state != QStringLiteral("unknown"))
        shown.insert(QStringLiteral("balance"), balance);
    if (!code.isEmpty())
        shown.insert(QStringLiteral("code"), code);

    const QString key = r.value(QStringLiteral("initialKey")).toString();
    if (!key.isEmpty() && field_wallet_ui::initialKeyDerivesAccount(key, accountId) &&
        r.value(QStringLiteral("keyType")).toString() == QStringLiteral("schnorr"))
        shown.insert(QStringLiteral("initialKey"), key);
    else
        shown.insert(QStringLiteral("keyCode"), key.isEmpty()
            ? QStringLiteral("initial_key_unavailable") : QStringLiteral("initial_key_unverified"));
    return shown;
}

} // namespace

void FieldWalletBackend::clearReceiveDetails()
{
    ++m_receiveGeneration;
    setReceiveDetailsJson(QString());
}

void FieldWalletBackend::publishReceiveUnavailable(
    const QString& accountId, const QString& code)
{
    setReceiveDetailsJson(QString::fromUtf8(QJsonDocument(QJsonObject{
        {QStringLiteral("accountId"), accountId},
        {QStringLiteral("state"), QStringLiteral("unavailable")},
        {QStringLiteral("code"), code}}).toJson(QJsonDocument::Compact)));
}

// Read-only details for the Receive dialog. Published only for the latest
// request, while the same wallet is open and the same public account is
// selected; a late or mismatched reply is dropped or shown as unavailable,
// never as another account's details.
void FieldWalletBackend::refreshReceiveDetails(QString requestedAccountId)
{
    if (m_autoSyncInFlight || m_autoSyncAwaitingStatus)
        return;
    ++m_receiveGeneration;
    const quint64 generation = m_receiveGeneration;
    const quint64 context = m_sendContextGeneration;
    const QString id = requestedAccountId.trimmed().toLower();
    const QString storage = storagePath();

    if (!isLowerHex64(id) || walletState() != QStringLiteral("open") ||
        id != accountId().toLower()) {
        publishReceiveUnavailable(id, QStringLiteral("account_not_selected"));
        return;
    }
    if (accountKind() != QStringLiteral("public")) {
        publishReceiveUnavailable(id, QStringLiteral("account_not_public"));
        return;
    }

    setReceiveDetailsJson(QString::fromUtf8(QJsonDocument(QJsonObject{
        {QStringLiteral("accountId"), id},
        {QStringLiteral("state"), QStringLiteral("loading")}}).toJson(QJsonDocument::Compact)));

    m_logos->field_wallet.wallet_get_receive_detailsAsyncResult(
        id,
        [this, id, generation, context, storage](logos::AsyncResult<QString> outcome) {
            if (generation != m_receiveGeneration || context != m_sendContextGeneration)
                return;
            if (id != accountId().toLower() ||
                accountKind() != QStringLiteral("public") ||
                walletState() != QStringLiteral("open") || storage != storagePath()) {
                clearReceiveDetails();
                return;
            }
            QJsonObject result;
            if (!outcome.ok() || !parseObject(outcome.value, result)) {
                publishReceiveUnavailable(id, QStringLiteral("receive_details_unavailable"));
                return;
            }
            if (!result.value(QStringLiteral("ok")).toBool()) {
                const QString code = result.value(QStringLiteral("code")).toString();
                publishReceiveUnavailable(id, isReceiveCode(code)
                    ? code : QStringLiteral("receive_details_unavailable"));
                return;
            }
            const auto shown = verifiedReceiveDetails(result, id);
            if (!shown.has_value()) {
                publishReceiveUnavailable(id, QStringLiteral("receive_details_malformed"));
                return;
            }
            setReceiveDetailsJson(QString::fromUtf8(
                QJsonDocument(*shown).toJson(QJsonDocument::Compact)));
        },
        Timeout(30000));
}

void FieldWalletBackend::refreshZoneBinding()
{
    if (m_autoSyncInFlight || m_autoSyncAwaitingStatus)
        return;
    const quint64 generation = m_dashboardContextGeneration;
    if(m_zonePreviewInFlight&&m_zonePreviewGeneration==generation)return;
    m_zonePreviewInFlight=true;m_zonePreviewGeneration=generation;

    m_logos
        ->field_wallet
        .wallet_zone_binding_previewAsyncResult(
            [this, generation](logos::AsyncResult<QString> outcome) {
                if(m_zonePreviewGeneration==generation)m_zonePreviewInFlight=false;
                if (generation != m_dashboardContextGeneration)
                    return;
                const auto continueEntry=[this]{
                    if(!m_privateEntryPending)return;
                    if(privateZoneVerified()){
                        QTimer::singleShot(0,this,[this]{maybeStartAccountDisplay();});
                    }else{
                        // A missing/unbound zone should not hold the entire
                        // dashboard hostage. Keep private values unavailable
                        // and retain the owed entry scan for a later verified preview.
                        setPrivateSyncState(QStringLiteral("stale"));
                        setTrackedAssetsLoaded(true);
                        setWalletError(QStringLiteral("Private sync awaits a verified wallet network."));
                        scheduleAutoSync(20000);
                    }
                };

                QJsonObject result;
                const auto verified =
                    outcome.ok() &&
                            parseLogged("zone_binding_preview", outcome.value, result)
                        ? verifiedZoneBindingPreview(result)
                        : std::optional<QJsonObject>{};

                if (!verified.has_value()) {
                    setZoneBindingJson(QString());
                    setZoneBindingError(QStringLiteral(
                        "Zone binding status unavailable."));
                    continueEntry();
                    return;
                }

                setZoneBindingError(QString());
                setZoneBindingJson(QString::fromUtf8(
                    QJsonDocument(*verified).toJson(QJsonDocument::Compact)));
                continueEntry();
            },
            Timeout(30000));
}

void FieldWalletBackend::bindWalletZone(QString zoneId)
{
    if (m_autoSyncInFlight || m_autoSyncAwaitingStatus)
        return;
    if (zoneBindingBusy())
        return;

    // Only bind the zone the user was actually shown. The core re-checks
    // this against the reviewed pin and refuses anything else.
    const QJsonObject shown =
        QJsonDocument::fromJson(zoneBindingJson().toUtf8()).object();
    if (shown.value(QStringLiteral("code")).toString() !=
            QStringLiteral("zone_bindable") ||
        shown.value(QStringLiteral("zoneId")).toString() != zoneId) {
        setZoneBindingResult(QStringLiteral("zone_confirmation_stale"));
        return;
    }

    const quint64 generation = m_dashboardContextGeneration;
    // The verified zone may change: Receive details belong to the old one.
    clearReceiveDetails();
    setZoneBindingBusy(true);
    setZoneBindingResult(QString());

    m_logos
        ->field_wallet
        .wallet_bind_zoneAsyncResult(
            zoneId,
            [this, generation](logos::AsyncResult<QString> outcome) {
                if (generation != m_dashboardContextGeneration)
                    return;
                setZoneBindingBusy(false);
                clearReceiveDetails();

                // zoneBindingResult carries the bind outcome ("zone_bound" or
                // the refusal code); zoneBindingError is only for the preview.
                QJsonObject result;
                const QString code =
                    outcome.ok() && parseLogged("bind_zone", outcome.value, result)
                        ? result.value(QStringLiteral("code")).toString()
                        : QString();
                if (code == QStringLiteral("zone_bound") &&
                    result.value(QStringLiteral("ok")).toBool()) {
                    setZoneBindingResult(code);
                    // Tracked tokens belong to a zone: re-resolve them.
                    clearTokenDiscovery();
                    refreshTrackedAssets();
                }
                else
                    setZoneBindingResult(code.isEmpty()
                        ? QStringLiteral("zone_binding_unconfirmed") : code);
                refreshZoneBinding();
            },
            Timeout(30000));
}

// App proposals execute only on a route that Field advertises, after a
// bound fee review (the candidate's confirmation token). Official Core 0.8.1
// cannot give one without signing (a public dry run signs), so no app route
// is advertised and nothing reaches Field Core here.
void FieldWalletBackend::executeTransaction(QString requestText, QString confirmationToken)
{
    if (m_autoSyncInFlight || m_autoSyncAwaitingStatus)
        return;
    Q_UNUSED(confirmationToken);
    if (approvalBusy() || !approvalRequestId(requestText))
        return;
    if (!walletProviderTransferAvailable()) {
        setApprovalError(QStringLiteral(
            "App transfers cannot be sent in this release: a reviewed fee needs "
            "a signing preview on official LEZ Core 0.8.1."));
        return;
    }
    executeApproval(*approvalRequestId(requestText));
}

void FieldWalletBackend::executeApproval(qulonglong requestId)
{
    if (m_autoSyncInFlight || m_autoSyncAwaitingStatus)
        return;
    if (approvalBusy())
        return;

    setApprovalBusy(true);
    setApprovalError(QString());
    setApprovalResult(QString());

    m_logos
        ->field_wallet
        .approval_execute_transactionAsyncResult(
            requestId,
            [this](logos::AsyncResult<QString> outcome) {
                if (!outcome.ok()) {
                    setApprovalError(
                        QStringLiteral(
                            "Transaction execution failed: ") +
                        QString::fromStdString(
                            outcome.error.message));
                    setApprovalBusy(false);
                    return;
                }

                QJsonObject result;

                if (!parseObject(
                        outcome.value,
                        result) ||
                    !result
                         .value(QStringLiteral("ok"))
                         .toBool()) {
                    setApprovalError(
                        QStringLiteral(
                            "Transaction execution failed."));
                    setApprovalBusy(false);
                    return;
                }

                setApprovalResult(outcome.value);
                setApprovalBusy(false);
                refreshApprovals();
            },
            Timeout(120000));
}

void FieldWalletBackend::executeKeycardTransaction(
    QString requestText,
    QString pin)
{
    if (m_autoSyncInFlight || m_autoSyncAwaitingStatus)
        return;
    const auto parsed = approvalRequestId(requestText);
    if (approvalBusy() || !parsed || !walletProviderTransferAvailable()) {
        pin.fill(QChar('\0'));
        return;
    }
    const qulonglong requestId = *parsed;

    if (pin.isEmpty()) {
        setApprovalError(
            QStringLiteral(
                "Enter the Keycard PIN."));
        return;
    }

    setApprovalBusy(true);
    setApprovalError(QString());
    setApprovalResult(QString());

    QString pinForCall = pin;

    m_logos
        ->field_wallet
        .approval_execute_transaction_keycardAsyncResult(
            requestId,
            pinForCall,
            [this](logos::AsyncResult<QString> outcome) {
                if (!outcome.ok()) {
                    setApprovalError(
                        QStringLiteral(
                            "Keycard transaction failed: ") +
                        QString::fromStdString(
                            outcome.error.message));
                    setApprovalBusy(false);
                    return;
                }

                QJsonObject result;

                if (!parseObject(
                        outcome.value,
                        result) ||
                    !result
                         .value(QStringLiteral("ok"))
                         .toBool()) {
                    setApprovalError(
                        QStringLiteral(
                            "Keycard transaction failed."));
                    setApprovalBusy(false);
                    return;
                }

                setApprovalResult(outcome.value);
                setApprovalBusy(false);
                refreshApprovals();
            },
            Timeout(120000));

    // Minimize lifetime of the mutable local copies.
    // Qt/RemoteObjects may have already serialized/copy-constructed
    // the value, so this is not an absolute zeroization guarantee.
    pin.fill(QChar('\0'));
    pinForCall.fill(QChar('\0'));
}

// ---------------------------------------------------------------------------
// Fungible tokens: read-only discovery and balances.
//
// The core is the only source of token state. The view keeps a per-wallet,
// per-account list of tracked tokens; each entry records the verified zone it
// was discovered in, and is shown only while the core reports that same zone.
// A balance is shown only for a verified token program and an initialized
// holding, so "0" there is a verified zero; anything else is never a balance.

namespace {

bool validTokenIdentity(const QString& value)
{
    return isLowerHex64(value) && value != QString(64, QLatin1Char('0'));
}

QString trackedAssetKey(const QString& storage, const QString& account)
{
    return walletMetadataKey(storage) +
        QStringLiteral("trackedAssets/v1/") + account;
}

QString pendingTrackKey(const QString& storage,const QString& account) {
    return walletMetadataKey(storage)+QStringLiteral("pendingHoldingTracks/v1/")+account;
}
QString suppressedTrackKey(const QString& storage,const QString& account) {
    return walletMetadataKey(storage)+QStringLiteral("suppressedHoldingTracks/v1/")+account;
}
struct TrackedEntry {
    QString zone;
    QString program;
    QString definition;
};

std::optional<TrackedEntry> parseTrackedEntry(const QString& entry)
{
    const auto parts = entry.split(QLatin1Char(':'));
    if (parts.size() != 3)
        return std::nullopt;
    for (const auto& part : parts)
        if (!validTokenIdentity(part))
            return std::nullopt;
    if (parts[1] == parts[2])
        return std::nullopt;
    return TrackedEntry{parts[0], parts[1], parts[2]};
}

// Validated, normalized core discovery. Refuses anything inconsistent: an
// unknown holding status, a balance outside "initialized", or execution
// claimed without a verified program and preview.
// The owner and exact holding account are different identities for an ATA.
std::optional<QJsonObject> verifiedPublicHolding(const QJsonObject& h,
        const QString& owner, const QString& kind)
{
    const auto holding=h.value("holdingAccountId").toString();
    const auto status=h.value("holdingStatus").toString();
    if (!validTokenIdentity(owner) || !validTokenIdentity(holding) || h.value("holdingKind")!=kind ||
        (kind=="holding" ? (h.value("ownerAccountId")!="" || holding!=owner)
         : (h.value("ownerAccountId")!=owner ||
            (kind=="direct" ? holding!=owner : kind!="associated" || holding==owner)))) return std::nullopt;
    if (status=="initialized") {
        const auto amount=h.value("balanceRaw");
        if(!amount.isString() || !isCanonicalU128(amount.toString())) return std::nullopt;
    } else if ((status!="not_initialized" && status!="unable_to_verify" && status!="conflicting_token")
               || h.contains("balanceRaw")) return std::nullopt;
    QJsonObject clean{{"holdingKind",kind},{"holdingAccountId",holding},{"ownerAccountId",kind=="holding"?QString():owner},{"holdingStatus",status}};
    if(status=="initialized")clean.insert("balanceRaw",h.value("balanceRaw"));
    return clean;
}
QJsonObject publicHoldingFor(const QJsonObject& token, const QString& kind)
{
    for(const auto& value : token.value("publicHoldings").toArray())
        if(value.toObject().value("holdingKind")==kind) return value.toObject();
    return {};
}
bool hasVerifiedTokenHolding(const QJsonObject& token)
{
    if(token.value("programVerified")!=true) return false;
    if(token.value("holdingStatus")=="initialized") return true;
    return token.value("accountKind")=="public" &&
        publicHoldingFor(token,"associated").value("holdingStatus")=="initialized";
}

std::optional<QJsonObject> verifiedTokenDiscovery(
    const QJsonObject& r, const QString& account, const QString& definition,
    const QString& accountKind)
{
    // A private holding comes only from this wallet's own synchronized
    // private state; a public one only from the public state.
    const QString expectedSource = accountKind == QStringLiteral("private")
        ? QStringLiteral("private_state_synced") : QStringLiteral("public_state");
    if ((accountKind != QStringLiteral("public") && accountKind != QStringLiteral("private")) ||
        r.value(QStringLiteral("accountKind")).toString() != accountKind ||
        r.value(QStringLiteral("holdingSource")).toString() != expectedSource)
        return std::nullopt;
    const QString holding = r.value(QStringLiteral("holdingStatus")).toString();
    const auto quantity = [](const QJsonValue& v) {
        return v.isString() && isCanonicalU128(v.toString());
    };
    if (r.value(QStringLiteral("ok")) != QJsonValue(true) ||
        r.value(QStringLiteral("accountId")).toString() != account ||
        r.value(QStringLiteral("definitionId")).toString() != definition ||
        !validTokenIdentity(r.value(QStringLiteral("zoneId")).toString()) ||
        !validTokenIdentity(r.value(QStringLiteral("programId")).toString()) ||
        r.value(QStringLiteral("programId")).toString() == definition ||
        r.value(QStringLiteral("programId")).toString() == account ||
        !r.value(QStringLiteral("name")).isString() ||
        r.value(QStringLiteral("name")).toString().size() > 256 ||
        !quantity(r.value(QStringLiteral("totalSupplyRaw"))) ||
        !(r.value(QStringLiteral("mintable")).isBool() ||
          r.value(QStringLiteral("mintable")).isNull()) ||
        !r.value(QStringLiteral("programVerified")).isBool() ||
        r.value(QStringLiteral("previewSupported")) != QJsonValue(false) ||
        r.value(QStringLiteral("executionSupported")) != QJsonValue(false))
        return std::nullopt;
    if (holding == QStringLiteral("initialized")) {
        if (!quantity(r.value(QStringLiteral("balanceRaw"))))
            return std::nullopt;
    } else if ((holding != QStringLiteral("not_initialized") &&
                holding != QStringLiteral("conflicting_token") &&
                holding != QStringLiteral("unable_to_verify")) ||
               r.contains(QStringLiteral("balanceRaw"))) {
        return std::nullopt;
    }
    QJsonObject shown;
    for (const char* key : {"accountId", "zoneId", "definitionId", "programId",
                            "programVerified", "holdingStatus", "name",
                            "totalSupplyRaw", "mintable", "accountKind", "holdingSource"})
        shown.insert(QLatin1String(key), r.value(QLatin1String(key)));
    if (r.value("programVerified").toBool() &&
        (r.value("accountKind") == QJsonValue("public")||r.value("accountKind") == QJsonValue("private")) &&
        r.value("tokenReviewAvailable") == QJsonValue(true) &&
        (r.value("programEvidence") == QJsonValue("registered_immutable_artifact") ||
         (r.value("programEvidence") == QJsonValue("published_immutable_artifact") ||
          (r.value("programEvidence") == QJsonValue("published_mutable_artifact") &&
           r.value("zoneId")==QJsonValue("52a0e23142834d7fd34215a14622015982d3c0b2e5c0252a74addf9bb6671bcb") &&
           r.value("programId")==QJsonValue("d7938095a321baf0b3acfd5837434c0694e32afeb3a948f1725fe3215997d6c9")))))
        shown.insert("tokenReviewAvailable", true);
    if (r.value("programVerified").toBool() &&
        (r.value("programEvidence") == QJsonValue("registered_immutable_artifact") ||
         r.value("programEvidence").toString() == QStringLiteral("published_mutable_artifact") ||
         r.value("programEvidence").toString() == QStringLiteral("published_immutable_artifact"))) {
        shown.insert("programEvidence", r.value("programEvidence"));
        const auto symbol = r.value("symbol").toString();
        if ((symbol == QStringLiteral("TKNA") || symbol == QStringLiteral("TKNB")) &&
            r.value("decimals").toInt(-1) == 18) {
            shown.insert("symbol", symbol);
            shown.insert("decimals", 18);
        }
    }
    // Gate only on an affirmative, verified runtime capability in the exact official zone.
    if (shown.value("tokenReviewAvailable")==true &&
        shown.value("zoneId")=="52a0e23142834d7fd34215a14622015982d3c0b2e5c0252a74addf9bb6671bcb" &&
        shown.value("programId")=="d7938095a321baf0b3acfd5837434c0694e32afeb3a948f1725fe3215997d6c9") {
        if (holding=="initialized" && r.value("foreignPrivateTokenReviewAvailable")==true)
            shown.insert("foreignPrivateTokenReviewAvailable",true);
        if (accountKind=="private") {
            // Existing receipt-backed requests can be retrieved even though the
            // initialized holder is no longer pristine. Creation must carry a
            // separate affirmative setup-state check from the current Core.
            if(holding=="initialized" && r.value("tokenReceiveLinkAvailable")==true) {
                shown.insert("tokenReceiveLinkAvailable",true);
                const auto evidence=r.value("tokenReceiveLinkEvidence").toString();
                if(evidence=="saved"||evidence=="search_history")shown.insert("tokenReceiveLinkEvidence",evidence);
            }
            if(holding=="not_initialized") {
                const auto setup=r.value("tokenReceiveLinkSetupState").toString();
                if(setup=="eligible" && r.value("tokenReceiveLinkAvailable")==true){
                    shown.insert("tokenReceiveLinkSetupState",setup);
                    shown.insert("tokenReceiveLinkAvailable",true);
                } else if(setup=="requires_fresh_account"||setup=="unable_to_verify") {
                    shown.insert("tokenReceiveLinkSetupState",setup);
                }
            }
        }
    }
    if (holding == QStringLiteral("initialized") && r.value("programVerified").toBool())
        shown.insert(QStringLiteral("balanceRaw"), r.value(QStringLiteral("balanceRaw")));
    if (accountKind=="public" && r.contains("publicHoldings")) {
        const auto rows=r.value("publicHoldings").toArray();
        if(rows.size()!=2) return std::nullopt;
        QJsonObject direct, associated;
        for (const auto& row : rows) {
            const auto kind=row.toObject().value("holdingKind").toString();
            const auto h=verifiedPublicHolding(row.toObject(),account,kind);
            if(!h) return std::nullopt;
            if(kind=="direct" && direct.isEmpty())direct=*h;
            else if(kind=="associated" && associated.isEmpty())associated=*h;
            else return std::nullopt;
        }
        if(direct.isEmpty()||associated.isEmpty()||direct.value("holdingStatus")!=holding||
           direct.value("balanceRaw")!=r.value("balanceRaw"))return std::nullopt;
        if(r.value("programVerified")==true) {
            shown.insert("publicHoldings",QJsonArray{associated,direct});
            if(r.value("associatedTokenReviewAvailable")==true &&
               shown.value("zoneId")=="52a0e23142834d7fd34215a14622015982d3c0b2e5c0252a74addf9bb6671bcb" &&
               shown.value("programId")=="d7938095a321baf0b3acfd5837434c0694e32afeb3a948f1725fe3215997d6c9")
                shown.insert("associatedTokenReviewAvailable",true);
            if(shown.value("associatedTokenReviewAvailable")==true && associated.value("holdingStatus")=="initialized"
                && r.value("associatedPrivateTokenReviewAvailable")==true)
                shown.insert("associatedPrivateTokenReviewAvailable",true);
        }
    }
    if(accountKind=="private" && shown.value("tokenReviewAvailable")==true &&
        holding=="initialized" && r.value("publicTokenRecipientResolutionAvailable")==true &&
        shown.value("zoneId")=="52a0e23142834d7fd34215a14622015982d3c0b2e5c0252a74addf9bb6671bcb" &&
        shown.value("programId")=="d7938095a321baf0b3acfd5837434c0694e32afeb3a948f1725fe3215997d6c9")
        shown.insert("publicTokenRecipientResolutionAvailable",true);
    shown.insert(QStringLiteral("previewSupported"), false);
    shown.insert(QStringLiteral("executionSupported"), false);
    shown.insert(QStringLiteral("state"), QStringLiteral("ready"));
    return shown;
}

QString compactJson(const QJsonValue& value)
{
    return QString::fromUtf8(value.isArray()
        ? QJsonDocument(value.toArray()).toJson(QJsonDocument::Compact)
        : QJsonDocument(value.toObject()).toJson(QJsonDocument::Compact));
}

const QStringList& knownTokenRefusals()
{
    static const QStringList codes{
        QStringLiteral("token_account_malformed"), QStringLiteral("token_actor_ambiguous"),
        QStringLiteral("token_definition_invalid"), QStringLiteral("token_program_incompatible"),
        QStringLiteral("token_zone_unverified"), QStringLiteral("account_not_owned"),
        QStringLiteral("account_not_public"), QStringLiteral("account_persistence_unverified"),
        QStringLiteral("wallet_context_changed"), QStringLiteral("wallet_not_open"),
        QStringLiteral("operation_in_progress"), QStringLiteral("lez_error"),
        QStringLiteral("private_sync_stale")};
    return codes;
}

} // namespace

void FieldWalletBackend::clearTokenViews()
{
    ++m_tokenDiscoveryGeneration;
    clearAssociatedTokenRecipient();
    ++m_assetRefreshGeneration;
    ++m_autoTrackGeneration;
    m_autoTrackInFlight=false;
    m_autoTrackSyncRetries=0;
    setTokenDiscoveryJson(QString());
    setTrackedAssetsJson(QStringLiteral("[]"));
    setTrackedAssetsError(QString());
    setTrackedAssetsLoaded(false);
}

void FieldWalletBackend::clearTokenDiscovery()
{
    ++m_tokenDiscoveryGeneration;
    clearAssociatedTokenRecipient();
    setTokenDiscoveryJson(QString());
}

void FieldWalletBackend::discoverToken(QString requestedAccount, QString requestedDefinition)
{
    if (m_autoSyncInFlight || m_autoSyncAwaitingStatus)
        return;
    clearTokenDiscovery();
    const quint64 generation = m_tokenDiscoveryGeneration;
    const QString account = requestedAccount.trimmed().toLower();
    // Preserve the case of Base58; only normalize after decoding the
    // complete 32-byte public token definition address.
    const auto normalizedDefinition = field_wallet_ui::accountIdHexFromAddress(requestedDefinition);
    const QString definition = normalizedDefinition.value_or(QString());
    const auto fail = [this](const QString& code) {
        setTokenDiscoveryJson(compactJson(QJsonObject{
            {QStringLiteral("state"), QStringLiteral("unable_to_verify")},
            {QStringLiteral("code"), code}}));
    };

    if (!validTokenIdentity(account) || !validTokenIdentity(definition) ||
        account == definition) {
        fail(QStringLiteral("invalid_address"));
        return;
    }
    if (walletState() != QStringLiteral("open") || !accountsLoaded() ||
        walletBusy() || walletSwitchBusy() || accountBusy()) {
        fail(QStringLiteral("wallet_not_ready"));
        return;
    }
    if (account != accountId().toLower() || !isSendingAccountKind(accountKind())) {
        fail(QStringLiteral("account_not_selected"));
        return;
    }

    const QString storage = storagePath();
    const QString kind = accountKind();
    setTokenDiscoveryJson(compactJson(QJsonObject{
        {QStringLiteral("state"), QStringLiteral("checking")},
        {QStringLiteral("accountId"), account},
        {QStringLiteral("definitionId"), definition}}));

    m_logos->field_wallet.wallet_discover_tokenAsyncResult(
        account, definition,
        [this, generation, storage, account, definition, fail, kind](
            logos::AsyncResult<QString> outcome) {
            if (generation != m_tokenDiscoveryGeneration ||
                storagePath() != storage || accountId().toLower() != account ||
                accountKind() != kind || walletState() != QStringLiteral("open"))
                return;
            QJsonObject result;
            if (!outcome.ok() || !parseLogged("discover_token", outcome.value, result) ||
                !result.value(QStringLiteral("ok")).isBool()) {
                fail(QStringLiteral("discovery_unavailable"));
                return;
            }
            if (!result.value(QStringLiteral("ok")).toBool()) {
                const QString code = result.value(QStringLiteral("code")).toString();
                fail(knownTokenRefusals().contains(code) ? code
                                                         : QStringLiteral("discovery_refused"));
                return;
            }
            const auto shown = verifiedTokenDiscovery(result, account, definition, kind);
            if (!shown) {
                fail(QStringLiteral("discovery_inconsistent"));
                return;
            }
            setTokenDiscoveryJson(compactJson(*shown));
        },
        Timeout(30000));
}

bool FieldWalletBackend::persistTrackedAsset(const QString& wallet,const QString& account,const QString& entry)
{
    if(wallet.isEmpty()||!validTokenIdentity(account)||!parseTrackedEntry(entry))return false;
    const auto settings=openDisplaySettings();
    if(!settings){setTrackedAssetsError("Token list storage is unavailable.");return false;}
    const auto key=trackedAssetKey(wallet,account);
    QStringList entries=settings->value(key).toStringList();
    if(settings->status()!=QSettings::NoError||entries.size()>128||entries.removeDuplicates()!=0||
       std::any_of(entries.cbegin(),entries.cend(),[](const QString& e){return !parseTrackedEntry(e);})){
        setTrackedAssetsError("The saved token list failed validation.");return false;
    }
    if(entries.contains(entry))return true;
    if(entries.size()>=128){setTrackedAssetsError("The token list is full.");return false;}
    entries.append(entry);settings->setValue(key,entries);settings->sync();
    if(settings->status()!=QSettings::NoError){setTrackedAssetsError("Could not save the token.");return false;}
    return true;
}
void FieldWalletBackend::rememberHoldingInitialization(const QString& wallet,const QJsonObject& token,
        qulonglong id,const QString& mode)
{
    const auto account=token.value("accountId").toString();
    const auto entry=token.value("zoneId").toString()+":"+token.value("programId").toString()+":"+token.value("definitionId").toString();
    if(!id||wallet.isEmpty()||wallet!=storagePath()||!validTokenIdentity(account)||!parseTrackedEntry(entry)||
       !QStringList{"associated","direct","private","link"}.contains(mode))return;
    const auto settings=openDisplaySettings();if(!settings)return;
    const auto key=pendingTrackKey(wallet,account);
    auto pending=settings->value(key).toStringList();
    const auto record=QString::number(id)+":"+entry+":"+mode;
    if(!pending.contains(record)&&pending.size()<128){pending.append(record);settings->setValue(key,pending);settings->sync();}
}
void FieldWalletBackend::forgetPendingTokenTracking(const QString& wallet,const QString& account,const QString& entry)
{
    const auto settings=openDisplaySettings();if(!settings)return;
    const auto key=pendingTrackKey(wallet,account);
    auto pending=settings->value(key).toStringList();
    // A manual Track/Hide action is the user's final display preference.
    for(int i=pending.size()-1;i>=0;--i){
        const auto fields=pending[i].split(':');
        if(fields.size()==5&&fields.mid(1,3).join(':')==entry)pending.removeAt(i);
    }
    settings->setValue(key,pending);settings->sync();
}
void FieldWalletBackend::autoTrackCreatedHoldings(const QJsonArray& verified)
{
    if(m_autoTrackInFlight||m_autoSyncInFlight||m_autoSyncAwaitingStatus||walletState()!="open"||
       !accountsLoaded()||walletBusy()||walletSwitchBusy()||accountBusy()||
       !isSendingAccountKind(accountKind()))return;
    const auto wallet=storagePath(),account=accountId().toLower(),kind=accountKind();
    if(wallet.isEmpty()||!validTokenIdentity(account))return;
    const auto settings=openDisplaySettings();if(!settings)return;
    const auto key=pendingTrackKey(wallet,account);
    auto pending=settings->value(key).toStringList();
    const auto suppressed=settings->value(suppressedTrackKey(wallet,account)).toStringList();
    if(settings->status()!=QSettings::NoError||pending.size()>128||suppressed.size()>128)return;
    // A private InitializeHolding request is wallet-only in the Core. A
    // persisted, verified successful receipt can recover the display intent
    // even if the UI never saved the original queue response or was closed
    // during a long proof. Do not infer intent from generic/provider calls.
    if(kind=="private"){
        const QString canonicalProgram="d7938095a321baf0b3acfd5837434c0694e32afeb3a948f1725fe3215997d6c9";
        const QString canonicalZone="52a0e23142834d7fd34215a14622015982d3c0b2e5c0252a74addf9bb6671bcb";
        for(const auto& value:verified){
            const auto r=value.toObject();
            const auto route=r.value("tokenRoute").toString();
            const auto payer=r.value("accountId").toString();
            const bool private_init=route=="private_token_initialize_v1"&&payer==account&&
                r.value("tokenActor")==r.value("tokenDefinition");
            const bool link=route=="private_token_receive_link_v1"&&payer!=account&&
                r.value("tokenActor")==account&&ownedAccountKind(accountsJson(),payer)=="public";
            if(r.value("outcome")!="applied"||r.value("moduleName")!="Field Wallet"||
               r.value("tokenAction")!="token_initialize"||(!private_init&&!link)||r.value("programId")!=canonicalProgram||
               r.value("receiptZone")!=canonicalZone||!tokenReviewZoneMatches(canonicalZone)||
               !isHex64(r.value("txHash").toString()))continue;
            const auto entry=canonicalZone+":"+canonicalProgram+":"+r.value("tokenDefinition").toString();
            bool ok=false;const auto id=r.value("requestId").toString().toULongLong(&ok);
            if(!ok||!id||!parseTrackedEntry(entry)||suppressed.contains(entry)||
               settings->value(trackedAssetKey(wallet,account)).toStringList().contains(entry))continue;
            const auto record=QString::number(id)+":"+entry+(link?":link":":private");
            if(!pending.contains(record)&&pending.size()<128){
                pending.append(record);settings->setValue(key,pending);settings->sync();
                if(settings->status()!=QSettings::NoError)return;
            }
        }
    }
    for(const auto& record:pending){
        const auto parts=record.split(':');
        if(parts.size()!=5)continue;
        const auto entry=parts.mid(1,3).join(':');
        const auto identity=parseTrackedEntry(entry);
        const auto mode=parts[4];
        bool ok=false;const auto id=parts[0].toULongLong(&ok);
        if(!ok||!id||!identity||suppressed.contains(entry)||!tokenReviewZoneMatches(identity->zone)||
           !QStringList{"associated","direct","private","link"}.contains(mode)||
           ((mode=="private"||mode=="link")!=(kind=="private")))continue;
        QJsonObject applied;
        for(const auto& value:verified){
            const auto r=value.toObject();
            if(r.value("requestId")!=parts[0]||r.value("tokenDefinition")!=identity->definition||
               r.value("tokenAction")!="token_initialize"||r.value("moduleName")!="Field Wallet")continue;
            const auto route=r.value("tokenRoute").toString();
            const bool matches=mode=="link"?route=="private_token_receive_link_v1"&&r.value("tokenActor")==account&&
                r.value("programId")==identity->program&&ownedAccountKind(accountsJson(),r.value("accountId").toString())=="public":
                r.value("accountId")==account&&(mode=="associated"?route=="public_associated_token_v1":
                    mode=="private"?route=="private_token_initialize_v1":route.isEmpty());
            if(!matches)continue;
            if(r.value("outcome")=="applied"&&r.value("receiptZone")==identity->zone)applied=r;
            if(r.value("outcome")=="reverted"||r.value("outcome")=="rejected"||r.value("outcome")=="failed")
                forgetPendingTokenTracking(wallet,account,entry);
        }
        if(applied.isEmpty())continue;
        if(settings->value(trackedAssetKey(wallet,account)).toStringList().contains(entry)){
            forgetPendingTokenTracking(wallet,account,entry);continue;
        }
        // Only a hash-matched successful receipt plus a current verified
        // holding permits adding it; absent/stale state never becomes zero.
        m_autoTrackInFlight=true;
        setTrackedAssetsLoaded(false);
        const auto generation=++m_autoTrackGeneration;
        m_logos->field_wallet.wallet_discover_tokenAsyncResult(account,identity->definition,
            [this,generation,wallet,account,kind,entry,identity,mode,applied](logos::AsyncResult<QString> reply){
                if(generation!=m_autoTrackGeneration)return;
                m_autoTrackInFlight=false;
                if(wallet!=storagePath()||account!=accountId().toLower()||kind!=accountKind()||
                   walletState()!="open")return;
                if(!tokenReviewZoneMatches(identity->zone)){
                    setTrackedAssetsError(QStringLiteral("Token zone changed during refresh."));
                    setAssetsRefreshError(QStringLiteral("Token refresh incomplete · retry Refresh."));
                    setTrackedAssetsLoaded(true);
                    setAssetsRefreshInFlight(false);
                    return;
                }
                setTrackedAssetsLoaded(true);
                const auto settingsNow=openDisplaySettings();
                if(!settingsNow)return;
                // Hide/Track may have been used while the read was pending.
                const auto pendingNow=settingsNow->value(pendingTrackKey(wallet,account)).toStringList();
                if(settingsNow->value(suppressedTrackKey(wallet,account)).toStringList().contains(entry))return;
                bool stillPending=false;
                for(const auto& r:pendingNow)stillPending |= r.split(':').mid(1,3).join(':')==entry;
                if(!stillPending)return;
                QJsonObject raw;
                if(!reply.ok()||!parseObject(reply.value,raw))return;
                if(kind=="private"&&raw.value("code")=="private_sync_stale"){
                    // Two prompt retries; subsequent refresh follows the
                    // normal background sync cadence, not an endless RPC loop.
                    if(m_autoTrackSyncRetries<2){++m_autoTrackSyncRetries;scheduleAutoSync(1000);}
                    return;
                }
                const auto shown=verifiedTokenDiscovery(raw,account,identity->definition,kind);
                if(!shown||shown->value("zoneId")!=identity->zone||shown->value("programId")!=identity->program||
                   !hasVerifiedTokenHolding(*shown))return;
                if(mode=="associated"){
                    const auto holding=publicHoldingFor(*shown,"associated");
                    if(holding.value("holdingStatus")!="initialized"||holding.value("holdingAccountId")!=applied.value("sourceHolding"))return;
                }else if(shown->value("holdingStatus")!="initialized")return;
                if(persistTrackedAsset(wallet,account,entry)){
                    m_autoTrackSyncRetries=0;
                    forgetPendingTokenTracking(wallet,account,entry);
                    refreshTrackedAssets();
                }
            },Timeout(30000));
        return;
    }
}

void FieldWalletBackend::trackDiscoveredToken()
{
    if (m_autoSyncInFlight || m_autoSyncAwaitingStatus)
        return;
    const QJsonObject token = QJsonDocument::fromJson(tokenDiscoveryJson().toUtf8()).object();
    const QString account = token.value(QStringLiteral("accountId")).toString();
    const QString zone = token.value(QStringLiteral("zoneId")).toString();
    const QString program = token.value(QStringLiteral("programId")).toString();
    const QString definition = token.value(QStringLiteral("definitionId")).toString();

    if (!hasVerifiedTokenHolding(token) || token.value(QStringLiteral("state")).toString() != QStringLiteral("ready") ||
        walletState() != QStringLiteral("open") || !accountsLoaded() ||
        walletBusy() || walletSwitchBusy() || accountBusy() ||
        !isSendingAccountKind(accountKind()) || storagePath().isEmpty() ||
        token.value(QStringLiteral("accountKind")).toString() != accountKind() ||
        account != accountId().toLower() ||
        !parseTrackedEntry(zone + QLatin1Char(':') + program + QLatin1Char(':') + definition))
        return;

    const QString entry=zone+QLatin1Char(':')+program+QLatin1Char(':')+definition;
    if(!persistTrackedAsset(storagePath(),account,entry))return;
    if(const auto settings=openDisplaySettings()){
        const auto key=suppressedTrackKey(storagePath(),account);
        auto hidden=settings->value(key).toStringList();
        if(hidden.removeAll(entry)){settings->setValue(key,hidden);settings->sync();}
    }
    forgetPendingTokenTracking(storagePath(),account,entry);
    clearTokenDiscovery();
    refreshTrackedAssets();
}

void FieldWalletBackend::removeTrackedAsset(
    QString account, QString zone, QString program, QString definition)
{
    const QString entry = zone + QLatin1Char(':') + program + QLatin1Char(':') + definition;
    if (walletState() != QStringLiteral("open") || !accountsLoaded() ||
        walletBusy() || walletSwitchBusy() || accountBusy() ||
        storagePath().isEmpty() || account != accountId().toLower() ||
        !validTokenIdentity(account) || !parseTrackedEntry(entry))
        return;

    const auto settings = openDisplaySettings();
    if (!settings) {
        setTrackedAssetsError(QStringLiteral("Token list storage is unavailable."));
        return;
    }
    const QString key = trackedAssetKey(storagePath(), account);
    QStringList entries = settings->value(key).toStringList();
    const auto hiddenKey=suppressedTrackKey(storagePath(),account);
    auto hidden=settings->value(hiddenKey).toStringList();
    if(!hidden.contains(entry)){
        if(hidden.size()>=128){setTrackedAssetsError("The hidden token list is full.");return;}
        hidden.append(entry);settings->setValue(hiddenKey,hidden);settings->sync();
        if(settings->status()!=QSettings::NoError){setTrackedAssetsError("Could not save the token display preference.");return;}
    }
    forgetPendingTokenTracking(storagePath(),account,entry);
    if (!entries.removeOne(entry))
        return;
    settings->setValue(key, entries);
    settings->sync();
    if (settings->status() != QSettings::NoError) {
        setTrackedAssetsError(QStringLiteral("Could not remove the token."));
        return;
    }
    refreshTrackedAssets();
}

void FieldWalletBackend::refreshTrackedAssets()
{
    if (m_privateEntryPending || m_autoSyncInFlight || m_autoSyncAwaitingStatus)
        return;
    const QString account = accountId().toLower();
    if (walletState() != QStringLiteral("open") || !accountsLoaded() ||
        walletBusy() || walletSwitchBusy() || accountBusy() ||
        !isSendingAccountKind(accountKind()) || storagePath().isEmpty() ||
        !validTokenIdentity(account))
        return;
    // A competing read during an account operation must not clear the old
    // assets or invalidate the scoped balance callback.
    const quint64 generation = ++m_assetRefreshGeneration;
    setTrackedAssetsLoaded(false);
    setTrackedAssetsJson(QStringLiteral("[]"));
    setTrackedAssetsError(QString());

    const auto settings = openDisplaySettings();
    if (!settings) {
        setTrackedAssetsError(QStringLiteral("Token list storage is unavailable."));
        setTrackedAssetsLoaded(true);
        return;
    }
    const QStringList entries = settings->value(trackedAssetKey(storagePath(), account)).toStringList();
    if (settings->status() != QSettings::NoError || entries.size() > 128) {
        setTrackedAssetsError(QStringLiteral("The saved token list is unavailable."));
        setTrackedAssetsLoaded(true);
        return;
    }

    QJsonArray assets;
    QSet<QString> seen;
    for (const auto& entry : entries) {
        const auto parsed = parseTrackedEntry(entry);
        if (!parsed || seen.contains(entry)) {
            setTrackedAssetsError(QStringLiteral("The saved token list failed validation."));
            setTrackedAssetsLoaded(true);
            return;
        }
        seen.insert(entry);
        assets.append(QJsonObject{
            {QStringLiteral("accountId"), account},
            {QStringLiteral("zoneId"), parsed->zone},
            {QStringLiteral("programId"), parsed->program},
            {QStringLiteral("definitionId"), parsed->definition},
            {QStringLiteral("state"), QStringLiteral("unverified")}});
    }
    setTrackedAssetsJson(compactJson(assets));
    if (!assets.isEmpty())
        resolveTrackedAsset(generation, storagePath(), account, 0);
    else {
        autoTrackCreatedHoldings(QJsonDocument::fromJson(walletTransactionsJson().toUtf8()).array());
        if(!m_autoTrackInFlight)setTrackedAssetsLoaded(true);
    }
}

// Resolve a bounded batch under the core's exclusive read operation, rather
// than repeating program evidence and head checks for each tracked asset.
void FieldWalletBackend::resolveTrackedAsset(
    quint64 generation, QString storage, QString account, int index, unsigned retry)
{
    const QString kind = accountKind();
    const auto current = [this, generation, storage, account, kind]() {
        return generation == m_assetRefreshGeneration &&
            storagePath() == storage && accountId().toLower() == account &&
            walletState() == QStringLiteral("open") && accountsLoaded() &&
            accountKind() == kind && isSendingAccountKind(kind);
    };
    if (!current())
        return;
    const QJsonArray assets = QJsonDocument::fromJson(trackedAssetsJson().toUtf8()).array();
    if (index < 0 || index >= assets.size()) {
        autoTrackCreatedHoldings(QJsonDocument::fromJson(walletTransactionsJson().toUtf8()).array());
        if(!m_autoTrackInFlight)setTrackedAssetsLoaded(true);
        return;
    }
    const int end = qMin(index + 8, int(assets.size()));
    QJsonArray definitions;
    for (int i = index; i < end; ++i)
        definitions.append(assets.at(i).toObject().value(QStringLiteral("definitionId")));
    const auto input = compactJson(definitions);
    m_logos->field_wallet.wallet_discover_tokensAsyncResult(
        account, input,
        [this, current, generation, storage, account, index, end, definitions, kind, retry](
            logos::AsyncResult<QString> outcome) {
            if (!current())
                return;
            QJsonObject envelope;
            const auto readable=outcome.ok()&&parseLogged("discover_tokens",outcome.value,envelope);
            if(readable&&envelope.value("ok")==QJsonValue(false)
                &&envelope.value("code")==QJsonValue("operation_in_progress")&&retry<4){
                QTimer::singleShot(250<<retry,this,[this,current,generation,storage,account,index,retry]{
                    if(current())resolveTrackedAsset(generation,storage,account,index,retry+1);
                });
                return;
            }
            const auto verified = readable&&envelope.value(QStringLiteral("ok")) == QJsonValue(true)
                && envelope.value(QStringLiteral("results")).isArray();
            const auto results = envelope.value(QStringLiteral("results")).toArray();
            QJsonArray assets = QJsonDocument::fromJson(trackedAssetsJson().toUtf8()).array();
            if (end > assets.size()) {
                setTrackedAssetsError(QStringLiteral("Token list changed during refresh."));
                setAssetsRefreshError(QStringLiteral("Token refresh incomplete · retry Refresh."));
                setTrackedAssetsLoaded(true);
                setAssetsRefreshInFlight(false);
                return;
            }
            for (int i=index; i<end; ++i) {
                const auto asset=assets.at(i).toObject();
                const auto definition=asset.value(QStringLiteral("definitionId")).toString();
                const auto item=i-index<results.size()?results.at(i-index).toObject():QJsonObject{};
                const auto result=item.value(QStringLiteral("result")).toObject();
                const bool resultValid=verified&&results.size()==definitions.size()
                    && definitions.at(i-index)==QJsonValue(definition)
                    && item.value(QStringLiteral("definitionId"))==QJsonValue(definition)
                    && !result.isEmpty();
                QJsonObject updated = asset;
                updated.insert(QStringLiteral("state"), QStringLiteral("unavailable"));
                if (resultValid) {
                    const QString code = result.value(QStringLiteral("code")).toString();
                    if (result.value(QStringLiteral("ok")) == QJsonValue(false) &&
                        code == QStringLiteral("token_zone_unverified")) {
                        updated.insert(QStringLiteral("state"), QStringLiteral("other_zone"));
                    } else if (const auto shown = verifiedTokenDiscovery(result, account, definition, kind)) {
                        if (shown->value(QStringLiteral("zoneId")) != asset.value(QStringLiteral("zoneId"))) {
                            // Tracked in another zone: never shown with this zone's state.
                            updated.insert(QStringLiteral("state"), QStringLiteral("other_zone"));
                        } else if (shown->value(QStringLiteral("programId")) !=
                                   asset.value(QStringLiteral("programId"))) {
                            updated.insert(QStringLiteral("code"), QStringLiteral("token_program_changed"));
                        } else {
                            updated.insert(QStringLiteral("name"), shown->value(QStringLiteral("name")));
                            updated.insert(QStringLiteral("holdingStatus"),
                                           shown->value(QStringLiteral("holdingStatus")));
                            if (shown->value(QStringLiteral("programVerified")) == QJsonValue(true)) {
                                updated.insert(QStringLiteral("state"), QStringLiteral("ready"));
                                for (const auto* key : {"symbol", "decimals", "programEvidence", "publicHoldings", "associatedTokenReviewAvailable"})
                                    if (shown->contains(key))
                                        updated.insert(key, shown->value(key));
                                if (shown->contains(QStringLiteral("balanceRaw")))
                                    updated.insert(QStringLiteral("balanceRaw"),
                                                   shown->value(QStringLiteral("balanceRaw")));
                            } else {
                                updated.insert(QStringLiteral("state"),
                                               QStringLiteral("unverified_program"));
                            }
                        }
                    } else if (result.value(QStringLiteral("ok")) == QJsonValue(false) &&
                               knownTokenRefusals().contains(code)) {
                        updated.insert(QStringLiteral("code"), code);
                    }
                }
                assets.replace(i, updated);
            }
            setTrackedAssetsJson(compactJson(assets));
            resolveTrackedAsset(generation, storage, account, end);
        },
        Timeout(60000));
}


// ---------------------------------------------------------------------------
// Dec 20 candidate: public account readiness, Send recipient readiness, and
// the Receive dialog's initial key and private receive keys.

void FieldWalletBackend::invalidateAccountReadiness()
{
    ++m_readinessGeneration;
    m_readinessStorage.clear();
    m_readinessZone.clear();
    m_readinessAccounts = QJsonObject();
    setAccountReadinessJson(QString());
}

void FieldWalletBackend::publishAccountReadiness()
{
    const QJsonObject value{
        {QStringLiteral("storagePath"), m_readinessStorage},
        {QStringLiteral("zoneId"),
         m_readinessZone.size() == 64 ? m_readinessZone : QString()},
        {QStringLiteral("accounts"), m_readinessAccounts},
    };
    setAccountReadinessJson(QString::fromUtf8(
        QJsonDocument(value).toJson(QJsonDocument::Compact)));
}

// Asks the core about every public account of the open wallet. An answer is
// used only for the current generation and wallet, for an account still in
// the inventory as public, naming that account, and (when ready) for the
// same verified zone as every other ready answer. Anything else is
// unable_to_verify; nothing is ever shown as absent.
void FieldWalletBackend::refreshAccountReadiness()
{
    if (m_autoSyncInFlight || m_autoSyncAwaitingStatus)
        return;
    invalidateAccountReadiness();
    const quint64 generation = m_readinessGeneration;

    if (walletState() != QStringLiteral("open") || !accountsLoaded())
        return;

    QStringList ids;
    const QJsonArray accounts =
        QJsonDocument::fromJson(accountsJson().toUtf8()).array();
    for (const QJsonValue& value : accounts) {
        const QJsonObject account = value.toObject();
        if (account.value(QStringLiteral("accountKind")).toString() != QStringLiteral("public"))
            continue;
        const QString id = account.value(QStringLiteral("accountId")).toString().toLower();
        if (id.size() == 64 && !ids.contains(id))
            ids << id;
    }
    if (ids.isEmpty())
        return;

    m_readinessStorage = storagePath();
    for (const QString& id : ids)
        m_readinessAccounts.insert(id, QJsonObject{{QStringLiteral("state"), QStringLiteral("checking")}});
    publishAccountReadiness();

    const QString storage = m_readinessStorage;
    for (const QString& id : ids) {
        m_logos->field_wallet.wallet_get_public_account_readinessAsyncResult(
            id,
            [this, id, generation, storage](logos::AsyncResult<QString> outcome) {
                if (generation != m_readinessGeneration || storagePath() != storage ||
                    !m_readinessAccounts.contains(id))
                    return;

                QString state = QStringLiteral("unable_to_verify");
                QString code;
                QJsonObject result;
                if (!outcome.ok()) {
                    code = QStringLiteral("readiness_unavailable");
                } else if (!parseObject(outcome.value, result) ||
                           !result.value(QStringLiteral("ok")).isBool()) {
                    code = QStringLiteral("readiness_invalid");
                } else if (!result.value(QStringLiteral("ok")).toBool()) {
                    code = QStringLiteral("readiness_refused");
                } else if (result.value(QStringLiteral("accountId")).toString() != id) {
                    code = QStringLiteral("readiness_invalid");
                } else {
                    const QString readiness = result.value(QStringLiteral("readiness")).toString();
                    const QString zone = result.value(QStringLiteral("zoneId")).toString();
                    const bool zoneHex = zone.size() == 64 &&
                        std::all_of(zone.cbegin(), zone.cend(), [](QChar c) {
                            const ushort u = c.unicode();
                            return (u >= '0' && u <= '9') || (u >= 'a' && u <= 'f');
                        });
                    if (readiness == QStringLiteral("ready")) {
                        if (!zoneHex) {
                            code = QStringLiteral("readiness_invalid");
                        } else if (!m_readinessZone.isEmpty() && m_readinessZone != zone) {
                            // Answers from different zones: none can be trusted.
                            code = QStringLiteral("zone_changed");
                            m_readinessZone = QStringLiteral("conflict");
                            for (auto it = m_readinessAccounts.begin();
                                 it != m_readinessAccounts.end(); ++it) {
                                if (it.value().toObject().value(QStringLiteral("state")).toString() ==
                                    QStringLiteral("ready"))
                                    it.value() = QJsonObject{
                                        {QStringLiteral("state"), QStringLiteral("unable_to_verify")},
                                        {QStringLiteral("code"), QStringLiteral("zone_changed")}};
                            }
                        } else {
                            m_readinessZone = zone;
                            state = QStringLiteral("ready");
                        }
                    } else if (readiness == QStringLiteral("unable_to_verify")) {
                        const QString reason = result.value(QStringLiteral("code")).toString();
                        const bool known = !reason.isEmpty() && reason.size() <= 64 &&
                            std::all_of(reason.cbegin(), reason.cend(), [](QChar c) {
                                return (c >= 'a' && c <= 'z') || c == '_';
                            });
                        code = known ? reason : QStringLiteral("readiness_invalid");
                    } else {
                        code = QStringLiteral("readiness_invalid");
                    }
                }

                QJsonObject entry{{QStringLiteral("state"), state}};
                if (!code.isEmpty())
                    entry.insert(QStringLiteral("code"), code);
                m_readinessAccounts.insert(id, entry);
                publishAccountReadiness();

                // Account readiness is advisory Send/Receive guidance.
                // It never delays fresh selected-account asset display.
            },
            Timeout(60000));
    }
}

// Recipient guidance for Send. The recipient is normalized exactly as
// prepareWalletSend normalizes it; the answer is used only for the latest
// request, the same wallet and recipient, and (when ready) the verified zone
// that answered the inventory's readiness, if any.
void FieldWalletBackend::refreshRecipientReadiness(QString recipient)
{
    if (m_autoSyncInFlight || m_autoSyncAwaitingStatus)
        return;
    ++m_recipientReadinessGeneration;
    const quint64 generation = m_recipientReadinessGeneration;
    const auto normalized = field_wallet_ui::accountIdHexFromAddress(recipient);
    const QString storage = storagePath();

    auto publish = [this](const QString& id, const QString& storagePath, bool owned,
                          const QString& zone, const QString& state, const QString& code) {
        QJsonObject value{
            {QStringLiteral("recipient"), id},
            {QStringLiteral("storagePath"), storagePath},
            {QStringLiteral("zoneId"), zone},
            {QStringLiteral("owned"), owned},
            {QStringLiteral("state"), state},
        };
        if (!code.isEmpty())
            value.insert(QStringLiteral("code"), code);
        setRecipientReadinessJson(QString::fromUtf8(
            QJsonDocument(value).toJson(QJsonDocument::Compact)));
    };

    if (!normalized.has_value() || walletState() != QStringLiteral("open")) {
        setRecipientReadinessJson(QString());
        return;
    }
    const QString id = *normalized;

    // Owned only when this wallet's inventory lists it as public and the core
    // agrees; LEZ Core then supplies the initial-key evidence itself.
    bool listedPublic = false;
    for (const QJsonValue& value : QJsonDocument::fromJson(accountsJson().toUtf8()).array()) {
        const QJsonObject account = value.toObject();
        if (account.value(QStringLiteral("accountId")).toString().toLower() == id &&
            account.value(QStringLiteral("accountKind")).toString() == QStringLiteral("public"))
            listedPublic = true;
    }

    publish(id, storage, false, QString(), QStringLiteral("checking"), QString());

    m_logos->field_wallet.wallet_get_public_account_readinessAsyncResult(
        id,
        [this, id, storage, generation, listedPublic, publish](logos::AsyncResult<QString> outcome) {
            if (generation != m_recipientReadinessGeneration || storagePath() != storage)
                return;
            QJsonObject result;
            if (!outcome.ok() || !parseObject(outcome.value, result) ||
                !result.value(QStringLiteral("ok")).toBool() ||
                result.value(QStringLiteral("accountId")).toString() != id ||
                !result.value(QStringLiteral("owned")).isBool()) {
                publish(id, storage, false, QString(), QStringLiteral("unable_to_verify"),
                        QStringLiteral("readiness_invalid"));
                return;
            }
            const bool owned = listedPublic && result.value(QStringLiteral("owned")).toBool();
            const QString readiness = result.value(QStringLiteral("readiness")).toString();
            const QString zone = result.value(QStringLiteral("zoneId")).toString();
            const bool zoneHex = zone.size() == 64 &&
                std::all_of(zone.cbegin(), zone.cend(), [](QChar c) {
                    const ushort u = c.unicode();
                    return (u >= '0' && u <= '9') || (u >= 'a' && u <= 'f');
                });
            if (readiness == QStringLiteral("ready") && zoneHex &&
                (m_readinessZone.size() != 64 || m_readinessZone == zone)) {
                publish(id, storage, owned, zone, QStringLiteral("ready"), QString());
                return;
            }
            const QString code = readiness == QStringLiteral("ready")
                ? (zoneHex ? QStringLiteral("zone_changed") : QStringLiteral("readiness_invalid"))
                : readiness == QStringLiteral("unable_to_verify")
                    ? QStringLiteral("existence_unverified")
                    : QStringLiteral("readiness_invalid");
            publish(id, storage, owned, QString(), QStringLiteral("unable_to_verify"), code);
        },
        Timeout(60000));
}

void FieldWalletBackend::invalidateReceiveInitialKey()
{
    ++m_receiveKeyGeneration;
    setReceiveInitialKeyJson(QString());
    ++m_receivePrivateKeysGeneration;
    setReceivePrivateKeysJson(QString());
}


namespace {
bool receiptPositionValid(const QString& value)
{
    bool ok = false;
    const auto position = value.toULongLong(&ok);
    return ok && QString::number(position) == value;
}
bool receiptDecimalValid(const QString& value)
{
    return !value.isEmpty() && value.size() <= 39 &&
        (value.size() == 1 || value[0] != QLatin1Char('0')) &&
        std::all_of(value.cbegin(), value.cend(), [](QChar ch) {return ch >= '0' && ch <= '9';});
}
QString compactReceiptJson(const QJsonObject& value)
{
    return QString::fromUtf8(QJsonDocument(value).toJson(QJsonDocument::Compact));
}
const QSet<QString>& receiptReviewNotSentCodes()
{
    static const QSet<QString> codes{
        "token_receipt_sync_stale","private_sync_stale","token_receipt_head_changed",
        "token_receipt_artifact_unverified","token_receipt_holding_unverified",
        "token_receipt_payer_unverified","token_receipt_catalog_unavailable",
        "pending_credit_changed","pending_list_unavailable",
        "receipt_fee_review_unavailable","insufficient_public_fee_balance",
        "token_receipt_context_unverified","token_receipt_context_changed",
        "token_receipt_message_changed","receipt_review_unavailable",
        "wallet_changed","invalid_position","invalid_fee_payer","fee_buffer_invalid",
        "invalid_receipt_fee_terms","token_receipt_message_binding_unavailable",
        "request_quarantined","wallet_session_unavailable"
    };
    return codes;
}
QString safeReceiptReviewCode(const QString& code)
{
    static const QSet<QString> unknown{"receipt_review_unverified","receipt_journal_unverified",
        "receipt_attempt_already_recorded","operation_in_progress","private_receipt_context_unverified",
        "receipt_review_transport_unavailable","receipt_review_response_mismatch"};
    return receiptReviewNotSentCodes().contains(code)||unknown.contains(code)
        ? code : QStringLiteral("receipt_review_unverified");
}
bool samePendingReviewCredit(const QJsonObject& saved,const QJsonObject& fresh)
{
    if(fresh.value("status")!=QJsonValue("pending"))return false;
    for(const auto* key:{"position","receivingAccount","creditKind","amountBaseUnits"})
        if(saved.value(key)!=fresh.value(key))return false;
    if(saved.value("creditKind")==QJsonValue("token"))
        for(const auto* key:{"tokenDefinition","tokenProgram","publicationCommitment"})
            if(saved.value(key)!=fresh.value(key))return false;
    return true;
}
}

QString FieldWalletBackend::privateReceiptReviewKey(const QString& account,const QString& position) const
{
    return QString::fromUtf8(QJsonDocument(QJsonArray{storagePath(),zoneBindingJson(),account,position})
        .toJson(QJsonDocument::Compact));
}

bool FieldWalletBackend::privateInboxContext(const QString& account) const
{
    QJsonObject routes;
    return parseObject(releaseRoutesJson(), routes) && routes.value("foreignPrivateTransfer").toBool()
        && walletState() == QStringLiteral("open") && !storagePath().isEmpty()
        && accountKind() == QStringLiteral("private") && account == accountId().toLower()
        && !m_autoSyncInFlight && !m_autoSyncAwaitingStatus && !walletSwitchBusy();
}

void FieldWalletBackend::invalidatePrivateInbox()
{
    clearPrivateReceiptReview();
    ++m_privateInboxGeneration;
    ++m_privateReceiptGeneration;
    setPrivateInboxJson(QString());
    setPrivateReceiptReviewJson(QString());
    setPrivateReceiptOutcomeJson(QString());
}

void FieldWalletBackend::clearPrivateReceiptReview()
{
    if (privateReceiptBusy())
        return;
    ++m_privateReceiptGeneration;
    QJsonObject review;
    if (parseObject(privateReceiptReviewJson(), review) && review.value("ok").toBool()) {
        const auto account = review.value("accountId").toString();
        const auto position = review.value("position").toString();
        const auto digest = review.value("approvalDigest").toString();
        if (receiptPositionValid(position) && !digest.isEmpty())
            m_logos->field_wallet.wallet_cancel_private_receipt_reviewAsyncResult(
                account,position,digest,[](logos::AsyncResult<QString>){},Timeout(30000));
    }
    setPrivateReceiptReviewJson(QString());
    setPrivateReceiptOutcomeJson(QString());
}

void FieldWalletBackend::invalidatePrivateInboxSyncRefresh()
{
    ++m_privateInboxSyncRefreshEpoch;
    setPrivateInboxRefreshPending(false);
    m_privateInboxExplicitRefresh=false;
}

void FieldWalletBackend::queuePrivateInboxAfterSync()
{
    if (walletState() != QStringLiteral("open") || accountKind() != QStringLiteral("private") ||
        !privateZoneVerified() || accountId().isEmpty() || storagePath().isEmpty()) return;
    const auto epoch = ++m_privateInboxSyncRefreshEpoch;
    setPrivateInboxRefreshPending(true);
    const auto account = accountId().toLower(), storage = storagePath(), zone = zoneBindingJson();
    // Let the already scheduled dashboard/asset/status reads finish first.
    // Only a local timer waits; no additional sync or chain query is launched.
    QTimer::singleShot(0, this, [this,epoch,account,storage,zone] {
        continuePrivateInboxAfterSync(epoch,account,storage,zone);
    });
}

void FieldWalletBackend::continuePrivateInboxAfterSync(quint64 epoch, QString account,
                                                       QString storage, QString zone, unsigned waits)
{
    if (epoch != m_privateInboxSyncRefreshEpoch || !privateInboxRefreshPending() ||
        account != accountId().toLower() || storage != storagePath() || zone != zoneBindingJson() ||
        walletState() != QStringLiteral("open") || accountKind() != QStringLiteral("private")) return;
    if (m_privateScanUnverified) {
        // Do not turn a known incomplete saved scan into a pending-list read.
        // Completion queues the one fresh scoped refresh.
        invalidatePrivateInboxSyncRefresh();
        return;
    }
    if (walletBusy() || walletSwitchBusy() || accountBusy() || m_autoSyncInFlight ||
        m_autoSyncAwaitingStatus || m_privateEntryPending || privateScanInFlight() ||
        m_executionStatusInFlight || !trackedAssetsLoaded() || m_autoTrackInFlight ||
        assetsRefreshInFlight() || privateInboxBusy() || privateReceiptBusy() ||
        sendBusy() || sendReviewBusy() || sendExecuteBusy() || approvalBusy() || approvalSubmitting() ||
        approvalStatusUncertain() || m_sendPreparedForContext || (m_foregroundActive && !m_privateInboxExplicitRefresh)) {
        // Bound local waiting (30 seconds). The existing periodic/popup
        // Inbox read handles later availability without hammering Core.
        if (waits >= 120) {
            setPrivateInboxJson(compactReceiptJson({{"accountId",account},{"ok",false}}));
            invalidatePrivateInboxSyncRefresh();
            return;
        }
        QTimer::singleShot(250, this, [this,epoch,account,storage,zone,waits] {
            continuePrivateInboxAfterSync(epoch,account,storage,zone,waits+1);
        });
        return;
    }
    if (!privateInboxContext(account)) {
        setPrivateInboxJson(compactReceiptJson({{"accountId",account},{"ok",false}}));
        invalidatePrivateInboxSyncRefresh();
        return;
    }
    setPrivateInboxRefreshPending(false); m_privateInboxExplicitRefresh=false;
    refreshPrivateInbox(account);
}

void FieldWalletBackend::refreshPrivateInbox(QString account)
{
    account = account.trimmed().toLower();
    if (!privateZoneVerified() || m_privateScanUnverified || !privateInboxContext(account) || privateInboxBusy() || privateReceiptBusy() ||
        m_privateEntryPending || privateScanInFlight() || sendExecuteBusy() || sendReviewBusy() ||
        approvalBusy() || approvalSubmitting() || approvalStatusUncertain() || m_sendPreparedForContext)
        return;
    if (accountBusy() || walletBusy() || assetsRefreshInFlight() || m_executionStatusInFlight ||
        !trackedAssetsLoaded() || m_autoTrackInFlight) {
        // Opening/Refresh in the Inbox may arrive during an ordinary dashboard read.
        // Keep its loading state until that read terminates, without a second sync.
        if (!privateInboxRefreshPending()) queuePrivateInboxAfterSync();
        if (m_foregroundActive) m_privateInboxExplicitRefresh=true;
        return;
    }
    // Any accepted scoped read fulfills the queued post-sync refresh.
    invalidatePrivateInboxSyncRefresh();
    const auto generation = ++m_privateInboxGeneration;
    const auto scope = storagePath();
    setPrivateInboxBusy(true);
    m_logos->field_wallet.wallet_list_private_inboxAsyncResult(account,
        [this, account, scope, generation](logos::AsyncResult<QString> outcome) {
            if (generation != m_privateInboxGeneration || scope != storagePath() ||
                m_privateScanUnverified || !privateInboxContext(account)) {
                setPrivateInboxBusy(false);
                const auto current=accountId().toLower();
                if (!m_privateScanUnverified && privateInboxContext(current))
                    QTimer::singleShot(0,this,[this,current] { refreshPrivateInbox(current); });
                return;
            }
            QJsonObject raw;
            if (!outcome.ok() || !parseObject(outcome.value, raw) ||
                !raw.value("ok").toBool() || raw.value("accountId").toString() != account ||
                !raw.value("messages").isArray()) {
                setPrivateInboxJson(compactReceiptJson({{"accountId",account},{"ok",false}}));
                setPrivateInboxBusy(false);
                return;
            }
            QJsonArray messages;
            QSet<QString> positions;
            for (const QJsonValue& value : raw.value("messages").toArray()) {
                const auto entry = value.toObject();
                const auto position = entry.value("position").toString();
                const auto status = entry.value("status").toString();
                const auto amount = entry.value("amountBaseUnits").toString();
                if (!receiptPositionValid(position) || positions.contains(position) ||
                    entry.value("receivingAccount").toString() != account ||
                    (status != "pending" && status != "submitted" && status != "indeterminate" &&
                     status != "included" && status != "reverted") || !receiptDecimalValid(amount)) {
                    setPrivateInboxJson(compactReceiptJson({{"accountId",account},{"ok",false}}));
                    setPrivateInboxBusy(false);
                    return;
                }
                positions.insert(position);
                const auto kind=entry.value("creditKind").toString("payment");
                if(kind!="payment"&&kind!="fee_refund"&&(kind!="token"||!validReceiptTokenIdentity(entry)||!isHex64(entry.value("publicationCommitment").toString()))){
                    setPrivateInboxJson(compactReceiptJson({{"accountId",account},{"ok",false}}));
                    setPrivateInboxBusy(false);
                    return;
                }
                QJsonObject shown{{"position",position},{"status",status},
                    {"amountBaseUnits",amount},{"receivingAccount",account},{"creditKind",kind}};
                if(kind=="token"){shown.insert("tokenDefinition",entry.value("tokenDefinition"));shown.insert("tokenProgram",entry.value("tokenProgram"));shown.insert("publicationCommitment",entry.value("publicationCommitment"));}
                const auto hash = entry.value("txHash").toString();
                if (QRegularExpression("^[0-9a-f]{64}$").match(hash).hasMatch())
                    shown["txHash"] = hash;
                if (status == "included" || status == "reverted") {
                    for (const auto* key : {"actualFee", "reportedRefund"})
                        if (receiptDecimalValid(entry.value(key).toString())) shown[key] = entry.value(key);
                }
                messages.append(shown);
            }
            // The Core list is exclusive and durable attempt records take
            // precedence over pending rows. Only an explicitly available,
            // fully validated list with the same pending publication can
            // release a local uncertain quote. Never clear on a lost reply,
            // omitted position, changed credit or indeterminate attempt.
            for(qsizetype i=0;i<messages.size();++i){
                auto row=messages.at(i).toObject();
                const auto position=row.value("position").toString();
                const auto key=privateReceiptReviewKey(account,position);
                auto locked=m_unverifiedReceiptReviews.find(key);
                if(locked==m_unverifiedReceiptReviews.end())continue;
                if(raw.value("listingAvailable")==QJsonValue(true)&&samePendingReviewCredit(*locked,row)){
                    m_unverifiedReceiptReviews.erase(locked);
                    QJsonObject review;
                    if(parseObject(privateReceiptReviewJson(),review)&&
                       review.value("reviewOutcome")==QJsonValue("indeterminate")&&
                       review.value("accountId")==account&&review.value("position")==position)
                        setPrivateReceiptReviewJson(QString());
                }else{
                    row.insert("reviewUnverified",true);
                    messages[i]=row;
                }
            }
            const auto prior=QJsonDocument::fromJson(privateInboxJson().toUtf8()).object();
            const auto previous=prior.value("messages").toArray();
            bool newTerminal=false,newTokenTerminal=false;
            for(const auto& value:messages) {
                const auto current=value.toObject();
                const auto status=current.value("status").toString();
                if(status!="included"&&status!="reverted")continue;
                bool already=false;
                if(prior.value("accountId").toString()==account)for(const auto& old:previous)
                    already|=old.toObject().value("position")==current.value("position")&&old.toObject().value("status")==current.value("status");
                newTerminal|=!already;
                newTokenTerminal|=!already&&status=="included"&&current.value("creditKind")==QJsonValue("token");
            }
            setPrivateInboxJson(compactReceiptJson({{"accountId",account},{"ok",true},
                {"listingAvailable",raw.value("listingAvailable").toBool(true)},{"messages",messages}}));
            setPrivateInboxBusy(false);
            if(newTerminal) refreshWalletTransactions();
            if(newTokenTerminal) refreshTrackedAssets();
        }, Timeout(30000));
}

void FieldWalletBackend::reviewPrivateReceipt(QString account, QString position, QString payer, QString buffer)
{
    account = account.trimmed().toLower();
    payer = payer.trimmed().toLower();
    bool bufferOk = false;
    const auto percent = buffer.toUInt(&bufferOk);
    if (!bufferOk || percent > 1000 || QString::number(percent) != buffer) return;
    if (m_privateScanUnverified || !privateInboxContext(account) || !receiptPositionValid(position) || privateReceiptBusy()
        || privateInboxBusy() || sendExecuteBusy() || sendReviewBusy() || approvalBusy())
        return;
    const auto inventory = QJsonDocument::fromJson(accountsJson().toUtf8()).array();
    bool owned = false;
    for (const auto& entry : inventory) {
        const auto a = entry.toObject();
        owned |= a.value("accountId").toString().toLower() == payer && a.value("accountKind").toString() == "public";
    }
    if (!owned) return;
    QJsonObject selected;
    for(const auto& row:QJsonDocument::fromJson(privateInboxJson().toUtf8()).object().value("messages").toArray())
        if(row.toObject().value("position")==QJsonValue(position))selected=row.toObject();
    if(selected.value("status")!=QJsonValue("pending")||selected.value("receivingAccount")!=account)return;
    const bool token=selected.value("creditKind")==QJsonValue("token");
    if(token&&!validReceiptTokenIdentity(selected))return;
    const auto reviewKey=privateReceiptReviewKey(account,position);
    if(m_unverifiedReceiptReviews.contains(reviewKey)){
        setPrivateReceiptReviewJson(compactReceiptJson({{"ok",false},{"accountId",account},{"position",position},
            {"code","receipt_review_unverified"},{"reviewOutcome","indeterminate"}}));
        return;
    }
    clearPrivateReceiptReview();
    const auto generation = ++m_privateReceiptGeneration;
    const auto scope = storagePath(), zone = zoneBindingJson();
    setPrivateReceiptBusy(true);
    m_logos->field_wallet.wallet_review_private_receiptAsyncResult(account,position,payer,buffer,
        [this,account,position,payer,buffer,generation,scope,zone,token,selected,reviewKey](logos::AsyncResult<QString> outcome) {
            setPrivateReceiptBusy(false);
            QJsonObject raw;
            const bool parsed = outcome.ok() && parseObject(outcome.value,raw);
            if (generation != m_privateReceiptGeneration || scope != storagePath() || zone != zoneBindingJson() ||
                m_privateScanUnverified || !privateInboxContext(account)) {
                if (parsed && scope == storagePath() && raw.value("ok").toBool() &&
                    raw.value("accountId").toString() == account && raw.value("position").toString() == position &&
                    !raw.value("approvalDigest").toString().isEmpty())
                    m_logos->field_wallet.wallet_cancel_private_receipt_reviewAsyncResult(
                        account,position,raw.value("approvalDigest").toString(),
                        [](logos::AsyncResult<QString>){},Timeout(30000));
                return;
            }
            if (!parsed || !raw.value("ok").toBool() ||
                raw.value("accountId").toString() != account || raw.value("position").toString() != position ||
                raw.value("payerId").toString() != payer || raw.value("bufferPercent").toString() != buffer || !receiptDecimalValid(raw.value("feeAtHead").toString()) ||
                !receiptDecimalValid(raw.value("reserveAtHead").toString()) || !receiptDecimalValid(raw.value("maxFee").toString()) ||
                !receiptDecimalValid(raw.value("amountBaseUnits").toString()) || raw.value("approvalDigest").toString().isEmpty() ||
                token!=(raw.value("creditKind")==QJsonValue("token")) ||
                (token&&(!validReceiptTokenTrust(raw)||raw.value("tokenDefinition")!=selected.value("tokenDefinition")||
                    raw.value("tokenProgram")!=selected.value("tokenProgram")||raw.value("publicationCommitment")!=selected.value("publicationCommitment")||raw.value("amountBaseUnits")!=selected.value("amountBaseUnits")))) {
                const auto code=!outcome.ok()?QStringLiteral("receipt_review_transport_unavailable"):
                    (!parsed||raw.value("ok")!=QJsonValue(false))?QStringLiteral("receipt_review_response_mismatch"):
                    safeReceiptReviewCode(raw.value("code").toString());
                const bool notSent=parsed&&raw.value("ok")==QJsonValue(false)&&
                    raw.value("accountId")==account&&raw.value("position")==position&&raw.value("payerId")==payer&&
                    raw.value("reviewOutcome")==QJsonValue("not_sent")&&receiptReviewNotSentCodes().contains(code);
                if(!notSent){
                    m_unverifiedReceiptReviews.insert(reviewKey,selected);
                    // Preserve the local lock even if the dialog is closed.
                    QJsonObject inbox;
                    if(parseObject(privateInboxJson(),inbox)&&inbox.value("accountId")==account){
                        auto rows=inbox.value("messages").toArray();
                        for(qsizetype i=0;i<rows.size();++i){
                            auto row=rows.at(i).toObject();
                            if(row.value("position")==position){row.insert("reviewUnverified",true);rows[i]=row;}
                        }
                        inbox.insert("messages",rows);
                        setPrivateInboxJson(compactReceiptJson(inbox));
                    }
                }
                setPrivateReceiptReviewJson(compactReceiptJson({{"ok",false},{"accountId",account},{"position",position},
                    {"code",code},{"reviewOutcome",notSent?"not_sent":"indeterminate"}}));
                return;
            }
            QJsonObject shown{{"ok",true},{"accountId",account},{"position",position},{"payerId",payer},
                {"estimatedGas",gasEstimate(raw)},
                {"gasLimit",isCanonicalDecimal(raw.value("gasLimit"),20) ? raw.value("gasLimit") : QJsonValue()},
                {"feeAtHead",raw.value("feeAtHead")},{"reserveAtHead",raw.value("reserveAtHead")},{"maxFee",raw.value("maxFee")},
                {"amountBaseUnits",raw.value("amountBaseUnits")},{"bufferPercent",buffer},{"approvalDigest",raw.value("approvalDigest")}};
            if(token){shown.insert("creditKind","token");shown.insert("tokenDefinition",raw.value("tokenDefinition"));
                shown.insert("tokenProgram",raw.value("tokenProgram"));shown.insert("tokenTrust",raw.value("tokenTrust"));shown.insert("publicationCommitment",raw.value("publicationCommitment"));}
            setPrivateReceiptReviewJson(compactReceiptJson(shown));
        }, Timeout(240000)); // composite quote; no automatic retry on timeout
}

void FieldWalletBackend::claimPrivateReceipt(QString account, QString position, QString digest)
{
    QJsonObject review;
    if (!parseObject(privateReceiptReviewJson(), review) || !review.value("ok").toBool() ||
        review.value("accountId").toString() != account || review.value("position").toString() != position ||
        review.value("approvalDigest").toString() != digest || digest.isEmpty())
        return;
    if(review.value("creditKind")=="token"){
        bool match=false;
        for(const auto& row:QJsonDocument::fromJson(privateInboxJson().toUtf8()).object().value("messages").toArray()){
            const auto selected=row.toObject();
            match|=selected.value("receivingAccount")==account&&selected.value("status")=="pending"&&
                selected.value("position")==position&&selected.value("creditKind")=="token"&&
                selected.value("tokenProgram")==review.value("tokenProgram")&&
                selected.value("tokenDefinition")==review.value("tokenDefinition")&&
                selected.value("amountBaseUnits")==review.value("amountBaseUnits")&&
                isHex64(review.value("publicationCommitment").toString())&&
                selected.value("publicationCommitment")==review.value("publicationCommitment");
        }
        if(!match)return;
    }
    receiptOperation(account,position,digest,true);
}

void FieldWalletBackend::checkPrivateReceipt(QString account, QString position)
{
    receiptOperation(account,position,QString(),false);
}

void FieldWalletBackend::receiptOperation(QString account, QString position, QString digest, bool claim)
{
    if ((claim && m_privateScanUnverified) || !privateInboxContext(account) || !receiptPositionValid(position) || privateReceiptBusy() ||
        privateInboxBusy() || sendExecuteBusy() || sendReviewBusy() || approvalBusy())
        return;
    const auto generation = ++m_privateReceiptGeneration;
    const auto scope = storagePath();
    setPrivateReceiptReviewJson(QString()); // exactly one dispatch for this review
    setPrivateReceiptOutcomeJson(QString());
    setPrivateReceiptBusy(true);
    auto done = [this,account,position,scope,generation](logos::AsyncResult<QString> outcome) {
        setPrivateReceiptBusy(false);
        if (generation != m_privateReceiptGeneration || scope != storagePath() ||
            !privateInboxContext(account)) return;
        QJsonObject raw;
        QString state = QStringLiteral("indeterminate");
        if (outcome.ok() && parseObject(outcome.value,raw) &&
            raw.value("accountId").toString() == account && raw.value("position").toString() == position) {
            const auto reported = raw.value("state").toString();
            if (reported == "indeterminate" || reported == "pending_review_required" || reported == "not_sent")
                state=reported;
            else if(raw.value("ok")==QJsonValue(true)&&(reported=="included"||reported=="submitted"||reported=="reverted")){
                const auto hash=raw.value("txHash").toString();
                if(isHex64(hash)&&hash==hash.toLower())state=reported;
            }
        }
        const auto txHash=raw.value("txHash").toString();
        setPrivateReceiptOutcomeJson(compactReceiptJson({{"accountId",account},{"position",position},
            {"state",state},{"code",raw.value("code").toString().left(64)},
            {"txHash",state=="submitted"||state=="included"||state=="reverted"?txHash:QString()}}));
        if (state == "included") {
            // Check status has already synced and verified the claim. Read
            // the updated balance directly rather than starting a competing
            // scan while the Inbox refresh is in flight.
            QJsonObject balance;
            if(parseObject(m_logos->field_wallet.wallet_get_balance(account),balance)
               &&balance.value("ok").toBool()&&scope==storagePath()&&account==accountId().toLower())
                setBalanceRaw(balance.value("balance").toString());
            refreshExecutionAvailability();
        }
        refreshWalletTransactions();
        refreshPrivateInbox(account);
    };
    if (claim)
        m_logos->field_wallet.wallet_claim_private_receiptAsyncResult(account,position,digest,done,Timeout(900000));
    else
        m_logos->field_wallet.wallet_check_private_receiptAsyncResult(account,position,done,Timeout(120000));
}

void FieldWalletBackend::publishReceivePrivateKeys(
    const QString& accountId, const QString& state,
    const QString& shareText, const QString& code)
{
    QJsonObject value{
        {QStringLiteral("accountId"), accountId},
        {QStringLiteral("state"), state},
    };
    if (!shareText.isEmpty())
        value.insert(QStringLiteral("shareText"), shareText);
    if (!code.isEmpty())
        value.insert(QStringLiteral("code"), code);
    setReceivePrivateKeysJson(QString::fromUtf8(
        QJsonDocument(value).toJson(QJsonDocument::Compact)));
}

// Read-only lookup for the Receive dialog of a private account: the public
// receive keys in the official two-line share format, never secret keys.
// The capability and the selected wallet/account must remain current.
void FieldWalletBackend::refreshReceivePrivateKeys(QString requestedAccountId)
{
    const quint64 generation = ++m_receivePrivateKeysGeneration;
    const QString id = requestedAccountId.trimmed().toLower();
    const QString scope = storagePath();
    const auto hex64 = [](const QString& value) {
        return value.size() == 64 && std::all_of(value.cbegin(), value.cend(), [](QChar c) {
            const ushort u=c.unicode();
            return (u>='0' && u<='9') || (u>='a' && u<='f');
        });
    };
    const auto available = [this] {
        return QJsonDocument::fromJson(releaseRoutesJson().toUtf8()).object()
            .value(QStringLiteral("foreignPrivateTransfer")) == QJsonValue(true);
    };
    const auto refuse = [this,id](const QString& code) {
        publishReceivePrivateKeys(id, QStringLiteral("unavailable"), QString(), code);
    };
    if (!available()) {
        refuse(QString::fromLatin1(field_wallet_ui::kRouteDisabledCode));
        return;
    }
    if (m_autoSyncInFlight || m_autoSyncAwaitingStatus) {
        refuse(QStringLiteral("sync_in_progress"));
        return;
    }
    if (!hex64(id) || scope.isEmpty() || walletState()!=QStringLiteral("open") ||
        id!=accountId().toLower() || accountKind()!=QStringLiteral("private")) {
        refuse(QStringLiteral("account_not_selected"));
        return;
    }

    publishReceivePrivateKeys(id, QStringLiteral("loading"), QString(), QString());
    m_logos->field_wallet.wallet_get_private_account_receive_keysAsyncResult(
        id,
        [this,id,scope,generation,hex64,available,refuse](logos::AsyncResult<QString> outcome) {
            if (generation!=m_receivePrivateKeysGeneration ||
                scope!=storagePath() || id!=accountId().toLower() ||
                walletState()!=QStringLiteral("open") || accountKind()!=QStringLiteral("private") ||
                !available())
                return;
            QJsonObject result;
            if (!outcome.ok() || !parseObject(outcome.value,result) ||
                result.value(QStringLiteral("ok"))!=QJsonValue(true) ||
                result.value(QStringLiteral("accountId")).toString()!=id ||
                !hex64(result.value(QStringLiteral("zoneId")).toString()) ||
                (m_readinessZone.size()==64 &&
                    result.value(QStringLiteral("zoneId")).toString()!=m_readinessZone)) {
                refuse(QStringLiteral("receive_keys_unavailable"));
                return;
            }
            const auto share=result.value(QStringLiteral("shareText")).toString();
            const auto keys=field_wallet_ui::parsePrivateReceiveKeys(share);
            if (!keys || field_wallet_ui::privateReceiveKeysShareText(*keys)!=share) {
                refuse(QStringLiteral("receive_keys_invalid"));
                return;
            }
            publishReceivePrivateKeys(id,QStringLiteral("ready"),share,QString());
        },
        Timeout(30000));
}

void FieldWalletBackend::publishReceiveInitialKey(
    const QString& accountId, const QString& state,
    const QString& initialKey, const QString& code)
{
    QJsonObject value{
        {QStringLiteral("accountId"), accountId},
        {QStringLiteral("state"), state},
    };
    if (!initialKey.isEmpty())
        value.insert(QStringLiteral("initialKey"), initialKey);
    if (!code.isEmpty())
        value.insert(QStringLiteral("code"), code);
    setReceiveInitialKeyJson(QString::fromUtf8(
        QJsonDocument(value).toJson(QJsonDocument::Compact)));
}

// Read-only lookup for the Receive dialog. The answer is published only for
// the request that is still current (same generation), for the account that
// is still selected and public, naming that account, and with a key that
// derives it; anything else is unavailable, never a guessed key.
void FieldWalletBackend::refreshReceiveInitialKey(QString requestedAccountId)
{
    if (m_autoSyncInFlight || m_autoSyncAwaitingStatus)
        return;
    ++m_receiveKeyGeneration;
    const quint64 generation = m_receiveKeyGeneration;
    const QString id = requestedAccountId.trimmed().toLower();

    const bool lowerHex64 = id.size() == 64 &&
        std::all_of(id.cbegin(), id.cend(), [](QChar c) {
            const ushort u = c.unicode();
            return (u >= '0' && u <= '9') || (u >= 'a' && u <= 'f');
        });

    if (!lowerHex64 || walletState() != QStringLiteral("open") ||
        id != accountId().toLower()) {
        publishReceiveInitialKey(id, QStringLiteral("unavailable"), QString(),
                                 QStringLiteral("account_not_selected"));
        return;
    }
    if (accountKind() != QStringLiteral("public")) {
        publishReceiveInitialKey(id, QStringLiteral("unavailable"), QString(),
                                 QStringLiteral("account_not_public"));
        return;
    }

    publishReceiveInitialKey(id, QStringLiteral("loading"), QString(), QString());

    m_logos->field_wallet.wallet_get_public_account_initial_keyAsyncResult(
        id,
        [this, id, generation](logos::AsyncResult<QString> outcome) {
            if (generation != m_receiveKeyGeneration)
                return;
            if (id != accountId().toLower() ||
                accountKind() != QStringLiteral("public") ||
                walletState() != QStringLiteral("open")) {
                publishReceiveInitialKey(id, QStringLiteral("unavailable"), QString(),
                                         QStringLiteral("account_changed"));
                return;
            }
            QJsonObject result;
            if (!outcome.ok() || !parseObject(outcome.value, result)) {
                publishReceiveInitialKey(id, QStringLiteral("unavailable"), QString(),
                                         QStringLiteral("initial_key_unavailable"));
                return;
            }
            if (!result.value(QStringLiteral("ok")).toBool()) {
                const QString code = result.value(QStringLiteral("code")).toString();
                const bool known = !code.isEmpty() && code.size() <= 64 &&
                    std::all_of(code.cbegin(), code.cend(), [](QChar c) {
                        return (c >= 'a' && c <= 'z') || c == '_';
                    });
                publishReceiveInitialKey(id, QStringLiteral("unavailable"), QString(),
                                         known ? code : QStringLiteral("initial_key_unavailable"));
                return;
            }
            const QString key = result.value(QStringLiteral("initialKey")).toString();
            if (result.value(QStringLiteral("accountId")).toString() != id ||
                !field_wallet_ui::initialKeyDerivesAccount(key, id)) {
                publishReceiveInitialKey(id, QStringLiteral("unavailable"), QString(),
                                         QStringLiteral("initial_key_unverified"));
                return;
            }
            publishReceiveInitialKey(id, QStringLiteral("ready"), key, QString());
        },
        Timeout(30000));
}

// ---------------------------------------------------------------------------
// Connections (Dec 20 candidate): one reviewed snapshot of pending requests
// and connected apps; every action is bound to the snapshot that was shown.

namespace {

QString connectionCompact(const QJsonObject& value)
{
    return QString::fromUtf8(
        QJsonDocument(value).toJson(QJsonDocument::Compact));
}

QString connectionCompactArray(const QJsonArray& value)
{
    return QString::fromUtf8(
        QJsonDocument(value).toJson(QJsonDocument::Compact));
}

bool connectionHex(const QString& value, int length)
{
    if (value.size() != length)
        return false;

    for (const auto c : value) {
        if (!((c >= QLatin1Char('0') && c <= QLatin1Char('9')) ||
              (c >= QLatin1Char('a') && c <= QLatin1Char('f'))))
            return false;
    }
    return true;
}

bool connectionKind(const QString& value)
{
    return value == QStringLiteral("public") ||
           value == QStringLiteral("private");
}

bool connectionCapsValid(const QJsonValue& value)
{
    if (!value.isArray())
        return false;

    const auto caps = value.toArray();
    if (caps.isEmpty() || caps.size() > 4)
        return false;

    QJsonArray seen;

    for (const auto& cap : caps) {
        if (!cap.isString() || seen.contains(cap))
            return false;

        const auto name = cap.toString();

        // Field Core names the program capability public_program.propose.
        if (name != QStringLiteral("account.identity.read") &&
            name != QStringLiteral("account.balance.read") &&
            name != QStringLiteral("transaction.propose") &&
            name != QStringLiteral("public_program.propose") &&
            name != QStringLiteral("program.public.propose") &&
            name != QStringLiteral("account.private.access"))
            return false;

        seen.append(cap);
    }
    return true;
}

bool connectionIdentityValid(const QJsonObject& value)
{
    const auto name = value.value(QStringLiteral("moduleName"));
    const auto instance = value.value(QStringLiteral("moduleInstance"));

    return name.isString() && instance.isString() &&
           !name.toString().isEmpty() &&
           name.toString().toUtf8().size() <= 256 &&
           instance.toString().toUtf8().size() <= 256;
}

bool connectionOk(const QJsonObject& value)
{
    const auto ok = value.value(QStringLiteral("ok"));
    return ok.isBool() && ok.toBool();
}

bool connectionSnapshotValid(const QJsonObject& value)
{
    if (!connectionOk(value) ||
        !value.value(QStringLiteral("walletScope")).isString() ||
        value.value(QStringLiteral("walletScope")).toString().isEmpty() ||
        !value.value(QStringLiteral("zoneId")).isString() ||
        !connectionHex(value.value(QStringLiteral("zoneId")).toString(), 64) ||
        !value.value(QStringLiteral("generation")).isString() ||
        !value.value(QStringLiteral("sessionId")).isString() ||
        !connectionHex(value.value(QStringLiteral("sessionId")).toString(), 32) ||
        !value.value(QStringLiteral("requests")).isArray() ||
        !value.value(QStringLiteral("apps")).isArray())
        return false;

    bool converted = false;
    const auto generation =
        value.value(QStringLiteral("generation")).toString();
    const auto number = generation.toULongLong(&converted);

    if (!converted || number == 0 ||
        QString::number(number) != generation)
        return false;

    QJsonArray requestIds;
    for (const auto& item : value.value(QStringLiteral("requests")).toArray()) {
        if (!item.isObject())
            return false;

        const auto request = item.toObject();
        const auto id = request.value(QStringLiteral("requestId"));

        if (!id.isString() || !connectionHex(id.toString(), 32) ||
            id.toString() == QString(32, QLatin1Char('0')) ||
            requestIds.contains(id) ||
            !connectionIdentityValid(request) ||
            !connectionCapsValid(request.value(QStringLiteral("capabilities"))))
            return false;

        requestIds.append(id);
    }

    QJsonArray identities;

    for (const auto& item : value.value(QStringLiteral("apps")).toArray()) {
        if (!item.isObject())
            return false;

        const auto app = item.toObject();
        if (!connectionIdentityValid(app) ||
            !app.value(QStringLiteral("grants")).isArray())
            return false;

        const auto grants = app.value(QStringLiteral("grants")).toArray();
        if (grants.isEmpty())
            return false;

        const QJsonValue identity(QJsonArray{
            app.value(QStringLiteral("moduleName")),
            app.value(QStringLiteral("moduleInstance"))
        });

        if (identities.contains(identity))
            return false;

        identities.append(identity);

        QJsonArray accounts;
        for (const auto& itemGrant : grants) {
            if (!itemGrant.isObject())
                return false;

            const auto grant = itemGrant.toObject();
            const auto id = grant.value(QStringLiteral("accountId"));
            const auto kind = grant.value(QStringLiteral("accountKind"));

            if (!id.isString() || !connectionHex(id.toString(), 64) ||
                !kind.isString() || !connectionKind(kind.toString()) ||
                accounts.contains(id) ||
                !connectionCapsValid(grant.value(QStringLiteral("capabilities"))))
                return false;

            accounts.append(id);
        }
    }

    return true;
}

QString connectionSafeCode(QString code)
{
    if (code.isEmpty() || code.size() > 96)
        return QStringLiteral("connection_failed");

    for (const auto c : code) {
        if (!((c >= QLatin1Char('a') && c <= QLatin1Char('z')) ||
              (c >= QLatin1Char('0') && c <= QLatin1Char('9')) ||
              c == QLatin1Char('_')))
            return QStringLiteral("connection_failed");
    }

    return code;
}

} // namespace

void FieldWalletBackend::invalidateConnections()
{
    ++m_connectionGeneration;
    setConnectionSnapshotJson(QStringLiteral("{}"));

    // An unknown mutation outcome stays visible across context changes: the
    // user must learn that an approval or disconnect may have applied.
    if (QJsonDocument::fromJson(connectionResult().toUtf8()).object()
            .value(QStringLiteral("state")).toString() != QStringLiteral("unknown")) {
        setConnectionError(QString());
        setConnectionResult(QString());
    }

    // An outstanding operation still owns the busy flag.
    // Invalidation must not allow overlapping mutations.
}

bool FieldWalletBackend::connectionContextAvailable() const
{
    return walletState() == QStringLiteral("open") &&
           !storagePath().isEmpty() &&
           !walletBusy() && !walletSwitchBusy() &&
           !zoneBindingBusy() && accountsLoaded();
}

void FieldWalletBackend::refreshConnections()
{
    if (m_autoSyncInFlight || m_autoSyncAwaitingStatus)
        return;
    if (connectionBusy() || !connectionContextAvailable())
        return;

    const auto generation = m_connectionGeneration;
    setConnectionBusy(true);
    setConnectionError(QString());

    // Field Core lists pending connection requests and connected apps
    // separately; the reviewed snapshot carries both, with this session's
    // inventory generation, so any action is bound to what was shown.
    const auto fail = [this](const QJsonObject& result, bool answered) {
        // A failed refresh never vouches for the snapshot on screen: the next
        // successful one starts a new generation.
        m_connectionInventoryContent.clear();
        m_connectionInventorySnapshot.clear();
        if (!answered) {
            setConnectionError(QStringLiteral("connection_inventory_unavailable"));
        } else {
            const QString code = connectionSafeCode(
                resultCode(result, QStringLiteral("connection_inventory_failed")));
            if (code != QStringLiteral("operation_in_progress"))
                setConnectionSnapshotJson(QStringLiteral("{}"));
            setConnectionError(code);
        }
        setConnectionBusy(false);
    };

    m_logos->field_wallet.approval_list_connection_requestsAsyncResult(
        [this, generation, fail](logos::AsyncResult<QString> outcome) {
            if (generation != m_connectionGeneration || !connectionContextAvailable()) {
                setConnectionBusy(false);
                return;
            }
            QJsonObject requests;
            if (!outcome.ok() || !parseObject(outcome.value, requests)) {
                fail(requests, false);
                return;
            }
            if (!connectionOk(requests)) {
                fail(requests, true);
                return;
            }
            m_logos->field_wallet.approval_list_connected_appsAsyncResult(
                [this, generation, fail, requests](logos::AsyncResult<QString> outcome) {
                    if (generation != m_connectionGeneration || !connectionContextAvailable()) {
                        setConnectionBusy(false);
                        return;
                    }
                    QJsonObject apps;
                    if (!outcome.ok() || !parseObject(outcome.value, apps)) {
                        fail(apps, false);
                        return;
                    }
                    if (!connectionOk(apps)) {
                        fail(apps, true);
                        return;
                    }
                    QJsonObject snapshot{
                        {QStringLiteral("ok"), true},
                        {QStringLiteral("walletScope"), apps.value(QStringLiteral("walletScope"))},
                        {QStringLiteral("zoneId"), apps.value(QStringLiteral("zoneId"))},
                        {QStringLiteral("sessionId"), m_connectionSession},
                        {QStringLiteral("requests"), requests.value(QStringLiteral("requests"))},
                        {QStringLiteral("apps"), apps.value(QStringLiteral("apps"))},
                    };
                    // A refresh that finds exactly the same wallet, zone,
                    // session, requests and grants keeps the snapshot (and its
                    // generation) the user is reviewing. Any material change,
                    // or anything that cleared the snapshot in between (a
                    // failed refresh, a context change), starts a new
                    // generation, which invalidates the open review. Core
                    // revalidates every action regardless.
                    const QString content = connectionCompact(snapshot);
                    const bool unchanged = !m_connectionInventoryContent.isEmpty() &&
                        content == m_connectionInventoryContent &&
                        connectionSnapshotJson() == m_connectionInventorySnapshot;
                    snapshot.insert(QStringLiteral("generation"), QString::number(
                        unchanged ? m_connectionInventory : ++m_connectionInventory));
                    if (!connectionSnapshotValid(snapshot)) {
                        m_connectionInventoryContent.clear();
                        m_connectionInventorySnapshot.clear();
                        setConnectionSnapshotJson(QStringLiteral("{}"));
                        setConnectionError(QStringLiteral("invalid_connection_inventory"));
                    } else if (!unchanged) {
                        m_connectionInventoryContent = content;
                        m_connectionInventorySnapshot = connectionCompact(snapshot);
                        setConnectionSnapshotJson(m_connectionInventorySnapshot);
                    }
                    setConnectionBusy(false);
                }, Timeout(30000));
        }, Timeout(30000));
}

void FieldWalletBackend::approveConnection(
    QString reviewedSnapshot, QString requestId,
    QString accountId, QString accountKind)
{
    connectionAction(QStringLiteral("approve"), reviewedSnapshot,
                     requestId, QString(), accountId, accountKind);
}

void FieldWalletBackend::rejectConnection(
    QString reviewedSnapshot, QString requestId)
{
    connectionAction(QStringLiteral("reject"), reviewedSnapshot,
                     requestId, QString(), QString(), QString());
}

void FieldWalletBackend::disconnectApp(
    QString reviewedSnapshot, QString moduleName, QString moduleInstance)
{
    connectionAction(QStringLiteral("disconnect"), reviewedSnapshot,
                     moduleName, moduleInstance, QString(), QString());
}

void FieldWalletBackend::connectionAction(
    QString action, QString reviewedSnapshot, QString target,
    QString instance, QString accountId, QString accountKind)
{
    if (m_autoSyncInFlight || m_autoSyncAwaitingStatus)
        return;
    if (connectionBusy())
        return;

    setConnectionResult(QString());
    setConnectionError(QString());

    QJsonObject snapshot;

    if (!connectionContextAvailable() ||
        reviewedSnapshot != connectionSnapshotJson() ||
        !parseObject(reviewedSnapshot, snapshot) ||
        !connectionSnapshotValid(snapshot)) {
        setConnectionError(QStringLiteral("connection_review_stale"));
        return;
    }

    const bool disconnect = action == QStringLiteral("disconnect");
    const bool approve = action == QStringLiteral("approve");

    QJsonArray caps;
    QJsonArray reviewedGrants;
    bool found = false;

    if (disconnect) {
        for (const auto& item : snapshot.value(QStringLiteral("apps")).toArray()) {
            const auto app = item.toObject();

            if (app.value(QStringLiteral("moduleName")).toString() == target &&
                app.value(QStringLiteral("moduleInstance")).toString() == instance) {
                reviewedGrants = app.value(QStringLiteral("grants")).toArray();
                found = true;
                break;
            }
        }
    } else {
        for (const auto& item : snapshot.value(QStringLiteral("requests")).toArray()) {
            const auto request = item.toObject();

            if (request.value(QStringLiteral("requestId")).toString() == target) {
                found = true;
                caps = request.value(QStringLiteral("capabilities")).toArray();
                break;
            }
        }
    }

    if (!found) {
        setConnectionError(QStringLiteral("connection_target_missing"));
        return;
    }

    if (approve) {
        bool owned = false;
        const auto inventory =
            QJsonDocument::fromJson(accountsJson().toUtf8());

        for (const auto& item : inventory.array()) {
            const auto account = item.toObject();

            if (account.value(QStringLiteral("accountId")).toString() == accountId &&
                account.value(QStringLiteral("accountKind")).toString() == accountKind) {
                owned = true;
                break;
            }
        }

        // A public connection grants one public account; a private-access
        // request (CK4) is approved separately for one private account.
        const bool privateAccess = caps.contains(QJsonValue(QStringLiteral("account.private.access")));
        if (!owned || !connectionHex(accountId, 64) ||
            accountKind != (privateAccess ? QStringLiteral("private") : QStringLiteral("public"))) {
            setConnectionError(QStringLiteral("connection_account_unavailable"));
            return;
        }
    }

    const auto generation = m_connectionGeneration;
    setConnectionBusy(true);

    const auto complete =
        [this, generation, action, target, instance, accountId, accountKind, caps]
        (logos::AsyncResult<QString> outcome) {
            if (generation != m_connectionGeneration ||
                !connectionContextAvailable()) {
                // The wallet context changed while Core decided. The mutation
                // may or may not have applied: report it as unknown. Never
                // retry; only a fresh inventory shows what happened.
                const QString unknown = QStringLiteral("connection_outcome_unknown");
                setConnectionError(unknown);
                setConnectionResult(connectionCompact(QJsonObject{
                    {QStringLiteral("action"), action},
                    {QStringLiteral("target"), target},
                    {QStringLiteral("instance"), instance},
                    {QStringLiteral("state"), QStringLiteral("unknown")},
                    {QStringLiteral("code"), unknown}
                }));
                setConnectionBusy(false);
                return;
            }

            QJsonObject result;
            QString state = QStringLiteral("unknown");
            QString code = QStringLiteral("connection_outcome_unknown");
            bool cleanupPending = false;
            // Proposals the wallet rejected durably; null when not reported.
            QJsonValue rejectedProposals;

            if (outcome.ok() && parseObject(outcome.value, result) &&
                result.value(QStringLiteral("ok")).isBool()) {
                if (!connectionOk(result)) {
                    state = QStringLiteral("refused");
                    code = connectionSafeCode(
                        resultCode(result, QStringLiteral("connection_failed")));
                } else {
                    bool matches = false;

                    const auto status =
                        result.value(QStringLiteral("status")).toString();

                    if (action == QStringLiteral("disconnect")) {
                        matches = status == QStringLiteral("disconnected");
                    } else {
                        matches =
                            result.value(QStringLiteral("requestId")).toString() == target &&
                            status == (action == QStringLiteral("approve")
                                ? QStringLiteral("approved")
                                : QStringLiteral("rejected"));

                        if (action == QStringLiteral("approve")) {
                            const auto returnedCaps =
                                result.value(QStringLiteral("capabilities"));

                            matches = matches &&
                                result.value(QStringLiteral("accountId")).toString() == accountId &&
                                result.value(QStringLiteral("accountKind")).toString() == accountKind &&
                                connectionCapsValid(returnedCaps) &&
                                returnedCaps.toArray().size() == caps.size();

                            for (const auto& cap : caps)
                                matches = matches && returnedCaps.toArray().contains(cap);
                        }
                    }

                    if (matches) {
                        state = QStringLiteral("applied");
                        code.clear();
                        const bool disconnected = action == QStringLiteral("disconnect");
                        cleanupPending = disconnected &&
                            result.value(QStringLiteral("proposalCleanupPending")).isBool() &&
                            result.value(QStringLiteral("proposalCleanupPending")).toBool();

                        const auto count = result.contains(QStringLiteral("rejectedTransactionRequests"))
                            ? result.value(QStringLiteral("rejectedTransactionRequests"))
                            : result.value(QStringLiteral("closedRequests"));
                        if (action != QStringLiteral("reject") && !cleanupPending &&
                            count.isDouble() && count.toDouble() >= 0 &&
                            count.toDouble() <= 1e9 &&
                            count.toDouble() == static_cast<double>(count.toInteger()))
                            rejectedProposals = count.toInteger();
                    }
                }
            }

            setConnectionSnapshotJson(QStringLiteral("{}"));
            setConnectionError(code);
            setConnectionResult(connectionCompact(QJsonObject{
                {QStringLiteral("action"), action},
                {QStringLiteral("target"), target},
                {QStringLiteral("instance"), instance},
                {QStringLiteral("state"), state},
                {QStringLiteral("code"), code},
                {QStringLiteral("cleanupPending"), cleanupPending},
                {QStringLiteral("rejectedProposals"), rejectedProposals}
            }));
            setConnectionBusy(false);

            // Only an inventory refresh may follow. Never retry a mutation.
        };

    if (disconnect) {
        // Field Core re-checks the reviewed wallet scope and zone.
        Q_UNUSED(reviewedGrants);
        m_logos->field_wallet.approval_disconnect_appAsyncResult(
            target, instance,
            snapshot.value(QStringLiteral("walletScope")).toString(),
            snapshot.value(QStringLiteral("zoneId")).toString(),
            complete, Timeout(30000));
    } else if (approve) {
        m_logos->field_wallet.approval_approve_connectionAsyncResult(
            target, accountId, complete, Timeout(30000));
    } else {
        m_logos->field_wallet.approval_reject_connectionAsyncResult(
            target, complete, Timeout(30000));
    }
}



// ---------------------------------------------------------------------------
// Remaining candidate routes. Each is either read-only, or closed on
// official LEZ Core 0.8.1 with the reason below; closed routes never reach
// Field Core.

void FieldWalletBackend::clearTokenTransferPreflight()
{
    ++m_tokenPreflightGeneration;
    setTokenTransferPreflightJson(QString());
}

void FieldWalletBackend::preflightTokenTransfer(
    QString recipientAddress, QString amountRaw)
{
    if (m_autoSyncInFlight || m_autoSyncAwaitingStatus)
        return;
    clearTokenTransferPreflight();

    const quint64 generation = m_tokenPreflightGeneration;

    const auto publish = [this](const QJsonObject& result) {
        setTokenTransferPreflightJson(QString::fromUtf8(
            QJsonDocument(result).toJson(QJsonDocument::Compact)));
    };

    const auto fail = [publish](const QString& code) {
        publish({
            {"state", "refused"},
            {"code", code},
            {"previewSupported", false},
            {"executionSupported", false}
        });
    };

    if (walletState() != QStringLiteral("open") ||
        !accountsLoaded() || walletBusy() ||
        walletSwitchBusy() || accountBusy() ||
        accountKind() != QStringLiteral("public") ||
        storagePath().isEmpty()) {
        fail(QStringLiteral("wallet_not_ready"));
        return;
    }

    const QString snapshot = tokenDiscoveryJson();
    const QString storage = storagePath();
    const QString sender = accountId().toLower();
    const QString zone = m_readinessZone;

    QJsonObject token;

    if (!parseObject(snapshot, token) ||
        token.value("state").toString() != "ready" ||
        token.value("programVerified") != QJsonValue(true) ||
        token.value("holdingStatus").toString() != "initialized" ||
        token.value("accountId").toString() != sender ||
        token.value("zoneId").toString() != zone ||
        !validTokenIdentity(sender) ||
        !validTokenIdentity(zone)) {
        fail(QStringLiteral("token_context_unverified"));
        return;
    }

    const QString definition =
        token.value("definitionId").toString();
    const QString program =
        token.value("programId").toString();

    if (!validTokenIdentity(definition) ||
        !validTokenIdentity(program)) {
        fail(QStringLiteral("token_context_unverified"));
        return;
    }

    const auto recipient =
        field_wallet_ui::accountIdHexFromAddress(recipientAddress);

    if (!recipient || *recipient == sender) {
        fail(QStringLiteral("invalid_recipient"));
        return;
    }

    const auto amount = field_wallet_ui::decimalToLe16Hex(amountRaw);

    if (!amount || amount->size() != 32 ||
        *amount == QString(32, QLatin1Char('0'))) {
        fail(QStringLiteral("invalid_amount"));
        return;
    }

    const QJsonObject identity{
        {"accountId", sender},
        {"destinationAccountId", *recipient},
        {"definitionId", definition},
        {"programId", program},
        {"zoneId", zone},
        {"amountLe16Hex", *amount}
    };

    auto pending = identity;
    pending.insert("state", "checking");
    pending.insert("previewSupported", false);
    pending.insert("executionSupported", false);
    publish(pending);

    const auto current = [
        this, generation, snapshot, storage, sender, zone
    ]() {
        return generation == m_tokenPreflightGeneration &&
            tokenDiscoveryJson() == snapshot &&
            storagePath() == storage &&
            accountId().toLower() == sender &&
            m_readinessZone == zone &&
            walletState() == QStringLiteral("open") &&
            accountsLoaded() &&
            accountKind() == QStringLiteral("public") &&
            !walletBusy() && !walletSwitchBusy() && !accountBusy();
    };

    m_logos->field_wallet.wallet_preflight_token_transferAsyncResult(
        sender, *recipient, definition, program, *amount, zone,
        [this, generation, current, identity, publish, fail](
            logos::AsyncResult<QString> outcome) {

            if (generation != m_tokenPreflightGeneration)
                return;

            if (!current()) {
                clearTokenTransferPreflight();
                return;
            }

            QJsonObject result;

            if (!outcome.ok() ||
                !parseObject(outcome.value, result) ||
                !result.value("ok").isBool()) {
                fail(QStringLiteral("preflight_unavailable"));
                return;
            }

            if (!result.value("ok").toBool()) {
                const QString code = result.value("code").toString();

                const QStringList known{
                    "permission_denied",
                    "wallet_not_ready",
                    "wallet_context_changed",
                    "wallet_context_unverified",
                    "token_zone_unverified",
                    "token_transfer_invalid",
                    "token_discovery_failed",
                    "token_deployment_unverified",
                    "software_signer_required",
                    "token_sender_not_owned_public",
                    "token_recipient_not_public",
                    "token_sender_unverified",
                    "token_recipient_unverified",
                    "token_sender_holding_invalid",
                    "token_recipient_holding_invalid",
                    "token_amount_zero",
                    "token_balance_insufficient",
                    "token_recipient_balance_overflow",
                    "account_persistence_unverified"
                };

                fail(known.contains(code)
                    ? code : QStringLiteral("preflight_refused"));
                return;
            }

            for (auto it = identity.constBegin();
                 it != identity.constEnd(); ++it) {
                if (result.value(it.key()) != it.value()) {
                    fail(QStringLiteral("preflight_identity_mismatch"));
                    return;
                }
            }

            // A public unsigned estimate is guidance only, never an approval.
            if (result.value("previewSupported") != QJsonValue(false) ||
                result.value("executionSupported") != QJsonValue(false)) {
                fail(QStringLiteral("preflight_invalid"));
                return;
            }

            auto verified = identity;
            verified.insert("state", "verified");
            verified.insert("previewSupported", false);
            verified.insert("executionSupported", false);
            // The readable effect (asset, amount, recipient, verified
            // program), passed on only when it names exactly these terms and
            // never claims a write is available.
            const QJsonObject effect = result.value("effectPreview").toObject();
            if (!effect.isEmpty() &&
                effect.value("kind") == QStringLiteral("token_transfer") &&
                effect.value("programVerified") == QJsonValue(true) &&
                effect.value("zoneId") == identity.value("zoneId") &&
                field_wallet_ui::decimalToLe16Hex(effect.value("amountRaw").toString()) ==
                    std::optional<QString>(identity.value("amountLe16Hex").toString()) &&
                effect.value("writeAvailable") == QJsonValue(false) &&
                effect.value("programId") == identity.value("programId") &&
                effect.value("recipient") == identity.value("destinationAccountId") &&
                effect.value("asset").toObject().value("definitionId") == identity.value("definitionId") &&
                effect.value("summary").isString() && effect.value("summary").toString().size() <= 400)
                verified.insert("effectPreview", effect);

            const auto fee = result.value("unsignedFee").toObject();
            if (verified.contains("effectPreview") && fee.size() == 5 &&
                isCanonicalU128(fee.value("height").toString()) &&
                isCanonicalU128(fee.value("cycles").toString()) &&
                isCanonicalU128(fee.value("gas_limit").toString()) &&
                isCanonicalU128(fee.value("fee_at_head").toString()) &&
                isCanonicalU128(fee.value("reserve_at_head").toString()))
                verified.insert("unsignedFee", fee);

            publish(verified);
        },
        Timeout(60000));
}

// Preparation only creates a pending request. Signing is exclusive to Requests.
void FieldWalletBackend::queueTokenRequest(bool transfer)
{
    QJsonObject token, check;
    if (!m_logos || walletState() != "open" || m_autoSyncInFlight || m_autoSyncAwaitingStatus || !parseObject(tokenDiscoveryJson(), token) ||
        token.value("state") != QJsonValue("ready") || token.contains("requestState") ||
        token.value("tokenReviewAvailable") != QJsonValue(true) ||
        (token.value("accountKind") != QJsonValue("public") &&
            (transfer || token.value("accountKind") != QJsonValue("private"))) ||
        token.value("accountId").toString() != accountId().toLower() ||
        token.value("zoneId").toString() != m_readinessZone ||
        token.value("holdingStatus").toString() != (transfer ? "initialized" : "not_initialized")) return;
    const auto definition = token.value("definitionId").toString();
    QString bytes = "01" + definition;
    if (transfer) {
        if (!parseObject(tokenTransferPreflightJson(), check) ||
            check.value("state") != QJsonValue("verified") ||
            !validTokenIdentity(check.value("destinationAccountId").toString()) ||
            check.value("amountLe16Hex").toString().size() != 32) return;
        for (const auto key : {"accountId","definitionId","programId","zoneId"})
            if (check.value(key) != token.value(key)) return;
        bytes = "02" + check.value("destinationAccountId").toString() + check.value("amountLe16Hex").toString();
    }
    token.insert("requestState", "saving");
    const auto snapshot = compactJson(token);
    const auto wallet = storagePath();
    setTokenDiscoveryJson(snapshot);
    m_logos->field_wallet.wallet_prepare_token_callAsyncResult(
        token.value("accountId").toString(), token.value("zoneId").toString(),
        token.value("programId").toString(), definition, bytes,
        [this,wallet,snapshot,token,transfer](logos::AsyncResult<QString> reply) mutable {
            if (wallet != storagePath()) return;
            QJsonObject result;
            const bool known = reply.ok() && parseObject(reply.value,result) && result.value("ok").isBool();
            const bool saved = known && result.value("ok").toBool() &&
                result.value("requestId").toVariant().toULongLong() > 0;
            if(saved&&!transfer)rememberHoldingInitialization(wallet,token,result.value("requestId").toVariant().toULongLong(),token.value("accountKind")=="private"?"private":"direct");
            if (snapshot == tokenDiscoveryJson()) {
                token.insert("requestState", saved ? "queued" :
                    known && !result.value("ok").toBool() ? "refused" : "unknown");
                if (saved) token.insert("queuedRequestId", QString::number(result.value("requestId").toVariant().toULongLong()));
                setTokenDiscoveryJson(compactJson(token));
            }
            refreshApprovals();
        }, Timeout(60000));
}
void FieldWalletBackend::prepareTokenInitialization() { queueTokenRequest(false); }
void FieldWalletBackend::reviewTokenInitialization() {}
void FieldWalletBackend::reviewTokenInitializationWithTip(QString) {}
void FieldWalletBackend::executeTokenInitialization(QString) {}
void FieldWalletBackend::cancelPendingTokenInitialization(qulonglong) {}
void FieldWalletBackend::resumePendingTokenInitialization(qulonglong) {}
void FieldWalletBackend::prepareTokenTransfer() { queueTokenRequest(true); }
void FieldWalletBackend::clearAssociatedTokenRecipient()
{
    ++m_associatedTokenRecipientGeneration;
    setAssociatedTokenRecipientJson(QString());
}
namespace {
bool recipientVerificationPending(const QJsonObject& r) {
    return r.value("ok")==false && r.value("code")=="recipient_verification_in_progress" && r.value("retryable")==true;
}
}
void FieldWalletBackend::resolveAssociatedTokenRecipient(QString owner, QString destinationKind)
{
    clearAssociatedTokenRecipient();
    const auto normalized=field_wallet_ui::accountIdHexFromAddress(owner);
    QJsonObject token;
    if(!normalized || destinationKind!="auto" || !m_logos || walletState()!="open" || !accountsLoaded() ||
       walletBusy() || walletSwitchBusy() || accountBusy() ||
       m_autoSyncInFlight || m_autoSyncAwaitingStatus ||
       !parseObject(tokenDiscoveryJson(),token) || token.value("state")!="ready" ||
       (accountKind()=="public" ? token.value("associatedTokenReviewAvailable")!=true :
          accountKind()=="private" ? token.value("publicTokenRecipientResolutionAvailable")!=true : true) ||
       token.value("accountKind")!=accountKind() || token.value("accountId")!=accountId().toLower() ||
       token.value("zoneId")!=m_readinessZone || token.contains("requestState"))return;
    owner=*normalized;
    const auto wallet=storagePath(), snapshot=tokenDiscoveryJson();
    const auto generation=m_associatedTokenRecipientGeneration;
    const auto discovery=m_tokenDiscoveryGeneration;
    const bool owned=ownedAccountKind(accountsJson(),owner)=="public";
    const auto current=[this,wallet,snapshot,generation,discovery](){
        return wallet==storagePath()&&snapshot==tokenDiscoveryJson()&&generation==m_associatedTokenRecipientGeneration&&discovery==m_tokenDiscoveryGeneration;
    };
    auto publish=[this,token,owner](QJsonObject r){
        r.insert("destinationInput",owner);
        for(const auto* key:{"accountId","zoneId","programId","definitionId"})r.insert(key,token.value(key));
        setAssociatedTokenRecipientJson(compactJson(r));
    };
    auto parse=[token,owner](logos::AsyncResult<QString> reply,const QString& kind) -> std::optional<QJsonObject> {
        QJsonObject r;
        if(!reply.ok()||!parseObject(reply.value,r)||r.value("ok")!=true)return std::nullopt;
        for(const auto* key:{"zoneId","programId","definitionId"})
            if(r.value(key)!=token.value(key))return std::nullopt;
        return verifiedPublicHolding(r,owner,kind);
    };
    publish({{"state","checking"}});
    const auto zone=token.value("zoneId").toString(),program=token.value("programId").toString(),definition=token.value("definitionId").toString();
    m_logos->field_wallet.wallet_resolve_associated_token_recipientAsyncResult(owner,zone,program,definition,"holding",
        [this,current,publish,parse,owner,zone,program,definition,owned](logos::AsyncResult<QString> reply){
            if(!current())return;
            const auto raw=parse(reply,"holding");
            if(!raw || raw->value("holdingStatus")=="unable_to_verify") {
                QJsonObject status;
                publish({{"state",reply.ok()&&parseObject(reply.value,status)&&recipientVerificationPending(status)?"verification_pending":"unavailable"}});
                return;
            }
            const bool rawReady=raw->value("holdingStatus")=="initialized";
            if(rawReady&&!owned){publish({{"state","ready"},{"holdings",QJsonArray{*raw}}});return;}
            m_logos->field_wallet.wallet_resolve_associated_token_recipientAsyncResult(owner,zone,program,definition,"associated",
                [current,publish,parse,raw,rawReady,owned](logos::AsyncResult<QString> associatedReply){
                    if(!current())return;
                    const auto associated=parse(associatedReply,"associated");
                    if(!associated || associated->value("holdingStatus")=="unable_to_verify"){
                        if(rawReady)publish({{"state","ready"},{"holdings",QJsonArray{*raw}}});
                        else {
                            QJsonObject status;
                            const bool known=associatedReply.ok()&&parseObject(associatedReply.value,status)&&status.value("ok")==false;
                            const bool rawRequired=known&&(status.value("code")=="recipient_owner_authority_unverified"||
                                status.value("code")=="recipient_holding_not_owner");
                            publish({{"state",rawRequired?"raw_holding_required":known&&recipientVerificationPending(status)?"verification_pending":"unavailable"}});
                        }
                        return;
                    }
                    QJsonArray holders;
                    if(rawReady) holders.append(*raw);
                    if(associated->value("holdingStatus")=="initialized")holders.append(*associated);
                    if(holders.isEmpty())publish({{"state","unavailable"}});
                    else publish({{"state","ready"},{"holdings",holders},
                        {"ownerDerivedRequiresConfirmation",!owned&&!rawReady}});
                },Timeout(30000));
        },Timeout(30000));
}
void FieldWalletBackend::prepareAssociatedTokenCall(QString operation,QString sourceKind,
        QString destinationKind,QString destinationOwner,QString units)
{
    QJsonObject token, recipient;
    if(!m_logos||walletState()!="open"||!accountsLoaded()||walletBusy()||walletSwitchBusy()||accountBusy()||
       m_autoSyncInFlight||m_autoSyncAwaitingStatus||
       !parseObject(tokenDiscoveryJson(),token)||token.value("state")!="ready"||
       token.value("associatedTokenReviewAvailable")!=true||token.value("accountKind")!="public"||
       accountKind()!="public"||token.value("accountId")!=accountId().toLower()||
       token.value("zoneId")!=m_readinessZone||token.contains("requestState"))return;
    const auto source=publicHoldingFor(token,sourceKind);
    QString bytes;
    if(operation=="initialize"){
        if(sourceKind!="associated"||!destinationKind.isEmpty()||!destinationOwner.isEmpty()||!units.isEmpty()||
           source.value("holdingStatus")!="not_initialized") return;
    }else if(operation=="transfer"){
        const auto normalized=field_wallet_ui::accountIdHexFromAddress(destinationOwner);
        const auto amount=field_wallet_ui::decimalToLe16Hex(units);
        if(!normalized||!amount||!isCanonicalU128(units)||units=="0"||
           source.value("holdingStatus")!="initialized"||
           (sourceKind!="associated"&&destinationKind!="associated"&&destinationKind!="holding")||
           !parseObject(associatedTokenRecipientJson(),recipient)||recipient.value("state")!="ready"||
           recipient.value("destinationInput")!=*normalized)return;
        for(const auto* key:{"accountId","zoneId","programId","definitionId"})
            if(recipient.value(key)!=token.value(key))return;
        QJsonObject destination;
        for(const auto& candidate:recipient.value("holdings").toArray()) {
            const auto h=verifiedPublicHolding(candidate.toObject(),*normalized,destinationKind);
            if(h && h->value("holdingStatus")=="initialized"){
                if(!destination.isEmpty())return; destination=*h;
            }
        }
        if(destination.isEmpty()||destination.value("holdingAccountId")==source.value("holdingAccountId"))return;
        destinationOwner=*normalized;bytes=*amount;
    }else return;
    token.insert("requestState","saving");
    const auto snapshot=compactJson(token),wallet=storagePath();
    const auto generation=m_requestContextGeneration;
    setTokenDiscoveryJson(snapshot);
    clearAssociatedTokenRecipient();
    m_logos->field_wallet.wallet_prepare_associated_token_callAsyncResult(
        token.value("accountId").toString(),token.value("zoneId").toString(),
        token.value("programId").toString(),token.value("definitionId").toString(),
        operation,sourceKind,destinationKind,destinationOwner,bytes,
        [this,wallet,generation,snapshot,token,operation](logos::AsyncResult<QString> reply) mutable {
            if(wallet!=storagePath()||generation!=m_requestContextGeneration)return;
            QJsonObject r;
            const bool known=reply.ok()&&parseObject(reply.value,r)&&r.value("ok").isBool();
            const bool saved=known&&r.value("ok")==true&&r.value("requestId").toVariant().toULongLong()>0;
            if(saved&&operation=="initialize")rememberHoldingInitialization(wallet,token,r.value("requestId").toVariant().toULongLong(),"associated");
            if(snapshot==tokenDiscoveryJson()){
                token.insert("requestState",saved?"queued":recipientVerificationPending(r)?"verification_pending":known&&r.value("ok")==false?"refused":"unknown");
                if (saved) token.insert("queuedRequestId", QString::number(r.value("requestId").toVariant().toULongLong()));
                setTokenDiscoveryJson(compactJson(token));
            }
            refreshApprovals();
        },Timeout(60000));
}

void FieldWalletBackend::prepareOwnedPrivateTokenTransfer(QString recipient, QString units)
{
    QJsonObject token;
    const auto amount=field_wallet_ui::decimalToLe16Hex(units);
    if(!m_logos || walletState()!="open" || m_autoSyncInFlight || m_autoSyncAwaitingStatus ||
       !accountsLoaded() || !parseObject(tokenDiscoveryJson(),token) || token.contains("requestState") ||
       token.value("state")!="ready" || (token.value("accountKind")!="public"&&token.value("accountKind")!="private") ||
       token.value("accountId")!=accountId().toLower() || token.value("zoneId")!=m_readinessZone ||
       token.value("tokenReviewAvailable")!=true || token.value("holdingStatus")!="initialized" ||
       (token.value("accountKind")=="public"&&ownedAccountKind(accountsJson(),recipient)!="private") || !isHex64(recipient) ||
       !amount || !isCanonicalU128(units) || units=="0")return;
    if(accountKind()=="private" && ownedAccountKind(accountsJson(),recipient)!="private"
       && token.value("publicTokenRecipientResolutionAvailable")==true){
        QJsonObject resolution;
        if(!parseObject(associatedTokenRecipientJson(),resolution)||resolution.value("state")!="ready")return;
        for(const auto* key:{"accountId","zoneId","programId","definitionId"})
            if(resolution.value(key)!=token.value(key))return;
        bool matched=false;
        for(const auto& candidate:resolution.value("holdings").toArray())
            matched |= candidate.toObject().value("holdingStatus")=="initialized" &&
                       candidate.toObject().value("holdingAccountId")==recipient;
        if(!matched)return;
    }
    token.insert("requestState","saving");
    const auto snapshot=compactJson(token),wallet=storagePath();
    const auto generation=m_requestContextGeneration;
    setTokenDiscoveryJson(snapshot);
    auto callback=[this,wallet,snapshot,generation,token](logos::AsyncResult<QString> reply) mutable {
        if(wallet!=storagePath()||generation!=m_requestContextGeneration)return;
        QJsonObject result;
        const bool known=reply.ok()&&parseObject(reply.value,result)&&result.value("ok").isBool();
        const bool saved=known&&result.value("ok").toBool()&&result.value("requestId").toVariant().toULongLong()>0;
        if(snapshot==tokenDiscoveryJson()){
            token.insert("requestState",saved?"queued":recipientVerificationPending(result)?"verification_pending":known&&!result.value("ok").toBool()?"refused":"unknown");
                if (saved) token.insert("queuedRequestId", QString::number(result.value("requestId").toVariant().toULongLong()));
            setTokenDiscoveryJson(compactJson(token));
        }
        refreshApprovals();
    };
    m_logos->field_wallet.wallet_prepare_owned_private_token_callAsyncResult(
        token.value("accountId").toString(),token.value("zoneId").toString(),token.value("programId").toString(),
        token.value("definitionId").toString(),recipient,*amount,callback,Timeout(60000));
}

namespace {
bool associatedPrivateTokenRoute(const QString& route)
{return route=="public_associated_to_owned_private_token_v1"||route=="public_associated_to_foreign_private_token_v1";}
bool associatedTokenRoute(const QString& route){return route=="public_associated_token_v1"||associatedPrivateTokenRoute(route);}
const QString kAssociatedProgram="b1299858809b9be2983f9bb716da31c376bcc5057fb3b6ff22a30ea6e79a5541";
const QString kTokenProgram="d7938095a321baf0b3acfd5837434c0694e32afeb3a948f1725fe3215997d6c9";
const QString kTokenZone="52a0e23142834d7fd34215a14622015982d3c0b2e5c0252a74addf9bb6671bcb";
bool associatedTerms(const QJsonObject& r,const QString& owner,const QString& program)
{
    const auto op=r.value("associatedOperation").toString(), source=r.value("sourceKind").toString(),
        dest=r.value("destinationKind").toString(), destinationOwner=r.value("destinationOwner").toString(),
        input=r.value("destinationInput").toString(), from=r.value("sourceHolding").toString(),
        to=r.value("destinationHolding").toString(), definition=r.value("tokenDefinition").toString(),
        amount=r.value("tokenAmountLe16").toString();
    if(!isHex64(owner)||!isHex64(from)||!isHex64(to)||!isHex64(definition)||
       r.value("tokenProgramId")!=kTokenProgram||r.value("ataProgramId")!=kAssociatedProgram||
       (source=="direct"?from!=owner||program!=kTokenProgram:source!="associated"||from==owner||program!=kAssociatedProgram))return false;
    const auto route=r.value("tokenRoute").toString();
    if(associatedPrivateTokenRoute(route)) {
        const bool foreign=route=="public_associated_to_foreign_private_token_v1";
        if(op!="transfer"||source!="associated"||dest!=(foreign?"foreign_private":"owned_private")||
           !destinationOwner.isEmpty()||(!input.isEmpty()&&input!=to)||r.value("tokenPrivateRecipient")!=to||
           from==to||amount.size()!=32||!isHex64(amount+amount)||amount==QString(32,'0')||
           r.value("ataImageBound")!=false||r.value("tokenImageBound")!=!foreign||
           r.value("deliveryMode")!=(foreign?"clear":"atomic"))return false;
        return !foreign || (r.value("asyncDeliveryRisk")==true &&
            isHex64(r.value("tokenReceiveRequestSha256").toString())&&isHex64(r.value("recipientInitializationTx").toString())&&
            isHex64(r.value("recipientInitializationPayer").toString()));
    }
    if(op=="initialize")
        return source=="associated"&&dest.isEmpty()&&destinationOwner.isEmpty()&&input.isEmpty()&&to==definition&&amount.isEmpty();
    return op=="transfer"&&isHex64(input)&&from!=to&&
        (dest=="holding"?destinationOwner.isEmpty()&&to==input:
         (destinationOwner==input&&(dest=="direct"?to==input:dest=="associated"&&to!=input)))&&
        (source=="associated"||dest=="associated"||dest=="holding")&&
        amount.size()==32&&isHex64(amount+amount)&&amount!=QString(32,'0');
}
bool associatedTrust(const QJsonObject& r,const QJsonObject& registry,const QString& zone,const QString& root)
{
    if(zone!=kTokenZone||r.value("mutableProgramRisk")!=true) return false;
    const auto t=r.value("tokenTrust").toObject(), a=r.value("ataTrust").toObject();
    QJsonObject tokenRegistry{{"claimVerified",false},{"liveImage",t.value("image")},{"status","not_registered"},
        {"loaderImmutable",false},{"claim",QJsonValue(QJsonValue::Null)}};
    if(!canonicalTokenTrust(t,tokenRegistry,zone,kTokenProgram)||
       a.value("program")!=kAssociatedProgram||a.value("image")!="0506eb887d8a4c2bc137ab322e98b7f5c03f24a0582ea4de62b88fc099004465"||
       a.value("elf")!="f31e06c9318a556c91ab21e72bc8f38c8047001d60d2c2843af75d68f12247d9"||
       a.value("idl")!="39393cdda18b7e428bedd66007b4242955ef6579d6189465636b650d6361c5f7"||
       a.value("header")!="c452580819d408f68be7657c0fc1d6efa54c666d4bd53bc18426ad5065f9dbea"||
       !isHex64(a.value("registry").toString())||a.value("mutable")!=true||
       a.value("sourceRebuild")!="matched"||a.value("artifactStatus")!="deployment_image_verified"||
       a.value("declaredSourceCommit")!="1a549ea9ef0044ca08f8b4926b85b28bdaf93010"||
       registry.value("claimVerified")!=false||registry.value("loaderImmutable")!=false)return false;
    return root==kTokenProgram?canonicalTokenTrust(t,registry,zone,root):
        root==kAssociatedProgram&&registry.value("liveImage")==a.value("image");
}
const QStringList kAssociatedTerms={"associatedOperation","sourceKind","destinationKind","sourceHolding","destinationHolding",
    "destinationOwner","destinationInput","tokenDefinition","tokenProgramId","ataProgramId","tokenAmountLe16"};
const QStringList kAssociatedPrivateTerms={"tokenPrivateRecipient","ataImageBound","tokenImageBound","deliveryMode"};
const QStringList kAssociatedForeignTerms={"asyncDeliveryRisk","tokenReceiveRequestSha256","recipientInitializationTx","recipientInitializationPayer"};
bool foreignTokenRoute(const QString& route)
{return route=="public_to_foreign_private_token_v1"||route=="private_to_foreign_private_token_v1"||route=="public_associated_to_foreign_private_token_v1";}
bool privateTokenSource(const QString& route)
{return route=="private_token_initialize_v1"||route=="private_to_public_token_v1"||
    route=="private_to_owned_private_token_v1"||route=="private_to_foreign_private_token_v1";}
bool tokenLinkRoute(const QString& route){return route=="private_token_receive_link_v1";}
bool reviewedPrivateTokenRoute(const QString& route)
{return privateTokenSource(route)||foreignTokenRoute(route)||tokenLinkRoute(route)||route=="public_to_owned_private_token_v1"||associatedPrivateTokenRoute(route);}
bool foreignTokenTerms(const QJsonObject& r,const QString& route)
{
    return foreignTokenRoute(route)&&r.value("asyncDeliveryRisk")==true&&
        r.value("deliveryMode")==(privateTokenSource(route)?"sealed":"clear")&&
        isHex64(r.value("tokenReceiveRequestSha256").toString())&&
        isHex64(r.value("recipientInitializationTx").toString())&&
        isHex64(r.value("recipientInitializationPayer").toString());
}
bool tokenReceiveRequestSyntax(const QString& text)
{
    // The wallet runtime validates the full fixed-size canonical payload,
    // checksum, keys, scope, historical evidence and recipient readiness.
    static const QRegularExpression syntax("^field-token-receive:v1:[A-Za-z0-9_-]{1994}[AEIMQUYcgkosw048]$");
    return syntax.match(text).hasMatch();
}
template<class Core, class Callback>
bool queueForeignToken(Core& core, QJsonObject token, QString request, QString amount, Callback callback)
{
    const auto account=token.value("accountId").toString(),zone=token.value("zoneId").toString(),
        program=token.value("programId").toString(),definition=token.value("definitionId").toString();
    if constexpr(requires{core.wallet_prepare_foreign_private_token_callAsyncResult(account,zone,program,definition,request,amount,callback,Timeout(60000));}){
        core.wallet_prepare_foreign_private_token_callAsyncResult(account,zone,program,definition,request,amount,callback,Timeout(60000));return true;
    }return false;
}
template<class Core,class Callback>
bool queueTokenLink(Core& core,QJsonObject token,QString payer,Callback callback)
{
    const auto account=token.value("accountId").toString(),zone=token.value("zoneId").toString(),
        program=token.value("programId").toString(),definition=token.value("definitionId").toString();
    if constexpr(requires{core.wallet_prepare_token_receive_linkAsyncResult(account,zone,program,definition,payer,callback,Timeout(60000));}){
        core.wallet_prepare_token_receive_linkAsyncResult(account,zone,program,definition,payer,callback,Timeout(60000));return true;
    }return false;
}
template<class Core,class Callback>
bool getTokenLink(Core& core,QJsonObject token,Callback callback)
{
    const auto account=token.value("accountId").toString(),zone=token.value("zoneId").toString(),
        program=token.value("programId").toString(),definition=token.value("definitionId").toString();
    if constexpr(requires{core.wallet_get_token_receive_linkAsyncResult(account,zone,program,definition,callback,Timeout(60000));}){
        core.wallet_get_token_receive_linkAsyncResult(account,zone,program,definition,callback,Timeout(60000));return true;
    }return false;
}
}
void FieldWalletBackend::prepareAssociatedPrivateTokenCall(QString recipientOrLink,QString units,QString route)
{
    QJsonObject token;
    const auto amount=field_wallet_ui::decimalToLe16Hex(units);
    const bool foreign=route=="public_associated_to_foreign_private_token_v1";
    if(!m_logos||walletState()!="open"||!accountsLoaded()||walletBusy()||walletSwitchBusy()||accountBusy()||
       m_autoSyncInFlight||m_autoSyncAwaitingStatus||!parseObject(tokenDiscoveryJson(),token)||token.value("state")!="ready"||
       token.value("associatedPrivateTokenReviewAvailable")!=true||token.value("accountKind")!="public"||
       accountKind()!="public"||token.value("accountId")!=accountId().toLower()||token.value("zoneId")!=m_readinessZone||
       (token.contains("requestState")&&!(foreign&&token.value("requestState")=="verification_pending"))||publicHoldingFor(token,"associated").value("holdingStatus")!="initialized"||
       !amount||!isCanonicalU128(units)||units=="0"||
       (foreign ? !tokenReceiveRequestSyntax(recipientOrLink) :
         route!="public_associated_to_owned_private_token_v1"||!isHex64(recipientOrLink)||ownedAccountKind(accountsJson(),recipientOrLink)!="private"))return;
    if(foreign){
        token.insert("requestState","verifying_recipient");
        const auto snapshot=compactJson(token),wallet=storagePath();
        const auto discovery=m_tokenDiscoveryGeneration,context=m_requestContextGeneration;
        setTokenDiscoveryJson(snapshot);
        clearAssociatedTokenRecipient();
        prepareForeignTokenAttempt(token,recipientOrLink,*amount,route,wallet,snapshot,context,discovery,10,QDeadlineTimer(240000));
        return;
    }
    token.insert("requestState","saving");
    const auto snapshot=compactJson(token),wallet=storagePath();
    const auto generation=m_requestContextGeneration;
    setTokenDiscoveryJson(snapshot);
    clearAssociatedTokenRecipient();
    m_logos->field_wallet.wallet_prepare_associated_private_token_callAsyncResult(
        token.value("accountId").toString(),token.value("zoneId").toString(),
        token.value("programId").toString(),token.value("definitionId").toString(),recipientOrLink,*amount,route,
        [this,wallet,generation,snapshot,token](logos::AsyncResult<QString> reply) mutable {
            if(wallet!=storagePath()||generation!=m_requestContextGeneration)return;
            QJsonObject r;
            const bool known=reply.ok()&&parseObject(reply.value,r)&&r.value("ok").isBool();
            const bool saved=known&&r.value("ok")==true&&r.value("requestId").toVariant().toULongLong()>0;
            if(snapshot==tokenDiscoveryJson()){
                token.insert("requestState",saved?"queued":recipientVerificationPending(r)?"verification_pending":known&&r.value("ok")==false?"refused":"unknown");
                if (saved) token.insert("queuedRequestId", QString::number(r.value("requestId").toVariant().toULongLong()));
                setTokenDiscoveryJson(compactJson(token));
            }
            refreshApprovals();
        },Timeout(60000));
}

void FieldWalletBackend::prepareForeignPrivateTokenTransfer(QString receiveRequest,QString units)
{
    QJsonObject token;
    const auto amount=field_wallet_ui::decimalToLe16Hex(units);
    if(!m_logos||walletState()!="open"||!accountsLoaded()||
       !parseObject(tokenDiscoveryJson(),token)||
       (token.contains("requestState")&&token.value("requestState")!="verification_pending")||
       token.value("state")!="ready"||
       token.value("foreignPrivateTokenReviewAvailable")!=true||token.value("holdingStatus")!="initialized"||
       token.value("accountId")!=accountId().toLower()||
       token.value("accountKind")!=accountKind()||!tokenReceiveRequestSyntax(receiveRequest)||
       !amount||!isCanonicalU128(units)||units=="0")return;
    if(m_autoSyncInFlight||m_autoSyncAwaitingStatus||walletBusy()||walletSwitchBusy()||accountBusy()){
        token.insert("requestCode","operation_in_progress");setTokenDiscoveryJson(compactJson(token));return;
    }
    if(!tokenReviewZoneMatches(token.value("zoneId").toString())){
        token.insert("requestState","refused");token.insert("requestCode","token_context_unverified");
        setTokenDiscoveryJson(compactJson(token));return;
    }
    token.remove("requestCode");
    token.insert("requestState","verifying_recipient");
    const auto snapshot=compactJson(token),wallet=storagePath();
    const auto discovery=m_tokenDiscoveryGeneration,context=m_requestContextGeneration;
    setTokenDiscoveryJson(snapshot);
    prepareForeignTokenAttempt(token,receiveRequest,*amount,QString(),wallet,snapshot,context,discovery,10,QDeadlineTimer(240000));
}

// Only the explicit trusted pre-draft marker is safe to retry. Transport
// failure or an ambiguous response might already have saved one draft:
// never retry it. Keep exact link, amount and route in this scoped callback,
// not in a public display object. Closing the view fences future slices.
void FieldWalletBackend::prepareForeignTokenAttempt(QJsonObject token,QString receiveRequest,QString amount,QString route,
    QString wallet,QString snapshot,quint64 context,quint64 discovery,unsigned remaining,QDeadlineTimer deadline)
{
    const auto current=[this,token,wallet,snapshot,context,discovery]{
        return wallet==storagePath()&&context==m_requestContextGeneration&&discovery==m_tokenDiscoveryGeneration&&
            snapshot==tokenDiscoveryJson()&&walletState()=="open"&&accountId().toLower()==token.value("accountId")&&
            accountKind()==token.value("accountKind")&&tokenReviewZoneMatches(token.value("zoneId").toString());
    };
    if(!current())return;
    if(!m_logos||deadline.hasExpired()||!accountsLoaded()||walletBusy()||walletSwitchBusy()||accountBusy()||
       m_autoSyncInFlight||m_autoSyncAwaitingStatus){
        token.insert("requestState","verification_pending");setTokenDiscoveryJson(compactJson(token));return;
    }
    auto done=[this,current,token,receiveRequest,amount,route,wallet,snapshot,context,discovery,remaining,deadline](logos::AsyncResult<QString> reply) mutable {
        QJsonObject r;
        const bool known=reply.ok()&&parseObject(reply.value,r)&&r.value("ok").isBool();
        const bool saved=known&&r.value("ok")==true&&r.value("requestId").toVariant().toULongLong()>0;
        // A close may race with completion. Never open a late review; saved
        // or ambiguous draft remains discoverable in the original scope.
        if(!current()){
            if(wallet==storagePath()&&context==m_requestContextGeneration)refreshApprovals();
            return;
        }
        const bool pending=known&&r.size()==3&&recipientVerificationPending(r);
        if(pending&&remaining>1&&!deadline.hasExpired()){
            QTimer::singleShot(500,this,[this,current,token,receiveRequest,amount,route,wallet,snapshot,context,discovery,remaining,deadline]{
                if(current())prepareForeignTokenAttempt(token,receiveRequest,amount,route,wallet,snapshot,context,discovery,remaining-1,deadline);
            });
            return;
        }
        token.insert("requestState",saved?"queued":pending?"verification_pending":known&&r.value("ok")==false?"refused":"unknown");
        if(saved)token.insert("queuedRequestId",QString::number(r.value("requestId").toVariant().toULongLong()));
        setTokenDiscoveryJson(compactJson(token));
        refreshApprovals();
    };
    if(route=="public_associated_to_foreign_private_token_v1"){
        m_logos->field_wallet.wallet_prepare_associated_private_token_callAsyncResult(
            token.value("accountId").toString(),token.value("zoneId").toString(),token.value("programId").toString(),
            token.value("definitionId").toString(),receiveRequest,amount,route,done,Timeout(60000));
    }else if(!route.isEmpty()||!queueForeignToken(m_logos->field_wallet,token,receiveRequest,amount,done)){
        token.insert("requestState","refused");setTokenDiscoveryJson(compactJson(token));
    }
}
void FieldWalletBackend::prepareTokenReceiveLink(QString payer)
{
    QJsonObject token;
    if(!m_logos||walletState()!="open"||
       !accountsLoaded()||!parseObject(tokenDiscoveryJson(),token)||token.contains("requestState")||
       token.value("tokenReceiveLinkAvailable")!=true||token.value("tokenReceiveLinkSetupState")!="eligible"||token.value("holdingStatus")!="not_initialized"||
       token.value("accountKind")!="private"||accountKind()!="private"||
       token.value("accountId")!=accountId().toLower())return;
    if(m_autoSyncInFlight||m_autoSyncAwaitingStatus||walletBusy()||walletSwitchBusy()||accountBusy()){
        token.insert("requestCode","operation_in_progress");setTokenDiscoveryJson(compactJson(token));return;
    }
    if(!tokenReviewZoneMatches(token.value("zoneId").toString())){
        token.insert("requestState","refused");token.insert("requestCode","token_context_unverified");
        setTokenDiscoveryJson(compactJson(token));return;
    }
    if(!isHex64(payer)||ownedAccountKind(accountsJson(),payer)!="public")return;
    token.remove("requestCode");
    token.insert("requestState","saving");
    const auto snapshot=compactJson(token), wallet=storagePath();
    const auto generation=m_requestContextGeneration;
    setTokenDiscoveryJson(snapshot);
    auto done=[this,wallet,snapshot,generation,token,payer](logos::AsyncResult<QString> reply) mutable {
        if(wallet!=storagePath()||generation!=m_requestContextGeneration)return;
        QJsonObject result;
        const bool known=reply.ok()&&parseObject(reply.value,result)&&result.value("ok").isBool();
        const bool saved=known&&result.value("ok").toBool()&&result.value("requestId").toVariant().toULongLong()>0;
        if(saved)rememberHoldingInitialization(wallet,token,result.value("requestId").toVariant().toULongLong(),"link");
        if(snapshot==tokenDiscoveryJson()){
            token.insert("requestState",saved?"queued":recipientVerificationPending(result)?"verification_pending":known&&!result.value("ok").toBool()?"refused":"unknown");
            if (saved) {
                token.insert("queuedRequestId", QString::number(result.value("requestId").toVariant().toULongLong()));
                token.insert("queuedFeePayerId",payer);
            }
            if (known && result.value("ok")==false) {
                const auto code=result.value("code").toString();
                // Only stable local error codes cross into the QML message map.
                static const QStringList safeCodes={"token_receive_link_requires_fresh_holder","token_receive_link_holder_unverified",
                    "private_sync_stale","token_quote_sync_persistence_unverified","operation_in_progress","token_context_unverified","software_signer_required",
                    "token_deployment_unverified","program_proposal_pending","request_failed","approval_not_authorized"};
                if(safeCodes.contains(code))token.insert("requestCode",code);
                if(code=="token_receive_link_requires_fresh_holder"||code=="token_receive_link_holder_unverified"){
                    token.remove("tokenReceiveLinkAvailable");
                    token.insert("tokenReceiveLinkSetupState",code=="token_receive_link_requires_fresh_holder"?
                        "requires_fresh_account":"unable_to_verify");
                }
            }
            setTokenDiscoveryJson(compactJson(token));
        }
        refreshApprovals();
    };
    if(!queueTokenLink(m_logos->field_wallet,token,payer,done)){
        token.insert("requestState","refused");setTokenDiscoveryJson(compactJson(token));
    }
}
void FieldWalletBackend::loadTokenReceiveLink()
{
    loadTokenReceiveLinkAttempt(10,QDeadlineTimer(240000));
}

void FieldWalletBackend::loadTokenReceiveLinkAttempt(unsigned remaining,QDeadlineTimer deadline)
{
    QJsonObject token;
    if(!m_logos||walletState()!="open"||
       !accountsLoaded()||!parseObject(tokenDiscoveryJson(),token)||
       token.value("tokenReceiveLinkAvailable")!=true||token.value("holdingStatus")!="initialized"||
       token.value("accountKind")!="private"||accountKind()!="private"||
       token.value("accountId")!=accountId().toLower()||
       (remaining==10&&token.value("receiveLinkState")=="loading"))return;
    if(m_autoSyncInFlight||m_autoSyncAwaitingStatus||!tokenReviewZoneMatches(token.value("zoneId").toString())){
        token.remove("receiveRequest");token.insert("receiveLinkState","unavailable");
        token.insert("receiveLinkCode",m_autoSyncInFlight||m_autoSyncAwaitingStatus?"operation_in_progress":"token_context_unverified");
        setTokenDiscoveryJson(compactJson(token));return;
    }
    token.remove("receiveRequest");
    token.remove("receiveLinkCode");
    token.insert("receiveLinkState","loading");
    const auto snapshot=compactJson(token), wallet=storagePath();
    const auto generation=m_tokenDiscoveryGeneration;
    setTokenDiscoveryJson(snapshot);
    auto done=[this,wallet,snapshot,generation,token,remaining,deadline](logos::AsyncResult<QString> reply) mutable {
        if(wallet!=storagePath()||generation!=m_tokenDiscoveryGeneration||snapshot!=tokenDiscoveryJson()||
           accountId().toLower()!=token.value("accountId")||!tokenReviewZoneMatches(token.value("zoneId").toString()))return;
        QJsonObject result;
        bool valid=reply.ok()&&parseObject(reply.value,result)&&result.value("ok")==true;
        for(auto key:{"accountId","zoneId","programId","definitionId"})valid&=result.value(key)==token.value(key);
        valid&=tokenReceiveRequestSyntax(result.value("receiveRequest").toString());
        token.insert("receiveLinkState",valid?"ready":"unavailable");
        if(valid){
            token.insert("receiveRequest",result.value("receiveRequest"));
            token.insert("tokenReceiveLinkEvidence","saved");
        }
        else {
            const auto code=result.value("code").toString();
            static const QStringList known={"token_receive_link_unavailable","token_context_unverified",
                "private_sync_stale","operation_in_progress","permission_denied","approval_not_authorized",
                "token_receive_history_pending","token_receive_saved_history_pending","token_receive_history_unsupported","token_receive_history_storage_unverified",
                "token_receive_history_unavailable","token_receive_link_holder_unverified","token_quote_sync_persistence_unverified"};
            // A partial scan never exposes a link or asserts readiness. Give
            // the core a short scheduling gap; closing the dialog clears this
            // generation and prevents all subsequent slices.
            if(reply.ok()&&result.value("ok")==false&&remaining>1&&!deadline.hasExpired()&&
                (code=="token_receive_history_pending"||code=="token_receive_saved_history_pending"||code=="token_receive_history_unavailable")){
                QTimer::singleShot(500,this,[this,wallet,snapshot,generation,token,remaining,deadline,code]() mutable {
                    if(wallet!=storagePath()||generation!=m_tokenDiscoveryGeneration||snapshot!=tokenDiscoveryJson()||
                       accountId().toLower()!=token.value("accountId")||!tokenReviewZoneMatches(token.value("zoneId").toString()))return;
                    if(deadline.hasExpired()||m_autoSyncInFlight||m_autoSyncAwaitingStatus||!accountsLoaded()||walletState()!="open"){
                        token.insert("receiveLinkState","unavailable");
                        token.insert("receiveLinkCode",code);
                        setTokenDiscoveryJson(compactJson(token));return;
                    }
                    loadTokenReceiveLinkAttempt(remaining-1,deadline);
                });
                return;
            }
            token.insert("receiveLinkCode",reply.ok()&&result.value("ok")==false&&known.contains(code)
                ?code:QStringLiteral("receive_request_unverified"));
        }
        setTokenDiscoveryJson(compactJson(token));
    };
    if(!getTokenLink(m_logos->field_wallet,token,done)){
        token.insert("receiveLinkState","unavailable");token.insert("receiveLinkCode","receive_request_unverified");setTokenDiscoveryJson(compactJson(token));
    }
}

void FieldWalletBackend::reviewTokenTransferWithTip(QString) {}
void FieldWalletBackend::executeTokenTransfer(QString) {}
void FieldWalletBackend::cancelPendingTokenTransfer(qulonglong) {}
void FieldWalletBackend::resumePendingTokenTransfer(qulonglong) {}

// First credit to an external public account: official lez_core 0.8.1 has
// no send that carries the recipient's initial key.
void FieldWalletBackend::prepareWalletSendWithInitialKey(
    QString sender, QString recipient, QString initialKey, QString amountBaseUnits)
{
    Q_UNUSED(sender); Q_UNUSED(recipient); Q_UNUSED(amountBaseUnits);
    initialKey.fill(QChar('\0'));
    setSendError(QStringLiteral(
        "A first credit to an account outside this wallet is not supported by "
        "official LEZ Core 0.8.1 (first_credit_unsupported)."));
}

// App transfer review: a reviewed public fee needs a dry run, and official
// Core 0.8.1 signs during one. Public reviews here are unsigned only (Send
// asks for your maximum fee), and app transfers are not sent in this release.
void FieldWalletBackend::reviewProviderTransfer(QString requestId, QString tip)
{
    if (m_autoSyncInFlight || m_autoSyncAwaitingStatus)
        return;
    Q_UNUSED(tip);
    setApprovalFeeReviewJson(QString::fromUtf8(QJsonDocument(QJsonObject{
        {QStringLiteral("ok"), false},
        {QStringLiteral("origin"), QStringLiteral("provider")},
        {QStringLiteral("requestId"), requestId},
        {QStringLiteral("code"), QStringLiteral("public_review_requires_user_maximum")}})
        .toJson(QJsonDocument::Compact)));
}

void FieldWalletBackend::clearProviderReview()
{
    setApprovalFeeReviewJson(QString());
}

// Program source check (read-only, any public program): Field Core reports
// bytecode/registry/rebuild evidence and the raw instruction, decoded only by
// an explicit review adapter bound to its zone and program. The source
// check never authorizes execution; the unsigned fee review is separate.
void FieldWalletBackend::verifyApprovalProgramSource(
    QString requestText, QString programId, QString zoneId)
{
    if (m_autoSyncInFlight || m_autoSyncAwaitingStatus)
        return;
    const auto parsed = approvalRequestId(requestText);
    if (!parsed || approvalProgramVerificationBusy() || walletState() != QStringLiteral("open"))
        return;
    const qulonglong requestId = *parsed;
    // Foreign receive history runs in bounded 20-second slices in Core.
    // Allow its surrounding program/holding/registry reads to finish too.
    // Other source verification retains the original timeout.
    bool foreignSource=false;
    for(const auto& item:QJsonDocument::fromJson(approvalTransactionsJson().toUtf8()).array()){
        const auto row=item.toObject();
        if(row.value("requestId")==requestText && row.value("publicProgramId")==programId &&
           foreignTokenRoute(row.value("tokenRoute").toString()))
            foreignSource=true;
    }
    const auto generation = ++m_programVerificationGeneration;
    const QString wallet = storagePath();
    setApprovalProgramVerificationJson(QString());
    setApprovalError(QString());
    setApprovalProgramVerificationBusy(true);
    m_logos->field_wallet.approval_verify_program_sourceAsyncResult(
        requestId,
        [this, generation, wallet, requestText, programId, zoneId, foreignSource](logos::AsyncResult<QString> outcome) {
            if (generation != m_programVerificationGeneration || wallet != storagePath())
                return;
            QJsonObject result;
            QJsonObject shown{
                {QStringLiteral("requestId"), requestText},
                {QStringLiteral("programId"), programId},
                {QStringLiteral("zoneId"), zoneId},
                {QStringLiteral("executionAuthorized"), false},
            };
            if (outcome.ok() && parseObject(outcome.value, result) &&
                result.value(QStringLiteral("ok")) == QJsonValue(true) &&
                QString::number(result.value(QStringLiteral("requestId")).toVariant().toULongLong()) == requestText &&
                result.value(QStringLiteral("programId")).toString() == programId &&
                result.value(QStringLiteral("zoneId")).toString() == zoneId &&
                result.value(QStringLiteral("executionAuthorized")) == QJsonValue(false)) {
                shown.insert(QStringLiteral("ok"), true);
                shown.insert(QStringLiteral("artifactStatus"), result.value(QStringLiteral("artifactStatus")));
                shown.insert(QStringLiteral("accountId"), result.value(QStringLiteral("accountId")));
                shown.insert(QStringLiteral("publicationBlocker"), result.value(QStringLiteral("publicationBlocker")));
                // Eligibility on the wire alone is insufficient; the visible
                // actor, immutable registry and decoded instruction must agree.
                shown.insert(QStringLiteral("publicationAvailable"), false);
                // Registry evidence is passed on beside artifactStatus, never merged
                // into it: a known status and an explicit claimVerified == false.
                const QJsonObject registry = result.value(QStringLiteral("registry")).toObject();
                static const QStringList registryStatuses{QStringLiteral("fresh"), QStringLiteral("stale"),
                    QStringLiteral("not_registered"), QStringLiteral("unavailable")};
                if (registryStatuses.contains(registry.value(QStringLiteral("status")).toString()) &&
                    registry.value(QStringLiteral("claimVerified")) == QJsonValue(false))
                    shown.insert(QStringLiteral("registry"), registry);
                // Recorded source-rebuild evidence: shipped with the app, never a
                // rebuild on this device (localRebuild must be false).
                const QJsonObject rebuild = result.value(QStringLiteral("sourceRebuild")).toObject();
                if (rebuild.value(QStringLiteral("status")).toString() == QStringLiteral("recorded_match") &&
                    rebuild.value(QStringLiteral("localRebuild")) == QJsonValue(false))
                    shown.insert(QStringLiteral("sourceRebuild"), rebuild);
                const auto trust=result.value("tokenTrust").toObject();
                const bool typed=isHex64(result.value("tokenDefinition").toString());
                const bool trusted=typed&&canonicalTokenTrust(trust,registry,zoneId,programId);
                if(trusted) shown.insert("tokenTrust",trust);
                if (const auto preview = reviewedEffectPreview(
                        result.value(QStringLiteral("effectPreview")).toObject(),
                        shown.value(QStringLiteral("registry")).toObject(),trusted?trust:QJsonObject{}))
                    shown.insert(QStringLiteral("effectPreview"), *preview);
                if (isHex64(result.value("tokenDefinition").toString()))
                    shown.insert("tokenDefinition",result.value("tokenDefinition"));
                const auto verifiedRegistry = shown.value(QStringLiteral("registry")).toObject();
                const auto route=result.value("tokenRoute").toString();
                if (!route.isEmpty()) shown.insert("tokenRoute",route);
                if(associatedTokenRoute(route) && (associatedPrivateTokenRoute(route)?result.value("ownedPrivateReviewAvailable")==true&&result.value("associatedPrivateTokenReviewAvailable")==true:result.value("associatedTokenReviewAvailable")==true) &&
                   associatedTrust(result,verifiedRegistry,zoneId,programId) &&
                   associatedTerms(result,shown.value("accountId").toString(),programId) &&
                   ownedAccountKind(accountsJson(),shown.value("accountId").toString())=="public" &&
                   (!associatedPrivateTokenRoute(route) ||
                    (foreignTokenRoute(route)?ownedAccountKind(accountsJson(),result.value("destinationHolding").toString()).isEmpty():
                     ownedAccountKind(accountsJson(),result.value("destinationHolding").toString())=="private"))) {
                    const auto preview=result.value("effectPreview").toObject();
                    const auto bytes=preview.value("instructionHex").toString();
                    static const QRegularExpression rawHex("^(?:[0-9a-f]{2}){1,2048}$");
                    if(preview.value("decodeStatus")=="decoded" && preview.value("effectScope")==route &&
                       rawHex.match(bytes).hasMatch()) {
                        bool requestMatches=false;
                        for(const auto& v:QJsonDocument::fromJson(approvalTransactionsJson().toUtf8()).array()) {
                            const auto pending=v.toObject();
                            if(pending.value("requestId")!=requestText || !pending.value("walletToken").isBool() ||
                               pending.value("tokenRoute")!=route || pending.value("accountId")!=shown.value("accountId")||
                               pending.value("publicProgramId")!=programId ||
                               pending.value("effectPreview").toObject().value("instructionHex")!=bytes)continue;
                            requestMatches=true;
                            for(const auto& key:kAssociatedTerms)
                                requestMatches &= pending.value(key)==result.value(key);
                            if(associatedPrivateTokenRoute(route))for(const auto& key:kAssociatedPrivateTerms)
                                requestMatches &= pending.value(key)==result.value(key);
                            if(associatedPrivateTokenRoute(route)&&foreignTokenRoute(route))for(const auto& key:kAssociatedForeignTerms)
                                requestMatches &= pending.value(key)==result.value(key);
                        }
                        if(requestMatches){
                            for(const auto& key:kAssociatedTerms) shown.insert(key,result.value(key));
                            for(const auto* key:{"tokenTrust","ataTrust","mutableProgramRisk"})shown.insert(key,result.value(key));
                            shown.insert("associatedTokenReviewAvailable",true);
                            if(associatedPrivateTokenRoute(route)){
                                shown.insert("ownedPrivateReviewAvailable",true);
                                shown.insert("associatedPrivateTokenReviewAvailable",true);
                                for(const auto& key:kAssociatedPrivateTerms)shown.insert(key,result.value(key));
                                if(foreignTokenRoute(route))for(const auto& key:kAssociatedForeignTerms)shown.insert(key,result.value(key));
                            }
                            shown.insert("effectPreview",preview);
                        }
                    }
                }
                const bool link=tokenLinkRoute(route);
                const bool foreign=foreignTokenRoute(route);
                const bool initialize=route=="private_token_initialize_v1"||link;
                const bool sourcePrivate=privateTokenSource(route);
                const bool destPrivate=route!="private_to_public_token_v1"&&(!initialize||link);
                const bool canonicalTestnet=zoneId=="52a0e23142834d7fd34215a14622015982d3c0b2e5c0252a74addf9bb6671bcb"&&
                    programId=="d7938095a321baf0b3acfd5837434c0694e32afeb3a948f1725fe3215997d6c9";
                if(reviewedPrivateTokenRoute(route)&&!associatedPrivateTokenRoute(route)){
                    const auto recipient=result.value("tokenPrivateRecipient").toString();
                    const auto units=result.value("tokenAmountLe16").toString();
                    if(result.value("ownedPrivateReviewAvailable")==true &&
                       trusted &&
                       isHex64(verifiedRegistry.value("liveImage").toString()) &&
                       isHex64(shown.value("accountId").toString()) && isHex64(shown.value("tokenDefinition").toString()) &&
                       isHex64(recipient) && (foreign ? (canonicalTestnet&&foreignTokenTerms(result,route)&&ownedAccountKind(accountsJson(),recipient).isEmpty())
                            : destPrivate?ownedAccountKind(accountsJson(),recipient)=="private":ownedAccountKind(accountsJson(),recipient)!="private") &&
                       (!link || (canonicalTestnet&&result.value("initializationPrivacyLink")==true)) &&
                       ownedAccountKind(accountsJson(),shown.value("accountId").toString())==(sourcePrivate?"private":"public") &&
                       (initialize?(units.isEmpty()&&(link||recipient==shown.value("tokenDefinition").toString())&&
                           shown.value("effectPreview").toObject().value("instructionHex")=="01"+shown.value("tokenDefinition").toString()):
                           (units.size()==32 && isHex64(units+units) && units!=QString(32,'0') &&
                            shown.value("effectPreview").toObject().value("instructionHex")=="02"+recipient+units))){
                        shown.insert("ownedPrivateReviewAvailable",true);
                        shown.insert("tokenPrivateRecipient",recipient);
                        shown.insert("tokenAmountLe16",units);
                        if(foreign)for(auto key:{"asyncDeliveryRisk","deliveryMode","tokenReceiveRequestSha256","recipientInitializationTx","recipientInitializationPayer"})
                            shown.insert(key,result.value(key));
                        if(link)shown.insert("initializationPrivacyLink",true);
                    }
                }

                const auto verifiedPreview = shown.value(QStringLiteral("effectPreview")).toObject();
                shown.insert(QStringLiteral("publicationAvailable"),
                    route.isEmpty() && result.value(QStringLiteral("publicationAvailable")) == QJsonValue(true) &&
                    isHex64(shown.value(QStringLiteral("accountId")).toString()) &&
                    (typed?trusted:(verifiedRegistry.value(QStringLiteral("loaderImmutable")) == QJsonValue(true) && verifiedRegistry.value("status")==QJsonValue("fresh"))) &&
                    isHex64(verifiedRegistry.value(QStringLiteral("liveImage")).toString()) &&
                    verifiedPreview.value(QStringLiteral("decodeStatus")) == QJsonValue("decoded"));
            } else {
                shown.insert(QStringLiteral("ok"), false);
                shown.insert(QStringLiteral("artifactStatus"), QStringLiteral("verification_unavailable"));
                if(outcome.ok()&&recipientVerificationPending(result)){
                    shown.insert("publicationBlocker","recipient_verification_in_progress");
                    setApprovalError(QStringLiteral("Recipient verification is still in progress. Nothing has been signed or sent. Check again when ready."));
                }
            }
            if(foreignSource && shown.value("publicationBlocker")!="recipient_verification_in_progress" &&
               shown.value("ownedPrivateReviewAvailable")!=true){
                QString code;
                if(!outcome.ok())code="source_rpc_unavailable";
                else if(result.value("ok")==true)code="source_terms_unverified";
                else if(QString::number(result.value("requestId").toVariant().toULongLong())==requestText &&
                        result.value("programId")==programId && result.value("zoneId")==zoneId &&
                        result.value("executionAuthorized")==false)
                    code=result.value("code").toString();
                const QMap<QString,QString> reasons{
                    {"source_rpc_unavailable","The recipient or program check did not finish (network timeout or unavailable service)."},
                    {"associated_source_context_unverified","The wallet or saved request context is no longer current."},
                    {"associated_source_token_unverified","The token program evidence could not be verified."},
                    {"associated_source_ata_unverified","The associated holding program evidence could not be verified."},
                    {"associated_source_recipient_unverified","The recipient's token receive evidence could not be verified."},
                    {"associated_source_recipient_network_unavailable","The network could not provide the recipient evidence needed for verification."},
                    {"associated_source_recipient_history_unavailable","The network did not provide the complete token initialization history."},
                    {"associated_source_holding_unverified","The source token holding could not be verified."},
                    {"associated_source_runtime_unavailable","The required token payment route is unavailable."},
                    {"source_terms_unverified","The program evidence or exact saved payment terms did not match."}
                };
                if(!reasons.contains(code))code="source_verification_unavailable";
                shown.insert("publicationBlocker",code);
                setApprovalError(reasons.value(code,"The recipient or program check could not be verified.")+
                    QStringLiteral(" Retry verification. Nothing signed or sent."));
            }
            setApprovalProgramVerificationJson(QString::fromUtf8(
                QJsonDocument(shown).toJson(QJsonDocument::Compact)));
            setApprovalProgramVerificationBusy(false);
        }, Timeout(foreignSource ? 90000 : 30000));
}

void FieldWalletBackend::clearApprovalProgramVerification()
{
    invalidateCoreProgramFee();
    ++m_programVerificationGeneration;
    setApprovalProgramVerificationBusy(false);
    setApprovalProgramVerificationJson(QString());
}

namespace {
template<class Core>
void cancelGenericFee(Core& core)
{
    auto ignore=[](logos::AsyncResult<QString>){};
    if constexpr(requires{core.approval_clear_program_feeAsyncResult(ignore,Timeout(30000));})
        core.approval_clear_program_feeAsyncResult(ignore,Timeout(30000));
}
template<class Core,class Callback>
bool requestGenericFee(Core& core,qulonglong id,qulonglong buffer,Callback callback)
{
    if constexpr(requires{core.approval_review_program_callAsyncResult(id,buffer,callback,Timeout(60000));}){
        core.approval_review_program_callAsyncResult(id,buffer,callback,Timeout(60000));return true;
    }return false;
}
template<class Core,class Callback>
bool executeGenericCall(Core& core,qulonglong id,const QString& digest,Callback callback)
{
    if constexpr(requires{core.approval_execute_program_callAsyncResult(id,digest,callback,Timeout(120000));}){
        core.approval_execute_program_callAsyncResult(id,digest,callback,Timeout(120000));return true;
    }return false;
}
}
void FieldWalletBackend::invalidateCoreProgramFee()
{
    if(m_logos&&walletState()==QStringLiteral("open"))cancelGenericFee(m_logos->field_wallet);
}
void FieldWalletBackend::clearApprovalProgramFee()
{
    invalidateCoreProgramFee();forgetApprovalProgramFee();
}
void FieldWalletBackend::forgetApprovalProgramFee()
{
    ++m_programVerificationGeneration;
    QJsonObject shown;
    if(parseObject(approvalProgramVerificationJson(),shown)){
        shown.remove(QStringLiteral("feeReview"));
        setApprovalProgramVerificationJson(QString::fromUtf8(QJsonDocument(shown).toJson(QJsonDocument::Compact)));
    }
    setApprovalProgramVerificationBusy(false);
}
void FieldWalletBackend::reviewApprovalProgramFee(QString requestText,int bufferPercent)
{ reviewProgramFeeImpl(requestText,bufferPercent,false); }
void FieldWalletBackend::reviewOwnedPrivateTokenFee(QString requestText,int bufferPercent)
{ reviewProgramFeeImpl(requestText,bufferPercent,true); }
void FieldWalletBackend::reviewProgramFeeImpl(QString requestText,int bufferPercent,bool privateRoute)
{
    if(m_autoSyncInFlight||m_autoSyncAwaitingStatus){
        setApprovalError(QStringLiteral("Wallet sync is in progress. Review fee again when ready. Nothing was signed or sent."));
        return;
    }
    if(approvalStatusUncertain()||approvalBusy()||approvalProgramVerificationBusy())return;
    if(walletState()!=QStringLiteral("open")||bufferPercent<0||bufferPercent>1000){
        setApprovalError(QStringLiteral("Fee review is unavailable in this wallet state. Nothing was signed or sent."));
        return;
    }
    auto id=approvalRequestId(requestText);QJsonObject shown;
    if(!id||!parseObject(approvalProgramVerificationJson(),shown)||
       shown.value(QStringLiteral("requestId")).toString()!=requestText||
       (privateRoute ? !reviewedPrivateTokenRoute(shown.value("tokenRoute").toString()) ||
                      shown.value("ownedPrivateReviewAvailable")!=true
                    : associatedTokenRoute(shown.value("tokenRoute").toString()) ? shown.value("associatedTokenReviewAvailable")!=true
                    : shown.contains("tokenRoute") || shown.value("publicationAvailable")!=true)){
        setApprovalError(QStringLiteral("Program evidence is no longer current. Review fee again. Nothing was signed or sent."));
        return;
    }
    forgetApprovalProgramFee();auto generation=m_programVerificationGeneration;auto wallet=storagePath();
    shown.remove(QStringLiteral("feeReview"));setApprovalProgramVerificationBusy(true);setApprovalError(QString());
    auto callback=[this,generation,wallet,requestText,shown,bufferPercent,privateRoute](logos::AsyncResult<QString> outcome) mutable {
            if(generation!=m_programVerificationGeneration||wallet!=storagePath())return;
            setApprovalProgramVerificationBusy(false);QJsonObject r;
            if(!outcome.ok()||!parseObject(outcome.value,r)||r.value("ok")!=QJsonValue(true)||
                QString::number(r.value("requestId").toVariant().toULongLong())!=requestText||
                !isHex64(r.value("approvalDigest").toString())||r.value("unsigned")!=QJsonValue(true)){
                if(outcome.ok()&&recipientVerificationPending(r)){
                    setApprovalError(QStringLiteral("Recipient verification is still in progress. Nothing has been signed or sent. Check the fee again when ready."));
                }else if(privateRoute && (!outcome.ok() || r.value("code")=="token_fee_check_unverified")){
                    setApprovalError(QStringLiteral("Fee check unverified. Check Activity; do not retry."));
                    refreshApprovalsImpl(true);
                }else if(r.value("code")=="associated_account_unresolved")
                    setApprovalError(QStringLiteral("This account has an unresolved transaction. Check its status in Activity before reviewing this holding. Nothing was signed or sent."));
                else if(r.value("code")=="associated_token_head_changed")
                    setApprovalError(QStringLiteral("The network advanced during fee calculation. Review fee again. Nothing was signed or sent."));
                else if((r.value("code")=="associated_token_quote_unavailable"||r.value("code")=="associated_private_token_quote_unavailable"))
                    setApprovalError(QStringLiteral("The associated holding fee could not be calculated from current network state. Review fee again. Nothing was signed or sent."));
                else if(r.value("code")=="associated_token_quote_invalid"||r.value("code")=="associated_private_token_quote_invalid"||r.value("code")=="ata_private_terms_changed")
                    setApprovalError(QStringLiteral("The holding fee did not match the reviewed operation. Nothing was signed or sent."));
                else if(r.value("code")=="token_receive_link_requires_fresh_holder")
                    setApprovalError(QStringLiteral("This account is no longer fresh. Cancel this draft and choose an unused private account for receiving from other wallets. Nothing was signed or sent."));
                else if(r.value("code")=="token_receive_link_holder_unverified")
                    setApprovalError(QStringLiteral("The private account could not be verified. Choose Later, sync and review this draft again. Nothing was signed or sent."));
                else if(r.value("code")=="token_quote_private_sync_needed")
                    setApprovalError(QStringLiteral("Private state is not current. Choose Later, sync the wallet, then review this draft again. Nothing was signed or sent."));
                else if(r.value("code")=="token_quote_head_changed")
                    setApprovalError(QStringLiteral("The network advanced during fee review. Review fee again. Nothing was signed or sent."));
                else if(r.value("code")=="token_quote_sync_persistence_unverified")
                    setApprovalError(QStringLiteral("Wallet sync could not be saved safely. Reopen Field Wallet and sync before reviewing again. Nothing was signed or sent."));
                else if(r.value("code")=="token_quote_private_fee_rpc_unavailable")
                    setApprovalError(QStringLiteral("The network did not complete the fee check. Your draft is saved. Nothing was signed or sent. Review fee again when ready."));
                else if(r.value("code")=="token_quote_fee_state_unavailable")
                    setApprovalError(QStringLiteral("Current network fee state could not be verified. Review fee again. Nothing was signed or sent."));
                else if(r.value("code")=="ata_private_context_unverified"||r.value("code")=="associated_private_token_context_unverified")
                    setApprovalError(QStringLiteral("The wallet or saved token request context is no longer current. Keep the draft and reopen it. Nothing was signed or sent."));
                else if(r.value("code")=="ata_private_quote_snapshot_changed")
                    setApprovalError(QStringLiteral("The recipient and fee snapshots no longer match. Review fee again. Nothing was signed or sent."));
                else if(r.value("code")=="ata_private_receiver_unverified")
                    setApprovalError(QStringLiteral("The recipient token evidence could not be verified for the fee review. Nothing was signed or sent."));
                else if(r.value("code")=="ata_private_network_unverified"||r.value("code")=="ata_private_quote_unavailable")
                    setApprovalError(QStringLiteral("The current network state or fee simulation could not be verified. Nothing was signed or sent."));
                else if(r.value("code")=="ata_private_approved_fee_changed")
                    setApprovalError(QStringLiteral("The fee terms could not be verified against current funds and network limits. Nothing was signed or sent."));
                else if(r.value("code")=="token_quote_account_unverified"||r.value("code")=="ata_private_account_unverified"||r.value("code")=="ata_private_holding_unverified"||r.value("code")=="token_quote_holding_unverified"||r.value("code")=="token_quote_holding_changed")
                    setApprovalError(QStringLiteral("The token holding or account could not be verified. Choose Later and sync before reviewing again. Nothing was signed or sent."));
                else if(r.value("code")=="ata_private_program_unverified"||r.value("code")=="token_deployment_unverified"||r.value("code")=="token_quote_catalog_unavailable")
                    setApprovalError(QStringLiteral("Token program evidence could not be verified. Check Registry and review fee again. Nothing was signed or sent."));
                else if(r.value("code")=="token_quote_balance_unavailable")
                    setApprovalError(QStringLiteral("The native fee balance could not be verified. Sync and review again. Nothing was signed or sent."));
                else if(r.value("code")=="token_quote_terms_invalid")
                    setApprovalError(QStringLiteral("The unsigned fee terms could not be verified. Check available native funds and review again. Nothing was signed or sent."));
                else if(r.value("code")=="token_nonce_already_attempted")
                    setApprovalError(QStringLiteral("A transaction for this account remains unresolved. Check Activity before reviewing again."));
                else setApprovalError(QStringLiteral("Fee unavailable. Check again."));
                return;
            }
            // A new valid registry entry can still differ from the one on screen.
            const auto registry = shown.value("registry").toObject();
            const auto preview = shown.value("effectPreview").toObject();
            const auto definition = shown.value("tokenDefinition").toString();
            const auto actor = r.value("tokenActor").toString();
            const auto raw = r.value("tokenAmountRaw").toString();
            const auto bytes = r.value("instructionHex").toString();
            const auto amount = field_wallet_ui::decimalToLe16Hex(raw);
            const auto privateRecipient=shown.value("tokenPrivateRecipient").toString();
            const auto route=shown.value("tokenRoute").toString();
            const bool foreign=foreignTokenRoute(route),link=tokenLinkRoute(route);
            const bool initialize=route=="private_token_initialize_v1"||link;
            const bool sourcePrivate=privateTokenSource(route);
            const bool destPrivate=route!="private_to_public_token_v1"&&(!initialize||link);
            bool extraTerms=true;
            if(foreign) {
                extraTerms=foreignTokenTerms(r,route);
                for(auto key:{"asyncDeliveryRisk","deliveryMode","tokenReceiveRequestSha256","recipientInitializationTx","recipientInitializationPayer"})
                    extraTerms&=r.value(key)==shown.value(key);
            }
            if(link)extraTerms=r.value("initializationPrivacyLink")==true&&shown.value("initializationPrivacyLink")==true;
            const bool privateMatches=privateRoute && extraTerms && r.value("effectScope")==shown.value("tokenRoute") &&
                r.value("tokenDefinition")==shown.value("tokenDefinition") &&
                isHex64(privateRecipient) && r.value("recipient")==privateRecipient &&
                r.value("recipientKind")==QJsonValue(foreign?"foreign_private":link?"owned_private":initialize?"token_definition":destPrivate?"owned_private":"public") && r.value("payerKind")==QJsonValue(sourcePrivate?"private":"public") &&
                r.value("publicFeePayerVisible")==QJsonValue(!sourcePrivate) && r.value("payer")==shown.value("accountId") &&
                (initialize?(raw.isEmpty()&&(link||privateRecipient==definition)&&shown.value("tokenAmountLe16").toString().isEmpty()):
                    (amount && *amount==shown.value("tokenAmountLe16").toString() && isCanonicalU128(raw) && raw!="0"));
            const bool associated=associatedTokenRoute(route);
            bool associatedMatches=associated && r.value("effectScope")==route &&
                associatedTerms(r,shown.value("accountId").toString(),shown.value("programId").toString())&&
                associatedTrust(r,registry,shown.value("zoneId").toString(),shown.value("programId").toString())&&
                r.value("ataTrust")==shown.value("ataTrust")&&r.value("tokenTrust")==shown.value("tokenTrust")&&
                (r.value("associatedOperation")=="initialize"?raw.isEmpty():
                    amount&&isCanonicalU128(raw)&&raw!="0"&&*amount==r.value("tokenAmountLe16").toString());
            if(associatedMatches)for(const auto& key:kAssociatedTerms)associatedMatches &= r.value(key)==shown.value(key);
            if(associatedMatches&&associatedPrivateTokenRoute(route)) {
                for(const auto& key:kAssociatedPrivateTerms)associatedMatches &= r.value(key)==shown.value(key);
                if(foreignTokenRoute(route))for(const auto& key:kAssociatedForeignTerms)associatedMatches &= r.value(key)==shown.value(key);
                associatedMatches &= privateRoute && r.value("associatedPrivateTokenReviewAvailable")==true && r.value("payer")==shown.value("accountId") && r.value("payerKind")=="public" &&
                    r.value("publicFeePayerVisible")==true && r.value("recipient")==shown.value("destinationHolding") &&
                    r.value("recipientKind")==shown.value("destinationKind");
            }
            const bool scopeMatches = associated ? associatedMatches : privateRoute ? privateMatches : definition.isEmpty()
                ? r.value("effectScope") == QJsonValue("single_public_actor_v1")
                : r.value("effectScope") == QJsonValue("public_token_pair_v1") &&
                  r.value("tokenDefinition").toString() == definition && isHex64(actor) &&
                  ((bytes == "01" + definition && actor == definition && raw.isEmpty()) ||
                   (amount && isCanonicalU128(raw) && raw != "0" && bytes == "02" + actor + *amount));
            if ((associated ? !associatedMatches : !definition.isEmpty() ? (!canonicalTokenTrust(shown.value("tokenTrust").toObject(),registry,shown.value("zoneId").toString(),shown.value("programId").toString())||r.value("tokenTrust")!=shown.value("tokenTrust")) : registry.value("loaderImmutable") != QJsonValue(true)) ||
                !scopeMatches ||
                !isHex64(r.value("image").toString()) || r.value("image") != registry.value("liveImage") ||
                !isHex64(r.value("idlSha256").toString()) || r.value("idlSha256") != (associated ? (shown.value("programId")==kAssociatedProgram ? shown.value("ataTrust").toObject().value("idl") : shown.value("tokenTrust").toObject().value("idlSha256")) : privateRoute ? shown.value("tokenTrust").toObject().value("idlSha256") : preview.value("idlSha256")) ||
                ((!privateRoute || associated) && r.value("instructionHex") != preview.value("instructionHex")) ||
                !isHex64(r.value("signer").toString()) || r.value("signer") != shown.value("accountId") ||
                !isHex64(r.value("zone").toString()) || r.value("zone") != shown.value("zoneId") ||
                r.value("program") != shown.value("programId")) {
                clearApprovalProgramVerification();
                setApprovalError(QStringLiteral("The program review no longer matches. Check Registry again."));
                return;
            }
            if(sourcePrivate){
                if(r.value("reserveIsMaximum")!=false||r.contains("maxCharge")||
                   r.value("feeReserve")!=r.value("minimumReserve")||
                   !isCanonicalDecimal(r.value("feeReserve"),39)||
                   !isCanonicalDecimal(r.value("feeEstimate"),39)||
                   !isCanonicalDecimal(r.value("nativeClaimAmount"),39)||
                   !r.value("nativeClaimCount").isDouble()||
                   r.value("nativeClaimCount").toInt(-1)<0||r.value("nativeClaimCount").toInt(-1)>4||
                   r.value("nativeClaimLimit")!=4||r.value("nativeClaimsMayChange")!=true){
                    setApprovalError(QStringLiteral("Private reserve response could not be verified."));return;
                }
            }else
            for(auto name:{"feeEstimate","minimumReserve","maxCharge","nextReserve","gasLimit"})
                if(!isCanonicalDecimal(r.value(QString::fromLatin1(name)),39)){
                    setApprovalError(QStringLiteral("Fee response could not be verified."));return;
                }
            r.insert("estimatedGas",gasEstimate(r));
            r.insert("bufferPercent",bufferPercent);shown.insert("feeReview",r);
            setApprovalProgramVerificationJson(QString::fromUtf8(QJsonDocument(shown).toJson(QJsonDocument::Compact)));
        };
    if(privateRoute)
        m_logos->field_wallet.approval_review_owned_private_token_callAsyncResult(*id,qulonglong(bufferPercent),callback,Timeout((shown.value("tokenRoute")=="public_associated_to_foreign_private_token_v1"||shown.value("tokenRoute")=="private_token_receive_link_v1"||shown.value("tokenRoute")=="private_to_foreign_private_token_v1")?180000:60000));
    else if(!requestGenericFee(m_logos->field_wallet,*id,qulonglong(bufferPercent),callback)){
        setApprovalProgramVerificationBusy(false);setApprovalError(QStringLiteral("Unsigned fee review unavailable."));
    }
}
void FieldWalletBackend::executeApprovalProgram(QString requestText,QString digest)
{ executeProgramImpl(requestText,digest,false); }
void FieldWalletBackend::executeOwnedPrivateToken(QString requestText,QString digest)
{ executeProgramImpl(requestText,digest,true); }
void FieldWalletBackend::executeProgramImpl(QString requestText,QString digest,bool privateRoute)
{
    if(approvalStatusUncertain()||m_autoSyncInFlight||m_autoSyncAwaitingStatus||approvalBusy()||approvalProgramVerificationBusy()||walletState()!=QStringLiteral("open"))return;
    auto id=approvalRequestId(requestText);QJsonObject shown;
    if(!id||!parseObject(approvalProgramVerificationJson(),shown)||
       shown.value("requestId").toString()!=requestText||
       (privateRoute ? !reviewedPrivateTokenRoute(shown.value("tokenRoute").toString()) ||
            shown.value("ownedPrivateReviewAvailable")!=true ||
            shown.value("feeReview").toObject().value("effectScope")!=shown.value("tokenRoute")
        : associatedTokenRoute(shown.value("tokenRoute").toString())
            ? shown.value("associatedTokenReviewAvailable")!=true || shown.value("feeReview").toObject().value("effectScope")!=shown.value("tokenRoute")
            : shown.contains("tokenRoute") || shown.value("publicationAvailable")!=true)||
       !shown.value("feeReview").isObject())return;
    const auto approved=shown.value("feeReview").toObject().value("approvalDigest").toString();
    const bool risk=shown.value("tokenTrust").toObject().value("category")==QJsonValue("canonical_testnet_mutable_public_v1");
    const auto route=shown.value("tokenRoute").toString();
    const QString prefix=associatedPrivateTokenRoute(route)?QStringLiteral("mutable-ata-private-v1/"):
        associatedTokenRoute(route)?QStringLiteral("mutable-ata-v1/"):foreignTokenRoute(route)?QStringLiteral("async-token-v1/"):
        tokenLinkRoute(route)?QStringLiteral("token-link-v1/"):
        risk?QStringLiteral("mutable-testnet-v1/"):QString();
    if(!isHex64(approved)||digest!=prefix+approved)return;
    // One click consumes the displayed quote, even on a lost reply.
    setApprovalSubmitting(true);forgetApprovalProgramFee();setApprovalBusy(true);setApprovalError(QString());setApprovalResult(QString());
    auto wallet=storagePath();
    const auto requestContext=m_requestContextGeneration;
    bool associatedForeign=false,privateForeign=false;
    if(route=="public_associated_to_foreign_private_token_v1"||route=="private_to_foreign_private_token_v1"){
        for(const auto& value:QJsonDocument::fromJson(approvalTransactionsJson().toUtf8()).array()){
            const auto row=value.toObject();
            if(row.value("requestId").toString()==requestText&&row.value("tokenRoute").toString()==route&&
               row.value("accountId")==shown.value("accountId")&&row.value("walletToken")==QJsonValue(true)){
                associatedForeign=route=="public_associated_to_foreign_private_token_v1";
                privateForeign=route=="private_to_foreign_private_token_v1";break;
            }
        }
    }
    auto callback=[this,wallet,requestText,requestContext,privateRoute,associatedForeign,privateForeign](logos::AsyncResult<QString> outcome){
        if(wallet!=storagePath()||requestContext!=m_requestContextGeneration)return;
        setApprovalSubmitting(false);setApprovalBusy(false);
        QJsonObject r;
        qulonglong autoPollId=0;
        if(outcome.ok()&&parseObject(outcome.value,r)&&r.value("ok")==QJsonValue(true)&&
            QString::number(r.value("requestId").toVariant().toULongLong())==requestText&&
            r.value("status").toString()==QStringLiteral("submitted")&&isHex64(r.value("txHash").toString())){
            setApprovalResult(outcome.value);
            setApprovalStatusUncertain(true);
            autoPollId=requestText.toULongLong();
        } else if(privateForeign&&outcome.ok()&&parseObject(outcome.value,r)&&
           r.value("code")==QJsonValue("private_foreign_token_not_sent")&&r.value("ok")==QJsonValue(false)&&
           r.value("status")==QJsonValue("not_sent")&&r.value("requestId").toVariant().toString()==requestText){
            const auto reason=r.value("reason").toString();
            QString explanation=QStringLiteral("The final checks could not be completed.");
            if(reason=="ata_private_receiver_unverified")explanation=QStringLiteral("The recipient could not be verified at the current head.");
            else if(reason=="token_quote_fee_state_unavailable")explanation=QStringLiteral("The current network fee state could not be verified.");
            else if(reason=="token_deployment_unverified")explanation=QStringLiteral("The token program could not be verified.");
            else if(reason=="token_quote_balance_unavailable")explanation=QStringLiteral("The native fee balance could not be verified.");
            setApprovalError(QStringLiteral("Not sent. ")+explanation+QStringLiteral(" Review the fee again."));
        } else if(associatedForeign&&outcome.ok()&&parseObject(outcome.value,r)&&
           r.value("code")==QJsonValue("associated_private_not_sent")&&r.value("ok")==QJsonValue(false)&&
           r.value("status")==QJsonValue("not_sent")&&r.value("requestId").toVariant().toString()==requestText){
            const auto reason=r.value("reason").toString();
            QString explanation=QStringLiteral("The final checks could not be completed.");
            if(reason=="token_quote_head_changed")explanation=QStringLiteral("The network advanced during confirmation.");
            else if(reason=="ata_private_quote_snapshot_changed")explanation=QStringLiteral("Recipient and fee snapshots did not match, and canonical continuity could not be verified.");
            else if(reason=="recipient_verification_in_progress"||reason=="ata_private_receiver_unverified"||reason=="ata_private_history_unverified")explanation=QStringLiteral("The recipient could not be verified at the current head.");
            else if(reason=="ata_private_approved_fee_changed"||reason=="ata_private_fee_invalid"||reason=="fee_exceeds_review"||reason=="generic_quote_changed"||reason=="insufficient_balance")explanation=QStringLiteral("Fee or gas terms changed.");
            else if(reason=="ata_private_terms_changed"||reason=="ata_private_context_changed"||reason=="generic_context_changed")explanation=QStringLiteral("The reviewed transaction terms changed.");
            else if(reason=="ata_private_program_unverified")explanation=QStringLiteral("The token program could not be verified.");
            else if(reason=="ata_private_account_unverified"||reason=="ata_private_holding_unverified")explanation=QStringLiteral("The source account or holding could not be verified.");
            else if(reason=="token_nonce_already_attempted"||reason=="ata_private_attempt_barrier_unverified")explanation=QStringLiteral("The local attempt check did not permit sending.");
            setApprovalError(QStringLiteral("Not sent. ")+explanation+QStringLiteral(" Review the fee again."));
        } else if(associatedForeign){
            // Never infer no-send from a legacy generic refusal or failure
            // to obtain the exact certified response.
            m_uncertainAssociatedRequest=requestText;
            setApprovalStatusUncertain(true);
            setApprovalError(QStringLiteral("Outcome not confirmed. Check request status before taking further action."));
        } else if(outcome.ok()&&recipientVerificationPending(r)){
            setApprovalError(QStringLiteral("Not sent. Recipient verification is still in progress. Review the fee again before confirming."));
        } else if(outcome.ok()&&parseObject(outcome.value,r)&&r.value("code")=="token_quote_head_changed"){
            setApprovalError(QStringLiteral("Not sent. The network advanced during confirmation. Review the fee again."));
        } else if(outcome.ok()&&parseObject(outcome.value,r)&&r.value("code")=="token_quote_private_sync_needed"){
            setApprovalError(QStringLiteral("Not sent. Private state is not current. Choose Later, sync, and review again."));
        } else if(outcome.ok()&&parseObject(outcome.value,r)&&r.value("code")=="token_quote_sync_persistence_unverified"){
            setApprovalError(QStringLiteral("Not sent. Sync could not be saved safely. Reopen Field and sync before reviewing."));
        } else if(outcome.ok()&&parseObject(outcome.value,r)&&r.value("code")=="token_fee_review_changed"){
            setApprovalError(QStringLiteral("Not sent. Fee reserve, gas or incoming credits changed. Review the new terms."));
        } else if(outcome.ok()&&parseObject(outcome.value,r)&&r.value("code")=="token_nonce_already_attempted"){
            setApprovalError(QStringLiteral("Not sent. This account has an unresolved transaction. Check Activity."));
        } else if(outcome.ok()&&parseObject(outcome.value,r)&&
            QStringList{"generic_not_sent_review_again","token_context_changed","generic_review_unavailable",
                        "generic_approval_mismatch","token_mutable_risk_not_acknowledged","token_review_again",
                        "associated_token_review_again","associated_token_approval_mismatch","associated_token_context_unverified"}.contains(r.value("code").toString())){
            setApprovalError(QStringLiteral("Not sent. Check fee again."));
        } else {
            setApprovalStatusUncertain(true);
            setApprovalError(QStringLiteral("Outcome not confirmed. Check request status before taking further action."));
        }
        refreshApprovalsImpl(true,autoPollId);
    };
    if(privateRoute)
        m_logos->field_wallet.approval_execute_owned_private_token_callAsyncResult(*id,digest,callback,Timeout(15 * 60 * 1000));
    else if(!executeGenericCall(m_logos->field_wallet,*id,digest,callback)){
        setApprovalSubmitting(false);setApprovalBusy(false);setApprovalError(QStringLiteral("Program execution unavailable."));
    }
}

// The candidate lets the user add a tip to a reviewed fee. Field keeps the
// reviewed fee at a zero tip (fee_review.h: the reviewed reserve must be the
// sender's zero-tip fee), so only a zero tip is reviewed.
void FieldWalletBackend::reviewWalletSendWithTip(qulonglong requestId, QString tipBaseUnits)
{
    const QString tip = tipBaseUnits.trimmed();
    if (!tip.isEmpty() && tip != QStringLiteral("0")) {
        setSendReviewError(QStringLiteral("review: tip_not_supported"));
        return;
    }
    reviewWalletSend(requestId);
}

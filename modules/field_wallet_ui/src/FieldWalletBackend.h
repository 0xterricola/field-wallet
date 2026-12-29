#ifndef FIELD_WALLET_BACKEND_H
#define FIELD_WALLET_BACKEND_H

#include <optional>
#include <QHash>
#include <QJsonObject>
#include <QSet>

#include <QObject>
#include <QJsonObject>
#include <QString>
#include <QTimer>
#include <QElapsedTimer>
#include <QDeadlineTimer>

#include <memory>

#include "PrivateReceiveKeysCodec.h"
#include "rep_FieldWalletBackend_source.h"

class LogosAPI;
class QSettings;
struct LogosModules;

class FieldWalletBackend : public FieldWalletBackendSimpleSource
{
    Q_OBJECT

public:
    explicit FieldWalletBackend(
        LogosAPI* logosAPI = nullptr,
        QObject* parent = nullptr);

    ~FieldWalletBackend() override;

public slots:
    QString ping() override;

    void refreshWallet() override;
    void chooseWalletFolder() override;

    void createWallet(
        QString password,
        QString sequencerAddr) override;

    void createNamedWallet(
        QString walletName,
        QString password,
        QString sequencerAddr) override;

    void restoreNamedWallet(
        QString walletName,
        QString mnemonic,
        QString password,
        QString sequencerAddr) override;

    void openWallet(
        QString configPath,
        QString storagePath,
        QString password) override;

    void openWalletAttempt(
        QString attemptId,
        QString configPath,
        QString storagePath,
        QString password) override;

    void switchWallet(
        QString configPath,
        QString storagePath,
        QString password) override;

    void renameWallet(
        QString storagePath,
        QString displayName) override;

    void clearRecoveryPhrase() override;
    void confirmWalletBackup(QString storagePath) override;

    void selectAccount(QString accountId) override;
    void renameAccount(QString accountId, QString displayName) override;
    void createPublicAccount() override;
    void createPrivateAccount() override;

    void refreshKeycard() override;
    void connectKeycard(QString pin) override;

    void prepareWalletSend(
        QString sender,
        QString recipient,
        QString amountBaseUnits) override;
    void adoptProviderTransfer(QString requestId, QString sender,
        QString recipient, QString amountBaseUnits) override;
    void clearRecipientKeysError() override;
    void prepareForeignPrivateSend(QString sender, QString recipientKeys,
        QString amountBaseUnits) override;

    void reviewWalletSendWithBuffer(qulonglong requestId, quint32 percent) override;
    void reviewShieldingAtMaximum(qulonglong requestId, quint32 percent, QString maximum) override;
    void reviewWalletSendWithMaximum(qulonglong requestId, QString maxFee) override;
    void reviewWalletSend(
        qulonglong requestId) override;
    void executeWalletSend(
        QString attemptId,
        qulonglong requestId) override;
    void resumePendingWalletSend(
        qulonglong requestId) override;
    void reconcileWalletReview(
        qulonglong requestId) override;

    void refreshWalletTransactions() override;
    void refreshRemoteActivity() override;
    void syncRemoteActivity(QString firstBlock) override;
    void rescanRemoteActivity(QString firstBlock) override;
    void inspectWalletHistory(QString attempt) override;
    void pollWalletTransaction(qulonglong requestId) override;
    void refreshZoneBinding() override;
    void refreshReceiveDetails(QString accountId) override;
    void clearReceiveDetails() override;
    void discoverToken(QString accountId, QString definitionId) override;
    void clearTokenDiscovery() override;
    void trackDiscoveredToken() override;
    void removeTrackedAsset(QString accountId, QString zoneId,
                            QString programId, QString definitionId) override;
    void refreshTrackedAssets() override;
    void refreshAssets() override;
    void refreshAccountReadiness() override;
    void refreshRecipientReadiness(QString recipient) override;
    void refreshReceiveInitialKey(QString accountId) override;
    void refreshReceivePrivateKeys(QString accountId) override;
    void refreshPrivateInbox(QString accountId) override;
    void reviewPrivateReceipt(QString accountId, QString position, QString payerId, QString bufferPercent) override;
    void claimPrivateReceipt(QString accountId, QString position, QString approvalDigest) override;
    void checkPrivateReceipt(QString accountId, QString position) override;
    void clearPrivateReceiptReview() override;
    void clearTokenTransferPreflight() override;
    void preflightTokenTransfer(QString recipientAddress, QString amountRaw) override;
    void prepareTokenInitialization() override;
    void reviewTokenInitialization() override;
    void reviewTokenInitializationWithTip(QString tipBaseUnits) override;
    void executeTokenInitialization(QString attemptId) override;
    void cancelPendingTokenInitialization(qulonglong requestId) override;
    void resumePendingTokenInitialization(qulonglong requestId) override;
    void prepareTokenTransfer() override;
    void resolveAssociatedTokenRecipient(QString owner, QString destinationKind) override;
    void clearAssociatedTokenRecipient() override;
    void prepareAssociatedTokenCall(QString operation, QString sourceKind, QString destinationKind, QString destinationOwner, QString units) override;
    void prepareAssociatedPrivateTokenCall(QString recipientOrLink, QString units, QString route) override;
    void prepareOwnedPrivateTokenTransfer(QString recipient, QString units) override;
    void prepareForeignPrivateTokenTransfer(QString receiveRequest, QString units) override;
    void prepareTokenReceiveLink(QString payerId) override;
    void loadTokenReceiveLink() override;
    void reviewTokenTransferWithTip(QString tipBaseUnits) override;
    void executeTokenTransfer(QString attemptId) override;
    void cancelPendingTokenTransfer(qulonglong requestId) override;
    void resumePendingTokenTransfer(qulonglong requestId) override;
    void prepareWalletSendWithInitialKey(QString sender, QString recipient,
                                         QString initialKey, QString amountBaseUnits) override;
    void reviewProviderTransfer(QString requestId, QString tip) override;
    void clearProviderReview() override;
    void reviewWalletSendWithTip(qulonglong requestId, QString tipBaseUnits) override;
    void verifyApprovalProgramSource(QString requestId, QString programId, QString zoneId) override;
    void clearApprovalProgramVerification() override;
    void reviewApprovalProgramFee(QString requestId, int bufferPercent) override;
    void clearApprovalProgramFee() override;
    void reviewOwnedPrivateTokenFee(QString requestId, int bufferPercent) override;
    void executeOwnedPrivateToken(QString requestId, QString digest) override;
    void executeApprovalProgram(QString requestId, QString digest) override;
    void bindWalletZone(QString zoneId) override;

    void cancelPendingWalletTransaction(
        qulonglong requestId) override;
    void refreshPendingWalletTransactions() override;
    void syncPrivateBalance() override;
    void refreshApprovals() override;
    void refreshConnections() override;
    void approveConnection(QString reviewedSnapshot, QString requestId,
                           QString accountId, QString accountKind) override;
    void rejectConnection(QString reviewedSnapshot, QString requestId) override;
    void disconnectApp(QString reviewedSnapshot, QString moduleName,
                       QString moduleInstance) override;
    void refreshExecutionAvailability() override;
    void setForegroundActive(bool active) override;
    void rejectTransaction(QString requestId) override;
    void executeTransaction(QString requestId, QString confirmationToken) override;
    void executeKeycardTransaction(QString requestId, QString pin) override;

    // Bounded background sync of the open wallet (wallet_auto_sync). Public
    // for tests; normally run by the auto-sync timer.
    void runAutoSync();

private:
    void loadTokenReceiveLinkAttempt(unsigned remaining,QDeadlineTimer deadline);
    void prepareForeignTokenAttempt(QJsonObject token,QString receiveRequest,QString amount,QString route,
        QString wallet,QString snapshot,quint64 contextGeneration,quint64 discoveryGeneration,
        unsigned remaining,QDeadlineTimer deadline);
    void queueTokenRequest(bool transfer);
    void reviewProgramFeeImpl(QString requestId, int bufferPercent, bool privateRoute);
    void executeProgramImpl(QString requestId, QString digest, bool privateRoute);
    void refreshApprovalsImpl(bool preserveOutcome, qulonglong autoPollId = 0);
    void resetAutoSync();
    void scheduleAutoSync(int delay_ms);
    void applyPrivateSync(const QJsonValue& value);
    bool applyPrivateScanProgress(const QJsonObject& result, qint64 previous = -1);
    void continuePrivateScan(quint64 generation, QString account, QString storage, qint64 previous, bool entry = false, unsigned batches = 0);
    void beginPrivateScan(bool entry);
    void loadSelectedBalance();
    void refreshSelectedAssets();
    bool autoSyncAllowed() const;
    QTimer* m_autoSyncTimer = nullptr;
    quint64 m_autoSyncGeneration = 0;
    int m_autoSyncFailures = 0;
    // Saved progress only; reset on a new selected scope. Never makes balances fresh.
    qint64 m_privateCatchupCursor = -1;
    bool m_privateScanUnverified = false;
    void resetPrivateCatchup();
    bool privateZoneVerified() const;
    bool tokenReviewZoneMatches(const QString& zone) const;
    void privateZoneChanged();
    bool m_zonePreviewInFlight = false;
    quint64 m_zonePreviewGeneration = 0;
    bool m_autoSyncInFlight = false;
    bool m_autoSyncAwaitingStatus = false;
    bool m_foregroundActive = false;
    bool m_executionStatusInFlight = false;
    quint64 m_executionStatusGeneration = 0;
    void applyExecutionAvailability(const QString& raw);
    void executeWalletSendImpl(QString attemptId, qulonglong requestId, bool freshStatus);
    void syncRemoteActivityImpl(QString firstBlock, bool rescan);
    void clearRemoteActivity();
    quint64 m_connectionGeneration = 0;
    quint64 m_connectionInventory = 0;
    // The app proposal being adopted while adoptProviderTransfer() runs.
    std::optional<qulonglong> m_adoptingProviderRequest;
    // The foreign recipient's receive keys while prepareForeignPrivateSend() runs.
    std::optional<field_wallet_ui::PrivateReceiveKeys> m_foreignRecipientKeys;
    // The last published inventory: its content without the generation, and
    // the exact snapshot text it was published as.
    QString m_connectionInventoryContent;
    QString m_connectionInventorySnapshot;
    QString m_connectionSession;
    void invalidateConnections();
    bool connectionContextAvailable() const;
    void connectionAction(QString action, QString reviewedSnapshot,
                          QString target, QString instance,
                          QString accountId, QString accountKind);
    void clearAccountData();
    void loadAccountsAndBalance(const QString& preferredAccountId = QString(), bool privateEntry = false);
    void createAccount(bool isPrivate);
    void loadSavedWallets();
    void loadWalletPreference();
    void rememberOpenedWallet();
    void applySyncState(const QJsonObject& result);
    // LEZ keeps one wallet open per session and cannot close it. Before a
    // create or import, ask the core for its state: true only when it
    // confirms that no wallet is open; otherwise sets walletError.
    bool confirmNoWalletOpen(const QString& operation);
    bool applyExternalWalletRefusal(const QJsonObject& result);
    // Opens a wallet; returns an empty string on success, else the error code.
    QString openWalletWithOutcome(
        const QString& configPath,
        const QString& storagePath,
        QString password);
    // Display metadata (wallet and account names, the last selected account)
    // for the active profile; nullptr when its location is not known.
    std::unique_ptr<QSettings> openDisplaySettings();

    LogosAPI* m_logosAPI;
    QString m_displaySettingsFile;
    LogosModules* m_logos;
    quint64 m_requestContextGeneration = 0;
    QString m_uncertainAssociatedRequest;

    // Tokens: each discovery, refresh and invalidation advances its
    // generation, so a late reply never restores an old view.
    quint64 m_tokenDiscoveryGeneration = 0;
    quint64 m_associatedTokenRecipientGeneration = 0;

    // Readiness and Receive keys (candidate): each request and invalidation
    // advances its generation, so a late reply never restores old state.
    quint64 m_readinessGeneration = 0;
    quint64 m_tokenPreflightGeneration = 0;
    quint64 m_programVerificationGeneration = 0;
    void forgetApprovalProgramFee();
    void invalidateCoreProgramFee();
    void executeApproval(qulonglong requestId);
    quint64 m_recipientReadinessGeneration = 0;
    quint64 m_receiveKeyGeneration = 0;
    quint64 m_receivePrivateKeysGeneration = 0;
    quint64 m_privateInboxGeneration = 0;
    quint64 m_privateInboxSyncRefreshEpoch = 0;
    // A successful wallet-wide sync owes exactly one selected-account Inbox read.
    bool m_privateInboxExplicitRefresh = false;
    void queuePrivateInboxAfterSync();
    void continuePrivateInboxAfterSync(quint64 epoch, QString account, QString storage,
                                       QString zone, unsigned waits = 0);
    void invalidatePrivateInboxSyncRefresh();
    quint64 m_privateReceiptGeneration = 0;
    // A lost/unverified quote response cannot authorize another quote until
    // the exclusive Core Inbox read proves this exact credit is pending.
    QHash<QString,QJsonObject> m_unverifiedReceiptReviews;
    QString privateReceiptReviewKey(const QString& account,const QString& position) const;
    bool privateInboxContext(const QString& account) const;
    void invalidatePrivateInbox();
    void receiptOperation(QString account, QString position, QString digest, bool claim);
    QString m_readinessStorage;
    QString m_readinessZone;
    QJsonObject m_readinessAccounts;
    void invalidateAccountReadiness();
    void publishAccountReadiness();
    void invalidateReceiveInitialKey();
    void publishReceiveInitialKey(const QString& accountId, const QString& state,
                                  const QString& initialKey, const QString& code);
    void publishReceivePrivateKeys(const QString& accountId, const QString& state,
                                   const QString& shareText, const QString& code);
    bool m_accountDisplayPending=false;
    bool m_privateEntryPending=false;
    bool m_dashboardReadinessPending=false;
    QElapsedTimer m_dashboardLoadTimer;
    void maybeStartAccountDisplay();
    void maybeStartDashboardReadiness();
    quint64 m_assetRefreshGeneration = 0;
    quint64 m_autoTrackGeneration = 0;
    bool m_autoTrackInFlight = false;
    unsigned m_autoTrackSyncRetries = 0;
    void rememberHoldingInitialization(const QString& wallet,const QJsonObject& token,
                                       qulonglong requestId,const QString& mode);
    void autoTrackCreatedHoldings(const QJsonArray& verified);
    bool persistTrackedAsset(const QString& wallet,const QString& account,const QString& entry);
    void forgetPendingTokenTracking(const QString& wallet,const QString& account,const QString& entry);
    void clearTokenViews();
    void resolveTrackedAsset(quint64 generation, QString storage,
                             QString account, int index, unsigned retry=0);

    quint64 m_historyRefreshGeneration = 0;
    // Wallet/account changes invalidate dashboard reads; same-scope asset
    // refresh invalidates send terms only.
    quint64 m_dashboardContextGeneration = 0;
    void refreshWalletTransactionsAndPoll(qulonglong autoPollId);
    void refreshWalletTransactionsAttempt(quint64 context, quint64 series,
                                          unsigned retry, qulonglong autoPollId);
    quint64 m_sendContextGeneration = 0;
    void clearCanceledPreparation(qulonglong requestId);
    bool m_sendPreparedForContext = false;

    void invalidateSendPreparation(bool scopeChanged = true);

    // Receive details: every request and every invalidation advances the
    // generation, so only the reply to the latest request, for the account
    // and wallet still selected, is ever published.
    quint64 m_receiveGeneration = 0;
    void publishReceiveUnavailable(const QString& accountId, const QString& code);
    void publishExecuteOutcome(
        const QString& attemptId,
        qulonglong requestId,
        const QString& state,
        const QString& code,
        const QString& reason = QString(),
        const QString& txHash = QString());

    // Requests (storage path + id) that reached the core's execution with an
    // outcome other than a provable not-sent refusal. They are never
    // offered for execution again in this session, whatever the UI asks.
    QSet<QString> m_sendAttemptedRequests;

    // Requests (storage path + id) whose dispatched fee preview has no
    // verified answer, with the prepared request they were dispatched for.
    // Blocked for review, confirmation and cancellation until the core
    // journal shows them Pending.
    QHash<QString, QJsonObject> m_unresolvedReviews;
    QSet<QString> m_reconcilingReviews;
    // Coalesce a pending-list refresh requested while a review/list RPC is
    // busy. Context invalidation drops it; no optimistic local draft record.
    bool m_sendRecoveryRefreshQueued = false;
    void markReviewUnresolved(
        qulonglong requestId,
        const QString& key,
        const QJsonObject& prepared,
        const QString& code);
    void publishReviewUnresolved(
        qulonglong requestId,
        const QString& state,
        const QString& code);
};

#endif // FIELD_WALLET_BACKEND_H

#ifndef FIELD_WALLET_BACKEND_H
#define FIELD_WALLET_BACKEND_H

#include <QHash>
#include <QJsonObject>
#include <QSet>

#include <QObject>
#include <QJsonObject>
#include <QString>

#include <memory>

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

    void reviewWalletSend(
        qulonglong requestId) override;
    void reviewWalletSendWithTip(
        qulonglong requestId, QString tipBaseUnits) override;
    void executeWalletSend(
        QString attemptId,
        qulonglong requestId) override;
    void resumePendingWalletSend(
        qulonglong requestId) override;
    void reconcileWalletReview(
        qulonglong requestId) override;

    void refreshWalletTransactions() override;
    void pollWalletTransaction(qulonglong requestId) override;
    void refreshZoneBinding() override;
    void bindWalletZone(QString zoneId) override;

    void cancelPendingWalletTransaction(
        qulonglong requestId) override;
    void refreshPendingWalletTransactions() override;
    void refreshApprovals() override;
    void refreshExecutionAvailability() override;
    void rejectTransaction(qulonglong requestId) override;
    void executeTransaction(qulonglong requestId) override;
    void executeKeycardTransaction(qulonglong requestId, QString pin) override;
    void refreshReceiveInitialKey(QString accountId) override;
    void refreshAccountReadiness() override;
    void prepareWalletSendWithInitialKey(
        QString sender, QString recipient, QString initialKey, QString amountBaseUnits) override;
    void refreshRecipientReadiness(QString recipient) override;
    void discoverToken(QString accountId, QString definitionAddress) override;
    void clearTokenDiscovery() override;
    void preflightTokenTransfer(
        QString recipientAddress, QString amountRaw) override;
    void clearTokenTransferPreflight() override;
    void prepareTokenTransfer() override;
    void reviewTokenTransferWithTip(QString tipBaseUnits) override;
    void executeTokenTransfer(QString attemptId) override;
    void resumePendingTokenTransfer(qulonglong requestId) override;
    void cancelPendingTokenTransfer(qulonglong requestId) override;
    void refreshAssets() override;
    void refreshTrackedAssets() override;
    void trackDiscoveredToken() override;
    void removeTrackedAsset(
        QString account, QString zone,
        QString program, QString definition) override;
    void prepareTokenInitialization() override;
    void reviewTokenInitialization() override;
    void reviewTokenInitializationWithTip(QString tipBaseUnits) override;
    void executeTokenInitialization(QString attemptId) override;
    void cancelPendingTokenInitialization(qulonglong requestId) override;
    void resumePendingTokenInitialization(qulonglong requestId) override;

private:
    void prepareWalletSendImpl(
        QString sender, QString recipient, QString initialKey, QString amountBaseUnits);
    void clearAccountData();
    void loadAccountsAndBalance(const QString& preferredAccountId = QString());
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

    quint64 m_sendContextGeneration = 0;
    quint64 m_receiveKeyGeneration = 0;
    quint64 m_readinessGeneration = 0;
    quint64 m_recipientReadinessGeneration = 0;
    quint64 m_tokenDiscoveryGeneration = 0;
    quint64 m_tokenPreflightGeneration = 0;
    QString m_readinessStorage;
    QString m_readinessZone;
    QJsonObject m_readinessAccounts;
    void invalidateAccountReadiness();
    void publishAccountReadiness();
    void invalidateReceiveInitialKey();
    void publishReceiveInitialKey(const QString& accountId, const QString& state,
                                  const QString& initialKey, const QString& code);
    bool m_sendPreparedForContext = false;
    QString m_tokenReviewKey;
    quint64 m_assetRefreshGeneration = 0;

    void resolveNextTrackedAsset(
        quint64 generation, QString storage,
        QString account, QString zone, int index);
    void verifyTokenInitializationRequest(
        QJsonObject snapshot, qulonglong requestId);
    void verifyTokenTransferRequest(
        QJsonObject snapshot, qulonglong requestId);

    void reviewPreparedTransaction(
        qulonglong requestId, bool tokenOperation,
        const QString& tipBaseUnits = QStringLiteral("0"));
    void executePreparedTransaction(
        QString attemptId, qulonglong requestId, bool tokenOperation);
    void cancelVerifiedPendingRequest(
        qulonglong requestId, bool tokenOperation);

    void invalidateSendPreparation();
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

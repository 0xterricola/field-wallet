#ifndef FIELD_WALLET_BACKEND_H
#define FIELD_WALLET_BACKEND_H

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

    void refreshWalletTransactions() override;
    void pollWalletTransaction(qulonglong requestId) override;
    void refreshZoneBinding() override;
    void bindWalletZone(QString zoneId) override;

    void cancelPendingWalletTransaction(
        qulonglong requestId) override;
    void refreshPendingWalletTransactions() override;
    void refreshApprovals() override;
    void rejectTransaction(qulonglong requestId) override;
    void executeTransaction(qulonglong requestId) override;
    void executeKeycardTransaction(qulonglong requestId, QString pin) override;

private:
    void clearAccountData();
    void loadAccountsAndBalance(const QString& preferredAccountId = QString());
    void createAccount(bool isPrivate);
    void loadSavedWallets();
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
    bool m_sendPreparedForContext = false;

    void invalidateSendPreparation();
};

#endif // FIELD_WALLET_BACKEND_H

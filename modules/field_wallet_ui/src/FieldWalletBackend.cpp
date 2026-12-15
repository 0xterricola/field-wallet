#include "FieldWalletBackend.h"

#include "AccountAddressCodec.h"
#include "InitialKeyCodec.h"
#include "SendAmountCodec.h"

#include "logos_api.h"
#include "logos_sdk.h"

#include <algorithm>
#include <functional>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QJsonParseError>
#include <QProcess>
#include <QFileInfo>
#include <QDir>
#include <QCryptographicHash>
#include <QSettings>
#include <QDebug>
#include <memory>
#include <optional>
#include <QStringList>

namespace {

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
    setApprovalBusy(false);
    setApprovalError(QString());
    setApprovalResult(QString());

    setWalletFolderSelection(QString());
    setWalletFolderHasConfig(false);
    setWalletFolderHasStorage(false);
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
    loadAccountsAndBalance();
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

void FieldWalletBackend::loadWalletPreference()
{
    setPreferredWalletKey(QString());

    const auto settings = openDisplaySettings();
    if (!settings ||
        settings->value("onboarding/version").toInt() != 1)
        return;

    const QString key =
        settings->value("onboarding/preferredWalletKey").toString();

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
        if (wallet.value("storagePath").toString() != storagePath() ||
            wallet.value("configPath").toString() != configPath() ||
            !wallet.value("recoveryPending").isBool() ||
            wallet.value("recoveryPending").toBool() ||
            wallet.contains("restoreState"))
            continue;

        const QByteArray key = QCryptographicHash::hash(
            storagePath().toUtf8(), QCryptographicHash::Sha256).toHex();

        const auto settings = openDisplaySettings();
        if (!settings)
            return;

        settings->setValue("onboarding/version", 1);
        settings->setValue(
            "onboarding/preferredWalletKey",
            QString::fromLatin1(key));
        settings->sync();

        if (settings->status() == QSettings::NoError)
            setPreferredWalletKey(QString::fromLatin1(key));
        return;
    }
}

void FieldWalletBackend::loadSavedWallets()
{
    setWalletDiscoveryState(QStringLiteral("loading"));
    setPreferredWalletKey(QString());
    setSharedWalletState(QStringLiteral("error"));

    const QString raw =
        m_logos
            ->field_wallet
            .wallet_list_saved();

    QJsonObject result;

    if (!parseObject(raw, result)) {
        setSavedWalletsJson(
            QStringLiteral("[]"));
        setWalletDiscoveryState(QStringLiteral("error"));
        return;
    }

    if (!result
             .value(QStringLiteral("ok"))
             .toBool()) {
        setSavedWalletsJson(
            QStringLiteral("[]"));
        setWalletDiscoveryState(QStringLiteral("error"));
        return;
    }

    if (!result.value(QStringLiteral("wallets")).isArray()) {
        setSavedWalletsJson(QStringLiteral("[]"));
        setWalletDiscoveryState(QStringLiteral("error"));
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
        setSavedWalletsJson(QStringLiteral("[]"));
        setWalletDiscoveryState(QStringLiteral("error"));
        return;
    }

    QSet<QString> walletIds;
    QSet<QString> storagePaths;
    int sharedCount = 0;

    for (const auto& value : sourceWallets) {
        const auto wallet = value.toObject();
        const QString id = wallet.value("id").toString();
        const QString config = wallet.value("configPath").toString();
        const QString storage = wallet.value("storagePath").toString();
        const QString kind = wallet.value("kind").toString();

        if (!value.isObject() || id.isEmpty() ||
            !QDir::isAbsolutePath(config) ||
            !QDir::isAbsolutePath(storage) ||
            walletIds.contains(id) ||
            storagePaths.contains(QDir::cleanPath(storage)) ||
            (!kind.isEmpty() &&
             kind != "shared_default" && kind != "named") ||
            (!kind.isEmpty() &&
             (kind == "shared_default") != (id == "default"))) {
            setSavedWalletsJson(QStringLiteral("[]"));
            setWalletDiscoveryState(QStringLiteral("error"));
            return;
        }

        walletIds.insert(id);
        storagePaths.insert(QDir::cleanPath(storage));

        if (id == "default")
            ++sharedCount;
    }

    if (sharedCount != (sharedState == "available" ? 1 : 0)) {
        setSavedWalletsJson(QStringLiteral("[]"));
        setWalletDiscoveryState(QStringLiteral("error"));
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
                    storagePath.toUtf8(),
                    QCryptographicHash::Sha256).toHex());

            const QString prefix =
                walletMetadataKey(
                    storagePath);

            const QString accountId =
                stored(prefix + QStringLiteral("accountId"));

            const QString accountKind =
                stored(prefix + QStringLiteral("accountKind"));

            const QString walletId =
                wallet.value(
                    QStringLiteral("id"))
                    .toString();

            // The shared default LEZ wallet (any LEZ app may have created
            // it) versus Field's named wallets. The core says which; a core
            // that predates the marker only ever calls the default "default".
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

            if (!accountId.isEmpty())
                wallet[
                    QStringLiteral(
                        "accountId")] =
                    accountId;

            if (!accountKind.isEmpty())
                wallet[
                    QStringLiteral(
                        "accountKind")] =
                    accountKind;
        }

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
    const QString& preferredAccountId)
{
    clearAccountData();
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
        invalidateReceiveInitialKey();

    setAccountId(accountId);
    setAccountKind(accountKind);

    rememberWalletAccount(
        openDisplaySettings().get(),
        storagePath(),
        accountId,
        accountKind);

    loadSavedWallets();

    // After creation, restoration, unlocking, selection and manual refresh,
    // which all reload the inventory here.
    refreshAccountReadiness();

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

                    QString message =
                        QStringLiteral("restore: ") +
                        resultCode(
                            result,
                            QStringLiteral(
                                "unknown error"));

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
                loadAccountsAndBalance();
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
    loadAccountsAndBalance();
    rememberOpenedWallet();
    return QString();
}

void FieldWalletBackend::switchWallet(
    QString configPath,
    QString storagePath,
    QString password)
{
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
                loadAccountsAndBalance();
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
    invalidateSendPreparation();
    if (accountBusy() || walletBusy() || walletSwitchBusy() ||
        walletState() != QStringLiteral("open") || !accountsLoaded()) {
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
        setWalletError(QStringLiteral("Account is not in the current wallet."));
        return;
    }

    setAccountBusy(true);
    setWalletError(QString());
    loadAccountsAndBalance(selectedAccountId);
    setAccountBusy(false);

    if (m_readinessStorage == storagePath() &&
        m_readinessAccounts.value(accountId()).toObject()
            .value("state").toString() == QStringLiteral("ready"))
        refreshTrackedAssets();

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



void FieldWalletBackend::refreshApprovals()
{
    if (approvalBusy())
        return;

    setApprovalBusy(true);
    setApprovalError(QString());

    m_logos
        ->field_wallet
        .approval_list_transaction_requestsAsyncResult(
            [this](logos::AsyncResult<QString> outcome) {
                if (!outcome.ok()) {
                    setApprovalError(
                        QStringLiteral(
                            "Approval refresh failed: ") +
                        QString::fromStdString(
                            outcome.error.message));
                    setApprovalBusy(false);
                    return;
                }

                QJsonObject result;

                if (!parseObject(
                        outcome.value,
                        result)) {
                    setApprovalError(
                        QStringLiteral(
                            "Approval list returned an "
                            "invalid response."));
                    setApprovalBusy(false);
                    return;
                }

                if (!result
                         .value(QStringLiteral("ok"))
                         .toBool()) {
                    setApprovalError(
                        resultCode(
                            result,
                            QStringLiteral(
                                "approval_list_failed")));
                    setApprovalBusy(false);
                    return;
                }

                const QJsonValue requests =
                    result.value(
                        QStringLiteral("requests"));

                if (!requests.isArray()) {
                    setApprovalError(
                        QStringLiteral(
                            "Approval list did not "
                            "contain a requests array."));
                    setApprovalBusy(false);
                    return;
                }

                setApprovalTransactionsJson(
                    QString::fromUtf8(
                        QJsonDocument(
                            requests.toArray())
                            .toJson(
                                QJsonDocument::Compact)));

                setApprovalBusy(false);
            },
            Timeout(30000));
}

void FieldWalletBackend::rejectTransaction(
    qulonglong requestId)
{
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
    cancelVerifiedPendingRequest(requestId, false);
}

void FieldWalletBackend::cancelPendingTokenInitialization(
    qulonglong requestId)
{
    cancelVerifiedPendingRequest(requestId, true);
}

void FieldWalletBackend::cancelPendingTokenTransfer(qulonglong requestId)
{
    cancelVerifiedPendingRequest(requestId, true);
}

void FieldWalletBackend::cancelVerifiedPendingRequest(
    qulonglong requestId, bool tokenOperation)
{
    if (sendCancelBusy() || sendExecuteBusy() || sendReviewBusy() ||
        (tokenOperation && !m_tokenReviewKey.isEmpty()))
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
        (accountKind() != QStringLiteral("public") &&
         accountKind() != QStringLiteral("private"))) {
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
        (tokenOperation
            ? tokenPendingTransactionsJson()
            : sendPendingTransactionsJson()).toUtf8(), &parseError);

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

        const QString entryKind = entry.value("kind").toString();
        const bool isToken = entryKind == "token_initialize_holding" ||
            entryKind == "token_transfer";

        if (isToken != tokenOperation)
            continue;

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
    const QString expectedSigner = listedEntry.value(
        QStringLiteral("signingSource")).toString();

    const QString expectedKind =
        listedEntry.value("kind").toString();

    const QJsonValue expectedKey =
        listedEntry.value("destinationInitialKey");

    const QString expectedDefinition =
        listedEntry.value("tokenDefinitionId").toString();

    const QString expectedProgram =
        listedEntry.value("tokenProgramId").toString();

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
             expectedRecipient, expectedAmount, expectedSigner,
             expectedDefinition, expectedProgram, expectedKind,
             expectedKey, tokenOperation](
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
                        .toString() == expectedSigner;

                const bool tokenIdentityMatches =
                    tokenOperation
                        ? (expectedKind == "token_initialize_holding" ||
                           expectedKind == "token_transfer") &&
                          status.value("kind").toString() == expectedKind &&
                          status.value("tokenDefinitionId").toString() ==
                              expectedDefinition &&
                          status.value("tokenProgramId").toString() ==
                              expectedProgram
                        : (expectedKind == "public_native_transfer" ||
                           expectedKind == "public_to_owned_private_native_transfer" ||
                           expectedKind == "private_to_owned_private_native_transfer" ||
                           expectedKind == "private_to_public_native_transfer") &&
                          status.value("kind").toString() == expectedKind &&
                          expectedKey.isString() &&
                          status.value("destinationInitialKey") == expectedKey;

                if (!valid || !tokenIdentityMatches) {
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

                            setSendCancelBusy(false);
                            refreshPendingWalletTransactions();
                        },
                        Timeout(30000));
            },
            Timeout(30000));
}

void FieldWalletBackend::refreshPendingWalletTransactions()
{
    if (sendRecoveryBusy())
        return;

    setSendRecoveryError(QString());
    setSendPendingTransactionsJson(QStringLiteral("[]"));
    setTokenPendingTransactionsJson(QStringLiteral("[]"));

    if (walletState() != QStringLiteral("open") ||
        walletBusy() ||
        walletSwitchBusy() ||
        accountBusy() ||
        !accountsLoaded() ||
        (accountKind() != QStringLiteral("public") &&
         accountKind() != QStringLiteral("private")) ||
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
                QJsonArray selectedTokens;

                for (const QJsonValue& value : requests) {
                    if (!value.isObject())
                        continue;

                    const QJsonObject request = value.toObject();

                    const QString kind = request.value(
                        QStringLiteral("kind")).toString();

                    if (kind == QStringLiteral("token_initialize_holding") ||
                        kind == QStringLiteral("token_transfer")) {
                        const bool transfer = kind == QStringLiteral("token_transfer");
                        const auto validId = [](const QJsonValue& value) {
                            if (!value.isString())
                                return false;

                            const QString text = value.toString();

                            return text.size() == 64 &&
                                text != QString(64, QChar('0')) &&
                                std::all_of(text.cbegin(), text.cend(),
                                    [](QChar ch) {
                                        return (ch >= '0' && ch <= '9') ||
                                               (ch >= 'a' && ch <= 'f');
                                    });
                        };

                        const auto account = request.value("accountId");
                        const auto definition =
                            request.value("tokenDefinitionId");
                        const auto program =
                            request.value("tokenProgramId");
                        const auto id = request.value("requestId");
                        const QString tokenAmount =
                            request.value("amountLe16Hex").toString();
                        const bool validAmount = tokenAmount.size() == 32 &&
                            tokenAmount != QString(32, QLatin1Char('0')) &&
                            std::all_of(tokenAmount.cbegin(), tokenAmount.cend(),
                                [](QChar ch) {
                                    return (ch >= '0' && ch <= '9') ||
                                           (ch >= 'a' && ch <= 'f');
                                });

                        if (!validId(account) ||
                            !validId(definition) ||
                            !validId(program) ||
                            account.toString() != expectedAccount ||
                            account == definition ||
                            account == program ||
                            definition == program ||
                            request.value("signingSource").toString() !=
                                "software" ||
                            request.value("status").toString() != "pending" ||
                            (transfer
                                ? !validId(request.value("destinationAccountId")) ||
                                  request.value("destinationAccountId") == account ||
                                  !validAmount
                                : !request.value("destinationAccountId")
                                      .toString().isEmpty() ||
                                  !request.value("amountLe16Hex")
                                      .toString().isEmpty()) ||
                            !request.value("destinationInitialKey")
                                .toString().isEmpty() ||
                            !id.isDouble() ||
                            id.toDouble() < 1 ||
                            id.toDouble() > 9007199254740991.0)
                            continue;

                        const auto requestId =
                            static_cast<qulonglong>(id.toDouble());

                        if (static_cast<double>(requestId) != id.toDouble())
                            continue;

                        QJsonObject display = request;
                        display.insert("requestId",
                            QString::number(requestId));

                        selectedTokens.append(display);
                        continue;
                    }

                    // Owned private -> owned private behaves like shielding
                    // here: both ends are this wallet's, the recipient private.
                    const bool privateRoute =
                        kind == QStringLiteral("private_to_owned_private_native_transfer");
                    const bool shielding = privateRoute ||
                        kind == QStringLiteral("public_to_owned_private_native_transfer");
                    // Deshielding: owned private -> owned public, no key.
                    const bool deshielding =
                        kind == QStringLiteral("private_to_public_native_transfer");

                    if (!shielding && !deshielding &&
                        kind != QStringLiteral("public_native_transfer"))
                        continue;
                    // A route listed only for the matching sender kind.
                    if ((privateRoute || deshielding) !=
                        (accountKind() == QStringLiteral("private")))
                        continue;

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

                    const QJsonValue savedKey =
                        request.value(QStringLiteral("destinationInitialKey"));
                    if (sender != expectedAccount ||
                        !isHex(sender, 64) ||
                        !isHex(recipient, 64) ||
                        !savedKey.isString() ||
                        ((shielding || deshielding) && (sender == recipient ||
                            !savedKey.toString().isEmpty() ||
                            signer != QStringLiteral("software"))) ||
                        (!savedKey.toString().isEmpty() &&
                         !field_wallet_ui::initialKeyDerivesAccount(
                             savedKey.toString(), recipient.toLower())) ||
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
                    const auto inventory =
                        QJsonDocument::fromJson(accountsJson().toUtf8());

                    bool ownedPrivate = false;
                    bool ownedPublic = false;
                    for (const auto& value : inventory.array()) {
                        const auto account = value.toObject();
                        if (account.value("accountId").toString().toLower() != recipient)
                            continue;
                        if (account.value("accountKind").toString() == QStringLiteral("private"))
                            ownedPrivate = true;
                        if (account.value("accountKind").toString() == QStringLiteral("public"))
                            ownedPublic = true;
                    }

                    // Keep mismatched requests visible for cancellation,
                    // but do not offer them for review.
                    display.insert(QStringLiteral("routeMismatch"),
                        !inventory.isArray() || shielding != ownedPrivate ||
                        (deshielding && !ownedPublic));
                    selected.append(display);
                }

                setSendPendingTransactionsJson(
                    QString::fromUtf8(
                        QJsonDocument(selected).toJson(
                            QJsonDocument::Compact)));

                setTokenPendingTransactionsJson(
                    QString::fromUtf8(
                        QJsonDocument(selectedTokens).toJson(
                            QJsonDocument::Compact)));

                setSendRecoveryBusy(false);
            },
            Timeout(30000));
}

void FieldWalletBackend::invalidateSendPreparation()
{
    ++m_assetRefreshGeneration;
    setTrackedAssetsJson(QStringLiteral("[]"));
    setTrackedAssetsError(QString());

    clearTokenDiscovery();
    // Every account or wallet context change also drops the Receive key and
    // account readiness.
    invalidateReceiveInitialKey();
    invalidateAccountReadiness();
    ++m_recipientReadinessGeneration;
    setRecipientReadinessJson(QString());
    ++m_sendContextGeneration;
    m_sendPreparedForContext = false;
    setSendCancelBusy(false);
    setSendCancelError(QString());
    setSendCancelResult(QString());
    setSendRecoveryBusy(false);
    setSendRecoveryError(QString());
    setSendPendingTransactionsJson(QStringLiteral("[]"));
    setTokenPendingTransactionsJson(QStringLiteral("[]"));
    setSendBusy(false);
    setSendError(QString());
    setSendPreparedJson(QString());
    setSendReviewBusy(false);
    setSendReviewError(QString());
    setSendFeeReviewJson(QString());
    setSendReviewUnresolvedJson(QString());
    setWalletTransactionsJson(QStringLiteral("[]"));
    setWalletTransactionsError(QString());
    setWalletExecutionUnsafe(false);
    setWalletUnmatchedQuarantine(0);
    setZoneBindingJson(QString());
    setZoneBindingError(QString());
    setZoneBindingResult(QString());
    setZoneBindingBusy(false);
}

void FieldWalletBackend::invalidateAccountReadiness()
{
    clearTokenTransferPreflight();
    ++m_assetRefreshGeneration;
    setTrackedAssetsJson(QStringLiteral("[]"));
    setTrackedAssetsError(QString());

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
                            clearTokenTransferPreflight();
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
                            if (m_readinessZone != zone)
                                clearTokenTransferPreflight();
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

                bool complete = true;

                for (const auto& value : m_readinessAccounts) {
                    if (value.toObject().value("state").toString() ==
                        QStringLiteral("checking")) {
                        complete = false;
                        break;
                    }
                }

                if (complete)
                    refreshTrackedAssets();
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

void FieldWalletBackend::clearTokenDiscovery()
{
    clearTokenTransferPreflight();
    if (!m_tokenReviewKey.isEmpty()) {
        QJsonObject prepared;

        if (sendReviewBusy() &&
            parseObject(sendPreparedJson(), prepared))
            m_unresolvedReviews.insert(m_tokenReviewKey, prepared);

        ++m_sendContextGeneration;
        m_tokenReviewKey.clear();
        m_sendPreparedForContext = false;
        setSendPreparedJson(QString());
        setSendFeeReviewJson(QString());
        setSendReviewBusy(false);
        setSendReviewError(QString());
        setSendReviewUnresolvedJson(QString());
    }

    ++m_tokenDiscoveryGeneration;
    setTokenDiscoveryJson(QString());
}

void FieldWalletBackend::prepareTokenInitialization()
{
    QJsonObject snapshot;

    if (!parseObject(tokenDiscoveryJson(), snapshot) ||
        snapshot.value("state").toString() != "ready" ||
        snapshot.value("programVerified") != QJsonValue(true) ||
        snapshot.value("holdingStatus").toString() != "not_initialized" ||
        snapshot.value("initializationState").toString() == "preparing" ||
        snapshot.value("initializationState").toString() == "verifying" ||
        snapshot.value("initializationState").toString() == "preparation_unverified" ||
        snapshot.value("initializationState").toString() == "prepared")
        return;

    const QString account = snapshot.value("accountId").toString();
    const QString definition = snapshot.value("definitionId").toString();
    const QString program = snapshot.value("programId").toString();
    const QString storage = storagePath();
    const quint64 generation = m_tokenDiscoveryGeneration;

    if (walletState() != QStringLiteral("open") ||
        walletBusy() || walletSwitchBusy() || accountBusy() ||
        !accountsLoaded() || storage.isEmpty() ||
        accountKind() != QStringLiteral("public") ||
        accountId().toLower() != account)
        return;

    const auto publish = [this](const QJsonObject& result) {
        setTokenDiscoveryJson(QString::fromUtf8(
            QJsonDocument(result).toJson(QJsonDocument::Compact)));
    };

    snapshot.insert("initializationState", "preparing");
    snapshot.remove("initializationError");
    snapshot.remove("requestId");
    publish(snapshot);

    m_logos->field_wallet.wallet_prepare_token_initializationAsyncResult(
        account, definition,
        [this, generation, account, definition, program, storage,
         snapshot, publish](logos::AsyncResult<QString> outcome) mutable {

            if (generation != m_tokenDiscoveryGeneration ||
                storagePath() != storage ||
                walletState() != QStringLiteral("open") ||
                !accountsLoaded() ||
                accountKind() != QStringLiteral("public") ||
                accountId().toLower() != account)
                return;

            QJsonObject result;

            const bool answered = outcome.ok() &&
                parseObject(outcome.value, result);

            const QJsonValue id = result.value("requestId");
            const double numericId = id.toDouble();

            if (!answered ||
                !result.value("ok").toBool() ||
                result.value("kind").toString() != "token_initialize_holding" ||
                result.value("accountId").toString() != account ||
                result.value("tokenDefinitionId").toString() != definition ||
                result.value("tokenProgramId").toString() != program ||
                !id.isDouble() || numericId < 1 ||
                numericId > 9007199254740991.0 ||
                static_cast<double>(
                    static_cast<qulonglong>(numericId)) != numericId) {

                snapshot.insert("initializationState",
                    answered && result.value("ok") == QJsonValue(false)
                        ? "preparation_failed"
                        : "preparation_unverified");
                snapshot.insert("initializationError",
                    answered ? "preparation_refused" : "preparation_unverified");
                publish(snapshot);
                return;
            }

            const auto requestId =
                static_cast<qulonglong>(numericId);

            verifyTokenInitializationRequest(snapshot, requestId);
        },
        Timeout(60000));
}

void FieldWalletBackend::verifyTokenInitializationRequest(
    QJsonObject snapshot, qulonglong requestId)
{
    const QString account = snapshot.value("accountId").toString();
    const QString definition = snapshot.value("definitionId").toString();
    const QString program = snapshot.value("programId").toString();
    const QString storage = storagePath();
    const quint64 generation = m_tokenDiscoveryGeneration;

    const auto publish = [this](const QJsonObject& result) {
        setTokenDiscoveryJson(QString::fromUtf8(
            QJsonDocument(result).toJson(QJsonDocument::Compact)));
    };

    snapshot.insert("requestId", QString::number(requestId));
    snapshot.insert("initializationState", "verifying");
    publish(snapshot);

    m_logos->field_wallet.wallet_get_transaction_statusAsyncResult(
        requestId,
        [this, generation, account, definition, program,
         storage, requestId, preparedSnapshot = snapshot, publish](
            logos::AsyncResult<QString> statusOutcome) {

            auto snapshot = preparedSnapshot;

            if (generation != m_tokenDiscoveryGeneration ||
                storagePath() != storage ||
                walletState() != QStringLiteral("open") ||
                !accountsLoaded() ||
                accountKind() != QStringLiteral("public") ||
                accountId().toLower() != account)
                return;

            QJsonObject status;

            const bool verified =
                statusOutcome.ok() &&
                parseObject(statusOutcome.value, status) &&
                status.value("ok") == QJsonValue(true) &&
                status.value("requestId").isDouble() &&
                status.value("requestId").toDouble() ==
                    static_cast<double>(requestId) &&
                status.value("kind").toString() ==
                    "token_initialize_holding" &&
                status.value("status").toString() == "pending" &&
                status.value("accountId").toString() == account &&
                status.value("tokenDefinitionId").toString() ==
                    definition &&
                status.value("tokenProgramId").toString() ==
                    program &&
                status.value("signingSource").toString() ==
                    "software";

            if (!verified) {
                snapshot.insert("initializationState",
                    "preparation_unverified");
                snapshot.insert("initializationError",
                    "request_status_unverified");
                publish(snapshot);
                return;
            }

            snapshot.insert("initializationState", "prepared");
            snapshot.remove("initializationError");
            publish(snapshot);
        },
        Timeout(30000));
}


namespace {

bool validAssetIdentity(const QString& value)
{
    return value.size() == 64 &&
        value != QString(64, QChar('0')) &&
        std::all_of(value.cbegin(), value.cend(), [](QChar ch) {
            return (ch >= '0' && ch <= '9') ||
                   (ch >= 'a' && ch <= 'f');
        });
}

QString trackedAssetKey(
    const QString& storage,
    const QString& zone,
    const QString& account)
{
    return walletMetadataKey(storage) +
        QStringLiteral("trackedAssets/v1/") +
        zone + QLatin1Char('/') + account;
}

bool validTrackedAssetEntry(const QString& entry)
{
    const auto parts = entry.split(QLatin1Char(':'));

    return parts.size() == 2 &&
        validAssetIdentity(parts[0]) &&
        validAssetIdentity(parts[1]) &&
        parts[0] != parts[1];
}

}

void FieldWalletBackend::refreshAssets()
{
    if (walletState() != QStringLiteral("open") || !accountsLoaded() ||
        walletBusy() || walletSwitchBusy() || accountBusy() ||
        sendBusy() || sendReviewBusy() || sendCancelBusy() || sendRecoveryBusy() ||
        accountId().isEmpty() || storagePath().isEmpty())
        return;

    invalidateSendPreparation();
    setWalletError(QString());

    const QString expectedAccount = accountId();
    const QString expectedStorage = storagePath();

    if (accountKind() == QStringLiteral("public")) {
        loadAccountsAndBalance(expectedAccount);
        if (walletError().isEmpty())
            refreshTrackedAssets();
        return;
    }

    if (accountKind() != QStringLiteral("private"))
        return;

    setAccountBusy(true);

    m_logos->field_wallet.wallet_syncAsyncResult(
        expectedStorage,
        [this, expectedAccount, expectedStorage](logos::AsyncResult<QString> outcome) {
            if (storagePath() != expectedStorage ||
                accountId() != expectedAccount) {
                setWalletError(QStringLiteral(
                    "Wallet context changed during synchronization. Refresh again."));
                setAccountBusy(false);
                return;
            }

            QJsonObject result;
            if (!outcome.ok() || !parseObject(outcome.value, result)) {
                setWalletError(QStringLiteral(
                    "Private balance synchronization could not be verified. "
                    "The displayed balance may be stale."));
                setAccountBusy(false);
                return;
            }

            if (!result.value(QStringLiteral("ok")).toBool(false) ||
                !result.value(QStringLiteral("syncComplete")).toBool(false)) {
                setWalletError(QStringLiteral(
                    "Private balance synchronization failed; displayed balance may be stale: ") +
                    resultCode(result, QStringLiteral("unknown error")));
                setAccountBusy(false);
                return;
            }

            loadAccountsAndBalance(expectedAccount);
            setAccountBusy(false);
        },
        Timeout(22 * 60 * 1000));
}

void FieldWalletBackend::refreshTrackedAssets()
{
    const auto generation = ++m_assetRefreshGeneration;
    setTrackedAssetsJson(QStringLiteral("[]"));
    setTrackedAssetsError(QString());

    const QString account = accountId().toLower();
    const QString zone = m_readinessZone;

    if (walletState() != QStringLiteral("open") ||
        !accountsLoaded() || walletBusy() ||
        walletSwitchBusy() || accountBusy() ||
        accountKind() != QStringLiteral("public") ||
        storagePath().isEmpty() ||
        !validAssetIdentity(account) ||
        !validAssetIdentity(zone))
        return;

    const auto settings = openDisplaySettings();

    if (!settings) {
        setTrackedAssetsError("Asset storage unavailable.");
        return;
    }

    const auto entries = settings->value(
        trackedAssetKey(storagePath(), zone, account))
        .toStringList();

    if (settings->status() != QSettings::NoError ||
        entries.size() > 128) {
        setTrackedAssetsError("Asset registry unavailable.");
        return;
    }

    QJsonArray assets;
    QSet<QString> seen;

    for (const auto& entry : entries) {
        if (!validTrackedAssetEntry(entry) ||
            seen.contains(entry)) {
            setTrackedAssetsError("Asset registry failed validation.");
            return;
        }

        seen.insert(entry);
        const auto parts = entry.split(QLatin1Char(':'));

        assets.append(QJsonObject{
            {"accountId", account},
            {"zoneId", zone},
            {"programId", parts[0]},
            {"definitionId", parts[1]},
            {"state", "unverified"}
        });
    }

    setTrackedAssetsJson(QString::fromUtf8(
        QJsonDocument(assets).toJson(QJsonDocument::Compact)));

    if (!assets.isEmpty())
        resolveNextTrackedAsset(
            generation, storagePath(), account, zone, 0);
}

void FieldWalletBackend::trackDiscoveredToken()
{
    QJsonObject token;

    if (!parseObject(tokenDiscoveryJson(), token) ||
        token.value("state").toString() != "ready" ||
        walletState() != QStringLiteral("open") ||
        walletBusy() || walletSwitchBusy() || accountBusy() ||
        !accountsLoaded() ||
        accountKind() != QStringLiteral("public") ||
        storagePath().isEmpty())
        return;

    const QString account = token.value("accountId").toString();
    const QString zone = token.value("zoneId").toString();
    const QString program = token.value("programId").toString();
    const QString definition = token.value("definitionId").toString();

    if (!validAssetIdentity(account) ||
        !validAssetIdentity(zone) ||
        !validAssetIdentity(program) ||
        !validAssetIdentity(definition) ||
        account != accountId().toLower() ||
        zone != m_readinessZone ||
        account == program || account == definition ||
        program == definition)
        return;

    const auto settings = openDisplaySettings();

    if (!settings) {
        setTrackedAssetsError("Asset storage unavailable.");
        return;
    }

    const QString key = trackedAssetKey(
        storagePath(), zone, account);

    auto entries = settings->value(key).toStringList();

    QSet<QString> seen;

    for (const auto& entry : entries) {
        if (!validTrackedAssetEntry(entry) ||
            seen.contains(entry)) {
            setTrackedAssetsError("Asset registry failed validation.");
            return;
        }

        seen.insert(entry);
    }

    const QString entry = program + QLatin1Char(':') + definition;

    if (entries.size() > 128 ||
        (!entries.contains(entry) && entries.size() >= 128)) {
        setTrackedAssetsError("Asset registry capacity reached.");
        return;
    }

    if (!entries.contains(entry))
        entries.append(entry);

    settings->setValue(key, entries);
    settings->sync();

    if (settings->status() != QSettings::NoError) {
        setTrackedAssetsError("Could not save tracked asset.");
        return;
    }

    refreshTrackedAssets();
}


namespace {

bool validateTokenDiscovery(
    QJsonObject& result,
    const QString& id,
    const QString& token,
    const QString& expectedZone)
{
    const QString zone = result.value("zoneId").toString();
    const QString program = result.value("programId").toString();
    const QString holding = result.value("holdingStatus").toString();

    const auto validHex = [](const QString& value) {
        return value.size() == 64 &&
            std::all_of(value.cbegin(), value.cend(), [](QChar ch) {
                return (ch >= '0' && ch <= '9') ||
                       (ch >= 'a' && ch <= 'f');
            });
    };

    const auto validQuantity = [](const QJsonValue& value) {
        if (!value.isString())
            return false;

        const QString digits = value.toString();
        const QString maximum =
            QStringLiteral("340282366920938463463374607431768211455");

        if (digits.isEmpty() ||
            digits.size() > maximum.size() ||
            (digits.size() > 1 && digits.startsWith('0')))
            return false;

        for (const QChar ch : digits)
            if (ch < '0' || ch > '9')
                return false;

        return digits.size() < maximum.size() ||
               digits <= maximum;
    };

    if (result.value("accountId").toString() != id ||
        result.value("definitionId").toString() != token ||
        !validHex(zone) || !validHex(program) ||
        (!expectedZone.isEmpty() && expectedZone != zone) ||
        !result.value("name").isString() ||
        !validQuantity(result.value("totalSupplyRaw")) ||
        (!result.value("mintable").isBool() &&
         !result.value("mintable").isNull()) ||
        !result.value("executionSupported").isBool() ||
        (result.value("executionSupported").toBool() &&
        (result.value("programVerified") != QJsonValue(true) ||
         result.value("previewSupported") != QJsonValue(true)))) {
        return false;
    }

    if (holding == "initialized") {
        if (!validQuantity(result.value("balanceRaw"))) {
            return false;
        }
    } else if ((holding != "not_initialized" &&
                holding != "conflicting_token" &&
                holding != "unable_to_verify") ||
               result.contains("balanceRaw")) {
        return false;
    }

    result.insert("programVerified",
        result.value("programVerified").isBool() &&
        result.value("programVerified").toBool());

    result.insert("previewSupported",
        result.value("programVerified") == QJsonValue(true) &&
        result.value("previewSupported") == QJsonValue(true));

    result.insert("state", "ready");

    return true;
}

}

void FieldWalletBackend::removeTrackedAsset(
    QString account, QString zone,
    QString program, QString definition)
{
    if (walletState() != QStringLiteral("open") ||
        !accountsLoaded() || walletBusy() ||
        walletSwitchBusy() || accountBusy() ||
        accountKind() != QStringLiteral("public") ||
        storagePath().isEmpty() ||
        account != accountId().toLower() ||
        zone != m_readinessZone ||
        !validAssetIdentity(account) ||
        !validAssetIdentity(zone) ||
        !validAssetIdentity(program) ||
        !validAssetIdentity(definition))
        return;

    const auto settings = openDisplaySettings();

    if (!settings) {
        setTrackedAssetsError("Asset storage unavailable.");
        return;
    }

    const QString key =
        trackedAssetKey(storagePath(), zone, account);

    auto entries = settings->value(key).toStringList();

    if (settings->status() != QSettings::NoError ||
        entries.size() > 128) {
        setTrackedAssetsError("Asset registry unavailable.");
        return;
    }

    QSet<QString> seen;

    for (const auto& entry : entries) {
        if (!validTrackedAssetEntry(entry) ||
            seen.contains(entry)) {
            setTrackedAssetsError("Asset registry failed validation.");
            return;
        }

        seen.insert(entry);
    }

    const QString entry = program + QLatin1Char(':') + definition;

    if (!entries.removeOne(entry))
        return;

    settings->setValue(key, entries);
    settings->sync();

    if (settings->status() != QSettings::NoError) {
        setTrackedAssetsError("Could not remove tracked asset.");
        return;
    }

    refreshTrackedAssets();
}

void FieldWalletBackend::resolveNextTrackedAsset(
    quint64 generation, QString storage,
    QString account, QString zone, int index)
{
    const auto current = [this, generation, storage, account, zone]() {
        return generation == m_assetRefreshGeneration &&
            storagePath() == storage &&
            accountId().toLower() == account &&
            m_readinessZone == zone &&
            walletState() == QStringLiteral("open") &&
            accountsLoaded() &&
            accountKind() == QStringLiteral("public");
    };

    if (!current())
        return;

    const auto assets = QJsonDocument::fromJson(
        trackedAssetsJson().toUtf8()).array();

    if (index < 0 || index >= assets.size())
        return;

    const auto asset = assets.at(index).toObject();
    const QString program = asset.value("programId").toString();
    const QString definition = asset.value("definitionId").toString();

    m_logos->field_wallet.wallet_discover_tokenAsyncResult(
        account, definition,
        [this, current, generation, storage, account, zone,
         index, program, definition, asset](
            logos::AsyncResult<QString> outcome) {

            if (!current())
                return;

            auto updated = asset;
            QJsonObject result;

            updated.insert("state", "unavailable");

            if (outcome.ok() &&
                parseObject(outcome.value, result) &&
                result.value("ok") == QJsonValue(true) &&
                validateTokenDiscovery(
                    result, account, definition, zone) &&
                result.value("programId").toString() == program) {

                updated.insert("name", result.value("name"));
                updated.insert("holdingStatus",
                    result.value("holdingStatus"));

                if (result.value("programVerified") == QJsonValue(true)) {
                    updated.insert("state", "ready");

                    if (result.contains("balanceRaw"))
                        updated.insert("balanceRaw",
                            result.value("balanceRaw"));
                } else {
                    updated.insert("state", "unverified_program");
                }
            }

            auto assets = QJsonDocument::fromJson(
                trackedAssetsJson().toUtf8()).array();

            if (index >= assets.size() ||
                assets.at(index).toObject() != asset)
                return;

            assets.replace(index, updated);

            setTrackedAssetsJson(QString::fromUtf8(
                QJsonDocument(assets).toJson(QJsonDocument::Compact)));

            resolveNextTrackedAsset(
                generation, storage, account, zone, index + 1);
        },
        Timeout(60000));
}


void FieldWalletBackend::clearTokenTransferPreflight()
{
    QJsonObject previous;
    QJsonObject prepared;
    if (parseObject(tokenTransferPreflightJson(), previous) &&
        parseObject(sendPreparedJson(), prepared) &&
        prepared.value("kind").toString() == "token_transfer" &&
        previous.value("requestId") == prepared.value("requestId")) {
        if (sendReviewBusy())
            m_unresolvedReviews.insert(m_tokenReviewKey, prepared);
        ++m_sendContextGeneration;
        m_tokenReviewKey.clear();
        m_sendPreparedForContext = false;
        setSendPreparedJson(QString());
        setSendFeeReviewJson(QString());
        setSendReviewBusy(false);
        setSendReviewError(QString());
        setSendReviewUnresolvedJson(QString());
    }
    ++m_tokenPreflightGeneration;
    setTokenTransferPreflightJson(QString());
}

void FieldWalletBackend::preflightTokenTransfer(
    QString recipientAddress, QString amountRaw)
{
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
        !validAssetIdentity(sender) ||
        !validAssetIdentity(zone)) {
        fail(QStringLiteral("token_context_unverified"));
        return;
    }

    const QString definition =
        token.value("definitionId").toString();
    const QString program =
        token.value("programId").toString();

    if (!validAssetIdentity(definition) ||
        !validAssetIdentity(program)) {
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

            if (result.value("previewSupported") != QJsonValue(true) ||
                result.value("executionSupported") != QJsonValue(true)) {
                fail(QStringLiteral("preflight_invalid"));
                return;
            }

            auto verified = identity;
            verified.insert("state", "verified");
            verified.insert("previewSupported", true);
            verified.insert("executionSupported", true);

            publish(verified);
        },
        Timeout(60000));
}

void FieldWalletBackend::prepareTokenTransfer()
{
    QJsonObject snapshot;
    QJsonObject discovery;
    if (!parseObject(tokenTransferPreflightJson(), snapshot) ||
        snapshot.value("state") != "verified" ||
        snapshot.value("previewSupported") != QJsonValue(true) ||
        snapshot.value("executionSupported") != QJsonValue(true) ||
        !parseObject(tokenDiscoveryJson(), discovery) ||
        discovery.value("state") != "ready" ||
        discovery.value("programVerified") != QJsonValue(true) ||
        discovery.value("holdingStatus") != "initialized" ||
        snapshot.value("accountId") != discovery.value("accountId") ||
        snapshot.value("definitionId") != discovery.value("definitionId") ||
        snapshot.value("programId") != discovery.value("programId") ||
        snapshot.value("zoneId") != discovery.value("zoneId") ||
        walletState() != "open" || accountKind() != "public" ||
        accountId().toLower() != snapshot.value("accountId").toString() ||
        storagePath().isEmpty() || walletBusy() || walletSwitchBusy() ||
        accountBusy() || sendBusy() || sendReviewBusy() || sendExecuteBusy() ||
        sendRecoveryBusy() || sendCancelBusy() || m_sendPreparedForContext ||
        !m_tokenReviewKey.isEmpty())
        return;

    const quint64 generation = m_tokenPreflightGeneration;
    const QString storage = storagePath();
    const QString discoverySnapshot = tokenDiscoveryJson();
    const auto publish = [this](const QJsonObject& value) {
        setTokenTransferPreflightJson(QString::fromUtf8(
            QJsonDocument(value).toJson(QJsonDocument::Compact)));
    };
    snapshot.insert("state", "preparing");
    publish(snapshot);

    m_logos->field_wallet.wallet_prepare_token_transferAsyncResult(
        snapshot.value("accountId").toString(),
        snapshot.value("destinationAccountId").toString(),
        snapshot.value("definitionId").toString(),
        snapshot.value("programId").toString(),
        snapshot.value("amountLe16Hex").toString(),
        snapshot.value("zoneId").toString(),
        [this, snapshot, publish, generation, storage, discoverySnapshot](
            logos::AsyncResult<QString> outcome) {
            if (generation != m_tokenPreflightGeneration ||
                storagePath() != storage ||
                tokenDiscoveryJson() != discoverySnapshot)
                return;

            QJsonObject result;
            const bool answered = outcome.ok() && parseObject(outcome.value, result);
            const auto id = result.value("requestId");
            const double number = id.toDouble();
            const bool correlated = answered && result.value("ok") == QJsonValue(true) &&
                result.value("kind") == "token_transfer" &&
                result.value("accountId") == snapshot.value("accountId") &&
                result.value("destinationAccountId") == snapshot.value("destinationAccountId") &&
                result.value("tokenDefinitionId") == snapshot.value("definitionId") &&
                result.value("tokenProgramId") == snapshot.value("programId") &&
                result.value("amountLe16Hex") == snapshot.value("amountLe16Hex") &&
                result.value("zoneId") == snapshot.value("zoneId") &&
                id.isDouble() && number >= 1 && number <= 9007199254740991.0 &&
                static_cast<double>(static_cast<qulonglong>(number)) == number;
            if (!correlated) {
                auto failed = snapshot;
                failed.insert("state", answered && result.value("ok") == QJsonValue(false)
                    ? "refused" : "preparation_unverified");
                failed.insert("code", answered && result.value("ok") == QJsonValue(false)
                    ? result.value("code").toString("request_failed")
                    : QStringLiteral("preparation_response_unverified"));
                publish(failed);
                refreshPendingWalletTransactions();
                return;
            }
            verifyTokenTransferRequest(snapshot, static_cast<qulonglong>(number));
        }, Timeout(60000));
}

void FieldWalletBackend::verifyTokenTransferRequest(
    QJsonObject snapshot, qulonglong requestId)
{
    const quint64 generation = m_tokenPreflightGeneration;
    const QString storage = storagePath();
    const QString discoverySnapshot = tokenDiscoveryJson();
    const auto publish = [this](const QJsonObject& value) {
        setTokenTransferPreflightJson(QString::fromUtf8(
            QJsonDocument(value).toJson(QJsonDocument::Compact)));
    };
    snapshot.insert("state", "verifying");
    snapshot.insert("requestId", QString::number(requestId));
    publish(snapshot);

    m_logos->field_wallet.wallet_get_transaction_statusAsyncResult(
        requestId,
        [this, snapshot, publish, generation, storage,
         discoverySnapshot, requestId](logos::AsyncResult<QString> outcome) {
            if (generation != m_tokenPreflightGeneration ||
                storagePath() != storage ||
                tokenDiscoveryJson() != discoverySnapshot)
                return;

            QJsonObject status;
            const bool valid = outcome.ok() && parseObject(outcome.value, status) &&
                status.value("ok") == QJsonValue(true) &&
                status.value("requestId").isDouble() &&
                status.value("requestId").toDouble() == static_cast<double>(requestId) &&
                status.value("kind") == "token_transfer" &&
                status.value("status") == "pending" &&
                status.value("signingSource") == "software" &&
                status.value("destinationInitialKey") == "" &&
                status.value("accountId") == snapshot.value("accountId") &&
                status.value("destinationAccountId") == snapshot.value("destinationAccountId") &&
                status.value("tokenDefinitionId") == snapshot.value("definitionId") &&
                status.value("tokenProgramId") == snapshot.value("programId") &&
                status.value("amountLe16Hex") == snapshot.value("amountLe16Hex");
            if (!valid) {
                auto failed = snapshot;
                failed.insert("state", "preparation_unverified");
                failed.insert("code", "request_status_unverified");
                publish(failed);
                return;
            }
            auto prepared = snapshot;
            prepared.insert("state", "prepared");
            prepared.remove("code");
            publish(prepared);
        }, Timeout(30000));
}

void FieldWalletBackend::discoverToken(
    QString accountId, QString definitionAddress)
{
    clearTokenDiscovery();
    const quint64 generation = m_tokenDiscoveryGeneration;

    const auto account =
        field_wallet_ui::accountIdHexFromAddress(accountId);

    const auto definition =
        field_wallet_ui::accountIdHexFromAddress(definitionAddress);

    const auto publish = [this](const QJsonObject& result) {
        setTokenDiscoveryJson(QString::fromUtf8(
            QJsonDocument(result).toJson(QJsonDocument::Compact)));
    };

    const auto fail = [publish](const QString& code) {
        publish({
            {"state", "unable_to_verify"},
            {"code", code}
        });
    };

    if (!account || !definition) {
        fail(QStringLiteral("invalid_address"));
        return;
    }

    if (walletState() != QStringLiteral("open") ||
        !accountsLoaded()) {
        fail(QStringLiteral("wallet_not_ready"));
        return;
    }

    const auto isOwnedPublic = [this](const QString& id) {
        const auto accounts =
            QJsonDocument::fromJson(accountsJson().toUtf8()).array();

        for (const auto& value : accounts) {
            const auto entry = value.toObject();

            if (entry.value("accountId").toString().toLower() == id &&
                entry.value("accountKind").toString() == "public")
                return true;
        }

        return false;
    };

    const QString id = *account;
    const QString token = *definition;
    const QString storage = storagePath();

    if (!isOwnedPublic(id)) {
        fail(QStringLiteral("account_not_owned_public"));
        return;
    }

    publish({
        {"state", "checking"},
        {"accountId", id},
        {"definitionId", token}
    });

    m_logos->field_wallet.wallet_discover_tokenAsyncResult(
        id, token,
        [this, id, token, storage, generation,
         publish, fail, isOwnedPublic](logos::AsyncResult<QString> outcome) {

            if (generation != m_tokenDiscoveryGeneration ||
                storagePath() != storage ||
                walletState() != QStringLiteral("open") ||
                !accountsLoaded() || !isOwnedPublic(id))
                return;

            QJsonObject result;

            if (!outcome.ok() ||
                !parseObject(outcome.value, result) ||
                !result.value("ok").isBool()) {
                fail(QStringLiteral("discovery_unavailable"));
                return;
            }

            if (!result.value("ok").toBool()) {
                const QString code = result.value("code").toString();

                const QStringList known{
                    "token_account_unavailable",
                    "token_account_malformed",
                    "token_actor_missing",
                    "token_actor_ambiguous",
                    "token_state_empty",
                    "token_state_oversized",
                    "token_definition_invalid",
                    "token_state_ambiguous",
                    "token_program_unverified",
                    "token_program_incompatible",
                    "token_zone_unverified",
                    "wallet_context_changed",
                    "lez_error"
                };

                fail(known.contains(code)
                    ? code : QStringLiteral("discovery_refused"));
                return;
            }

            if (!validateTokenDiscovery(
                    result, id, token, m_readinessZone)) {
                fail(QStringLiteral("discovery_invalid"));
                return;
            }

            publish(result);
        },
        Timeout(60000));
}

void FieldWalletBackend::invalidateReceiveInitialKey()
{
    ++m_receiveKeyGeneration;
    setReceiveInitialKeyJson(QString());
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

namespace {

// The core refused a transfer equivalent to one that is executing, was
// submitted, or has an unknown outcome. There is no override.
QString equivalentTransferMessage(const QJsonValue& blockingId)
{
    const QString request = blockingId.isDouble() && blockingId.toDouble() >= 1
        ? QStringLiteral(" (request %1)").arg(
              static_cast<qulonglong>(blockingId.toDouble()))
        : QString();
    return QStringLiteral(
        "An identical transfer from this wallet (same sender, recipient and amount)%1 "
        "was already submitted or has an unknown outcome. Sending it again could pay "
        "twice, so Field Wallet will not prepare it. Check that transfer's status in "
        "Activity. Once the wallet confirms its outcome, you can send again; if its "
        "outcome cannot be confirmed, this transfer stays blocked.").arg(request);
}

} // namespace

void FieldWalletBackend::prepareWalletSend(
    QString sender,
    QString recipient,
    QString amountBaseUnits)
{
    prepareWalletSendImpl(sender, recipient, QString(), amountBaseUnits);
}

// First-credit send: the recipient is also named by its initial public key.
// An invalid key is refused; it never falls back to an address-only send.
void FieldWalletBackend::prepareWalletSendWithInitialKey(
    QString sender,
    QString recipient,
    QString initialKey,
    QString amountBaseUnits)
{
    if (initialKey.trimmed().isEmpty()) {
        if (!sendBusy() && !sendExecuteBusy())
            setSendError(QStringLiteral("Enter the recipient's initial public key."));
        return;
    }
    prepareWalletSendImpl(sender, recipient, initialKey, amountBaseUnits);
}

void FieldWalletBackend::prepareWalletSendImpl(
    QString sender,
    QString recipient,
    QString initialKey,
    QString amountBaseUnits)
{
    if (sendBusy() || sendExecuteBusy())
        return;

    if (syncIncomplete()) {
        setSendError(QStringLiteral(
            "Chain sync is incomplete for this wallet, so balances may be out of date. "
            "Restart Field Wallet and reopen the wallet to retry before sending."));
        return;
    }

    if (m_sendPreparedForContext) {
        setSendError(QStringLiteral(
            "A transaction is already prepared for this account. "
            "Switch or refresh the account before preparing another."));
        return;
    }

    setSendReviewError(QString());
    setSendFeeReviewJson(QString());
    setSendError(QString());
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
    // Hex or canonical Base58, normalized to the internal lowercase hex form
    // before it reaches the core; the transfer identity is unchanged.
    const auto recipientId =
        field_wallet_ui::accountIdHexFromAddress(recipient);

    const auto amount =
        field_wallet_ui::decimalToLe16Hex(
            amountBaseUnits.trimmed());

    if (!validId(senderId) ||
        !recipientId.has_value() ||
        !amount.has_value()) {
        setSendError(QStringLiteral(
            "Invalid sender, recipient, or amount."));
        return;
    }

    if (walletState() != QStringLiteral("open") ||
        walletBusy() ||
        walletSwitchBusy() ||
        accountBusy() ||
        !accountsLoaded() ||
        (accountKind() != QStringLiteral("public") &&
         accountKind() != QStringLiteral("private")) ||
        senderId.compare(
            accountId(),
            Qt::CaseInsensitive) != 0) {
        setSendError(QStringLiteral(
            "Select an available software account."));
        return;
    }
    // A private sender can send only to another account of this wallet:
    // another private account (owned private -> owned private) or one of its
    // public accounts (deshielding). The core re-checks ownership, the
    // signer and that a public recipient is already admitted.
    const bool privateSender = accountKind() == QStringLiteral("private");

    const QString expectedSender = senderId.toLower();
    const QString expectedRecipient = *recipientId;
    const QString expectedAmount = *amount;
    bool shielding = false;
    bool ownedPublicRecipient = false;
    for (const auto& value :
            QJsonDocument::fromJson(accountsJson().toUtf8()).array()) {
        const auto account = value.toObject();
        if (account.value("accountId").toString().toLower() != expectedRecipient)
            continue;
        if (account.value("accountKind").toString() == QStringLiteral("private"))
            shielding = true;
        if (account.value("accountKind").toString() == QStringLiteral("public"))
            ownedPublicRecipient = true;
    }

    const bool deshielding = privateSender && !shielding && ownedPublicRecipient;
    if (privateSender &&
        ((!shielding && !deshielding) || expectedRecipient == expectedSender)) {
        setSendError(QStringLiteral(
            "A private account can send only to another account in this wallet."));
        return;
    }
    if (deshielding && !initialKey.trimmed().isEmpty()) {
        setSendError(QStringLiteral(
            "Moving funds to a public account does not use an initial public key."));
        return;
    }

    const QString expectedKind = deshielding
        ? QStringLiteral("private_to_public_native_transfer")
        : privateSender
        ? QStringLiteral("private_to_owned_private_native_transfer")
        : shielding
        ? QStringLiteral("public_to_owned_private_native_transfer")
        : QStringLiteral("public_native_transfer");
    // Empty for an address-only send; otherwise the canonical key, which
    // must derive the recipient (InitialKeyCodec.h).
    const QString expectedKey = initialKey.trimmed();
    if (shielding && !expectedKey.isEmpty()) {
        setSendError(QStringLiteral(
            "Private recipients do not use an initial public key."));
        return;
    }
    if (!expectedKey.isEmpty() &&
        !field_wallet_ui::initialKeyDerivesAccount(expectedKey, expectedRecipient)) {
        setSendError(QStringLiteral(
            "The initial public key does not belong to this recipient. Nothing was prepared."));
        return;
    }

    const QString expectedStorage = storagePath();
    const quint64 expectedGeneration = m_sendContextGeneration;

    setSendBusy(true);

    const std::function<void(logos::AsyncResult<QString>)> onPrepared =
            [this, expectedSender, expectedRecipient,
             expectedAmount, expectedKey, expectedStorage,
             expectedKind, expectedGeneration](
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

                // Deshielding refusals the user can act on; nothing was prepared.
                if (outcome.ok() && parseObject(outcome.value, prepared) &&
                    prepared.value(QStringLiteral("ok")) == QJsonValue(false)) {
                    const QString code =
                        prepared.value(QStringLiteral("code")).toString();
                    if (code == QStringLiteral("recipient_not_admitted")) {
                        fail(QStringLiteral(
                            "This public account has not received funds on chain yet, so it "
                            "cannot receive funds from a private account. Nothing was prepared."));
                        return;
                    }
                    if (code == QStringLiteral("private_sync_stale")) {
                        fail(QStringLiteral(
                            "This wallet is not synchronized with the chain. Refresh balances, "
                            "then try again. Nothing was prepared."));
                        return;
                    }
                }

                if (!outcome.ok() ||
                    !parseObject(outcome.value, prepared) ||
                    !prepared.value(
                        QStringLiteral("ok")).toBool()) {
                    fail(QStringLiteral(
                        "Transaction preparation failed."));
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
                         expectedRecipient, expectedAmount, expectedKey,
                         expectedKind, expectedStorage, requestId,
                         expectedGeneration](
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
                                !status.value(QStringLiteral("destinationInitialKey")).isString() ||
                                status.value(QStringLiteral("destinationInitialKey"))
                                    .toString() != expectedKey ||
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
                                QStringLiteral("destinationInitialKey"),
                                expectedKey);
                            verified.insert(
                                QStringLiteral("signingSource"),
                                QStringLiteral("software"));
                            verified.insert(
                                QStringLiteral("status"),
                                QStringLiteral("pending"));

                            verified.insert(
                                QStringLiteral("kind"), expectedKind);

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

    if (deshielding)
        m_logos->field_wallet.wallet_prepare_deshielding_transferAsyncResult(
            expectedSender, expectedRecipient, expectedAmount,
            onPrepared, Timeout(30000));
    else if (privateSender)
        m_logos->field_wallet.wallet_prepare_private_transferAsyncResult(
            expectedSender, expectedRecipient, expectedAmount,
            onPrepared, Timeout(30000));
    else if (shielding)
        m_logos->field_wallet.wallet_prepare_shielding_transferAsyncResult(
            expectedSender, expectedRecipient, expectedAmount,
            onPrepared, Timeout(30000));
    else if (expectedKey.isEmpty())
        m_logos->field_wallet.wallet_prepare_public_transferAsyncResult(
            expectedSender, expectedRecipient, expectedAmount, onPrepared, Timeout(30000));
    else
        m_logos->field_wallet.wallet_prepare_public_transfer_with_initial_keyAsyncResult(
            expectedSender, expectedRecipient, expectedKey, expectedAmount, onPrepared,
            Timeout(30000));
}

namespace {

// The routes whose sender is a private account of this wallet.
bool privateSenderRoute(const QString& kind)
{
    return kind == QStringLiteral("private_to_owned_private_native_transfer") ||
           kind == QStringLiteral("private_to_public_native_transfer");
}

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

// A tip in base units the core accepts: a canonical u64 decimal (upstream
// FeeParams::tip is a u64). "0" is no tip.
bool isCanonicalTip(const QString& tip)
{
    static const QString kMax = QStringLiteral("18446744073709551615");
    if (!isCanonicalDecimal(QJsonValue(tip), 20))
        return false;
    return tip.size() < kMax.size() || tip <= kMax;
}

} // namespace

void FieldWalletBackend::resumePendingTokenInitialization(
    qulonglong requestId)
{
    QJsonObject token;

    if (requestId == 0 || requestId > 9007199254740991ULL ||
        !parseObject(tokenDiscoveryJson(), token) ||
        token.value("state").toString() != "ready" ||
        token.value("programVerified") != QJsonValue(true) ||
        token.value("holdingStatus").toString() != "not_initialized" ||
        !token.value("initializationState").toString().isEmpty() ||
        walletState() != QStringLiteral("open") ||
        walletBusy() || walletSwitchBusy() || accountBusy() ||
        !accountsLoaded() || storagePath().isEmpty() ||
        accountKind() != QStringLiteral("public") ||
        accountId().toLower() != token.value("accountId").toString() ||
        sendBusy() || sendReviewBusy() || sendExecuteBusy() ||
        sendRecoveryBusy() || sendCancelBusy() ||
        m_sendPreparedForContext || !m_tokenReviewKey.isEmpty())
        return;

    const auto pending = QJsonDocument::fromJson(
        tokenPendingTransactionsJson().toUtf8());

    if (!pending.isArray())
        return;

    int matches = 0;

    for (const auto& value : pending.array()) {
        const auto request = value.toObject();

        if (request.value("requestId").toString() ==
                QString::number(requestId) &&
            request.value("kind").toString() ==
                "token_initialize_holding" &&
            request.value("status").toString() == "pending" &&
            request.value("signingSource").toString() == "software" &&
            request.value("accountId") == token.value("accountId") &&
            request.value("tokenDefinitionId") ==
                token.value("definitionId") &&
            request.value("tokenProgramId") ==
                token.value("programId"))
            ++matches;
    }

    if (matches != 1)
        return;

    verifyTokenInitializationRequest(token, requestId);
}

void FieldWalletBackend::reviewTokenInitialization()
{
    reviewTokenInitializationWithTip(QStringLiteral("0"));
}

void FieldWalletBackend::reviewTokenInitializationWithTip(QString tipBaseUnits)
{
    // The tip the user chose: a canonical u64 decimal in base units.
    if (!isCanonicalTip(tipBaseUnits)) {
        setSendReviewError(QStringLiteral("review: fee_tip_invalid"));
        return;
    }

    QJsonObject token;

    if (!parseObject(tokenDiscoveryJson(), token) ||
        token.value("state").toString() != "ready" ||
        token.value("programVerified") != QJsonValue(true) ||
        token.value("previewSupported") != QJsonValue(true) ||
        token.value("initializationState").toString() != "prepared" ||
        token.value("holdingStatus").toString() != "not_initialized" ||
        walletState() != QStringLiteral("open") ||
        walletBusy() || walletSwitchBusy() || accountBusy() ||
        syncIncomplete() || walletExecutionUnsafe() ||
        !accountsLoaded() ||
        accountKind() != QStringLiteral("public") ||
        accountId().toLower() != token.value("accountId").toString() ||
        storagePath().isEmpty() ||
        sendBusy() || sendReviewBusy() || sendExecuteBusy() ||
        sendRecoveryBusy() || sendCancelBusy())
        return;

    bool validId = false;
    const auto requestId =
        token.value("requestId").toString().toULongLong(&validId);

    if (!validId || requestId == 0 ||
        requestId > 9007199254740991ULL ||
        token.value("requestId").toString() != QString::number(requestId))
        return;

    const QString key =
        storagePath() + QLatin1Char('#') + QString::number(requestId);

    if (m_unresolvedReviews.contains(key) ||
        m_sendAttemptedRequests.contains(key))
        return;

    // Review again (for example with a different tip): only this same
    // prepared request, while its earlier review context is in place and
    // it was never executed. The earlier review is withdrawn first, so
    // confirmation needs this new review.
    if (m_sendPreparedForContext || !m_tokenReviewKey.isEmpty()) {
        QJsonObject current;
        if (m_tokenReviewKey != key || !m_sendPreparedForContext ||
            !parseObject(sendPreparedJson(), current) ||
            current.value(QStringLiteral("kind")).toString() !=
                QStringLiteral("token_initialize_holding") ||
            current.value(QStringLiteral("requestId")).toString() !=
                QString::number(requestId))
            return;
        reviewPreparedTransaction(requestId, true, tipBaseUnits);
        return;
    }

    const QJsonObject prepared{
        {"requestId", QString::number(requestId)},
        {"kind", "token_initialize_holding"},
        {"status", "pending"},
        {"signingSource", "software"},
        {"accountId", token.value("accountId")},
        {"tokenDefinitionId", token.value("definitionId")},
        {"tokenProgramId", token.value("programId")},
        {"zoneId", token.value("zoneId")}
    };

    ++m_sendContextGeneration;
    m_tokenReviewKey = key;
    m_sendPreparedForContext = true;

    setSendPreparedJson(QString::fromUtf8(
        QJsonDocument(prepared).toJson(QJsonDocument::Compact)));

    reviewPreparedTransaction(requestId, true, tipBaseUnits);
}

void FieldWalletBackend::resumePendingTokenTransfer(qulonglong requestId)
{
    QJsonObject transfer;
    if (requestId == 0 || requestId > 9007199254740991ULL ||
        !parseObject(tokenTransferPreflightJson(), transfer) ||
        transfer.value("state") != "verified" ||
        transfer.value("previewSupported") != QJsonValue(true) ||
        walletState() != "open" || accountKind() != "public" ||
        accountId().toLower() != transfer.value("accountId").toString() ||
        storagePath().isEmpty() || sendBusy() || sendReviewBusy() ||
        sendExecuteBusy() || sendRecoveryBusy() || sendCancelBusy() ||
        m_sendPreparedForContext || !m_tokenReviewKey.isEmpty())
        return;

    const auto pending = QJsonDocument::fromJson(
        tokenPendingTransactionsJson().toUtf8());
    if (!pending.isArray())
        return;
    int matches = 0;
    for (const auto& value : pending.array()) {
        const auto request = value.toObject();
        if (request.value("requestId") == QString::number(requestId) &&
            request.value("kind") == "token_transfer" &&
            request.value("status") == "pending" &&
            request.value("signingSource") == "software" &&
            request.value("accountId") == transfer.value("accountId") &&
            request.value("destinationAccountId") ==
                transfer.value("destinationAccountId") &&
            request.value("tokenDefinitionId") == transfer.value("definitionId") &&
            request.value("tokenProgramId") == transfer.value("programId") &&
            request.value("amountLe16Hex") == transfer.value("amountLe16Hex"))
            ++matches;
    }
    if (matches == 1)
        verifyTokenTransferRequest(transfer, requestId);
}

void FieldWalletBackend::reviewTokenTransferWithTip(QString tipBaseUnits)
{
    if (!isCanonicalTip(tipBaseUnits)) {
        setSendReviewError(QStringLiteral("review: fee_tip_invalid"));
        return;
    }

    QJsonObject transfer;
    QJsonObject discovery;
    if (!parseObject(tokenTransferPreflightJson(), transfer) ||
        transfer.value("state") != "prepared" ||
        transfer.value("previewSupported") != QJsonValue(true) ||
        transfer.value("executionSupported") != QJsonValue(true) ||
        !parseObject(tokenDiscoveryJson(), discovery) ||
        discovery.value("state") != "ready" ||
        discovery.value("programVerified") != QJsonValue(true) ||
        discovery.value("holdingStatus") != "initialized" ||
        transfer.value("accountId") != discovery.value("accountId") ||
        transfer.value("definitionId") != discovery.value("definitionId") ||
        transfer.value("programId") != discovery.value("programId") ||
        transfer.value("zoneId") != discovery.value("zoneId") ||
        walletState() != "open" || accountKind() != "public" ||
        accountId().toLower() != transfer.value("accountId").toString() ||
        storagePath().isEmpty() || syncIncomplete() ||
        walletExecutionUnsafe() || walletBusy() || walletSwitchBusy() ||
        accountBusy() || sendBusy() || sendReviewBusy() ||
        sendExecuteBusy() || sendRecoveryBusy() || sendCancelBusy())
        return;

    bool validId = false;
    const auto requestId = transfer.value("requestId")
        .toString().toULongLong(&validId);
    if (!validId || requestId == 0 || requestId > 9007199254740991ULL ||
        transfer.value("requestId") != QString::number(requestId))
        return;
    const QString key = storagePath() + QLatin1Char('#') +
        QString::number(requestId);
    if (m_unresolvedReviews.contains(key) ||
        m_sendAttemptedRequests.contains(key))
        return;

    if (m_sendPreparedForContext || !m_tokenReviewKey.isEmpty()) {
        QJsonObject current;
        if (m_tokenReviewKey != key || !m_sendPreparedForContext ||
            !parseObject(sendPreparedJson(), current) ||
            current.value("kind") != "token_transfer" ||
            current.value("requestId") != QString::number(requestId))
            return;
        reviewPreparedTransaction(requestId, true, tipBaseUnits);
        return;
    }

    const QJsonObject prepared{
        {"requestId", QString::number(requestId)},
        {"kind", "token_transfer"},
        {"status", "pending"},
        {"signingSource", "software"},
        {"accountId", transfer.value("accountId")},
        {"destinationAccountId", transfer.value("destinationAccountId")},
        {"amountLe16Hex", transfer.value("amountLe16Hex")},
        {"tokenDefinitionId", transfer.value("definitionId")},
        {"tokenProgramId", transfer.value("programId")},
        {"zoneId", transfer.value("zoneId")}
    };
    ++m_sendContextGeneration;
    m_tokenReviewKey = key;
    m_sendPreparedForContext = true;
    setSendPreparedJson(QString::fromUtf8(
        QJsonDocument(prepared).toJson(QJsonDocument::Compact)));
    reviewPreparedTransaction(requestId, true, tipBaseUnits);
}

void FieldWalletBackend::reviewWalletSend(
    qulonglong requestId)
{
    reviewPreparedTransaction(requestId, false);
}

void FieldWalletBackend::reviewWalletSendWithTip(
    qulonglong requestId, QString tipBaseUnits)
{
    if (!isCanonicalTip(tipBaseUnits)) {
        setSendReviewError(QStringLiteral("review: fee_tip_invalid"));
        return;
    }
    reviewPreparedTransaction(requestId, false, tipBaseUnits);
}

void FieldWalletBackend::reviewPreparedTransaction(
    qulonglong requestId, bool tokenOperation, const QString& tipBaseUnits)
{
    if (tokenOperation != (!m_tokenReviewKey.isEmpty()))
        return;

    if (!isCanonicalTip(tipBaseUnits))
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

    setSendReviewBusy(true);
    setSendReviewError(QString());
    setSendFeeReviewJson(QString());
    setSendReviewUnresolvedJson(QString());

    const quint64 generation = m_sendContextGeneration;

    const QString tip = tipBaseUnits;

    m_logos
        ->field_wallet
        .wallet_review_transfer_with_tipAsyncResult(
            requestId,
            tip,
            [this, generation, requestId, key, prepared, tip](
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
                    // A simulated revert carries the program's reason
                    // (sanitized by the core); shown bounded and printable.
                    QString reason;
                    for (const QChar c : result.value(QStringLiteral("reason"))
                                             .toString().left(200))
                        reason.append(c.unicode() >= 0x20 && c.unicode() <= 0x7e
                                          ? c : QLatin1Char(' '));
                    reason = reason.trimmed();
                    setSendReviewError(QStringLiteral("review: ") + code +
                        (reason.isEmpty() ? QString()
                                          : QStringLiteral(" (") + reason + QLatin1Char(')')));
                    // Not sent and still Pending in the core: a token review
                    // releases its context so the same prepared request can be
                    // reviewed again (or cancelled) without preparing another.
                    if (!m_tokenReviewKey.isEmpty() && m_tokenReviewKey == key) {
                        m_tokenReviewKey.clear();
                        m_sendPreparedForContext = false;
                        setSendPreparedJson(QString());
                    }
                    return;
                }

                const QJsonObject review =
                    result.value(QStringLiteral("feeReview")).toObject();
                const QString kind = review.value(QStringLiteral("kind")).toString();
                const QString payer = review.value(QStringLiteral("payer")).toString();

                // A public review also reports what admission holds at head
                // (refunded down to the charged fee); optional for older cores.
                const QJsonValue reserveAtHead =
                    review.value(QStringLiteral("reserveAtHead"));
                if (!id.isDouble() ||
                    (kind != QStringLiteral("public") &&
                     kind != QStringLiteral("private")) ||
                    !isCanonicalDecimal(review.value(QStringLiteral("maxCharge")), 39) ||
                    !isCanonicalDecimal(review.value(QStringLiteral("tip")), 20) ||
                    // The review must declare exactly the tip the user chose.
                    review.value(QStringLiteral("tip")).toString() != tip ||
                    !isCanonicalDecimal(review.value(QStringLiteral("feeAtHead")), 39) ||
                    (!reserveAtHead.isUndefined() &&
                     (kind != QStringLiteral("public") ||
                      !isCanonicalDecimal(reserveAtHead, 39))) ||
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
                shown.insert(QStringLiteral("height"), review.value(QStringLiteral("height")).toString());
                if (!reserveAtHead.isUndefined())
                    shown.insert(QStringLiteral("reserveAtHead"), reserveAtHead);
                // Only a public max_fee is an enforceable maximum; a private
                // reserve is re-priced at submission.
                shown.insert(QStringLiteral("maxChargeEnforceable"),
                             kind == QStringLiteral("public"));

                setSendFeeReviewJson(QString::fromUtf8(
                    QJsonDocument(shown).toJson(QJsonDocument::Compact)));
            },
            Timeout(120000));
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
    const QString key = storagePath() + QLatin1Char('#') + QString::number(requestId);
    if (!m_unresolvedReviews.contains(key))
        return;

    // At most one status read per request at a time.
    if (m_reconcilingReviews.contains(key))
        return;

    const QJsonObject expected = m_unresolvedReviews.value(key);

    const bool tokenTransfer =
        expected.value("kind").toString() == "token_transfer";
    const bool tokenOperation = tokenTransfer ||
        expected.value("kind").toString() == "token_initialize_holding";

    if (tokenOperation) {
        QJsonObject token;

        if (sendReviewBusy() || sendExecuteBusy() ||
            sendCancelBusy() || sendBusy() ||
            (m_sendPreparedForContext && m_tokenReviewKey != key) ||
            !parseObject(tokenTransfer
                ? tokenTransferPreflightJson() : tokenDiscoveryJson(), token) ||
            token.value("requestId").toString() != QString::number(requestId) ||
            token.value("accountId") != expected.value("accountId") ||
            token.value("definitionId") != expected.value("tokenDefinitionId") ||
            token.value("programId") != expected.value("tokenProgramId") ||
            token.value("zoneId") != expected.value("zoneId") ||
            (tokenTransfer &&
             (token.value("destinationAccountId") !=
                  expected.value("destinationAccountId") ||
              token.value("amountLe16Hex") !=
                  expected.value("amountLe16Hex"))))
            return;
    }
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
            [this, requestId, key, expected, code, generation,
             tokenOperation, tokenTransfer,
             tokenGeneration = m_tokenDiscoveryGeneration,
             preflightGeneration = m_tokenPreflightGeneration](
                logos::AsyncResult<QString> response) {
                m_reconcilingReviews.remove(key);
                if (generation != m_sendContextGeneration ||
                    !m_unresolvedReviews.contains(key) ||
                    (tokenOperation &&
                     tokenGeneration != m_tokenDiscoveryGeneration) ||
                    (tokenTransfer &&
                     preflightGeneration != m_tokenPreflightGeneration))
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

                if (tokenOperation &&
                    (status.value("kind") != expected.value("kind") ||
                     status.value("accountId") != expected.value("accountId") ||
                     status.value("tokenDefinitionId") !=
                         expected.value("tokenDefinitionId") ||
                     status.value("tokenProgramId") !=
                         expected.value("tokenProgramId") ||
                     status.value("signingSource").toString() != "software" ||
                     (tokenTransfer &&
                      (status.value("destinationAccountId") !=
                           expected.value("destinationAccountId") ||
                       status.value("amountLe16Hex") !=
                           expected.value("amountLe16Hex"))))) {
                    publishReviewUnresolved(
                        requestId, QStringLiteral("unresolved"), code);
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

                if (tokenOperation) {
                    QJsonObject token;

                    if (!parseObject(tokenTransfer
                            ? tokenTransferPreflightJson() : tokenDiscoveryJson(), token) ||
                        walletState() != QStringLiteral("open") ||
                        accountKind() != QStringLiteral("public") ||
                        accountId().toLower() !=
                            expected.value("accountId").toString() ||
                        storagePath() + QLatin1Char('#') +
                            QString::number(requestId) != key ||
                        token.value("requestId").toString() !=
                            QString::number(requestId) ||
                        token.value("definitionId") !=
                            expected.value("tokenDefinitionId") ||
                        token.value("programId") !=
                            expected.value("tokenProgramId") ||
                        token.value("zoneId") != expected.value("zoneId") ||
                        (!tokenTransfer && token.value("programVerified") != QJsonValue(true)) ||
                        (tokenTransfer &&
                         (token.value("destinationAccountId") !=
                              expected.value("destinationAccountId") ||
                          token.value("amountLe16Hex") !=
                              expected.value("amountLe16Hex")))) {
                        publishReviewUnresolved(
                            requestId, QStringLiteral("ineligible"), code);
                        return;
                    }

                    m_unresolvedReviews.remove(key);
                    m_tokenReviewKey.clear();
                    m_sendPreparedForContext = false;

                    setSendPreparedJson(QString());
                    setSendFeeReviewJson(QString());
                    setSendReviewError(QString());

                    if (tokenTransfer) {
                        token.insert("state", "prepared");
                        token.remove("code");
                        setTokenTransferPreflightJson(QString::fromUtf8(
                            QJsonDocument(token).toJson(QJsonDocument::Compact)));
                    } else {
                        token.insert("initializationState", "prepared");
                        token.remove("initializationError");
                        setTokenDiscoveryJson(QString::fromUtf8(
                            QJsonDocument(token).toJson(QJsonDocument::Compact)));
                    }

                    publishReviewUnresolved(
                        requestId, QStringLiteral("restored"), code);

                    refreshPendingWalletTransactions();
                    return;
                }

                // Pending: nothing was sent. Review controls come back only
                // for the same eligible request in the same context.
                const bool eligible =
                    status.value(QStringLiteral("kind")) ==
                        expected.value(QStringLiteral("kind")) &&
                    status.value(QStringLiteral("destinationInitialKey")) ==
                        expected.value(QStringLiteral("destinationInitialKey")) &&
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
                    // The sender kind must match the route: a private sender
                    // for the private transfer and deshielding routes, a
                    // public sender for every other route.
                    accountKind() == (privateSenderRoute(
                                          expected.value(QStringLiteral("kind")).toString())
                                          ? QStringLiteral("private")
                                          : QStringLiteral("public")) &&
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

void FieldWalletBackend::refreshExecutionAvailability()
{
    // Execution availability can change during a wallet session.
    // Only explicit booleans true with no blocker permit confirmation.
    QJsonObject status;
    if (!parseObject(m_logos->field_wallet.wallet_status(), status)) {
        setWalletShieldingAvailable(false);
        setWalletPrivateTransferAvailable(false);
        setWalletDeshieldingAvailable(false);
        setWalletExecutionAvailable(false);
        setWalletExecutionBlocker(QStringLiteral("execution_status_unavailable"));
        return;
    }

    const QJsonValue value = status.value(QStringLiteral("execution"));
    const QJsonObject execution = value.toObject();
    const QJsonValue submission = execution.value(QStringLiteral("submissionEnabled"));
    const QJsonValue blockerValue = execution.value(QStringLiteral("blocker"));
    const QString blocker = blockerValue.toString();

    // Fees are not an availability gate: each reviewed fee is approved by
    // the user's confirmation.
    if (status.value(QStringLiteral("ok")) != QJsonValue(true) ||
        !value.isObject() || !submission.isBool() ||
        !blockerValue.isString()) {
        setWalletShieldingAvailable(false);
        setWalletPrivateTransferAvailable(false);
        setWalletDeshieldingAvailable(false);
        setWalletExecutionAvailable(false);
        setWalletExecutionBlocker(QStringLiteral("execution_status_unavailable"));
        return;
    }

    const bool available = submission.toBool() && blocker.isEmpty();
    const QJsonValue shielding =
        execution.value(QStringLiteral("shieldingSubmissionEnabled"));

    setWalletShieldingAvailable(
        available && shielding == QJsonValue(true));
    setWalletPrivateTransferAvailable(
        available &&
        execution.value(QStringLiteral("privateTransferSubmissionEnabled")) == QJsonValue(true));
    setWalletDeshieldingAvailable(
        available &&
        execution.value(QStringLiteral("deshieldingSubmissionEnabled")) == QJsonValue(true));
    setWalletExecutionAvailable(available);
    if (available)
        setWalletExecutionBlocker(QString());
    else if (!submission.toBool())
        // The testnet-only build reports which environment condition is
        // unmet; any other closed switch is submission_disabled.
        setWalletExecutionBlocker(blocker.startsWith(QStringLiteral("testnet_"))
            ? blocker.left(64) : QStringLiteral("submission_disabled"));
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

void FieldWalletBackend::executeTokenInitialization(QString attemptId)
{
    QJsonObject token;

    if (!parseObject(tokenDiscoveryJson(), token))
        return;

    bool validId = false;
    const auto requestId =
        token.value("requestId").toString().toULongLong(&validId);

    if (!validId || requestId == 0 ||
        requestId > 9007199254740991ULL ||
        token.value("requestId").toString() != QString::number(requestId))
        return;

    executePreparedTransaction(attemptId, requestId, true);
}

void FieldWalletBackend::executeTokenTransfer(QString attemptId)
{
    QJsonObject transfer;
    if (!parseObject(tokenTransferPreflightJson(), transfer))
        return;
    bool validId = false;
    const auto requestId = transfer.value("requestId")
        .toString().toULongLong(&validId);
    if (!validId || requestId == 0 || requestId > 9007199254740991ULL ||
        transfer.value("requestId") != QString::number(requestId))
        return;
    executePreparedTransaction(attemptId, requestId, true);
}

void FieldWalletBackend::executeWalletSend(
    QString attemptId,
    qulonglong requestId)
{
    executePreparedTransaction(attemptId, requestId, false);
}

void FieldWalletBackend::executePreparedTransaction(
    QString attemptId,
    qulonglong requestId,
    bool tokenOperation)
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
    refreshExecutionAvailability();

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
        (accountKind() != QStringLiteral("public") &&
         accountKind() != QStringLiteral("private"))) {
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

    const QString route = prepared.value("kind").toString();

    if (!tokenOperation &&
        route != QStringLiteral("public_native_transfer") &&
        !(route == QStringLiteral("public_to_owned_private_native_transfer") &&
          walletShieldingAvailable()) &&
        !(route == QStringLiteral("private_to_owned_private_native_transfer") &&
          walletPrivateTransferAvailable()) &&
        !(route == QStringLiteral("private_to_public_native_transfer") &&
          walletDeshieldingAvailable())) {
        refuse(QStringLiteral("execution_route_unsupported"));
        return;
    }
    // The private-sender routes' fee is private (paid inside the proof by
    // the sender); every other route's is public.
    const QString expectedFeeKind =
        route == QStringLiteral("private_to_owned_private_native_transfer") ||
        route == QStringLiteral("private_to_public_native_transfer")
            ? QStringLiteral("private") : QStringLiteral("public");

    QJsonObject review;
    if (!parseObject(sendFeeReviewJson(), review) ||
        review.value(QStringLiteral("requestId")).toString() !=
            QString::number(requestId) ||
        review.value(QStringLiteral("kind")).toString() != expectedFeeKind) {
        refuse(QStringLiteral("fee_review_required"));
        return;
    }

    const bool tokenTransfer =
        prepared.value("kind").toString() == "token_transfer";
    const bool tokenRequest = tokenTransfer ||
        prepared.value("kind").toString() == "token_initialize_holding";

    if (tokenOperation != tokenRequest ||
        tokenOperation != !m_tokenReviewKey.isEmpty()) {
        refuse(QStringLiteral("transaction_kind_mismatch"));
        return;
    }

    if (tokenOperation) {
        QJsonObject token;

        if (!parseObject(tokenTransfer
                ? tokenTransferPreflightJson() : tokenDiscoveryJson(), token) ||
            (tokenTransfer
                ? token.value("state") != "prepared" ||
                  token.value("destinationAccountId") !=
                      prepared.value("destinationAccountId") ||
                  token.value("amountLe16Hex") != prepared.value("amountLe16Hex")
                : token.value("state") != "ready" ||
                  token.value("initializationState") != "prepared" ||
                  token.value("holdingStatus") != "not_initialized" ||
                  token.value("programVerified") != QJsonValue(true)) ||
            token.value("previewSupported") != QJsonValue(true) ||
            token.value("executionSupported") != QJsonValue(true) ||
            token.value("requestId") != prepared.value("requestId") ||
            token.value("accountId") != prepared.value("accountId") ||
            token.value("definitionId") != prepared.value("tokenDefinitionId") ||
            token.value("programId") != prepared.value("tokenProgramId") ||
            token.value("zoneId") != prepared.value("zoneId") ||
            m_tokenReviewKey != attemptKey) {
            refuse(QStringLiteral("token_confirmation_unavailable"));
            return;
        }
    }

    setSendExecuteBusy(true);
    setSendExecuteOutcome(QString());

    const quint64 generation = m_sendContextGeneration;
    const QString expectedStorage = storagePath();

    m_logos
        ->field_wallet
        .wallet_execute_transactionAsyncResult(
            requestId,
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
                    if (correlated && hash.size() <= 128)
                        txHash = hash;

                    if ((!id.isUndefined() || terminal) && !correlated) {
                        state = QStringLiteral("indeterminate");
                        code = QStringLiteral("execution_response_mismatch");
                        reason.clear();
                    } else if (status == QStringLiteral("submitted") && ok.isBool()) {
                        state = QStringLiteral("submitted");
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
                    refreshWalletTransactions();
                    refreshPendingWalletTransactions();
                }
            },
            Timeout(
                route == QStringLiteral("public_to_owned_private_native_transfer") ||
                route == QStringLiteral("private_to_owned_private_native_transfer") ||
                route == QStringLiteral("private_to_public_native_transfer")
                    ? 20 * 60 * 1000
                    : 180000));
}

void FieldWalletBackend::resumePendingWalletSend(
    qulonglong requestId)
{
    if (sendBusy() || sendExecuteBusy() || sendReviewBusy() || sendCancelBusy())
        return;

    if (syncIncomplete()) {
        setSendError(QStringLiteral(
            "Chain sync is incomplete for this wallet, so balances may be out of date. "
            "Restart Field Wallet and reopen the wallet to retry before sending."));
        return;
    }

    if (m_sendPreparedForContext) {
        setSendError(QStringLiteral(
            "A transaction is already prepared for this account. "
            "Switch or refresh the account before preparing another."));
        return;
    }

    if (walletState() != QStringLiteral("open") || walletBusy() ||
        walletSwitchBusy() || accountBusy() || !accountsLoaded() ||
        (accountKind() != QStringLiteral("public") &&
         accountKind() != QStringLiteral("private")) || accountId().isEmpty()) {
        setSendError(QStringLiteral("Select an available software account."));
        return;
    }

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

                // A saved first-credit key must still derive the recipient.
                const QString savedKey =
                    status.value(QStringLiteral("destinationInitialKey")).toString();
                if (!status.value(QStringLiteral("destinationInitialKey")).isString() ||
                    (!savedKey.isEmpty() &&
                     !field_wallet_ui::initialKeyDerivesAccount(savedKey, recipient))) {
                    fail(QStringLiteral("The saved request cannot be resumed."));
                    return;
                }

                const QString kind = status.value(QStringLiteral("kind")).toString();
                const bool privateRoute =
                    kind == QStringLiteral("private_to_owned_private_native_transfer");
                const bool shielding = privateRoute ||
                    kind == QStringLiteral("public_to_owned_private_native_transfer");
                const bool deshielding =
                    kind == QStringLiteral("private_to_public_native_transfer");

                const auto inventory =
                    QJsonDocument::fromJson(accountsJson().toUtf8());

                bool ownedPrivate = false;
                bool ownedPublic = false;
                for (const auto& value : inventory.array()) {
                    const auto account = value.toObject();
                    if (account.value("accountId").toString().toLower() != recipient)
                        continue;
                    if (account.value("accountKind").toString() == QStringLiteral("private"))
                        ownedPrivate = true;
                    if (account.value("accountKind").toString() == QStringLiteral("public"))
                        ownedPublic = true;
                }

                if (!inventory.isArray() ||
                    (privateRoute || deshielding) !=
                        (accountKind() == QStringLiteral("private")) ||
                    (!shielding && !deshielding &&
                     kind != QStringLiteral("public_native_transfer")) ||
                    shielding != ownedPrivate ||
                    (deshielding && !ownedPublic) ||
                    ((shielding || deshielding) &&
                     (sender == recipient || !savedKey.isEmpty())) ||
                    requestId == 0 || requestId > 9007199254740991ULL ||
                    !id.isDouble() || id.toDouble() != static_cast<double>(requestId) ||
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
                verified.insert(QStringLiteral("destinationInitialKey"), savedKey);
                verified.insert(QStringLiteral("signingSource"), QStringLiteral("software"));
                verified.insert(QStringLiteral("status"), QStringLiteral("pending"));
                verified.insert(QStringLiteral("kind"),
                                status.value(QStringLiteral("kind")));
                verified.insert(QStringLiteral("resumed"), true);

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

// Validated copy of wallet_list_transactions, or an empty optional if any
// entry is malformed (nothing is shown partially).
std::optional<QJsonArray> verifiedWalletTransactions(const QJsonArray& requests)
{
    static const QStringList kOutcomes = {
        QStringLiteral("pending"), QStringLiteral("executing"),
        QStringLiteral("submitted"), QStringLiteral("included"),
        QStringLiteral("failed"), QStringLiteral("rejected"),
        QStringLiteral("indeterminate")};

    QJsonArray out;
    for (const QJsonValue& value : requests) {
        const QJsonObject r = value.toObject();
        const QJsonValue id = r.value(QStringLiteral("requestId"));
        const QString outcome = r.value(QStringLiteral("outcome")).toString();
        const QString hash = r.value(QStringLiteral("txHash")).toString();
        const QString amount = r.value(QStringLiteral("amountLe16Hex")).toString();
        const QJsonValue kindValue = r.value(QStringLiteral("kind"));
        const QString kind = kindValue.toString();
        const bool tokenInitialization = kind == QStringLiteral("token_initialize_holding");
        const bool tokenTransfer = kind == QStringLiteral("token_transfer");
        static const QStringList kNativeKinds = {
            QStringLiteral("public_native_transfer"),
            QStringLiteral("private_to_public_native_transfer"),
            QStringLiteral("public_to_owned_private_native_transfer"),
            QStringLiteral("private_to_owned_private_native_transfer")};
        const QString destination = r.value(QStringLiteral("destinationAccountId")).toString();
        const QString definition = r.value(QStringLiteral("tokenDefinitionId")).toString();
        const QString program = r.value(QStringLiteral("tokenProgramId")).toString();
        const QJsonValue unverifiedValue = r.value(QStringLiteral("unverifiedTxHash"));
        const QString unverifiedHash = unverifiedValue.toString();
        const bool tokenAmount = amount.size() == 32 &&
            amount != QString(32, QLatin1Char('0')) &&
            std::all_of(amount.cbegin(), amount.cend(), [](QChar ch) {
                return (ch >= '0' && ch <= '9') ||
                       (ch >= 'a' && ch <= 'f');
            });
        const bool validRoute = tokenInitialization
            ? r.value(QStringLiteral("destinationAccountId")).isString() &&
              r.value(QStringLiteral("amountLe16Hex")).isString() &&
              destination.isEmpty() && amount.isEmpty() &&
              isHex64(definition) && isHex64(program) &&
              definition != program
            : tokenTransfer
                ? isHex64(destination) && tokenAmount &&
                  isHex64(definition) && isHex64(program) &&
                  destination != definition && destination != program &&
                  definition != program &&
                  destination != r.value(QStringLiteral("accountId")).toString()
                : (kindValue.isUndefined() || kNativeKinds.contains(kind)) &&
                  isHex64(destination) && amount.size() == 32 &&
                  definition.isEmpty() && program.isEmpty();

        if (!value.isObject() || !id.isDouble() || id.toDouble() < 1 ||
            !kOutcomes.contains(outcome) ||
            !isHex64(r.value(QStringLiteral("accountId")).toString()) ||
            !validRoute ||
            !r.value(QStringLiteral("txHash")).isString() ||
            (!hash.isEmpty() && !isHex64(hash)) ||
            !r.value(QStringLiteral("pollable")).isBool() ||
            (r.value(QStringLiteral("pollable")).toBool() && hash.isEmpty()) ||
            (!unverifiedValue.isUndefined() && !unverifiedValue.isString()) ||
            (!unverifiedHash.isEmpty() &&
             (!isHex64(unverifiedHash) || outcome != QStringLiteral("indeterminate") ||
              r.value(QStringLiteral("pollable")).toBool() || !hash.isEmpty())))
            return std::nullopt;

        QJsonObject shown;
        shown.insert(QStringLiteral("requestId"), QString::number(static_cast<qulonglong>(id.toDouble())));
        shown.insert(QStringLiteral("kind"), kind);
        shown.insert(QStringLiteral("outcome"), outcome);
        shown.insert(QStringLiteral("accountId"), r.value(QStringLiteral("accountId")).toString().toLower());
        shown.insert(QStringLiteral("destinationAccountId"), destination.toLower());
        shown.insert(QStringLiteral("amountLe16Hex"), amount.toLower());
        shown.insert(QStringLiteral("tokenDefinitionId"), definition.toLower());
        shown.insert(QStringLiteral("tokenProgramId"), program.toLower());
        shown.insert(QStringLiteral("txHash"), hash.toLower());
        shown.insert(QStringLiteral("unverifiedTxHash"), unverifiedHash.toLower());
        shown.insert(QStringLiteral("pollable"), r.value(QStringLiteral("pollable")).toBool());
        shown.insert(QStringLiteral("feeReviewed"), r.value(QStringLiteral("feeReviewed")).toBool());
        // A submitted private transfer whose declared fee differs from its
        // review: a code, shown beside (not instead of) its status.
        const QString discrepancy = r.value(QStringLiteral("feeDiscrepancy")).toString();
        const bool discrepancyValid = discrepancy.size() <= 64 &&
            std::all_of(discrepancy.cbegin(), discrepancy.cend(), [](QChar c) {
                return (c >= 'a' && c <= 'z') || c == '_';
            });
        shown.insert(QStringLiteral("feeDiscrepancy"),
                     discrepancyValid ? discrepancy : QStringLiteral("fee_discrepancy_unreadable"));
        out.append(shown);
    }
    return out;
}

} // namespace

void FieldWalletBackend::refreshWalletTransactions()
{
    const quint64 generation = m_sendContextGeneration;

    m_logos
        ->field_wallet
        .wallet_list_transactionsAsyncResult(
            [this, generation](logos::AsyncResult<QString> outcome) {
                if (generation != m_sendContextGeneration)
                    return;

                QJsonObject result;
                if (!outcome.ok() ||
                    !parseLogged("list_transactions", outcome.value, result) ||
                    !result.value(QStringLiteral("ok")).toBool()) {
                    setWalletTransactionsError(QStringLiteral(
                        "Transaction history unavailable."));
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
                    return;
                }

                setWalletTransactionsError(QString());
                setWalletTransactionsJson(QString::fromUtf8(
                    QJsonDocument(*verified).toJson(QJsonDocument::Compact)));
            },
            Timeout(30000));
}

void FieldWalletBackend::pollWalletTransaction(
    qulonglong requestId)
{
    if (walletPollBusy())
        return;

    setWalletPollBusy(true);

    // lez_core polls by waiting for blocks, so this can take a while; it
    // never marks anything failed.
    m_logos
        ->field_wallet
        .wallet_poll_transactionAsyncResult(
            requestId,
            [this](logos::AsyncResult<QString> outcome) {
                setWalletPollBusy(false);
                QJsonObject result;
                if (outcome.ok())
                    parseLogged("poll_transaction", outcome.value, result);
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

void FieldWalletBackend::refreshZoneBinding()
{
    const quint64 generation = m_sendContextGeneration;

    m_logos
        ->field_wallet
        .wallet_zone_binding_previewAsyncResult(
            [this, generation](logos::AsyncResult<QString> outcome) {
                if (generation != m_sendContextGeneration)
                    return;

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
                    return;
                }

                setZoneBindingError(QString());
                setZoneBindingJson(QString::fromUtf8(
                    QJsonDocument(*verified).toJson(QJsonDocument::Compact)));
            },
            Timeout(30000));
}

void FieldWalletBackend::bindWalletZone(QString zoneId)
{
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

    const quint64 generation = m_sendContextGeneration;
    setZoneBindingBusy(true);
    setZoneBindingResult(QString());

    m_logos
        ->field_wallet
        .wallet_bind_zoneAsyncResult(
            zoneId,
            [this, generation](logos::AsyncResult<QString> outcome) {
                if (generation != m_sendContextGeneration)
                    return;
                setZoneBindingBusy(false);

                // zoneBindingResult carries the bind outcome ("zone_bound" or
                // the refusal code); zoneBindingError is only for the preview.
                QJsonObject result;
                const QString code =
                    outcome.ok() && parseLogged("bind_zone", outcome.value, result)
                        ? result.value(QStringLiteral("code")).toString()
                        : QString();
                if (code == QStringLiteral("zone_bound") &&
                    result.value(QStringLiteral("ok")).toBool())
                    setZoneBindingResult(code);
                else
                    setZoneBindingResult(code.isEmpty()
                        ? QStringLiteral("zone_binding_unconfirmed") : code);
                refreshZoneBinding();
            },
            Timeout(30000));
}

void FieldWalletBackend::executeTransaction(
    qulonglong requestId)
{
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
    qulonglong requestId,
    QString pin)
{
    if (approvalBusy())
        return;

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

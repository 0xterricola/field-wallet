#pragma once

#include "rep_FieldWalletBackend_replica.h"
#include <QJsonObject>
#include <QStringList>
#include <functional>

namespace field_cli {

enum ExitCode { kOk = 0, kUsage = 1, kRefused = 2, kUnknownOutcome = 3, kTimeout = 4 };

struct CommandResult {
    int code = kOk;
    QJsonObject json;
};

// Inspection through the existing Field UI replica; never a direct Core or
// LEZ caller and deliberately no private, token or program transaction commands.
class CliSession {
public:
    explicit CliSession(FieldWalletBackendReplica* backend, int timeoutMs = 180000,
                        QString sessionDir = {});
    CommandResult run(const QStringList& args);
    CommandResult openForInspection(const QString& config, const QString& storage,
                                    const QString& passwordFile);
    static QString usage();
    static QString usageError(const QStringList& args);

private:
    bool barrier();
    bool waitUntil(const std::function<bool()>& done, int timeoutMs);
    bool waitIdle();
    bool syncVerifiedPrivate(CommandResult& failure);
    CommandResult status();
    CommandResult wallets();
    CommandResult accounts();
    CommandResult balance(const QStringList& args);
    CommandResult receive(const QStringList& args);
    CommandResult history();
    CommandResult zone();
    CommandResult send(const QStringList& args);
    CommandResult sendReviewed(const QStringList& args);
    CommandResult approveReviewed(const QStringList& args);
    bool reviewDryRun(qulonglong requestId, const QString& senderKind, const QString& payer, quint32 buffer, const QString& maximum,
                      QJsonObject& review, CommandResult& failure);
    CommandResult approve(const QStringList& args);
    CommandResult poll(const QStringList& args);
    bool publicSender(const QString& id, CommandResult& failure);
    bool reviewPublic(qulonglong requestId, const QString& maximum, const QString& payer,
                      QJsonObject& review, CommandResult& failure);
    QString receiptPath(const QString& id) const;
    bool selectAccountId(const QString& id, CommandResult& failure);
    FieldWalletBackendReplica* m_backend;
    int m_timeoutMs;
    QString m_sessionDir;
    quint64 m_attempt = 0;
};

} // namespace field_cli

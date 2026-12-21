#pragma once

#include "rep_FieldWalletBackend_replica.h"
#include <QJsonObject>
#include <QStringList>
#include <functional>

namespace field_cli {

enum ExitCode { kOk = 0, kUsage = 1, kRefused = 2, kTimeout = 4 };

struct CommandResult {
    int code = kOk;
    QJsonObject json;
};

// Inspection through the existing Field UI replica; never a direct Core or
// LEZ caller and deliberately no transaction or write-management commands.
class CliSession {
public:
    explicit CliSession(FieldWalletBackendReplica* backend, int timeoutMs = 180000);
    CommandResult run(const QStringList& args);
    CommandResult openForInspection(const QString& config, const QString& storage,
                                    const QString& passwordFile);
    static QString usage();

private:
    bool barrier();
    bool waitUntil(const std::function<bool()>& done, int timeoutMs);
    bool waitIdle();
    CommandResult status();
    CommandResult wallets();
    CommandResult accounts();
    CommandResult balance(const QStringList& args);
    CommandResult zone();
    bool selectAccountId(const QString& id, CommandResult& failure);
    FieldWalletBackendReplica* m_backend;
    int m_timeoutMs;
    quint64 m_attempt = 0;
};

} // namespace field_cli

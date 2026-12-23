#ifndef PROBE_BACKEND_H
#define PROBE_BACKEND_H

#include <QObject>
#include <QString>

#include <functional>

#include "rep_ProbeBackend_source.h"

class LogosAPI;
struct LogosModules;

// One button, one probe module call; no retries, no wallet state. Review,
// fee consent and approval happen in Field Wallet.
class ProbeBackend : public ProbeBackendSimpleSource
{
    Q_OBJECT

public:
    explicit ProbeBackend(LogosAPI* logosAPI = nullptr, QObject* parent = nullptr);
    ~ProbeBackend() override;

public slots:
    void connectApp(QString zoneId) override;
    void requestPrivateAccess() override;
    void refresh() override;
    void propose(QString route, QString sender, QString recipient,
                 QString nullifierKey, QString viewingKey, QString amount) override;
    void refreshStatus() override;

private:
    using Call = std::function<void(std::function<void(bool, QString)>)>;
    void run(const char* action, Call call, bool proposal = false);

    LogosAPI* m_logosAPI;
    LogosModules* m_logos;
};

// A probe reply the view may show (known keys and types only).
bool isValidProbeState(const QString& reply);

#endif

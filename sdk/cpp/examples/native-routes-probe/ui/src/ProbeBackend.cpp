#include "ProbeBackend.h"

#include "logos_api.h"
#include "logos_sdk.h"

#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>

namespace {
QString compact(const QJsonObject& o)
{
    return QString::fromUtf8(QJsonDocument(o).toJson(QJsonDocument::Compact));
}
} // namespace

bool isValidProbeState(const QString& reply)
{
    QJsonParseError error{};
    const auto doc = QJsonDocument::fromJson(reply.toUtf8(), &error);
    if (error.error != QJsonParseError::NoError || !doc.isObject())
        return false;
    const auto o = doc.object();
    return o.value("ok").isBool() && o.value("stage").isString() && o.value("zone").isString() &&
        o.value("publicAccounts").isArray() && o.value("privateAccounts").isArray() &&
        o.value("lastRequestId").isString() && o.value("lastStatus").isString() &&
        o.value("recipientNote").isString() && o.value("locked").isBool() &&
        (!o.contains("error") || o.value("error").isString());
}

ProbeBackend::ProbeBackend(LogosAPI* logosAPI, QObject* parent)
    : ProbeBackendSimpleSource(parent),
      m_logosAPI(logosAPI ? logosAPI : new LogosAPI("native_routes_probe_ui", this)),
      m_logos(new LogosModules(m_logosAPI))
{
    setStateJson(compact(QJsonObject{{"ok", true}, {"stage", "idle"}, {"zone", ""},
        {"publicAccounts", QJsonArray{}}, {"privateAccounts", QJsonArray{}},
        {"lastRequestId", ""}, {"lastStatus", ""}, {"recipientNote", ""}, {"locked", false}}));
    setBusy(false);
}

ProbeBackend::~ProbeBackend()
{
    delete m_logos;
}

void ProbeBackend::run(const char* action, Call call, bool proposal)
{
    if (busy())
        return;
    setBusy(true);
    call([this, action, proposal](bool ok, QString reply) {
        setBusy(false);
        if (ok && isValidProbeState(reply)) {
            setStateJson(reply);
            return;
        }
        // An unclear proposal reply may still have queued it: lock.
        auto previous = QJsonDocument::fromJson(stateJson().toUtf8()).object();
        previous.insert("ok", false);
        previous.insert("error", proposal ? QStringLiteral("proposal_outcome_unknown")
                                          : QString::fromLatin1(action) + "_unavailable");
        if (proposal)
            previous.insert("locked", true);
        setStateJson(compact(previous));
    });
}

void ProbeBackend::connectApp(QString zoneId)
{
    run("connect", [this, zoneId](std::function<void(bool, QString)> done) {
        m_logos->native_routes_probe.connectAsyncResult(zoneId,
            [done](logos::AsyncResult<QString> r) { done(r.ok(), r.value); }, Timeout(30000));
    });
}

void ProbeBackend::requestPrivateAccess()
{
    run("request_private_access", [this](std::function<void(bool, QString)> done) {
        m_logos->native_routes_probe.request_private_accessAsyncResult(
            [done](logos::AsyncResult<QString> r) { done(r.ok(), r.value); }, Timeout(30000));
    });
}

void ProbeBackend::refresh()
{
    run("refresh", [this](std::function<void(bool, QString)> done) {
        m_logos->native_routes_probe.refreshAsyncResult(
            [done](logos::AsyncResult<QString> r) { done(r.ok(), r.value); }, Timeout(30000));
    });
}

void ProbeBackend::propose(QString route, QString sender, QString recipient,
                           QString nullifierKey, QString viewingKey, QString amount)
{
    if (QJsonDocument::fromJson(stateJson().toUtf8()).object().value("locked").toBool())
        return;
    run("propose", [=](std::function<void(bool, QString)> done) {
        m_logos->native_routes_probe.proposeAsyncResult(route, sender, recipient,
            nullifierKey, viewingKey, amount,
            [done](logos::AsyncResult<QString> r) { done(r.ok(), r.value); }, Timeout(60000));
    }, true);
}

void ProbeBackend::refreshStatus()
{
    run("refresh_status", [this](std::function<void(bool, QString)> done) {
        m_logos->native_routes_probe.refresh_statusAsyncResult(
            [done](logos::AsyncResult<QString> r) { done(r.ok(), r.value); }, Timeout(30000));
    });
}

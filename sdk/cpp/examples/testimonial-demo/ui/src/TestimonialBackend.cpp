#include "TestimonialBackend.h"

#include "logos_api.h"
#include "logos_sdk.h"

#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QSet>

namespace {

QString compact(const QJsonObject& object)
{
    return QString::fromUtf8(QJsonDocument(object).toJson(QJsonDocument::Compact));
}

bool canonicalAccount(const QString& id)
{
    if (id.size() != 64)
        return false;
    for (const QChar c : id)
        if (!((c >= QLatin1Char('0') && c <= QLatin1Char('9')) ||
              (c >= QLatin1Char('a') && c <= QLatin1Char('f'))))
            return false;
    return true;
}

} // namespace

bool isValidTestimonialState(const QString& reply)
{
    static const QSet<QString> stages{
        "idle", "awaiting_connection", "connected", "awaiting_approval", "publishing",
        "submitted", "included", "published", "rejected", "unknown"};
    QJsonParseError error{};
    const auto doc = QJsonDocument::fromJson(reply.toUtf8(), &error);
    if (error.error != QJsonParseError::NoError || !doc.isObject())
        return false;
    const auto o = doc.object();
    if (!o.value("ok").isBool() || !o.value("stage").isString() ||
        !stages.contains(o.value("stage").toString()) || !o.value("accounts").isArray() ||
        !o.value("selectedAccount").isString() || !o.value("requestId").isString() ||
        (o.contains("proposalBound") && !o.value("proposalBound").isBool()) ||
        (o.contains("error") && !o.value("error").isString()) ||
        (o.contains("idlStatus") && (!o.value("idlStatus").isString() ||
            o.value("idlStatus").toString().size() > 64)))
        return false;
    for (const auto& account : o.value("accounts").toArray())
        if (!account.isString() || !canonicalAccount(account.toString()))
            return false;
    const auto selected = o.value("selectedAccount").toString();
    if (!selected.isEmpty() && !canonicalAccount(selected))
        return false;
    if (o.value("stage").toString() == "published") {
        const QString request = o.value("requestId").toString();
        bool validRequest = false;
        const auto id = request.toULongLong(&validRequest, 10);
        if (!validRequest || id == 0 || QString::number(id) != request ||
            selected.isEmpty() || !o.value("accounts").toArray().contains(QJsonValue(selected)) ||
            !o.value("recordVerified").isBool() || !o.value("recordVerified").toBool())
            return false;
    }
    return true;
}

TestimonialBackend::TestimonialBackend(LogosAPI* logosAPI, QObject* parent)
    : TestimonialBackendSimpleSource(parent),
      m_logosAPI(logosAPI ? logosAPI : new LogosAPI("testimonial_ui", this)),
      m_logos(new LogosModules(m_logosAPI))
{
    setStateJson(compact(QJsonObject{{"ok", true}, {"stage", "idle"},
        {"accounts", QJsonArray{}}, {"selectedAccount", ""}, {"requestId", ""},
        {"idlStatus", "none"}}));
    setBusy(false);
    setProposalLocked(false);
}

TestimonialBackend::~TestimonialBackend()
{
    delete m_logos;
}

void TestimonialBackend::run(const char* action, Call call, bool proposal)
{
    if (busy())
        return;
    setBusy(true);
    call([this, action, proposal](bool ok, QString reply) {
        apply(action, ok, reply, proposal);
    });
}

void TestimonialBackend::apply(const char* action, bool transportOk,
                                   const QString& reply, bool proposal)
{
    setBusy(false);
    if (transportOk && isValidTestimonialState(reply)) {
        // A lost UI-level proposal reply is not resolved by a valid
        // Connected/no-request response or by the previous rejected ID.
        // The app module must attest a known ACK or exact included readback.
        if (proposalLocked()) {
            const auto current=QJsonDocument::fromJson(reply.toUtf8()).object();
            const auto id=current.value("requestId").toString();
            bool canonicalId=false;
            const auto numericId=id.toULongLong(&canonicalId,10);
            const auto stage=current.value("stage").toString();
            if (!canonicalId || numericId==0 || QString::number(numericId)!=id || id==m_previousRequest ||
                m_previousAccount.isEmpty() || current.value("selectedAccount").toString()!=m_previousAccount ||
                !current.value("accounts").toArray().contains(QJsonValue(m_previousAccount)) ||
                stage=="idle" || stage=="connected" || stage=="awaiting_connection" ||
                !current.value("proposalBound").toBool()) {
                auto retained=QJsonDocument::fromJson(stateJson().toUtf8()).object();
                retained.insert("ok",false);
                retained.insert("error","proposal_recovery_unverified");
                retained.insert("stage","unknown");
                setStateJson(compact(retained));
                return;
            }
        }
        setStateJson(reply);
        setProposalLocked(false);
        return;
    }
    // Keep what was shown and say the module did not answer clearly. A lost
    // proposal reply may still have queued it: lock until a refresh.
    auto previous = QJsonDocument::fromJson(stateJson().toUtf8()).object();
    previous.insert("ok", false);
    previous.insert("error", proposal ? QStringLiteral("proposal_outcome_unknown")
                                      : QString::fromLatin1(action) + "_unavailable");
    if (proposal) {
        m_previousRequest=previous.value("requestId").toString();
        m_previousAccount=previous.value("selectedAccount").toString();
        previous.insert("requestId", "");
        previous.insert("stage", "unknown");
        setProposalLocked(true);
    }
    setStateJson(compact(previous));
}

void TestimonialBackend::connectApp()
{
    run("connect", [this](std::function<void(bool, QString)> done) {
        m_logos->testimonial.connectAsyncResult(
            [done](logos::AsyncResult<QString> r) { done(r.ok(), r.value); }, Timeout(30000));
    });
}

void TestimonialBackend::refreshConnection()
{
    run("refresh_connection", [this](std::function<void(bool, QString)> done) {
        m_logos->testimonial.refresh_connectionAsyncResult(
            [done](logos::AsyncResult<QString> r) { done(r.ok(), r.value); }, Timeout(30000));
    });
}

void TestimonialBackend::loadAccounts()
{
    run("load_accounts", [this](std::function<void(bool, QString)> done) {
        m_logos->testimonial.load_accountsAsyncResult(
            [done](logos::AsyncResult<QString> r) { done(r.ok(), r.value); }, Timeout(30000));
    });
}

void TestimonialBackend::selectAccount(QString accountId)
{
    if (!canonicalAccount(accountId))
        return;
    run("select_account", [this, accountId](std::function<void(bool, QString)> done) {
        m_logos->testimonial.select_accountAsyncResult(accountId,
            [done](logos::AsyncResult<QString> r) { done(r.ok(), r.value); }, Timeout(30000));
    });
}

void TestimonialBackend::propose(QString text, QString username)
{
    if (proposalLocked() || text.trimmed().isEmpty() || text.toUtf8().size() > 512 ||
        username.toUtf8().size() > 64)
        return;
    run("propose", [this, text, username](std::function<void(bool, QString)> done) {
        m_logos->testimonial.proposeAsyncResult(text, username,
            [done](logos::AsyncResult<QString> r) { done(r.ok(), r.value); }, Timeout(60000));
    }, true);
}

void TestimonialBackend::refreshStatus()
{
    run("refresh_status", [this](std::function<void(bool, QString)> done) {
        m_logos->testimonial.refresh_statusAsyncResult(
            [done](logos::AsyncResult<QString> r) { done(r.ok(), r.value); }, Timeout(30000));
    });
}

void TestimonialBackend::refreshState()
{
    run("state", [this](std::function<void(bool, QString)> done) {
        m_logos->testimonial.stateAsyncResult(
            [done](logos::AsyncResult<QString> r) { done(r.ok(), r.value); }, Timeout(30000));
    });
}

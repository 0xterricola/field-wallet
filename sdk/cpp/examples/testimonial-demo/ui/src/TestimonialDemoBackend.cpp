#include "TestimonialDemoBackend.h"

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

bool isValidTestimonialDemoState(const QString& reply)
{
    static const QSet<QString> stages{
        "idle", "awaiting_connection", "connected", "awaiting_approval", "publishing",
        "submitted", "included", "rejected", "unknown"};
    QJsonParseError error{};
    const auto doc = QJsonDocument::fromJson(reply.toUtf8(), &error);
    if (error.error != QJsonParseError::NoError || !doc.isObject())
        return false;
    const auto o = doc.object();
    if (!o.value("ok").isBool() || !o.value("stage").isString() ||
        !stages.contains(o.value("stage").toString()) || !o.value("accounts").isArray() ||
        !o.value("selectedAccount").isString() || !o.value("requestId").isString() ||
        (o.contains("error") && !o.value("error").isString()))
        return false;
    for (const auto& account : o.value("accounts").toArray())
        if (!account.isString() || !canonicalAccount(account.toString()))
            return false;
    const auto selected = o.value("selectedAccount").toString();
    return selected.isEmpty() || canonicalAccount(selected);
}

TestimonialDemoBackend::TestimonialDemoBackend(LogosAPI* logosAPI, QObject* parent)
    : TestimonialDemoBackendSimpleSource(parent),
      m_logosAPI(logosAPI ? logosAPI : new LogosAPI("testimonial_demo_ui", this)),
      m_logos(new LogosModules(m_logosAPI))
{
    setStateJson(compact(QJsonObject{{"ok", true}, {"stage", "idle"},
        {"accounts", QJsonArray{}}, {"selectedAccount", ""}, {"requestId", ""}}));
    setBusy(false);
    setProposalLocked(false);
}

TestimonialDemoBackend::~TestimonialDemoBackend()
{
    delete m_logos;
}

void TestimonialDemoBackend::run(const char* action, Call call, bool proposal)
{
    if (busy())
        return;
    setBusy(true);
    call([this, action, proposal](bool ok, QString reply) {
        apply(action, ok, reply, proposal);
    });
}

void TestimonialDemoBackend::apply(const char* action, bool transportOk,
                                   const QString& reply, bool proposal)
{
    setBusy(false);
    if (transportOk && isValidTestimonialDemoState(reply)) {
        setStateJson(reply);
        // Only the module's own answer releases a lost-proposal lock.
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
        previous.insert("stage", "unknown");
        setProposalLocked(true);
    }
    setStateJson(compact(previous));
}

void TestimonialDemoBackend::connectApp()
{
    run("connect", [this](std::function<void(bool, QString)> done) {
        m_logos->testimonial_demo.connectAsyncResult(
            [done](logos::AsyncResult<QString> r) { done(r.ok(), r.value); }, Timeout(30000));
    });
}

void TestimonialDemoBackend::refreshConnection()
{
    run("refresh_connection", [this](std::function<void(bool, QString)> done) {
        m_logos->testimonial_demo.refresh_connectionAsyncResult(
            [done](logos::AsyncResult<QString> r) { done(r.ok(), r.value); }, Timeout(30000));
    });
}

void TestimonialDemoBackend::loadAccounts()
{
    run("load_accounts", [this](std::function<void(bool, QString)> done) {
        m_logos->testimonial_demo.load_accountsAsyncResult(
            [done](logos::AsyncResult<QString> r) { done(r.ok(), r.value); }, Timeout(30000));
    });
}

void TestimonialDemoBackend::selectAccount(QString accountId)
{
    if (!canonicalAccount(accountId))
        return;
    run("select_account", [this, accountId](std::function<void(bool, QString)> done) {
        m_logos->testimonial_demo.select_accountAsyncResult(accountId,
            [done](logos::AsyncResult<QString> r) { done(r.ok(), r.value); }, Timeout(30000));
    });
}

void TestimonialDemoBackend::propose(QString text, QString username)
{
    if (proposalLocked() || text.trimmed().isEmpty() || text.toUtf8().size() > 512 ||
        username.toUtf8().size() > 64)
        return;
    run("propose", [this, text, username](std::function<void(bool, QString)> done) {
        m_logos->testimonial_demo.proposeAsyncResult(text, username,
            [done](logos::AsyncResult<QString> r) { done(r.ok(), r.value); }, Timeout(60000));
    }, true);
}

void TestimonialDemoBackend::refreshStatus()
{
    run("refresh_status", [this](std::function<void(bool, QString)> done) {
        m_logos->testimonial_demo.refresh_statusAsyncResult(
            [done](logos::AsyncResult<QString> r) { done(r.ok(), r.value); }, Timeout(30000));
    });
}

void TestimonialDemoBackend::refreshState()
{
    run("state", [this](std::function<void(bool, QString)> done) {
        m_logos->testimonial_demo.stateAsyncResult(
            [done](logos::AsyncResult<QString> r) { done(r.ok(), r.value); }, Timeout(30000));
    });
}

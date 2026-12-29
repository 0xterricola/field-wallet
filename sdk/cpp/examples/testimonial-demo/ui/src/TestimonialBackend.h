#ifndef TESTIMONIAL_BACKEND_H
#define TESTIMONIAL_BACKEND_H

#include <QObject>
#include <QString>

#include <functional>

#include "rep_TestimonialBackend_source.h"

class LogosAPI;
struct LogosModules;

// Thin bridge from the view to the testimonial module. It holds no
// wallet state and never retries: each button is one module call, and the
// view shows what the module answers. Review, the cap and approval happen
// in Field Wallet, not here.
class TestimonialBackend : public TestimonialBackendSimpleSource
{
    Q_OBJECT

public:
    explicit TestimonialBackend(LogosAPI* logosAPI = nullptr, QObject* parent = nullptr);
    ~TestimonialBackend() override;

public slots:
    void connectApp() override;
    void refreshConnection() override;
    void loadAccounts() override;
    void selectAccount(QString accountId) override;
    void propose(QString text, QString username) override;
    void refreshStatus() override;
    void refreshState() override;

private:
    using Call = std::function<void(std::function<void(bool, QString)>)>;
    void run(const char* action, Call call, bool proposal = false);
    void apply(const char* action, bool transportOk, const QString& reply, bool proposal);

    LogosAPI* m_logosAPI;
    LogosModules* m_logos;
    QString m_previousRequest;
    QString m_previousAccount;
};

// A module reply the view may show: {ok, stage, accounts, selectedAccount,
// requestId[, error]} with a known stage and canonical account ids.
bool isValidTestimonialState(const QString& reply);

#endif

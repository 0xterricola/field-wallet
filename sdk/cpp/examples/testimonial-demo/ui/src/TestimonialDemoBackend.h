#ifndef TESTIMONIAL_DEMO_BACKEND_H
#define TESTIMONIAL_DEMO_BACKEND_H

#include <QObject>
#include <QString>

#include <functional>

#include "rep_TestimonialDemoBackend_source.h"

class LogosAPI;
struct LogosModules;

// Thin bridge from the view to the testimonial_demo module. It holds no
// wallet state and never retries: each button is one module call, and the
// view shows what the module answers. Review, the cap and approval happen
// in Field Wallet, not here.
class TestimonialDemoBackend : public TestimonialDemoBackendSimpleSource
{
    Q_OBJECT

public:
    explicit TestimonialDemoBackend(LogosAPI* logosAPI = nullptr, QObject* parent = nullptr);
    ~TestimonialDemoBackend() override;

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
};

// A module reply the view may show: {ok, stage, accounts, selectedAccount,
// requestId[, error]} with a known stage and canonical account ids.
bool isValidTestimonialDemoState(const QString& reply);

#endif

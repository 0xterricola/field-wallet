#pragma once
#include "logos_api.h"
#include <QString>
#include <QStringList>
#include <functional>
#include <string>

struct Timeout { explicit Timeout(int) {} };
namespace logos {
template<class T> struct AsyncResult {
    T value;
    struct { std::string message; } error;
    bool ok() const { return error.message.empty(); }
};
}

namespace testimonial_test {
struct State {
    QStringList calls;
    QString reply;
    bool transportFailure = false;
    bool deferred = false;
    std::function<void()> pending;
    QString lastAccount, lastText, lastUsername;
};
inline State state;
}

struct TestTestimonialModule {
    template<class Cb> void answer(const char* method, Cb cb)
    {
        auto& st = testimonial_test::state;
        st.calls << QString::fromLatin1(method);
        auto deliver = [cb, reply = st.reply, fail = st.transportFailure]() {
            logos::AsyncResult<QString> r{reply, {}};
            if (fail) r.error.message = "timeout";
            cb(r);
        };
        if (st.deferred) st.pending = deliver; else deliver();
    }
    template<class Cb> void connectAsyncResult(Cb cb, Timeout) { answer("connect", cb); }
    template<class Cb> void refresh_connectionAsyncResult(Cb cb, Timeout) { answer("refresh_connection", cb); }
    template<class Cb> void load_accountsAsyncResult(Cb cb, Timeout) { answer("load_accounts", cb); }
    template<class Cb> void select_accountAsyncResult(const QString& id, Cb cb, Timeout)
    { testimonial_test::state.lastAccount = id; answer("select_account", cb); }
    template<class Cb> void proposeAsyncResult(const QString& text, const QString& username, Cb cb, Timeout)
    { testimonial_test::state.lastText = text; testimonial_test::state.lastUsername = username; answer("propose", cb); }
    template<class Cb> void refresh_statusAsyncResult(Cb cb, Timeout) { answer("refresh_status", cb); }
    template<class Cb> void stateAsyncResult(Cb cb, Timeout) { answer("state", cb); }
};

struct LogosModules {
    explicit LogosModules(LogosAPI*) {}
    TestTestimonialModule testimonial;
};

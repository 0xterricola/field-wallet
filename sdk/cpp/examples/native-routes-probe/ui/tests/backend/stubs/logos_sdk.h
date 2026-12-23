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

namespace probe_test {
struct State {
    QStringList calls;
    QString reply;
    bool transportFailure = false;
    QStringList lastArgs;
};
inline State state;
}

struct TestProbeModule {
    template<class Cb> void answer(const char* method, QStringList args, Cb cb)
    {
        auto& st = probe_test::state;
        st.calls << QString::fromLatin1(method);
        st.lastArgs = args;
        logos::AsyncResult<QString> r{st.reply, {}};
        if (st.transportFailure) r.error.message = "timeout";
        cb(r);
    }
    template<class Cb> void connectAsyncResult(const QString& z, Cb cb, Timeout) { answer("connect", {z}, cb); }
    template<class Cb> void request_private_accessAsyncResult(Cb cb, Timeout) { answer("request_private_access", {}, cb); }
    template<class Cb> void refreshAsyncResult(Cb cb, Timeout) { answer("refresh", {}, cb); }
    template<class Cb> void proposeAsyncResult(const QString& a, const QString& b, const QString& c,
                                               const QString& d, const QString& e, const QString& f, Cb cb, Timeout)
    { answer("propose", {a, b, c, d, e, f}, cb); }
    template<class Cb> void refresh_statusAsyncResult(Cb cb, Timeout) { answer("refresh_status", {}, cb); }
};

struct LogosModules {
    explicit LogosModules(LogosAPI*) {}
    TestProbeModule native_routes_probe;
};

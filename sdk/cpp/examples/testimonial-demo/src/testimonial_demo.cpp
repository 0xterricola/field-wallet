#include "testimonial_demo.h"
#include "logos_sdk.h"

#include <nlohmann/json.hpp>

#include "../include/field/provider/client.hpp"
#include "../include/field/provider/logos_transport.hpp"
#include "testimonial_demo_flow.hpp"

namespace {

using NativeTransport = field::provider::LogosTransport<LogosModules, logos::CallError>;
using NativeClient = field::provider::Client<NativeTransport>;
using Flow = field::testimonial_demo::TestimonialDemoFlow<NativeClient>;

// Testnet v1 zone the Testimonial program is deployed in. Field refuses any
// other zone, and refuses this one unless the open wallet is bound to it.
constexpr const char* kTestimonialZone =
    "52a0e23142834d7fd34215a14622015982d3c0b2e5c0252a74addf9bb6671bcb";

} // namespace

// Compile every transport member against the bindings the Logos module
// builder generated from Field, not only the members this flow calls. A
// call to a method Field does not implement fails this module's build.
template class field::provider::LogosTransport<LogosModules, logos::CallError>;

struct TestimonialDemo::Impl {
    explicit Impl(LogosModules& modules) : transport(modules), client(transport), flow(client) {}
    NativeTransport transport;
    NativeClient client;
    Flow flow;
};

TestimonialDemo::TestimonialDemo() = default;
TestimonialDemo::~TestimonialDemo() = default;

std::string TestimonialDemo::name() const { return "testimonial_demo"; }
std::string TestimonialDemo::version() const { return "0.1.0-sandbox"; }

template<typename Step>
std::string TestimonialDemo::run(Step step)
{
    std::lock_guard<std::mutex> lock(mutex_);
    if (!impl_)
        impl_ = std::make_unique<Impl>(modules());
    const bool ok = step(impl_->flow);
    nlohmann::json out{{"ok", ok},
        {"stage", field::testimonial_demo::stageName(impl_->flow.stage())},
        {"accounts", impl_->flow.accounts()},
        {"selectedAccount", impl_->flow.selectedAccount()},
        {"requestId", impl_->flow.requestId()}};
    if (!ok)
        out["error"] = impl_->flow.lastError();
    return out.dump();
}

std::string TestimonialDemo::connect()
{ return run([](Flow& f) { return f.connect(); }); }
std::string TestimonialDemo::refresh_connection()
{ return run([](Flow& f) { return f.refreshConnection(); }); }
std::string TestimonialDemo::load_accounts()
{ return run([](Flow& f) { return f.loadAccounts(); }); }
std::string TestimonialDemo::select_account(const std::string& account_id)
{ return run([&](Flow& f) { return f.selectAccount(account_id); }); }
std::string TestimonialDemo::propose(const std::string& text, const std::string& username)
{
    return run([&](Flow& f) { return f.propose(kTestimonialZone, text, username); });
}
std::string TestimonialDemo::refresh_status()
{ return run([](Flow& f) { return f.refreshStatus(); }); }
std::string TestimonialDemo::state()
{ return run([](Flow&) { return true; }); }

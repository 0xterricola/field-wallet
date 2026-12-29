#include "testimonial.h"
#include "logos_sdk.h"

#include <nlohmann/json.hpp>

#include <field/provider/client.hpp>
#include <field/provider/logos_transport.hpp>
#include "testimonial_flow.hpp"

namespace {

using NativeTransport = field::provider::LogosTransport<LogosModules, logos::CallError>;
using NativeClient = field::provider::Client<NativeTransport>;
using Flow = field::testimonial::TestimonialFlow<NativeClient>;

// The LEZ testnet zone the Testimonial V2 program is deployed in. Field refuses
// a program call unless the open wallet is bound to the zone the app names.
const std::string kTestimonialZone(field::testimonial::kTestnetZoneId);

} // namespace

// Compile every transport member against the bindings the Logos module
// builder generated from Field, not only the members this flow calls. A
// call to a method Field does not implement fails this module's build.
template class field::provider::LogosTransport<LogosModules, logos::CallError>;

struct Testimonial::Impl {
    explicit Impl(LogosModules& modules) : transport(modules), client(transport), flow(client) {}
    NativeTransport transport;
    NativeClient client;
    Flow flow;
};

Testimonial::Testimonial() = default;
Testimonial::~Testimonial() = default;

std::string Testimonial::name() const { return "testimonial"; }
std::string Testimonial::version() const { return "0.2.0"; }

template<typename Step>
std::string Testimonial::run(Step step)
{
    std::lock_guard<std::mutex> lock(mutex_);
    if (!impl_)
        impl_ = std::make_unique<Impl>(modules());
    const bool ok = step(impl_->flow);
    nlohmann::json out{{"ok", ok},
        {"stage", field::testimonial::stageName(impl_->flow.stage())},
        {"accounts", impl_->flow.accounts()},
        {"selectedAccount", impl_->flow.selectedAccount()},
        {"requestId", impl_->flow.requestId()},
        {"proposalBound", impl_->flow.proposalBound()},
        {"connectionCheckRequired", impl_->flow.connectionCheckRequired()},
        {"idlStatus", impl_->flow.idlStatus()},
        {"recordVerified", impl_->flow.stage() == field::testimonial::Stage::Published && impl_->flow.publishedRecord().has_value()}};
    if(out["recordVerified"]==true){
        const auto& record=*impl_->flow.publishedRecord();
        out["publishedRecord"]={{"text",record.text},
            {"username",record.username?nlohmann::json(*record.username):nlohmann::json(nullptr)},
            {"recovered",impl_->flow.publicationRecovered()}};
    }
    if (!ok)
        out["error"] = impl_->flow.lastError();
    return out.dump();
}

std::string Testimonial::connect()
{ return run([](Flow& f) { return f.connect(); }); }
std::string Testimonial::refresh_connection()
{ return run([](Flow& f) { return f.refreshConnection(); }); }
std::string Testimonial::load_accounts()
{ return run([](Flow& f) { return f.loadAccounts(); }); }
std::string Testimonial::select_account(const std::string& account_id)
{ return run([&](Flow& f) { return f.selectAccount(account_id); }); }
std::string Testimonial::propose(const std::string& text, const std::string& username)
{
    return run([&](Flow& f) { return f.propose(kTestimonialZone, text, username); });
}
std::string Testimonial::refresh_status()
{ return run([](Flow& f) { return f.refreshStatus(); }); }
std::string Testimonial::state()
{ return run([](Flow&) { return true; }); }

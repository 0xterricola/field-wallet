#include "native_routes_probe.h"
#include "logos_sdk.h"

#include <nlohmann/json.hpp>

#include <field/provider/client.hpp>
#include <field/provider/logos_transport.hpp>
#include "native_routes_flow.hpp"

#include <optional>

namespace {

using NativeTransport = field::provider::LogosTransport<LogosModules, logos::CallError>;
using NativeClient = field::provider::Client<NativeTransport>;
using Flow = field::native_routes::NativeRoutesFlow<NativeClient>;
using field::native_routes::Proposal;
using field::native_routes::Stage;
using field::provider::TransferRoute;

std::optional<TransferRoute> routeNamed(const std::string& name)
{
    if (name == "public_to_public") return TransferRoute::PublicToPublic;
    if (name == "public_to_private") return TransferRoute::PublicToPrivate;
    if (name == "public_to_foreign_private") return TransferRoute::PublicToForeignPrivate;
    if (name == "private_to_private") return TransferRoute::PrivateToPrivate;
    if (name == "private_to_public") return TransferRoute::PrivateToPublic;
    if (name == "private_to_foreign_private") return TransferRoute::PrivateToForeignPrivate;
    return std::nullopt;
}

const char* stageName(Stage s)
{
    switch (s) {
    case Stage::Idle: return "idle";
    case Stage::AwaitingConnection: return "awaiting_connection";
    case Stage::Connected: return "connected";
    case Stage::AwaitingPrivateAccess: return "awaiting_private_access";
    }
    return "idle";
}

const char* proposalName(Proposal p)
{
    switch (p) {
    case Proposal::Queued: return "queued";
    case Proposal::InReview: return "in_review";
    case Proposal::Submitted: return "submitted";
    case Proposal::Included: return "included";
    case Proposal::Rejected: return "rejected";
    case Proposal::Failed: return "failed";
    case Proposal::Unknown: return "unknown";
    }
    return "unknown";
}

bool zoneHex(const std::string& z)
{
    if (z.size() != 64)
        return false;
    for (const char c : z)
        if (!((c >= '0' && c <= '9') || (c >= 'a' && c <= 'f')))
            return false;
    return true;
}

} // namespace

// Compile every transport member against the bindings generated from Field.
template class field::provider::LogosTransport<LogosModules, logos::CallError>;

struct NativeRoutesProbe::Impl {
    Impl(LogosModules& modules, std::string zone_id)
        : zone(zone_id), transport(modules), client(transport), flow(client, std::move(zone_id)) {}
    std::string zone;
    NativeTransport transport;
    NativeClient client;
    Flow flow;
    std::string lastRequestId;
    std::optional<TransferRoute> lastRoute;
    std::string lastStatus;
};

NativeRoutesProbe::NativeRoutesProbe() = default;
NativeRoutesProbe::~NativeRoutesProbe() = default;

std::string NativeRoutesProbe::name() const { return "native_routes_probe"; }
std::string NativeRoutesProbe::version() const { return "0.1.0-sandbox"; }

template<typename Step>
std::string NativeRoutesProbe::run(Step step)
{
    std::lock_guard<std::mutex> lock(mutex_);
    std::string error;
    const bool ok = step(error);
    nlohmann::json out{{"ok", ok}, {"stage", impl_ ? stageName(impl_->flow.stage()) : "idle"},
                       {"zone", impl_ ? impl_->zone : ""},
                       {"publicAccounts", impl_ ? impl_->flow.publicAccounts() : std::vector<std::string>{}},
                       {"privateAccounts", impl_ ? impl_->flow.privateAccounts() : std::vector<std::string>{}},
                       {"lastRequestId", impl_ ? impl_->lastRequestId : ""},
                       {"lastStatus", impl_ ? impl_->lastStatus : ""},
                       {"recipientNote", ""},
                       {"locked", impl_ && impl_->flow.locked()}};
    if (impl_ && impl_->lastRoute && !impl_->lastStatus.empty()) {
        const auto st = impl_->lastStatus == "submitted" ? Proposal::Submitted
                      : impl_->lastStatus == "included" ? Proposal::Included : Proposal::Queued;
        out["recipientNote"] = field::native_routes::recipientSideText(*impl_->lastRoute, st);
    }
    if (!ok)
        out["error"] = error;
    return out.dump();
}

std::string NativeRoutesProbe::connect(const std::string& zone_id)
{
    return run([&](std::string& error) {
        if (!zoneHex(zone_id)) { error = "zone_invalid"; return false; }
        if (impl_ && impl_->flow.stage() != Stage::Idle) { error = "already_connecting"; return false; }
        impl_ = std::make_unique<Impl>(modules(), zone_id);
        if (impl_->flow.connect()) return true;
        error = impl_->flow.lastError();
        return false;
    });
}

std::string NativeRoutesProbe::request_private_access()
{
    return run([&](std::string& error) {
        if (!impl_) { error = "not_connected"; return false; }
        if (impl_->flow.requestPrivateAccess()) return true;
        error = impl_->flow.lastError();
        return false;
    });
}

std::string NativeRoutesProbe::refresh()
{
    return run([&](std::string& error) {
        if (!impl_) { error = "not_connected"; return false; }
        if (impl_->flow.refresh()) return true;
        error = impl_->flow.lastError();
        return false;
    });
}

std::string NativeRoutesProbe::propose(const std::string& route, const std::string& sender,
                                       const std::string& recipient,
                                       const std::string& nullifier_public_key,
                                       const std::string& viewing_public_key,
                                       const std::string& amount_base_units)
{
    return run([&](std::string& error) {
        if (!impl_) { error = "not_connected"; return false; }
        if (impl_->flow.locked()) { error = "outcome_unknown_do_not_resend"; return false; }
        const auto r = routeNamed(route);
        if (!r) { error = "route_invalid"; return false; }
        const bool foreign = *r == TransferRoute::PublicToForeignPrivate ||
                             *r == TransferRoute::PrivateToForeignPrivate;
        std::optional<field::provider::RecipientKeys> keys;
        if (foreign) {
            if (!recipient.empty()) { error = "recipient_must_be_empty_for_keys"; return false; }
            keys = field::provider::RecipientKeys{nullifier_public_key, viewing_public_key};
        } else if (!nullifier_public_key.empty() || !viewing_public_key.empty()) {
            error = "keys_only_for_foreign_private";
            return false;
        }
        const auto id = impl_->flow.propose(*r, sender, recipient, keys, amount_base_units);
        if (!id) { error = impl_->flow.lastError(); return false; }
        impl_->lastRequestId = *id;
        impl_->lastRoute = *r;
        impl_->lastStatus = "queued";
        return true;
    });
}

std::string NativeRoutesProbe::refresh_status()
{
    return run([&](std::string& error) {
        if (!impl_ || impl_->lastRequestId.empty()) { error = "no_proposal"; return false; }
        const auto st = impl_->flow.refreshStatus(impl_->lastRequestId);
        if (!st) { error = impl_->flow.lastError(); return false; }
        impl_->lastStatus = proposalName(*st);
        return true;
    });
}

std::string NativeRoutesProbe::state()
{
    return run([](std::string&) { return true; });
}

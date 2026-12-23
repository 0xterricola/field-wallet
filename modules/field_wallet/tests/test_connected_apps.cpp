#include <logos_test.h>

// Connected Apps: listing and disconnecting app grants through the scoped
// permission store. Synthetic fixtures only; no wallet, network or Core.

#include "connected_apps.h"
#include "connection_request_store.h"
#include "provider_access.h"
#include "provider_identity.h"
#include "provider_state.h"

#include <cstdlib>
#include <filesystem>
#include <stdexcept>
#include <string>

using namespace field;

namespace {

const std::string kModuleSource =
#include "fw_module_source.inc"
    ;

std::string functionBody(const std::string& signature)
{
    const auto start = kModuleSource.find(signature);
    if (start == std::string::npos)
        return {};
    const auto end = kModuleSource.find("\n}\n", start);
    return kModuleSource.substr(start, end - start);
}

struct Fixture {
    std::filesystem::path path;
    Fixture()
    {
        auto pattern = (std::filesystem::temp_directory_path() / "field-connected-XXXXXX").string();
        if (!::mkdtemp(pattern.data()))
            throw std::runtime_error("temporary directory failed");
        path = pattern;
    }
    ~Fixture()
    {
        std::error_code ec;
        std::filesystem::remove_all(path, ec);
    }
};

std::string key(const std::string& name, const std::string& instance = "")
{
    logos::LogosCaller caller;
    caller.kind = logos::CallerKind::Module;
    caller.name = name;
    caller.instance = instance;
    return *callerKey(caller);
}

const std::string kWalletA = "/wallets/a/storage.json";
const std::string kWalletB = "/wallets/b/storage.json";
const std::string kZone1(64, '1');
const std::string kZone2(64, '2');
const std::string kAccount1(64, 'a');
const std::string kAccount2(64, 'b');

const std::set<Capability> kRead = {Capability::AccountIdentityRead};
const std::set<Capability> kTestimonial = {Capability::AccountIdentityRead,
                                           Capability::PublicProgramPropose};

// app_a: two accounts in wallet A / zone 1, plus wallet B and zone 2;
// app_b: one account in wallet A / zone 1.
void seed(ProviderState& state)
{
    const auto a = key("app_a");
    const auto b = key("app_b", "2");
    LOGOS_ASSERT_TRUE(state.replaceCapabilities(a, kAccount1, AccountKind::Public, kTestimonial, kWalletA, kZone1));
    LOGOS_ASSERT_TRUE(state.replaceCapabilities(a, kAccount2, AccountKind::Public, kRead, kWalletA, kZone1));
    LOGOS_ASSERT_TRUE(state.replaceCapabilities(a, kAccount1, AccountKind::Public, kRead, kWalletB, kZone1));
    LOGOS_ASSERT_TRUE(state.replaceCapabilities(a, kAccount1, AccountKind::Public, kRead, kWalletA, kZone2));
    LOGOS_ASSERT_TRUE(state.replaceCapabilities(b, kAccount1, AccountKind::Public, kRead, kWalletA, kZone1));
}

ConnectionContext context(const std::string& wallet, const std::string& zone)
{
    return {wallet, zone, 1};
}

} // namespace

LOGOS_TEST(connected_apps_decode_only_exact_module_keys)
{
    const auto decoded = decodeModuleCallerKey(key("app|with:colons", "x|y"));
    LOGOS_ASSERT_TRUE(decoded.has_value());
    LOGOS_ASSERT_EQ(decoded->module_name, std::string("app|with:colons"));
    LOGOS_ASSERT_EQ(decoded->module_instance, std::string("x|y"));
    for (const char* bad : {"", "module|", "module|0:|0:", "module|05:app_a|0:",
                            "module|5:app_a|0:x", "module|9:app_a|0:", "app_a",
                            "module|5:app_a0:"})
        LOGOS_ASSERT_FALSE(decodeModuleCallerKey(bad).has_value());
}

LOGOS_TEST(connected_apps_list_only_this_wallet_and_zone)
{
    Fixture fixture;
    ProviderState state;
    state.initialize(fixture.path);
    seed(state);
    // Never listed: a revoked grant, a legacy grant without a zone, and the
    // trusted wallet UI itself.
    LOGOS_ASSERT_TRUE(state.replaceCapabilities(key("app_c"), kAccount1, AccountKind::Public, kRead, kWalletA, kZone1));
    LOGOS_ASSERT_TRUE(state.revokePermission(key("app_c"), kAccount1, kWalletA, kZone1));
    PermissionGrant legacy;   // older state, written directly: zone-less
    legacy.caller_key = key("app_d");
    legacy.account_id = kAccount1;
    legacy.wallet_storage_path = kWalletA;
    legacy.capabilities = kRead;
    LOGOS_ASSERT_TRUE(state.putPermission(legacy));
    LOGOS_ASSERT_FALSE(state.replaceCapabilities(key("app_e"), kAccount1, AccountKind::Public, kRead, kWalletA));
    LOGOS_ASSERT_TRUE(state.replaceCapabilities(key("field_wallet_ui"), kAccount1, AccountKind::Public, kRead, kWalletA, kZone1));

    const auto apps = connectedApps(state.permissions(), context(kWalletA, kZone1));
    LOGOS_ASSERT_EQ(apps.size(), std::size_t(2));
    LOGOS_ASSERT_EQ(apps[0].identity.module_name, std::string("app_a"));
    LOGOS_ASSERT_EQ(apps[0].grants.size(), std::size_t(2));
    LOGOS_ASSERT_EQ(apps[1].identity.module_name, std::string("app_b"));
    LOGOS_ASSERT_EQ(apps[1].identity.module_instance, std::string("2"));

    const auto json = connectedAppsJson(apps);
    LOGOS_ASSERT_EQ(json[0]["grants"][0]["accountKind"].get<std::string>(), std::string("public"));
    LOGOS_ASSERT_TRUE(json[0]["grants"][0]["capabilities"].is_array());

    // Another wallet or zone shows only its own grants.
    LOGOS_ASSERT_EQ(connectedApps(state.permissions(), context(kWalletB, kZone1)).size(), std::size_t(1));
    LOGOS_ASSERT_EQ(connectedApps(state.permissions(), context(kWalletA, kZone2)).size(), std::size_t(1));
    LOGOS_ASSERT_EQ(connectedApps(state.permissions(), context(kWalletB, kZone2)).size(), std::size_t(0));
    // No context, no list.
    LOGOS_ASSERT_EQ(connectedApps(state.permissions(), ConnectionContext{}).size(), std::size_t(0));
    LOGOS_ASSERT_EQ(connectedApps(state.permissions(), {kWalletA, "zone", 1}).size(), std::size_t(0));
}

LOGOS_TEST(connected_apps_disconnect_is_scoped_and_survives_restart)
{
    Fixture fixture;
    const auto a = key("app_a");
    const auto b = key("app_b", "2");
    {
        ProviderState state;
        state.initialize(fixture.path);
        seed(state);
        const auto revoked = state.revokeCallerPermissions(a, kWalletA, kZone1);
        LOGOS_ASSERT_TRUE(revoked.has_value());
        LOGOS_ASSERT_EQ(*revoked, std::size_t(2));
        // Again: nothing left to revoke, nothing written.
        LOGOS_ASSERT_EQ(*state.revokeCallerPermissions(a, kWalletA, kZone1), std::size_t(0));
    }

    ProviderState restarted;
    restarted.initialize(fixture.path);
    LOGOS_ASSERT_TRUE(restarted.ready());
    const auto& p = restarted.permissions();
    // Revoked for both accounts of that wallet and zone, and stays revoked.
    for (const auto capability : {Capability::AccountIdentityRead, Capability::PublicProgramPropose}) {
        LOGOS_ASSERT_FALSE(p.allows(a, kAccount1, capability, kWalletA, kZone1));
        LOGOS_ASSERT_FALSE(p.allows(a, kAccount2, capability, kWalletA, kZone1));
    }
    // Untouched: the same app in another wallet or zone, and another app.
    LOGOS_ASSERT_TRUE(p.allows(a, kAccount1, Capability::AccountIdentityRead, kWalletB, kZone1));
    LOGOS_ASSERT_TRUE(p.allows(a, kAccount1, Capability::AccountIdentityRead, kWalletA, kZone2));
    LOGOS_ASSERT_TRUE(p.allows(b, kAccount1, Capability::AccountIdentityRead, kWalletA, kZone1));
    const auto apps = connectedApps(p, context(kWalletA, kZone1));
    LOGOS_ASSERT_EQ(apps.size(), std::size_t(1));
    LOGOS_ASSERT_EQ(apps[0].identity.module_name, std::string("app_b"));

    // Only a new, explicit approval brings the app back.
    LOGOS_ASSERT_TRUE(restarted.replaceConnection(a, kAccount2, {Capability::AccountIdentityRead, Capability::PublicProgramPropose}, kWalletA, kZone1));
    LOGOS_ASSERT_TRUE(restarted.permissions().allows(a, kAccount2, Capability::PublicProgramPropose, kWalletA, kZone1));
    LOGOS_ASSERT_FALSE(restarted.permissions().allows(a, kAccount1, Capability::AccountIdentityRead, kWalletA, kZone1));
}

LOGOS_TEST(connected_apps_disconnect_refuses_unscoped_input)
{
    Fixture fixture;
    ProviderState state;
    state.initialize(fixture.path);
    seed(state);
    const auto a = key("app_a");
    LOGOS_ASSERT_FALSE(state.revokeCallerPermissions(a, "", kZone1).has_value());
    LOGOS_ASSERT_FALSE(state.revokeCallerPermissions(a, kWalletA, "").has_value());
    LOGOS_ASSERT_FALSE(state.revokeCallerPermissions(a, kWalletA, "zone").has_value());
    LOGOS_ASSERT_FALSE(state.revokeCallerPermissions("", kWalletA, kZone1).has_value());
    LOGOS_ASSERT_TRUE(state.permissions().allows(a, kAccount1, Capability::AccountIdentityRead, kWalletA, kZone1));
}

LOGOS_TEST(connected_apps_failed_disconnect_write_closes_the_provider)
{
    Fixture fixture;
    ProviderState state;
    state.initialize(fixture.path);
    seed(state);
    const auto target = fixture.path / "permissions.json";
    std::filesystem::remove(target);
    std::filesystem::create_directory(target);

    LOGOS_ASSERT_FALSE(state.revokeCallerPermissions(key("app_a"), kWalletA, kZone1).has_value());
    LOGOS_ASSERT_FALSE(state.ready());
    // Fail closed: no grant is usable for the rest of the process.
    LOGOS_ASSERT_FALSE(state.revokeCallerPermissions(key("app_b", "2"), kWalletA, kZone1).has_value());
}

LOGOS_TEST(connected_apps_disconnect_closes_only_that_apps_requests)
{
    ConnectionRequestStore store;
    const auto ctx = context(kWalletA, kZone1);
    const auto other = context(kWalletB, kZone1);
    auto request = [&](char id, const std::string& caller, const ConnectionContext& c) {
        return ConnectionRequest{std::string(31, '0') + id, caller, "m", "", c, kRead,
                                 ConnectionStatus::Pending};
    };
    const auto id = [](char c) { return std::string(31, '0') + c; };
    // One pending request per app at a time: approve before the next one.
    LOGOS_ASSERT_TRUE(store.create(request('4', key("app_a"), other)));
    LOGOS_ASSERT_TRUE(store.finish(id('4'), other, ConnectionStatus::Approved));
    LOGOS_ASSERT_TRUE(store.create(request('1', key("app_a"), ctx)));
    LOGOS_ASSERT_TRUE(store.finish(id('1'), ctx, ConnectionStatus::Approved));
    LOGOS_ASSERT_TRUE(store.create(request('2', key("app_a"), ctx)));
    LOGOS_ASSERT_TRUE(store.create(request('3', key("app_b", "2"), ctx)));

    LOGOS_ASSERT_EQ(store.closeForCaller(key("app_a"), ctx), std::size_t(2));
    LOGOS_ASSERT_TRUE(*store.statusForCaller(std::string(31, '0') + '1', key("app_a"), ctx) == ConnectionStatus::Rejected);
    LOGOS_ASSERT_TRUE(*store.statusForCaller(std::string(31, '0') + '2', key("app_a"), ctx) == ConnectionStatus::Rejected);
    LOGOS_ASSERT_TRUE(*store.statusForCaller(std::string(31, '0') + '3', key("app_b", "2"), ctx) == ConnectionStatus::Pending);
    LOGOS_ASSERT_TRUE(*store.statusForCaller(std::string(31, '0') + '4', key("app_a"), other) == ConnectionStatus::Approved);
    LOGOS_ASSERT_EQ(store.closeForCaller(key("app_a"), ctx), std::size_t(0));
}

LOGOS_TEST(connected_apps_endpoints_are_trusted_scoped_and_never_grant)
{
    const auto list = functionBody("std::string FieldWalletModule::approval_list_connected_apps(");
    const auto disconnect = functionBody("std::string FieldWalletModule::approval_disconnect_app(");
    const auto revoke = functionBody("std::string FieldWalletModule::approval_revoke(");
    LOGOS_ASSERT_FALSE(list.empty());
    LOGOS_ASSERT_FALSE(disconnect.empty());
    for (const auto* body : {&list, &disconnect}) {
        LOGOS_ASSERT_TRUE(body->find("refuseIfNotOperational(") != std::string::npos);
        LOGOS_ASSERT_TRUE(body->find("ExclusiveOperation exclusive(transaction_state_)") != std::string::npos);
        LOGOS_ASSERT_TRUE(body->find("isTrustedApprovalCaller(logos::currentCaller())") != std::string::npos);
        LOGOS_ASSERT_TRUE(body->find("zone_bound_pending_reopen_") != std::string::npos);
        for (const char* grant : {"replaceCapabilities", "grantCapability", "putPermission",
                                  "replaceConnection", "ConnectionStatus::Approved",
                                  "beginExecution", "markSucceeded"})
            LOGOS_ASSERT_TRUE(body->find(grant) == std::string::npos);
    }
    // The disconnect applies only to the reviewed wallet and zone, revokes in
    // one write and never targets the wallet UI.
    LOGOS_ASSERT_TRUE(disconnect.find("wallet_scope != context.wallet_scope || zone_id != context.zone_id") != std::string::npos);
    LOGOS_ASSERT_TRUE(disconnect.find("revokeCallerPermissions(") != std::string::npos);
    LOGOS_ASSERT_TRUE(disconnect.find("field::isTrustedApprovalCaller(target)") != std::string::npos);
    // Per-account revocation targets the verified zone's grant.
    LOGOS_ASSERT_TRUE(revoke.find("verified_zone_id_)") != std::string::npos);
}

LOGOS_TEST(connection_scopes_are_wired_least_privilege_in_the_module)
{
    const auto request = functionBody("std::string FieldWalletModule::provider_request_connection(");
    const auto approve = functionBody("std::string FieldWalletModule::approval_approve_connection(");
    const auto balance = functionBody("std::string FieldWalletModule::provider_get_balance(");
    const auto program_call = functionBody("std::string FieldWalletModule::provider_propose_program_call(");
    LOGOS_ASSERT_FALSE(request.empty() || approve.empty() || balance.empty() || program_call.empty());
    // Requests are checked against the scope policy, not one fixed set.
    LOGOS_ASSERT_TRUE(request.find("field::connectionCapabilitiesAllowed(capabilities)") != std::string::npos);
    LOGOS_ASSERT_TRUE(request.find("capabilities != std::set<field::Capability>{") == std::string::npos);
    // Approval grants exactly what the reviewed request asked for, to one
    // wallet-owned software public account, in the reviewed wallet and zone.
    LOGOS_ASSERT_TRUE(approve.find("isTrustedApprovalCaller(logos::currentCaller())") != std::string::npos);
    // A public connection replaces the app's grants with one public account;
    // a private-access request (CK4) adds one private account, separately.
    LOGOS_ASSERT_TRUE(approve.find("provider_state_.replaceConnection(request->caller_key, account_id,\n"
                                   "              request->capabilities, context.wallet_scope, context.zone_id)") != std::string::npos);
    LOGOS_ASSERT_TRUE(approve.find("provider_state_.addPrivateAccess(request->caller_key, account_id,") != std::string::npos);
    LOGOS_ASSERT_TRUE(approve.find("account->account_kind != wanted_kind") != std::string::npos);
    LOGOS_ASSERT_TRUE(approve.find("? field::AccountKind::Private\n                                            : field::AccountKind::Public") != std::string::npos);
    // Balance reads need an explicit balance grant bound to the verified zone
    // of this wallet; there is no zone-less (legacy) fallback.
    LOGOS_ASSERT_TRUE(balance.find("field::Capability::AccountBalanceRead,\n        activeWalletScope(),\n        providerGrantZone())") != std::string::npos);
    LOGOS_ASSERT_TRUE(balance.find("activeWalletScope());") == std::string::npos);
    LOGOS_ASSERT_TRUE(balance.find("AccountIdentityRead") == std::string::npos);
    // Program call proposals need the program-proposal scope, bound to the
    // verified zone, and the app's expected zone must match it.
    LOGOS_ASSERT_TRUE(program_call.find("field::Capability::PublicProgramPropose, scope, zone") != std::string::npos);
    LOGOS_ASSERT_TRUE(program_call.find("expected_zone != zone") != std::string::npos);
    // App-neutral: Field Core names no app program in the proposal path, and
    // never reviews a trusted token deployment as an opaque call.
    LOGOS_ASSERT_TRUE(program_call.find("kTestimonial") == std::string::npos);
    LOGOS_ASSERT_TRUE(program_call.find("program_handled_by_wallet") != std::string::npos);
}

// The Testimonial app is installed as `testimonial`. A grant held by the
// sandbox `testimonial_demo` module never authorizes it: grants are keyed by
// the caller's module identity, and nothing migrates them. The renamed app
// needs its own connection, reviewed and approved in Field.
LOGOS_TEST(renamed_testimonial_app_does_not_inherit_the_demo_grant)
{
    Fixture fixture;
    ProviderState state;
    state.initialize(fixture.path);
    LOGOS_ASSERT_TRUE(state.ready());
    const auto demo = key("testimonial_demo");
    const auto app = key("testimonial");
    LOGOS_ASSERT_TRUE(demo != app);
    LOGOS_ASSERT_TRUE(state.replaceConnection(demo, kAccount1, kTestimonial, kWalletA, kZone1));

    logos::LogosCaller caller;
    caller.kind = logos::CallerKind::Module;
    caller.name = "testimonial";
    for (const auto capability : kTestimonial) {
        LOGOS_ASSERT_FALSE(state.permissions().allows(app, kAccount1, capability, kWalletA, kZone1));
        LOGOS_ASSERT_FALSE(authorizedGrant(caller, state.permissions(), kAccount1, capability,
                                           kWalletA, kZone1).has_value());
    }
    LOGOS_ASSERT_TRUE(authorizedGrants(caller, state.permissions(), Capability::AccountIdentityRead,
                                       kWalletA, kZone1).empty());
    // The renamed app is listed only after its own approval.
    LOGOS_ASSERT_EQ(connectedApps(state.permissions(), context(kWalletA, kZone1)).size(), std::size_t(1));
    LOGOS_ASSERT_TRUE(state.replaceConnection(app, kAccount1, kTestimonial, kWalletA, kZone1));
    caller.name = "testimonial";
    LOGOS_ASSERT_TRUE(authorizedGrant(caller, state.permissions(), kAccount1,
                                      Capability::PublicProgramPropose, kWalletA, kZone1).has_value());
    // Field Core names no Testimonial module: any app may ask, none is preferred.
    LOGOS_ASSERT_TRUE(kModuleSource.find("\"testimonial_demo\"") == std::string::npos);
    LOGOS_ASSERT_TRUE(kModuleSource.find("\"testimonial\"") == std::string::npos);
}

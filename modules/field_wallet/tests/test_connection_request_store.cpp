#include <logos_test.h>
#include <set>
#include <vector>

#include "connection_request_store.h"

using namespace field;

namespace {

ConnectionRequest makeRequest()
{
    return {
        std::string(32, 'a'),
        "module|5:app_a|0:",
        "app_a",
        "",
        {"wallet-a", "zone-a", 1},
        {Capability::AccountIdentityRead},
        ConnectionStatus::Pending
    };
}

} // namespace

LOGOS_TEST(connection_request_isolates_callers)
{
    ConnectionRequestStore store;
    const auto request = makeRequest();

    LOGOS_ASSERT_TRUE(store.create(request));

    LOGOS_ASSERT_TRUE(
        store.statusForCaller(
            request.id, request.caller_key,
            request.context).has_value());

    LOGOS_ASSERT_FALSE(
        store.statusForCaller(
            request.id, "other-app",
            request.context).has_value());
}

LOGOS_TEST(connection_request_binds_wallet_zone_generation)
{
    ConnectionRequestStore store;
    const auto request = makeRequest();

    LOGOS_ASSERT_TRUE(store.create(request));

    for (const auto& context : {
        ConnectionContext{"wallet-b", "zone-a", 1},
        ConnectionContext{"wallet-a", "zone-b", 1},
        ConnectionContext{"wallet-a", "zone-a", 2}
    }) {
        LOGOS_ASSERT_FALSE(
            store.pending(request.id, context).has_value());

        LOGOS_ASSERT_FALSE(
            store.finish(request.id, context,
                         ConnectionStatus::Approved));

        LOGOS_ASSERT_FALSE(
            store.statusForCaller(
                request.id, request.caller_key,
                context).has_value());
    }
}

LOGOS_TEST(connection_request_cannot_expand_pending_consent)
{
    ConnectionRequestStore store;
    auto request = makeRequest();

    LOGOS_ASSERT_TRUE(store.create(request));

    auto expanded = request;
    expanded.id = std::string(32, 'b');
    expanded.capabilities.insert(Capability::TransactionPropose);

    LOGOS_ASSERT_FALSE(store.create(expanded));

    const auto original =
        store.pending(request.id, request.context);

    LOGOS_ASSERT_TRUE(original.has_value());

    LOGOS_ASSERT_FALSE(
        original->capabilities.contains(
            Capability::TransactionPropose));
}

LOGOS_TEST(connection_request_terminal_state_is_immutable)
{
    ConnectionRequestStore store;
    const auto request = makeRequest();

    LOGOS_ASSERT_TRUE(store.create(request));

    LOGOS_ASSERT_TRUE(
        store.finish(request.id, request.context,
                     ConnectionStatus::Rejected));

    LOGOS_ASSERT_FALSE(
        store.finish(request.id, request.context,
                     ConnectionStatus::Approved));

    LOGOS_ASSERT_FALSE(
        store.pending(request.id, request.context).has_value());

    LOGOS_ASSERT_TRUE(
        store.statusForCaller(
            request.id, request.caller_key,
            request.context) == ConnectionStatus::Rejected);
}

LOGOS_TEST(connection_request_invalidates_old_session)
{
    ConnectionRequestStore store;
    const auto request = makeRequest();

    LOGOS_ASSERT_TRUE(store.create(request));

    store.invalidate();

    LOGOS_ASSERT_FALSE(
        store.pending(request.id, request.context).has_value());

    LOGOS_ASSERT_FALSE(
        store.finish(request.id, request.context,
                     ConnectionStatus::Approved));
}

LOGOS_TEST(connection_request_refuses_invalid_inputs)
{
    ConnectionRequestStore store;

    auto request = makeRequest();
    request.context.generation = 0;
    LOGOS_ASSERT_FALSE(store.create(request));

    request = makeRequest();
    request.id = std::string(32, '0');
    LOGOS_ASSERT_FALSE(store.create(request));

    request = makeRequest();
    request.capabilities.clear();
    LOGOS_ASSERT_FALSE(store.create(request));

    request = makeRequest();
    request.capabilities.insert(static_cast<Capability>(999));
    LOGOS_ASSERT_FALSE(store.create(request));

    request = makeRequest();
    request.status = ConnectionStatus::Approved;
    LOGOS_ASSERT_FALSE(store.create(request));
}

LOGOS_TEST(connection_request_bounds_pending_resources)
{
    ConnectionRequestStore store;

    constexpr char hex[] = "0123456789abcdef";

    for (std::size_t i = 0; i < store.capacity; ++i) {
        auto request = makeRequest();

        request.id[30] = hex[i / 16];
        request.id[31] = hex[i % 16];
        request.caller_key = "caller-" + std::to_string(i);

        LOGOS_ASSERT_TRUE(store.create(request));
    }

    auto extra = makeRequest();
    extra.id = std::string(32, 'f');

    LOGOS_ASSERT_FALSE(store.create(extra));

    const auto pending = store.pendingAll(extra.context);

    LOGOS_ASSERT_EQ(pending.size(), store.capacity);

    LOGOS_ASSERT_TRUE(
        store.finish(pending.front().id, extra.context,
                     ConnectionStatus::Rejected));

    LOGOS_ASSERT_TRUE(store.create(extra));

    LOGOS_ASSERT_EQ(store.size(), store.capacity);
}

LOGOS_TEST(connection_request_approval_requires_pending_state)
{
    ConnectionRequestStore store;
    const auto request = makeRequest();

    LOGOS_ASSERT_FALSE(
        store.finish(request.id, request.context,
                     ConnectionStatus::Approved));

    LOGOS_ASSERT_TRUE(store.create(request));

    LOGOS_ASSERT_TRUE(
        store.finish(request.id, request.context,
                     ConnectionStatus::Approved));

    LOGOS_ASSERT_FALSE(store.create(request));

    LOGOS_ASSERT_TRUE(
        store.statusForCaller(
            request.id, request.caller_key,
            request.context) == ConnectionStatus::Approved);
}

#include "provider_state.h"
#include <cstdlib>
#include <filesystem>

namespace {

struct ConnectionPermissionFixture {
    std::filesystem::path path;

    ConnectionPermissionFixture()
    {
        auto pattern =
            (std::filesystem::temp_directory_path() /
             "field-connection-XXXXXX").string();

        const char* result = ::mkdtemp(pattern.data());

        if (!result)
            throw std::runtime_error("temporary directory failed");

        path = result;
    }

    ~ConnectionPermissionFixture()
    {
        std::error_code ec;
        std::filesystem::remove_all(path, ec);
    }
};

const std::string kZ(64, 'a');

} // namespace

LOGOS_TEST(connection_permission_reapproval_drops_revoked_authority)
{
    PermissionStore store;

    LOGOS_ASSERT_TRUE(store.grantCapability(
        "app", "account", AccountKind::Public,
        Capability::TransactionPropose, "wallet"));

    LOGOS_ASSERT_TRUE(
        store.revoke("app", "account", "wallet"));

    LOGOS_ASSERT_TRUE(store.grantCapability(
        "app", "account", AccountKind::Public,
        Capability::AccountIdentityRead, "wallet"));

    LOGOS_ASSERT_FALSE(store.allows(
        "app", "account",
        Capability::TransactionPropose, "wallet"));

    LOGOS_ASSERT_TRUE(store.allows(
        "app", "account",
        Capability::AccountIdentityRead, "wallet"));
}

LOGOS_TEST(connection_permission_replacement_is_exact)
{
    PermissionStore store;

    LOGOS_ASSERT_TRUE(store.replaceCapabilities(
        "app", "account", AccountKind::Public,
        {Capability::AccountIdentityRead,
         Capability::TransactionPropose},
        "wallet", kZ));

    LOGOS_ASSERT_TRUE(store.replaceCapabilities(
        "app", "account", AccountKind::Public,
        {Capability::AccountIdentityRead},
        "wallet", kZ));

    LOGOS_ASSERT_FALSE(store.allows(
        "app", "account",
        Capability::TransactionPropose, "wallet", kZ));

    LOGOS_ASSERT_TRUE(store.allows(
        "app", "account",
        Capability::AccountIdentityRead, "wallet", kZ));
}

LOGOS_TEST(connection_permission_rejects_invalid_replacement)
{
    PermissionStore store;

    LOGOS_ASSERT_TRUE(store.replaceCapabilities(
        "app", "account", AccountKind::Public,
        {Capability::AccountIdentityRead}, "wallet", kZ));

    LOGOS_ASSERT_FALSE(store.replaceCapabilities(
        "app", "account", AccountKind::Private,
        {Capability::TransactionPropose}, "wallet", kZ));

    LOGOS_ASSERT_FALSE(store.replaceCapabilities(
        "app", "account", AccountKind::Public,
        {}, "wallet", kZ));

    LOGOS_ASSERT_FALSE(store.replaceCapabilities(
        "app", "account", AccountKind::Public,
        {static_cast<Capability>(999)}, "wallet", kZ));

    LOGOS_ASSERT_FALSE(store.replaceCapabilities(
        "app", "account", AccountKind::Public,
        {Capability::TransactionPropose}, "", kZ));

    // A grant with no verified zone is never created.
    LOGOS_ASSERT_FALSE(store.replaceCapabilities(
        "app", "other", AccountKind::Public,
        {Capability::AccountIdentityRead}, "wallet"));

    LOGOS_ASSERT_TRUE(store.allows(
        "app", "account",
        Capability::AccountIdentityRead, "wallet", kZ));

    LOGOS_ASSERT_FALSE(store.allows(
        "app", "account",
        Capability::TransactionPropose, "wallet", kZ));
}

LOGOS_TEST(connection_permission_set_survives_restart)
{
    ConnectionPermissionFixture fixture;

    ProviderState state;
    state.initialize(fixture.path);

    LOGOS_ASSERT_TRUE(state.replaceCapabilities(
        "app", "account", AccountKind::Public,
        {Capability::AccountIdentityRead,
         Capability::AccountBalanceRead},
        "wallet", kZ));

    ProviderState reopened;
    reopened.initialize(fixture.path);

    LOGOS_ASSERT_TRUE(reopened.ready());

    LOGOS_ASSERT_TRUE(reopened.permissions().allows(
        "app", "account",
        Capability::AccountIdentityRead, "wallet", kZ));

    LOGOS_ASSERT_TRUE(reopened.permissions().allows(
        "app", "account",
        Capability::AccountBalanceRead, "wallet", kZ));

    LOGOS_ASSERT_FALSE(reopened.permissions().allows(
        "app", "account",
        Capability::AccountBalanceRead, "other-wallet"));

    LOGOS_ASSERT_FALSE(reopened.permissions().allows(
        "other-app", "account",
        Capability::AccountBalanceRead, "wallet", kZ));
}

LOGOS_TEST(connection_permission_persistence_failure_closes_provider)
{
    ConnectionPermissionFixture fixture;

    ProviderState state;
    state.initialize(fixture.path);

    LOGOS_ASSERT_TRUE(state.replaceCapabilities(
        "app", "account", AccountKind::Public,
        {Capability::AccountIdentityRead}, "wallet", kZ));

    const auto target = fixture.path / "permissions.json";

    std::filesystem::remove(target);
    std::filesystem::create_directory(target);

    LOGOS_ASSERT_FALSE(state.replaceCapabilities(
        "app", "account", AccountKind::Public,
        {Capability::TransactionPropose}, "wallet", kZ));

    LOGOS_ASSERT_FALSE(state.ready());

    LOGOS_ASSERT_FALSE(state.permissions().allows(
        "app", "account",
        Capability::TransactionPropose, "wallet", kZ));
}

LOGOS_TEST(connection_request_generation_rejects_stale_creation)
{
    ConnectionRequestStore store;
    auto request = makeRequest();

    LOGOS_ASSERT_TRUE(store.create(request));

    const auto old_generation = store.generation();

    store.invalidate();

    LOGOS_ASSERT_TRUE(store.generation() != old_generation);

    LOGOS_ASSERT_FALSE(store.create(request));

    request.context.generation = store.generation();
    request.id = std::string(32, 'b');

    LOGOS_ASSERT_TRUE(store.create(request));
}

LOGOS_TEST(connection_request_ids_use_secure_entropy)
{
    const auto first = secureConnectionRequestId();
    const auto second = secureConnectionRequestId();

    LOGOS_ASSERT_TRUE(first.has_value());
    LOGOS_ASSERT_TRUE(second.has_value());

    LOGOS_ASSERT_TRUE(validConnectionRequestId(*first));
    LOGOS_ASSERT_TRUE(validConnectionRequestId(*second));
    LOGOS_ASSERT_TRUE(*first != *second);
}

#include "provider_access.h"

LOGOS_TEST(connection_permission_isolates_zones)
{
    PermissionStore store;

    const std::string a(64, 'a');
    const std::string b(64, 'b');

    LOGOS_ASSERT_TRUE(store.replaceCapabilities(
        "app", "account", AccountKind::Public,
        {Capability::AccountIdentityRead}, "wallet", a));

    LOGOS_ASSERT_TRUE(store.replaceCapabilities(
        "app", "account", AccountKind::Public,
        {Capability::TransactionPropose}, "wallet", b));

    LOGOS_ASSERT_TRUE(store.allows(
        "app", "account",
        Capability::AccountIdentityRead, "wallet", a));

    LOGOS_ASSERT_FALSE(store.allows(
        "app", "account",
        Capability::TransactionPropose, "wallet", a));

    LOGOS_ASSERT_FALSE(store.allows(
        "app", "account",
        Capability::AccountIdentityRead, "wallet", b));

    LOGOS_ASSERT_FALSE(store.allows(
        "app", "account",
        Capability::AccountIdentityRead, "wallet"));

    LOGOS_ASSERT_TRUE(store.revoke(
        "app", "account", "wallet", a));

    LOGOS_ASSERT_TRUE(store.allows(
        "app", "account",
        Capability::TransactionPropose, "wallet", b));
}

LOGOS_TEST(connection_permission_legacy_zone_is_not_inferred)
{
    PermissionStore store;

    logos::LogosCaller caller;
    caller.kind = logos::CallerKind::Module;
    caller.name = "app";

    const auto key = callerKey(caller);
    LOGOS_ASSERT_TRUE(key.has_value());

    LOGOS_ASSERT_TRUE(store.replaceCapabilities(
        *key, "account", AccountKind::Public,
        {Capability::AccountIdentityRead}, "wallet", kZ));

    auto legacy = permissionStoreToJson(store);
    legacy["schemaVersion"] = 2;
    legacy["grants"][0].erase("zoneId");

    const auto migrated = permissionStoreFromJson(legacy);

    LOGOS_ASSERT_TRUE(migrated.has_value());

    LOGOS_ASSERT_FALSE(authorizedGrant(
        caller, *migrated, "account",
        Capability::AccountIdentityRead,
        "wallet", std::string(64, 'a')).has_value());

    LOGOS_ASSERT_TRUE(authorizedGrants(
        caller, *migrated,
        Capability::AccountIdentityRead,
        "wallet", std::string(64, 'a')).empty());

    // Nor by naming no zone: zone-less access is never authorized.
    LOGOS_ASSERT_FALSE(authorizedGrant(caller, *migrated, "account",
        Capability::AccountIdentityRead, "wallet").has_value());
    LOGOS_ASSERT_TRUE(authorizedGrants(caller, *migrated,
        Capability::AccountIdentityRead, "wallet").empty());
}

LOGOS_TEST(connection_permission_rejects_invalid_zone)
{
    PermissionStore store;

    LOGOS_ASSERT_FALSE(store.replaceCapabilities(
        "app", "account", AccountKind::Public,
        {Capability::AccountIdentityRead},
        "wallet", "invalid-zone"));

    LOGOS_ASSERT_TRUE(store.replaceCapabilities(
        "app", "account", AccountKind::Public,
        {Capability::AccountIdentityRead},
        "wallet", std::string(64, 'a')));

    auto malformed = permissionStoreToJson(store);

    malformed["grants"][0]["zoneId"] = "invalid";

    LOGOS_ASSERT_FALSE(
        permissionStoreFromJson(malformed).has_value());

    malformed["grants"][0].erase("zoneId");

    LOGOS_ASSERT_FALSE(
        permissionStoreFromJson(malformed).has_value());
}

LOGOS_TEST(connection_permission_zone_revocation_survives_restart)
{
    ConnectionPermissionFixture fixture;
    const std::string a(64, 'a');
    const std::string b(64, 'b');

    ProviderState state;
    state.initialize(fixture.path);

    for (const auto& zone : {a, b}) {
        LOGOS_ASSERT_TRUE(state.replaceCapabilities(
            "app", "account", AccountKind::Public,
            {Capability::AccountIdentityRead}, "wallet", zone));
    }

    LOGOS_ASSERT_TRUE(state.revokePermission(
        "app", "account", "wallet", a));

    ProviderState restarted;
    restarted.initialize(fixture.path);

    LOGOS_ASSERT_TRUE(restarted.ready());

    LOGOS_ASSERT_FALSE(restarted.permissions().allows(
        "app", "account",
        Capability::AccountIdentityRead, "wallet", a));

    LOGOS_ASSERT_TRUE(restarted.permissions().allows(
        "app", "account",
        Capability::AccountIdentityRead, "wallet", b));
}

LOGOS_TEST(testimonial_connection_replaces_prior_accounts_durably)
{
    ConnectionPermissionFixture fixture;
    const std::string zone(64, 'a');
    const std::string first(64, 'b');
    const std::string second(64, 'c');
    ProviderState state;
    state.initialize(fixture.path);
    const std::set<Capability> testimonial{
        Capability::AccountIdentityRead, Capability::PublicProgramPropose};
    LOGOS_ASSERT_TRUE(state.replaceConnection(
        "app", first, testimonial, "wallet", zone));
    LOGOS_ASSERT_TRUE(state.replaceConnection(
        "app", second, testimonial, "wallet", zone));
    ProviderState restarted;
    restarted.initialize(fixture.path);
    LOGOS_ASSERT_TRUE(restarted.ready());
    LOGOS_ASSERT_FALSE(restarted.permissions().allows(
        "app", first, Capability::PublicProgramPropose, "wallet", zone));
    LOGOS_ASSERT_FALSE(restarted.permissions().allows(
        "app", first, Capability::AccountIdentityRead, "wallet", zone));
    LOGOS_ASSERT_TRUE(restarted.permissions().allows(
        "app", second, Capability::PublicProgramPropose, "wallet", zone));
    LOGOS_ASSERT_FALSE(restarted.permissions().allows(
        "app", second, Capability::PublicProgramPropose, "other-wallet", zone));
    LOGOS_ASSERT_FALSE(restarted.permissions().allows(
        "app", second, Capability::PublicProgramPropose, "wallet", std::string(64, 'd')));
}

LOGOS_TEST(connection_scopes_are_least_privilege_and_identity_based)
{
    using C = Capability;
    // Identity alone, or with balance and/or public program proposals.
    for (const auto& ok : std::vector<std::set<C>>{
             {C::AccountIdentityRead},
             {C::AccountIdentityRead, C::AccountBalanceRead},
             {C::AccountIdentityRead, C::PublicProgramPropose},
             {C::AccountIdentityRead, C::AccountBalanceRead, C::PublicProgramPropose},
             // Native transfer proposals: an explicit, separate scope. It
             // lets the app propose; the wallet reviews and executes.
             {C::AccountIdentityRead, C::TransactionPropose},
             {C::AccountIdentityRead, C::AccountBalanceRead, C::TransactionPropose}})
        LOGOS_ASSERT_TRUE(connectionCapabilitiesAllowed(ok));
    // Never without identity, never empty, never an unknown scope.
    for (const auto& bad : std::vector<std::set<C>>{
             {}, {C::AccountBalanceRead}, {C::PublicProgramPropose},
             {C::AccountBalanceRead, C::PublicProgramPropose},
             {C::TransactionPropose}, {C::AccountBalanceRead, C::TransactionPropose},
             {C::AccountIdentityRead, static_cast<C>(999)}})
        LOGOS_ASSERT_FALSE(connectionCapabilitiesAllowed(bad));
}

LOGOS_TEST(connection_grants_exactly_the_approved_scopes_and_survive_restart)
{
    ConnectionPermissionFixture fixture;
    const std::string zone(64, 'a'), other_zone(64, 'd');
    const std::string account(64, 'b');
    ProviderState state;
    state.initialize(fixture.path);
    // Identity only: no balance, no program proposals.
    LOGOS_ASSERT_TRUE(state.replaceConnection("app", account,
        {Capability::AccountIdentityRead}, "wallet", zone));
    LOGOS_ASSERT_TRUE(state.permissions().allows("app", account, Capability::AccountIdentityRead, "wallet", zone));
    LOGOS_ASSERT_FALSE(state.permissions().allows("app", account, Capability::AccountBalanceRead, "wallet", zone));
    LOGOS_ASSERT_FALSE(state.permissions().allows("app", account, Capability::PublicProgramPropose, "wallet", zone));
    // Re-approval with balance replaces the set; still no program proposals.
    LOGOS_ASSERT_TRUE(state.replaceConnection("app", account,
        {Capability::AccountIdentityRead, Capability::AccountBalanceRead}, "wallet", zone));
    ProviderState restarted;
    restarted.initialize(fixture.path);
    LOGOS_ASSERT_TRUE(restarted.ready());
    const auto& p = restarted.permissions();
    LOGOS_ASSERT_TRUE(p.allows("app", account, Capability::AccountBalanceRead, "wallet", zone));
    LOGOS_ASSERT_FALSE(p.allows("app", account, Capability::PublicProgramPropose, "wallet", zone));
    LOGOS_ASSERT_FALSE(p.allows("app", account, Capability::TransactionPropose, "wallet", zone));
    // Bound to this app, wallet and zone; never a legacy (zone-less) grant.
    LOGOS_ASSERT_FALSE(p.allows("other", account, Capability::AccountBalanceRead, "wallet", zone));
    LOGOS_ASSERT_FALSE(p.allows("app", account, Capability::AccountBalanceRead, "other-wallet", zone));
    LOGOS_ASSERT_FALSE(p.allows("app", account, Capability::AccountBalanceRead, "wallet", other_zone));
    LOGOS_ASSERT_FALSE(p.allows("app", account, Capability::AccountBalanceRead, "wallet", ""));
    // Revocation removes every scope of that grant.
    LOGOS_ASSERT_TRUE(restarted.revokePermission("app", account, "wallet", zone));
    LOGOS_ASSERT_FALSE(restarted.permissions().allows("app", account, Capability::AccountIdentityRead, "wallet", zone));
    LOGOS_ASSERT_FALSE(restarted.permissions().allows("app", account, Capability::AccountBalanceRead, "wallet", zone));
}

LOGOS_TEST(connection_refuses_scopes_outside_the_policy)
{
    ConnectionPermissionFixture fixture;
    const std::string zone(64, 'a'), account(64, 'b');
    ProviderState state;
    state.initialize(fixture.path);
    LOGOS_ASSERT_FALSE(state.replaceConnection("app", account, {Capability::AccountBalanceRead}, "wallet", zone));
    LOGOS_ASSERT_FALSE(state.replaceConnection("app", account,
        {Capability::TransactionPropose}, "wallet", zone));
    LOGOS_ASSERT_FALSE(state.replaceConnection("app", account, {}, "wallet", zone));
    LOGOS_ASSERT_FALSE(state.replaceConnection("app", account, {Capability::AccountIdentityRead}, "wallet", "zone"));
    LOGOS_ASSERT_TRUE(state.permissions().all().empty());
}

// One provider regression across restarts, through the module's own authorization helper:
// a legacy zone-less balance grant on disk is replaced by an approved zone-bound connection,
// a narrower reapproval removes balance, and approving another account removes the first
// account entirely. Nothing is merged with, or resurrected from, an earlier grant.
LOGOS_TEST(legacy_zoneless_balance_grant_is_replaced_narrowed_and_moved_across_restarts)
{
    using C = Capability;
    ConnectionPermissionFixture fixture;
    const std::string wallet = "/wallets/one/storage.json";
    const std::string zone(64, 'a');
    const std::string first(64, 'b'), second(64, 'c');
    logos::LogosCaller app;
    app.kind = logos::CallerKind::Module;
    app.name = "app_a";
    const std::string key = *callerKey(app);
    const auto can = [&](const ProviderState& s, const std::string& account, C capability,
                         const std::string& z) {
        return authorizedGrant(app, s.permissions(), account, capability, wallet, z).has_value();
    };
    const auto restart = [&] {
        auto s = std::make_unique<ProviderState>();
        s->initialize(fixture.path);
        LOGOS_ASSERT_TRUE(s->ready());
        return s;
    };

    // 0. An older build left a zone-less balance grant for this app in this wallet, plus an
    //    even older one without a wallet, and another app's zone-bound grant.
    {
        PermissionStore legacy;
        PermissionGrant zoneless;
        zoneless.caller_key = key;
        zoneless.account_id = first;
        zoneless.wallet_storage_path = wallet;
        zoneless.capabilities = {C::AccountIdentityRead, C::AccountBalanceRead};
        LOGOS_ASSERT_TRUE(legacy.put(zoneless));
        PermissionGrant walletless = zoneless;
        walletless.wallet_storage_path.clear();
        LOGOS_ASSERT_TRUE(legacy.put(walletless));
        PermissionGrant other;
        other.caller_key = "module|5:app_b|0:";
        other.account_id = first;
        other.wallet_storage_path = wallet;
        other.zone_id = zone;
        other.capabilities = {C::AccountIdentityRead, C::AccountBalanceRead};
        LOGOS_ASSERT_TRUE(legacy.put(other));
        PermissionRepository repository(fixture.path / "permissions.json");
        LOGOS_ASSERT_TRUE(repository.save(legacy));
    }
    auto state = restart();
    // A legacy grant never authorizes in a verified zone; no zone is inferred.
    LOGOS_ASSERT_FALSE(can(*state, first, C::AccountBalanceRead, zone));
    LOGOS_ASSERT_FALSE(can(*state, first, C::AccountIdentityRead, zone));
    LOGOS_ASSERT_FALSE(authorizedGrant(app, state->permissions(), first, C::AccountBalanceRead, "", "").has_value());

    // 1. The user approves identity + balance for the same account in this zone.
    LOGOS_ASSERT_TRUE(state->replaceConnection(key, first, {C::AccountIdentityRead, C::AccountBalanceRead}, wallet, zone));
    state = restart();
    LOGOS_ASSERT_TRUE(can(*state, first, C::AccountBalanceRead, zone));
    const auto replaced = state->permissions().find(key, first, wallet, "");
    LOGOS_ASSERT_TRUE(replaced.has_value() && replaced->revoked); // the legacy grant is replaced, not kept
    LOGOS_ASSERT_FALSE(replaced->allows(C::AccountBalanceRead));

    // 2. Narrower reapproval: identity only. Balance is gone and stays gone.
    LOGOS_ASSERT_TRUE(state->replaceConnection(key, first, {C::AccountIdentityRead}, wallet, zone));
    state = restart();
    LOGOS_ASSERT_TRUE(can(*state, first, C::AccountIdentityRead, zone));
    LOGOS_ASSERT_FALSE(can(*state, first, C::AccountBalanceRead, zone));

    // 3. The user approves another account (identity + balance). The first account loses
    //    every scope; neither the legacy balance nor the step-1 balance comes back.
    LOGOS_ASSERT_TRUE(state->replaceConnection(key, second, {C::AccountIdentityRead, C::AccountBalanceRead}, wallet, zone));
    state = restart();
    LOGOS_ASSERT_TRUE(can(*state, second, C::AccountIdentityRead, zone));
    LOGOS_ASSERT_TRUE(can(*state, second, C::AccountBalanceRead, zone));
    LOGOS_ASSERT_FALSE(can(*state, first, C::AccountIdentityRead, zone));
    LOGOS_ASSERT_FALSE(can(*state, first, C::AccountBalanceRead, zone));
    LOGOS_ASSERT_TRUE(state->permissions().find(key, first, wallet, zone)->revoked);
    LOGOS_ASSERT_TRUE(state->permissions().find(key, first, wallet, "")->revoked);
    // Bound to this wallet and zone only.
    LOGOS_ASSERT_FALSE(authorizedGrant(app, state->permissions(), second, C::AccountBalanceRead, wallet, std::string(64, 'd')).has_value());
    LOGOS_ASSERT_FALSE(authorizedGrant(app, state->permissions(), second, C::AccountBalanceRead, "/wallets/two/storage.json", zone).has_value());
    // Another app's grant is untouched by this app's approvals.
    logos::LogosCaller other_app;
    other_app.kind = logos::CallerKind::Module;
    other_app.name = "app_b";
    LOGOS_ASSERT_TRUE(authorizedGrant(other_app, state->permissions(), first, C::AccountBalanceRead, wallet, zone).has_value());
    // In this wallet, exactly one live grant for this app: the second account, identity + balance.
    std::size_t live = 0;
    for (const auto& g : state->permissions().all())
        if (g.caller_key == key && g.wallet_storage_path == wallet && !g.revoked) {
            ++live;
            LOGOS_ASSERT_EQ(g.account_id, second);
            LOGOS_ASSERT_TRUE((g.capabilities == std::set<C>{C::AccountIdentityRead, C::AccountBalanceRead}));
        }
    LOGOS_ASSERT_EQ(live, 1u);
    // The wallet-less legacy grant stays as stored but is never reachable: authorization
    // requires a wallet scope and an exact zone.
    LOGOS_ASSERT_FALSE(authorizedGrant(app, state->permissions(), first, C::AccountBalanceRead, "", "").has_value());
    LOGOS_ASSERT_FALSE(authorizedGrant(app, state->permissions(), first, C::AccountBalanceRead, "", zone).has_value());
}

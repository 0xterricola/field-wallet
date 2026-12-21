#include <logos_test.h>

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
        "wallet"));

    LOGOS_ASSERT_TRUE(store.replaceCapabilities(
        "app", "account", AccountKind::Public,
        {Capability::AccountIdentityRead},
        "wallet"));

    LOGOS_ASSERT_FALSE(store.allows(
        "app", "account",
        Capability::TransactionPropose, "wallet"));

    LOGOS_ASSERT_TRUE(store.allows(
        "app", "account",
        Capability::AccountIdentityRead, "wallet"));
}

LOGOS_TEST(connection_permission_rejects_invalid_replacement)
{
    PermissionStore store;

    LOGOS_ASSERT_TRUE(store.replaceCapabilities(
        "app", "account", AccountKind::Public,
        {Capability::AccountIdentityRead}, "wallet"));

    LOGOS_ASSERT_FALSE(store.replaceCapabilities(
        "app", "account", AccountKind::Private,
        {Capability::TransactionPropose}, "wallet"));

    LOGOS_ASSERT_FALSE(store.replaceCapabilities(
        "app", "account", AccountKind::Public,
        {}, "wallet"));

    LOGOS_ASSERT_FALSE(store.replaceCapabilities(
        "app", "account", AccountKind::Public,
        {static_cast<Capability>(999)}, "wallet"));

    LOGOS_ASSERT_FALSE(store.replaceCapabilities(
        "app", "account", AccountKind::Public,
        {Capability::TransactionPropose}, ""));

    LOGOS_ASSERT_TRUE(store.allows(
        "app", "account",
        Capability::AccountIdentityRead, "wallet"));

    LOGOS_ASSERT_FALSE(store.allows(
        "app", "account",
        Capability::TransactionPropose, "wallet"));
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
        "wallet"));

    ProviderState reopened;
    reopened.initialize(fixture.path);

    LOGOS_ASSERT_TRUE(reopened.ready());

    LOGOS_ASSERT_TRUE(reopened.permissions().allows(
        "app", "account",
        Capability::AccountIdentityRead, "wallet"));

    LOGOS_ASSERT_TRUE(reopened.permissions().allows(
        "app", "account",
        Capability::AccountBalanceRead, "wallet"));

    LOGOS_ASSERT_FALSE(reopened.permissions().allows(
        "app", "account",
        Capability::AccountBalanceRead, "other-wallet"));

    LOGOS_ASSERT_FALSE(reopened.permissions().allows(
        "other-app", "account",
        Capability::AccountBalanceRead, "wallet"));
}

LOGOS_TEST(connection_permission_persistence_failure_closes_provider)
{
    ConnectionPermissionFixture fixture;

    ProviderState state;
    state.initialize(fixture.path);

    LOGOS_ASSERT_TRUE(state.replaceCapabilities(
        "app", "account", AccountKind::Public,
        {Capability::AccountIdentityRead}, "wallet"));

    const auto target = fixture.path / "permissions.json";

    std::filesystem::remove(target);
    std::filesystem::create_directory(target);

    LOGOS_ASSERT_FALSE(state.replaceCapabilities(
        "app", "account", AccountKind::Public,
        {Capability::TransactionPropose}, "wallet"));

    LOGOS_ASSERT_FALSE(state.ready());

    LOGOS_ASSERT_FALSE(state.permissions().allows(
        "app", "account",
        Capability::TransactionPropose, "wallet"));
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
        {Capability::AccountIdentityRead}, "wallet"));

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
    LOGOS_ASSERT_TRUE(state.replaceTestimonialConnection(
        "app", first, "wallet", zone));
    LOGOS_ASSERT_TRUE(state.replaceTestimonialConnection(
        "app", second, "wallet", zone));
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

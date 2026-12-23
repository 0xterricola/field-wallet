#include <logos_test.h>

#include "provider_state.h"

#include <filesystem>
#include <fstream>
#include <string>

namespace {

std::filesystem::path stateTestDir(const std::string& name)
{
    const auto path =
        std::filesystem::temp_directory_path() /
        "field_wallet_state_tests" /
        name;

    std::error_code ec;
    std::filesystem::remove_all(path, ec);
    std::filesystem::create_directories(path);

    return path;
}

field::PermissionGrant stateTestGrant()
{
    field::PermissionGrant grant;
    grant.caller_key = "module|5:app_a|0:";
    grant.account_id = "account-a";
    grant.account_kind = field::AccountKind::Private;
    grant.wallet_storage_path = "w";
    grant.zone_id = std::string(64, 'a');
    grant.capabilities.insert(
        field::Capability::AccountBalanceRead);
    // CK4: a private grant needs its separate private-account approval.
    grant.capabilities.insert(field::Capability::PrivateAccountAccess);

    return grant;
}

} // namespace

LOGOS_TEST(provider_state_without_path_is_not_ready) {
    field::ProviderState state;

    state.initialize({});

    LOGOS_ASSERT_FALSE(state.ready());

    LOGOS_ASSERT_TRUE(
        state.status() ==
        field::ProviderStateStatus::Uninitialized);
}

LOGOS_TEST(provider_state_missing_store_starts_ready_and_empty) {
    field::ProviderState state;

    state.initialize(
        stateTestDir("missing-store"));

    LOGOS_ASSERT_TRUE(state.ready());

    LOGOS_ASSERT_EQ(
        state.permissions().size(),
        static_cast<std::size_t>(0));
}

LOGOS_TEST(provider_state_loads_existing_permissions) {
    const auto dir =
        stateTestDir("existing-store");

    field::PermissionStore store;

    LOGOS_ASSERT_TRUE(
        store.put(stateTestGrant()));

    field::PermissionRepository repository(
        dir / "permissions.json");

    LOGOS_ASSERT_TRUE(repository.save(store));

    field::ProviderState state;
    state.initialize(dir);

    LOGOS_ASSERT_TRUE(state.ready());

    LOGOS_ASSERT_TRUE(
        state.permissions().allows(
            "module|5:app_a|0:",
            "account-a",
            field::Capability::AccountBalanceRead, "w", std::string(64, 'a')));
}

LOGOS_TEST(provider_state_corrupt_store_fails_closed) {
    const auto dir =
        stateTestDir("corrupt-store");

    const auto path =
        dir / "permissions.json";

    {
        std::ofstream output(path);
        output << "{ corrupt json";
    }

    field::ProviderState state;
    state.initialize(dir);

    LOGOS_ASSERT_FALSE(state.ready());

    LOGOS_ASSERT_TRUE(
        state.status() ==
        field::ProviderStateStatus::InvalidStore);

    LOGOS_ASSERT_EQ(
        state.permissions().size(),
        static_cast<std::size_t>(0));

    LOGOS_ASSERT_FALSE(
        state.putPermission(
            stateTestGrant()));
}

LOGOS_TEST(provider_state_put_permission_persists_transactionally) {
    const auto dir =
        stateTestDir("transactional-put");

    field::ProviderState first;
    first.initialize(dir);

    LOGOS_ASSERT_TRUE(first.ready());

    LOGOS_ASSERT_TRUE(
        first.putPermission(
            stateTestGrant()));

    field::ProviderState second;
    second.initialize(dir);

    LOGOS_ASSERT_TRUE(second.ready());

    LOGOS_ASSERT_TRUE(
        second.permissions().allows(
            "module|5:app_a|0:",
            "account-a",
            field::Capability::AccountBalanceRead, "w", std::string(64, 'a')));
}

LOGOS_TEST(provider_state_revoke_permission_persists_transactionally) {
    const auto dir =
        stateTestDir("transactional-revoke");

    field::ProviderState first;
    first.initialize(dir);

    LOGOS_ASSERT_TRUE(
        first.putPermission(
            stateTestGrant()));

    LOGOS_ASSERT_TRUE(
        first.revokePermission(
            "module|5:app_a|0:",
            "account-a", "w", std::string(64, 'a')));

    field::ProviderState second;
    second.initialize(dir);

    LOGOS_ASSERT_TRUE(second.ready());

    LOGOS_ASSERT_FALSE(
        second.permissions().allows(
            "module|5:app_a|0:",
            "account-a",
            field::Capability::AccountBalanceRead, "w", std::string(64, 'a')));
}

LOGOS_TEST(provider_state_failed_persistence_does_not_change_memory) {
    const auto root =
        stateTestDir("failed-persistence");

    const auto dir =
        root / "state";

    std::filesystem::create_directories(dir);

    field::ProviderState state;
    state.initialize(dir);

    LOGOS_ASSERT_TRUE(state.ready());

    std::error_code ec;
    std::filesystem::remove_all(dir, ec);

    {
        std::ofstream blocker(dir);
        blocker << "not a directory";
    }

    LOGOS_ASSERT_FALSE(
        state.putPermission(
            stateTestGrant()));

    LOGOS_ASSERT_EQ(
        state.permissions().size(),
        static_cast<std::size_t>(0));
}

LOGOS_TEST(provider_state_connection_grant_rejects_kind_change) {
    const auto dir =
        stateTestDir("grant-kind-change");
    const std::string zone(64, 'a');

    field::ProviderState state;
    state.initialize(dir);

    LOGOS_ASSERT_TRUE(state.replaceCapabilities("module|5:app_a|0:", "account-a",
        field::AccountKind::Public, {field::Capability::AccountIdentityRead}, "w", zone));
    LOGOS_ASSERT_FALSE(state.replaceCapabilities("module|5:app_a|0:", "account-a",
        field::AccountKind::Private, {field::Capability::AccountBalanceRead}, "w", zone));
    LOGOS_ASSERT_TRUE(state.permissions().allows("module|5:app_a|0:", "account-a",
        field::Capability::AccountIdentityRead, "w", zone));
    LOGOS_ASSERT_FALSE(state.permissions().allows("module|5:app_a|0:", "account-a",
        field::Capability::AccountBalanceRead, "w", zone));
    // No zone, no grant.
    LOGOS_ASSERT_FALSE(state.replaceCapabilities("module|5:app_a|0:", "account-b",
        field::AccountKind::Public, {field::Capability::AccountIdentityRead}, "w"));
}

namespace {
// Writes a store holding one zone-less (legacy) grant and one zone-bound one.
void writeLegacyStore(const std::filesystem::path& dir)
{
    field::ProviderState seed;
    seed.initialize(dir);
    auto legacy = stateTestGrant();
    legacy.zone_id.clear();
    legacy.capabilities = {field::Capability::AccountIdentityRead,
        field::Capability::AccountBalanceRead, field::Capability::TransactionPropose};
    LOGOS_ASSERT_TRUE(seed.putPermission(legacy));
    LOGOS_ASSERT_TRUE(seed.replaceCapabilities("module|5:app_a|0:", "account-z",
        field::AccountKind::Public, {field::Capability::AccountIdentityRead}, "w",
        std::string(64, 'a')));
}
} // namespace

LOGOS_TEST(provider_state_quarantines_zoneless_grants_durably_on_open) {
    const auto dir = stateTestDir("quarantine-legacy");
    writeLegacyStore(dir);

    field::ProviderState state;
    state.initialize(dir);
    LOGOS_ASSERT_TRUE(state.ready());
    LOGOS_ASSERT_EQ(state.quarantinedLegacyGrants(), static_cast<std::size_t>(1));
    const auto legacy = state.permissions().find("module|5:app_a|0:", "account-a", "w");
    LOGOS_ASSERT_TRUE(legacy.has_value());
    LOGOS_ASSERT_TRUE(legacy->revoked);
    LOGOS_ASSERT_TRUE(legacy->capabilities.empty());
    // The zone-bound grant is untouched.
    LOGOS_ASSERT_TRUE(state.permissions().allows("module|5:app_a|0:", "account-z",
        field::Capability::AccountIdentityRead, "w", std::string(64, 'a')));

    // Restart: the quarantine was saved, nothing comes back, nothing to redo.
    field::ProviderState reopened;
    reopened.initialize(dir);
    LOGOS_ASSERT_TRUE(reopened.ready());
    LOGOS_ASSERT_EQ(reopened.quarantinedLegacyGrants(), static_cast<std::size_t>(0));
    const auto still = reopened.permissions().find("module|5:app_a|0:", "account-a", "w");
    LOGOS_ASSERT_TRUE(still.has_value() && still->revoked && still->capabilities.empty());

    // Reapproval is a new zone-bound connection grant; the legacy entry stays
    // revoked and never regains authority.
    LOGOS_ASSERT_TRUE(reopened.replaceConnection("module|5:app_a|0:", "account-a",
        {field::Capability::AccountIdentityRead}, "w", std::string(64, 'a')));
    LOGOS_ASSERT_TRUE(reopened.permissions().allows("module|5:app_a|0:", "account-a",
        field::Capability::AccountIdentityRead, "w", std::string(64, 'a')));
    LOGOS_ASSERT_FALSE(reopened.permissions().allows("module|5:app_a|0:", "account-a",
        field::Capability::AccountIdentityRead, "w"));
}

LOGOS_TEST(provider_state_unsaved_quarantine_keeps_provider_closed) {
    const auto dir = stateTestDir("quarantine-unsaved");
    writeLegacyStore(dir);
    std::filesystem::permissions(dir, std::filesystem::perms::owner_read |
        std::filesystem::perms::owner_exec);
    field::ProviderState state;
    state.initialize(dir);
    std::filesystem::permissions(dir, std::filesystem::perms::owner_all);
    if (state.ready()) {
        // Running with privileges that ignore directory permissions: the
        // write went through, so the quarantine must be durable.
        field::ProviderState reopened;
        reopened.initialize(dir);
        LOGOS_ASSERT_EQ(reopened.quarantinedLegacyGrants(), static_cast<std::size_t>(0));
        return;
    }
    LOGOS_ASSERT_TRUE(state.status() == field::ProviderStateStatus::IoError);
    LOGOS_ASSERT_EQ(state.permissions().size(), static_cast<std::size_t>(0));
}

LOGOS_TEST(provider_revocation_is_durable_across_restart) {
    const auto dir = stateTestDir("revocation-durable");
    {
        field::ProviderState state;
        state.initialize(dir);
        LOGOS_ASSERT_TRUE(state.putPermission(stateTestGrant()));
        const auto grant = stateTestGrant();
        LOGOS_ASSERT_TRUE(state.revokePermission(grant.caller_key, grant.account_id,
                                                 grant.wallet_storage_path, grant.zone_id));
    }
    // A crash leftover beside the store is never read.
    std::ofstream(dir / ".permissions.json.tmp-0123456789abcdef") << "{\"garbage\":";
    field::ProviderState restarted;
    restarted.initialize(dir);
    LOGOS_ASSERT_TRUE(restarted.ready());
    const auto grant = stateTestGrant();
    const auto found = restarted.permissions().find(
        grant.caller_key, grant.account_id, grant.wallet_storage_path, grant.zone_id);
    LOGOS_ASSERT_TRUE(found.has_value());
    LOGOS_ASSERT_TRUE(found->revoked);
    LOGOS_ASSERT_FALSE(found->allows(field::Capability::AccountBalanceRead));
}

LOGOS_TEST(provider_revocation_that_cannot_be_saved_fails_closed) {
    const auto dir = stateTestDir("revocation-unsaved");
    field::ProviderState state;
    state.initialize(dir);
    LOGOS_ASSERT_TRUE(state.putPermission(stateTestGrant()));

    // Make the store impossible to replace: a directory at its path.
    std::filesystem::remove(dir / "permissions.json");
    std::filesystem::create_directories(dir / "permissions.json");

    const auto grant = stateTestGrant();
    LOGOS_ASSERT_FALSE(state.revokePermission(grant.caller_key, grant.account_id,
                                              grant.wallet_storage_path, grant.zone_id));
    // The grant is not left usable: the whole provider state is closed.
    LOGOS_ASSERT_FALSE(state.ready());
    LOGOS_ASSERT_FALSE(state.putPermission(stateTestGrant()));
}

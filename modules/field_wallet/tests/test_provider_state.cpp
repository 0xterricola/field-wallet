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
    grant.capabilities.insert(
        field::Capability::AccountBalanceRead);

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
            field::Capability::AccountBalanceRead));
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
            field::Capability::AccountBalanceRead));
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
            "account-a"));

    field::ProviderState second;
    second.initialize(dir);

    LOGOS_ASSERT_TRUE(second.ready());

    LOGOS_ASSERT_FALSE(
        second.permissions().allows(
            "module|5:app_a|0:",
            "account-a",
            field::Capability::AccountBalanceRead));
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

LOGOS_TEST(provider_state_grant_capability_merges_and_persists) {
    const auto dir =
        stateTestDir("grant-capability-merge");

    field::ProviderState first;
    first.initialize(dir);

    LOGOS_ASSERT_TRUE(
        first.grantCapability(
            "module|5:app_a|0:",
            "account-a",
            field::AccountKind::Public,
            field::Capability::AccountIdentityRead));

    LOGOS_ASSERT_TRUE(
        first.grantCapability(
            "module|5:app_a|0:",
            "account-a",
            field::AccountKind::Public,
            field::Capability::AccountBalanceRead));

    field::ProviderState second;
    second.initialize(dir);

    LOGOS_ASSERT_TRUE(second.ready());

    LOGOS_ASSERT_TRUE(
        second.permissions().allows(
            "module|5:app_a|0:",
            "account-a",
            field::Capability::AccountIdentityRead));

    LOGOS_ASSERT_TRUE(
        second.permissions().allows(
            "module|5:app_a|0:",
            "account-a",
            field::Capability::AccountBalanceRead));
}

LOGOS_TEST(provider_state_grant_capability_rejects_kind_change) {
    const auto dir =
        stateTestDir("grant-kind-change");

    field::ProviderState state;
    state.initialize(dir);

    LOGOS_ASSERT_TRUE(
        state.grantCapability(
            "module|5:app_a|0:",
            "account-a",
            field::AccountKind::Public,
            field::Capability::AccountIdentityRead));

    LOGOS_ASSERT_FALSE(
        state.grantCapability(
            "module|5:app_a|0:",
            "account-a",
            field::AccountKind::Private,
            field::Capability::AccountBalanceRead));

    LOGOS_ASSERT_TRUE(
        state.permissions().allows(
            "module|5:app_a|0:",
            "account-a",
            field::Capability::AccountIdentityRead));

    LOGOS_ASSERT_FALSE(
        state.permissions().allows(
            "module|5:app_a|0:",
            "account-a",
            field::Capability::AccountBalanceRead));
}

LOGOS_TEST(provider_revocation_is_durable_across_restart) {
    const auto dir = stateTestDir("revocation-durable");
    {
        field::ProviderState state;
        state.initialize(dir);
        LOGOS_ASSERT_TRUE(state.putPermission(stateTestGrant()));
        const auto grant = stateTestGrant();
        LOGOS_ASSERT_TRUE(state.revokePermission(grant.caller_key, grant.account_id,
                                                 grant.wallet_storage_path));
    }
    // A crash leftover beside the store is never read.
    std::ofstream(dir / ".permissions.json.tmp-0123456789abcdef") << "{\"garbage\":";
    field::ProviderState restarted;
    restarted.initialize(dir);
    LOGOS_ASSERT_TRUE(restarted.ready());
    const auto grant = stateTestGrant();
    const auto found = restarted.permissions().find(
        grant.caller_key, grant.account_id, grant.wallet_storage_path);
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
                                              grant.wallet_storage_path));
    // The grant is not left usable: the whole provider state is closed.
    LOGOS_ASSERT_FALSE(state.ready());
    LOGOS_ASSERT_FALSE(state.putPermission(stateTestGrant()));
}

#include <logos_test.h>

#include <optional>
#include <stdexcept>
#include <string>
#include <vector>

#include "account_persistence.h"

namespace {

struct FakeWallet {
    std::vector<std::string> live;
    std::vector<std::string> saved;
    std::vector<std::string> durable;
    bool save_succeeds = true;
    bool sync_succeeds = true;
    int creations = 0;

    std::optional<std::string> create(const std::string& kind)
    {
        const std::string id = kind + std::to_string(++creations);
        live.push_back(id);
        return id;
    }

    bool save()
    {
        if (!save_succeeds)
            return false;
        saved = live;
        return true;
    }

    bool sync()
    {
        if (!sync_succeeds)
            return false;
        durable = saved;
        return true;
    }

    std::vector<std::string> visible(const field::AccountPersistenceState& state) const
    {
        const auto read = state.read();
        return read.verified ? live : std::vector<std::string>{};
    }
};

field::AccountPersistenceState::CreateResult createAccount(
    field::AccountPersistenceState& state,
    FakeWallet& wallet,
    const std::string& kind)
{
    return state.createAndPersist(
        [&]() { return wallet.create(kind); },
        [&]() { return wallet.save(); },
        [&]() { return wallet.sync(); });
}

} // namespace

LOGOS_TEST(sequential_public_and_private_accounts_are_visible_only_after_durable_save)
{
    field::AccountPersistenceState state;
    FakeWallet wallet;

    const auto public_id = createAccount(state, wallet, "public");
    LOGOS_ASSERT_TRUE(public_id.status == field::AccountPersistenceState::Status::Verified);
    LOGOS_ASSERT_EQ(public_id.account_id, std::string("public1"));
    LOGOS_ASSERT_TRUE(wallet.durable == wallet.visible(state));

    const auto private_id = createAccount(state, wallet, "private");
    LOGOS_ASSERT_TRUE(private_id.status == field::AccountPersistenceState::Status::Verified);
    LOGOS_ASSERT_EQ(private_id.account_id, std::string("private2"));
    LOGOS_ASSERT_TRUE(wallet.durable == wallet.visible(state));
    LOGOS_ASSERT_EQ(wallet.durable.size(), std::size_t(2));
}

LOGOS_TEST(failed_save_hides_unpersisted_accounts_and_latches_until_restart)
{
    for (const std::string kind : {"public", "private"}) {
        field::AccountPersistenceState state;
        FakeWallet wallet;
        LOGOS_ASSERT_TRUE(createAccount(state, wallet, "public").status ==
                          field::AccountPersistenceState::Status::Verified);
        wallet.save_succeeds = false;

        const auto failed = createAccount(state, wallet, kind);
        LOGOS_ASSERT_TRUE(failed.status == field::AccountPersistenceState::Status::Unverified);
        LOGOS_ASSERT_TRUE(failed.account_id.empty());
        LOGOS_ASSERT_TRUE(state.status() == field::AccountPersistenceState::Status::Unverified);
        LOGOS_ASSERT_EQ(wallet.live.size(), std::size_t(2));
        LOGOS_ASSERT_EQ(wallet.durable.size(), std::size_t(1));
        LOGOS_ASSERT_TRUE(wallet.visible(state).empty());

        wallet.save_succeeds = true;
        LOGOS_ASSERT_TRUE(createAccount(state, wallet, kind).status ==
                          field::AccountPersistenceState::Status::Unverified);
        LOGOS_ASSERT_EQ(wallet.creations, 2);
    }
}

LOGOS_TEST(failed_directory_sync_hides_account_even_after_lez_save_succeeds)
{
    field::AccountPersistenceState state;
    FakeWallet wallet;
    wallet.sync_succeeds = false;
    LOGOS_ASSERT_TRUE(createAccount(state, wallet, "private").status ==
                      field::AccountPersistenceState::Status::Unverified);
    LOGOS_ASSERT_EQ(wallet.saved.size(), std::size_t(1));
    LOGOS_ASSERT_TRUE(wallet.durable.empty());
    LOGOS_ASSERT_TRUE(wallet.visible(state).empty());
    LOGOS_ASSERT_TRUE(state.status() == field::AccountPersistenceState::Status::Unverified);
}

LOGOS_TEST(uncertain_create_result_hides_mutated_live_inventory)
{
    field::AccountPersistenceState state;
    FakeWallet wallet;
    const auto result = state.createAndPersist(
        [&]() -> std::optional<std::string> {
            wallet.live.push_back("created-before-transport-error");
            return std::nullopt;
        },
        [&]() { return wallet.save(); },
        [&]() { return wallet.sync(); });
    LOGOS_ASSERT_TRUE(result.status == field::AccountPersistenceState::Status::Unverified);
    LOGOS_ASSERT_TRUE(result.account_id.empty());
    LOGOS_ASSERT_TRUE(wallet.visible(state).empty());
    LOGOS_ASSERT_TRUE(wallet.saved.empty());
}

LOGOS_TEST(save_exception_hides_mutated_live_inventory)
{
    field::AccountPersistenceState state;
    FakeWallet wallet;
    const auto result = state.createAndPersist(
        [&]() { return wallet.create("public"); },
        [&]() -> bool { throw std::runtime_error("transport lost"); },
        [&]() { return wallet.sync(); });
    LOGOS_ASSERT_TRUE(result.status == field::AccountPersistenceState::Status::Unverified);
    LOGOS_ASSERT_TRUE(result.account_id.empty());
    LOGOS_ASSERT_TRUE(state.status() == field::AccountPersistenceState::Status::Unverified);
    LOGOS_ASSERT_TRUE(wallet.visible(state).empty());
}

LOGOS_TEST(active_inventory_reader_defers_creation_without_mutating_wallet)
{
    field::AccountPersistenceState state;
    FakeWallet wallet;
    {
        const auto read = state.read();
        LOGOS_ASSERT_TRUE(read.verified);
        const auto deferred = createAccount(state, wallet, "public");
        LOGOS_ASSERT_TRUE(deferred.status == field::AccountPersistenceState::Status::Busy);
        LOGOS_ASSERT_TRUE(deferred.account_id.empty());
        LOGOS_ASSERT_TRUE(wallet.live.empty());
    }
    LOGOS_ASSERT_TRUE(createAccount(state, wallet, "public").status ==
                      field::AccountPersistenceState::Status::Verified);
}

LOGOS_TEST(nested_calls_during_account_save_return_busy_without_deadlock)
{
    field::AccountPersistenceState state;
    FakeWallet wallet;
    const auto outer = state.createAndPersist(
        [&]() {
            const auto nested_read = state.read();
            LOGOS_ASSERT_TRUE(nested_read.status == field::AccountPersistenceState::Status::Busy);
            const auto nested_create = createAccount(state, wallet, "private");
            LOGOS_ASSERT_TRUE(nested_create.status == field::AccountPersistenceState::Status::Busy);
            LOGOS_ASSERT_TRUE(wallet.live.empty());
            return wallet.create("public");
        },
        [&]() { return wallet.save(); },
        [&]() { return wallet.sync(); });
    LOGOS_ASSERT_TRUE(outer.status == field::AccountPersistenceState::Status::Verified);
    LOGOS_ASSERT_EQ(outer.account_id, std::string("public1"));
    LOGOS_ASSERT_EQ(wallet.live.size(), std::size_t(1));
}

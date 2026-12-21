// Wallet discovery and creation destinations (PR #7 storage work, ported):
// disposable folders only, never a real wallet.
#include <logos_test.h>

#include <atomic>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <map>
#include <string>

#include <unistd.h>

#include "durable_file.h"
#include "recovery_backup.h"
#include "wallet_discovery.h"

namespace {

namespace fs = std::filesystem;

struct Profile {
    fs::path root;     // a disposable wallet home
    std::string config, storage;
    Profile()
    {
        static std::atomic<int> counter{0};
        root = fs::temp_directory_path() /
            ("field-discovery-" + std::to_string(::getpid()) + "-" + std::to_string(counter++));
        fs::remove_all(root);
        fs::create_directories(root);
        root = fs::canonical(root);
        config = (root / "wallet_config.json").string();
        storage = (root / "storage.json").string();
    }
    ~Profile() { std::error_code ec; fs::remove_all(root, ec); }
    void put(const fs::path& path, const std::string& text) const
    {
        std::ofstream(path, std::ios::binary) << text;
    }
    std::string state() const { return field::sharedWalletState(config, storage); }
    // Every entry under the profile with its contents (symlinks by target).
    std::map<std::string, std::string> snapshot() const
    {
        std::map<std::string, std::string> out;
        for (auto it = fs::recursive_directory_iterator(root); it != fs::recursive_directory_iterator(); ++it) {
            const auto rel = fs::relative(it->path(), root).string();
            if (it->is_symlink())
                out[rel] = "-> " + fs::read_symlink(it->path()).string();
            else if (it->is_regular_file()) {
                std::ifstream in(it->path(), std::ios::binary);
                out[rel] = std::string(std::istreambuf_iterator<char>(in), {});
            } else
                out[rel] = "<dir>";
        }
        return out;
    }
};

} // namespace

LOGOS_TEST(fresh_profile_has_no_shared_wallet)
{
    Profile p;
    LOGOS_ASSERT_EQ(p.state(), std::string("absent"));
    LOGOS_ASSERT_TRUE(p.snapshot().empty());     // discovery wrote nothing
}

LOGOS_TEST(existing_profile_wallet_is_available)
{
    Profile p;
    p.put(p.config, "{\"sequencer\":{}}");
    p.put(p.storage, "{\"vault\":\"opaque\"}");
    const auto before = p.snapshot();
    LOGOS_ASSERT_EQ(p.state(), std::string("available"));
    LOGOS_ASSERT_TRUE(p.snapshot() == before);
}

LOGOS_TEST(partial_wallets_are_incomplete_never_absent)
{
    {
        Profile p;
        p.put(p.config, "{}");
        LOGOS_ASSERT_EQ(p.state(), std::string("incomplete"));
    }
    {
        Profile p;
        p.put(p.storage, "{}");
        LOGOS_ASSERT_EQ(p.state(), std::string("incomplete"));
    }
    {
        Profile p;   // LEZ's spent-nullifier cache alone is still wallet data
        p.put(p.root / "storage.nullifiers", std::string(4, '\0'));
        LOGOS_ASSERT_EQ(p.state(), std::string("incomplete"));
    }
    {
        Profile p;   // an interrupted creation leaves the recovery marker
        p.put(field::recoveryMarkerPath(p.storage), "pending\n");
        LOGOS_ASSERT_EQ(p.state(), std::string("incomplete"));
    }
}

LOGOS_TEST(symlinked_or_odd_wallet_entries_are_errors_and_never_followed)
{
    {
        Profile p;
        const auto elsewhere = p.root.parent_path() / (p.root.filename().string() + "-real");
        std::ofstream(elsewhere) << "{}";
        p.put(p.config, "{}");
        fs::create_symlink(elsewhere, p.storage);
        LOGOS_ASSERT_EQ(p.state(), std::string("error"));
        fs::remove(elsewhere);
    }
    {
        Profile p;   // dangling: following it would look "absent"
        fs::create_symlink(p.root / "missing.json", p.storage);
        LOGOS_ASSERT_EQ(p.state(), std::string("error"));
        LOGOS_ASSERT_FALSE(fs::exists(p.root / "missing.json"));
    }
    {
        Profile p;
        fs::create_directory(p.config);
        LOGOS_ASSERT_EQ(p.state(), std::string("error"));
    }
    {
        Profile p;
        fs::create_symlink(p.root / "x", p.root / "storage.nullifiers");
        LOGOS_ASSERT_EQ(p.state(), std::string("error"));
    }
    LOGOS_ASSERT_TRUE(field::walletEntryState("/nonexistent-field-test/x") ==
                      field::WalletEntryState::Absent);
}

LOGOS_TEST(creating_over_an_existing_wallet_changes_nothing)
{
    // Every layout a creation must refuse: the exclusive create leaves the
    // existing entries byte-identical (and follows no symlink).
    for (int layout = 0; layout < 4; ++layout) {
        Profile p;
        p.put(p.storage, "{\"vault\":\"keep\"}");
        if (layout == 1)
            p.put(p.config, "{\"zone_id\":\"keep\"}");
        if (layout == 2)
            fs::create_symlink(p.root / "absent-target", p.config);
        if (layout == 3)
            fs::create_directory(p.config);
        const auto before = p.snapshot();
        LOGOS_ASSERT_TRUE(p.state() != "absent");
        if (layout != 0) {
            LOGOS_ASSERT_FALSE(field::createFileDurablyUnder(p.root, p.config, "{\"new\":true}"));
        }
        LOGOS_ASSERT_FALSE(field::createFileDurablyUnder(p.root, p.storage, "replacement"));
        LOGOS_ASSERT_FALSE(field::createDirectoryExclusivelyUnder(p.root, p.root));
        LOGOS_ASSERT_TRUE(p.snapshot() == before);
        LOGOS_ASSERT_FALSE(fs::exists(p.root / "absent-target"));
    }
}

LOGOS_TEST(a_named_wallet_folder_is_reserved_once)
{
    Profile p;
    const auto folder = p.root / "wallets" / "alpha";
    LOGOS_ASSERT_TRUE(field::createDirectoryExclusivelyUnder(p.root, folder));
    std::ofstream(folder / "storage.json") << "first";
    LOGOS_ASSERT_FALSE(field::createDirectoryExclusivelyUnder(p.root, folder));
    std::ifstream in(folder / "storage.json");
    LOGOS_ASSERT_EQ(std::string(std::istreambuf_iterator<char>(in), {}), std::string("first"));
}

#include <logos_test.h>

#include <atomic>
#include <filesystem>
#include <fstream>
#include <string>

#include <unistd.h>

#include "recovery_backup.h"

namespace {

namespace fs = std::filesystem;

struct Wallets {
    fs::path root;
    std::string default_storage;
    std::string named_storage;

    Wallets()
    {
        static std::atomic<int> counter{0};
        const fs::path raw = fs::temp_directory_path() /
               ("field-recovery-" + std::to_string(::getpid()) + "-" + std::to_string(counter++));
        fs::remove_all(raw);
        fs::create_directories(raw / "wallet" / "wallets" / "named");
        root = fs::canonical(raw);
        default_storage = (root / "wallet" / "storage.json").string();
        named_storage = (root / "wallet" / "wallets" / "named" / "storage.json").string();
        std::ofstream(default_storage) << "{}";
        std::ofstream(named_storage) << "{}";
    }
    ~Wallets()
    {
        std::error_code ignored;
        fs::remove_all(root, ignored);
    }
};

} // namespace

LOGOS_TEST(recovery_marker_is_scoped_to_its_own_wallet)
{
    Wallets w;
    LOGOS_ASSERT_TRUE(field::writeRecoveryMarker(w.root, w.named_storage));
    LOGOS_ASSERT_TRUE(field::recoveryBackupPendingAt(w.named_storage));
    LOGOS_ASSERT_FALSE(field::recoveryBackupPendingAt(w.default_storage));

    bool removed = false;
    LOGOS_ASSERT_TRUE(field::clearRecoveryMarker(w.root, w.default_storage, removed));
    LOGOS_ASSERT_FALSE(removed);
    // Confirming another wallet never clears this one.
    LOGOS_ASSERT_TRUE(field::recoveryBackupPendingAt(w.named_storage));
}

LOGOS_TEST(recovery_confirmation_after_restart_targets_the_chosen_wallet)
{
    Wallets w;
    LOGOS_ASSERT_TRUE(field::writeRecoveryMarker(w.root, w.named_storage));
    const std::vector<std::string> managed = {w.default_storage, w.named_storage};

    // After a restart no wallet is open: an unnamed confirmation is refused
    // rather than redirected to the default wallet.
    LOGOS_ASSERT_EQ(field::resolveRecoveryConfirmTarget("", false, "", managed).code,
                    std::string("wallet_required"));

    // The user picks the named wallet explicitly.
    const auto target = field::resolveRecoveryConfirmTarget(w.named_storage, false, "", managed);
    LOGOS_ASSERT_EQ(target.code, std::string(""));
    LOGOS_ASSERT_EQ(target.storage, w.named_storage);
    bool removed = false;
    LOGOS_ASSERT_TRUE(field::clearRecoveryMarker(w.root, target.storage, removed));
    LOGOS_ASSERT_TRUE(removed);
    LOGOS_ASSERT_FALSE(field::recoveryBackupPendingAt(w.named_storage));
}

LOGOS_TEST(recovery_confirmation_follows_the_live_wallet_after_switching)
{
    Wallets w;
    LOGOS_ASSERT_TRUE(field::writeRecoveryMarker(w.root, w.default_storage));
    LOGOS_ASSERT_TRUE(field::writeRecoveryMarker(w.root, w.named_storage));
    const std::vector<std::string> managed = {w.default_storage, w.named_storage};

    // The named wallet is live: an unnamed confirmation applies to it only.
    const auto live = field::resolveRecoveryConfirmTarget("", true, w.named_storage, managed);
    LOGOS_ASSERT_EQ(live.storage, w.named_storage);
    bool removed = false;
    LOGOS_ASSERT_TRUE(field::clearRecoveryMarker(w.root, live.storage, removed));
    LOGOS_ASSERT_TRUE(field::recoveryBackupPendingAt(w.default_storage));
}

LOGOS_TEST(recovery_confirmation_refuses_unmanaged_paths_and_odd_markers)
{
    Wallets w;
    const std::vector<std::string> managed = {w.default_storage, w.named_storage};
    LOGOS_ASSERT_EQ(field::resolveRecoveryConfirmTarget(
                        (w.root / "elsewhere" / "storage.json").string(), false, "", managed).code,
                    std::string("wallet_not_managed"));

    // A symlink or directory at the marker path still counts as pending and
    // is never removed by confirmation.
    const fs::path outside = w.root / "outside-sentinel";
    std::ofstream(outside) << "keep";
    fs::create_symlink(outside, field::recoveryMarkerPath(w.named_storage));
    LOGOS_ASSERT_TRUE(field::recoveryBackupPendingAt(w.named_storage));
    bool removed = false;
    LOGOS_ASSERT_FALSE(field::clearRecoveryMarker(w.root, w.named_storage, removed));
    LOGOS_ASSERT_TRUE(fs::exists(outside));
}

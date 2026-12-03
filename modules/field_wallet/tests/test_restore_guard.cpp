#include <logos_test.h>

#include <atomic>
#include <filesystem>
#include <fstream>
#include <string>

#include <unistd.h>

#include "restore_guard.h"

namespace {

namespace fs = std::filesystem;

const std::string kModuleSource =
#include "fw_module_source.inc"
    ;

struct RestoreSandbox {
    fs::path base;     // canonical
    fs::path anchor;   // the confined data folder
    fs::path wallets;  // anchor/wallets
    fs::path outside;  // never touched
    RestoreSandbox()
    {
        static std::atomic<int> counter{0};
        const fs::path raw = fs::temp_directory_path() /
            ("field-restore-" + std::to_string(::getpid()) + "-" + std::to_string(counter++));
        fs::remove_all(raw);
        fs::create_directories(raw / "anchor" / "wallets");
        fs::create_directories(raw / "outside");
        base = fs::canonical(raw);
        anchor = base / "anchor";
        wallets = anchor / "wallets";
        outside = base / "outside";
    }
    ~RestoreSandbox()
    {
        std::error_code ignored;
        fs::remove_all(base, ignored);
    }
    fs::path wallet(const std::string& name, bool marked) const
    {
        const fs::path folder = wallets / name;
        fs::create_directories(folder);
        std::ofstream(folder / "config.json") << "{}";
        std::ofstream(folder / "storage.json") << "{\"encrypted\":true}";
        std::ofstream(folder / "storage.nullifiers") << "n";
        if (marked)
            std::ofstream(folder / field::kRestorePendingFile) << "restoring\n";
        return folder;
    }
};

std::string body(const std::string& method)
{
    const std::size_t start = kModuleSource.find("std::string FieldWalletModule::" + method + "(");
    if (start == std::string::npos)
        return {};
    const std::size_t end = kModuleSource.find("\nstd::string FieldWalletModule::", start + 1);
    return kModuleSource.substr(start, end - start);
}

} // namespace

LOGOS_TEST(restore_gate_refuses_concurrent_restores_and_latches_unfinished_outcomes)
{
    field::RestoreGate gate;
    LOGOS_ASSERT_TRUE(gate.status() == field::RestoreGate::Status::Idle);
    LOGOS_ASSERT_TRUE(gate.begin());
    LOGOS_ASSERT_TRUE(gate.status() == field::RestoreGate::Status::Running);
    LOGOS_ASSERT_FALSE(gate.begin());
    gate.abandonBeforeLez();
    LOGOS_ASSERT_TRUE(gate.status() == field::RestoreGate::Status::Idle);

    LOGOS_ASSERT_TRUE(gate.begin());
    gate.succeed();
    LOGOS_ASSERT_TRUE(gate.status() == field::RestoreGate::Status::Idle);

    LOGOS_ASSERT_TRUE(gate.begin());
    gate.markUnfinished();
    LOGOS_ASSERT_TRUE(gate.status() == field::RestoreGate::Status::Unfinished);
    // Latched until restart: nothing returns it to Idle.
    LOGOS_ASSERT_FALSE(gate.begin());
    gate.succeed();
    gate.abandonBeforeLez();
    LOGOS_ASSERT_TRUE(gate.status() == field::RestoreGate::Status::Unfinished);
}

LOGOS_TEST(restore_marker_blocks_its_wallet_and_fails_closed)
{
    RestoreSandbox box;
    const fs::path clean = box.wallet("clean", false);
    const fs::path marked = box.wallet("marked", true);
    LOGOS_ASSERT_FALSE(field::restorePendingAt((clean / "storage.json").string()));
    LOGOS_ASSERT_TRUE(field::restorePendingAt((marked / "storage.json").string()));

    // A symlink or directory at the marker path still blocks the wallet.
    const fs::path link = box.wallet("link", false);
    fs::create_symlink(box.outside / "nothing", link / field::kRestorePendingFile);
    LOGOS_ASSERT_TRUE(field::restorePendingAt((link / "storage.json").string()));
    const fs::path dir = box.wallet("dir", false);
    fs::create_directories(dir / field::kRestorePendingFile);
    LOGOS_ASSERT_TRUE(field::restorePendingAt((dir / "storage.json").string()));
}

LOGOS_TEST(sweep_removes_only_marked_wallet_folders)
{
    RestoreSandbox box;
    const fs::path keep = box.wallet("keep", false);
    box.wallet("unfinished", true);
    box.wallet("unfinished2", true);

    const auto result = field::sweepUnfinishedRestoresUnder(box.anchor, box.wallets);
    LOGOS_ASSERT_TRUE(result.ok);
    LOGOS_ASSERT_EQ(result.removed.size(), std::size_t(2));
    LOGOS_ASSERT_FALSE(fs::exists(box.wallets / "unfinished"));
    LOGOS_ASSERT_FALSE(fs::exists(box.wallets / "unfinished2"));
    LOGOS_ASSERT_TRUE(fs::exists(keep / "config.json"));
    LOGOS_ASSERT_TRUE(fs::exists(keep / "storage.json"));
    LOGOS_ASSERT_TRUE(fs::exists(keep / "storage.nullifiers"));

    // Idempotent: nothing left to remove.
    const auto again = field::sweepUnfinishedRestoresUnder(box.anchor, box.wallets);
    LOGOS_ASSERT_TRUE(again.ok);
    LOGOS_ASSERT_TRUE(again.removed.empty());
}

LOGOS_TEST(sweep_never_follows_symlinks_or_acts_on_foreign_markers)
{
    RestoreSandbox box;
    // A wallet folder that is a symlink to an outside folder carrying a marker.
    fs::create_directories(box.outside / "victim");
    std::ofstream(box.outside / "victim" / "storage.json") << "keep";
    std::ofstream(box.outside / "victim" / field::kRestorePendingFile) << "restoring\n";
    fs::create_symlink(box.outside / "victim", box.wallets / "aliased");

    // A real wallet whose marker is a symlink, not a file Field wrote.
    const fs::path foreign = box.wallet("foreign", false);
    fs::create_symlink(box.outside / "nothing", foreign / field::kRestorePendingFile);

    const auto result = field::sweepUnfinishedRestoresUnder(box.anchor, box.wallets);
    LOGOS_ASSERT_FALSE(result.ok);  // the foreign marker is reported
    LOGOS_ASSERT_TRUE(result.removed.empty());
    LOGOS_ASSERT_TRUE(fs::exists(box.outside / "victim" / "storage.json"));
    LOGOS_ASSERT_TRUE(fs::exists(box.outside / "victim" / field::kRestorePendingFile));
    LOGOS_ASSERT_TRUE(fs::is_symlink(fs::symlink_status(box.wallets / "aliased")));
    LOGOS_ASSERT_TRUE(fs::exists(foreign / "storage.json"));
    LOGOS_ASSERT_TRUE(fs::exists(foreign / "config.json"));

    // A symlinked wallets root is refused outright.
    RestoreSandbox other;
    fs::remove_all(other.wallets);
    fs::create_symlink(box.outside, other.wallets);
    LOGOS_ASSERT_FALSE(field::sweepUnfinishedRestoresUnder(other.anchor, other.wallets).ok);
    LOGOS_ASSERT_TRUE(fs::exists(box.outside / "victim" / "storage.json"));
}

LOGOS_TEST(sweep_leaves_a_folder_marked_when_it_holds_anything_unexpected)
{
    RestoreSandbox box;
    const fs::path odd = box.wallet("odd", true);
    fs::create_directories(odd / "subfolder");
    std::ofstream(odd / "subfolder" / "data") << "x";

    const auto result = field::sweepUnfinishedRestoresUnder(box.anchor, box.wallets);
    LOGOS_ASSERT_FALSE(result.ok);
    // The regular files went, but the marker stays so the wallet stays blocked.
    LOGOS_ASSERT_TRUE(fs::exists(odd / field::kRestorePendingFile));
    LOGOS_ASSERT_TRUE(fs::exists(odd / "subfolder" / "data"));
    LOGOS_ASSERT_TRUE(field::restorePendingAt((odd / "storage.json").string()));

    // No wallets folder yet is fine.
    RestoreSandbox empty;
    fs::remove_all(empty.wallets);
    LOGOS_ASSERT_TRUE(field::sweepUnfinishedRestoresUnder(empty.anchor, empty.wallets).ok);
}

LOGOS_TEST(restore_marks_the_wallet_before_lez_and_never_cleans_up_after_it)
{
    const std::string restore = body("wallet_restore_named");
    LOGOS_ASSERT_FALSE(restore.empty());
    const auto gate = restore.find("restore_gate_.begin()");
    const auto marker = restore.find("field::restorePendingMarkerPath(paths.storage)");
    const auto create = restore.find("lez_core.create_new(");
    const auto lez_restore = restore.find("lez_core.restore_storage(");
    const auto save = restore.find("lez_core.save(");
    const auto unmark = restore.find("field::removeRegularFileUnder(marker->anchor, marker->target");
    const auto succeed = restore.find("restore_gate_.succeed()");
    LOGOS_ASSERT_TRUE(gate != std::string::npos && marker != std::string::npos &&
                      create != std::string::npos && lez_restore != std::string::npos &&
                      save != std::string::npos && unmark != std::string::npos &&
                      succeed != std::string::npos);
    LOGOS_ASSERT_TRUE(gate < marker && marker < create && create < lez_restore &&
                      lez_restore < save && save < unmark && unmark < succeed);
    // The long call uses Field's restore bound, not the two-minute default.
    LOGOS_ASSERT_TRUE(restore.find("field::kRestoreCallTimeoutMs", lez_restore) != std::string::npos);
    // Once LEZ has been called nothing is removed in this process.
    LOGOS_ASSERT_TRUE(restore.find("removeWallet", create) == std::string::npos);
    LOGOS_ASSERT_TRUE(restore.find("markUnfinished", create) != std::string::npos ||
                      restore.find("unfinished(", create) != std::string::npos);
    // Folders left by an earlier unfinished restore are swept before checking the name.
    const auto sweep = restore.find("sweepUnfinishedRestores(*default_paths)");
    const auto exists = restore.find("wallet_already_exists");
    LOGOS_ASSERT_TRUE(sweep != std::string::npos && exists != std::string::npos && sweep < exists);
}

LOGOS_TEST(unfinished_restores_are_never_listed_opened_or_switched_to)
{
    LOGOS_ASSERT_TRUE(body("wallet_list_saved").find("sweepUnfinishedRestores(*paths)") != std::string::npos);
    LOGOS_ASSERT_TRUE(body("wallet_open").find("field::restorePendingAt(storage_path)") != std::string::npos);
    LOGOS_ASSERT_TRUE(body("wallet_switch").find("field::restorePendingAt(storage_path)") != std::string::npos);
    const auto list = kModuleSource.find("listManagedWallets(\n    const WalletPaths& default_paths)");
    LOGOS_ASSERT_TRUE(list != std::string::npos);
    LOGOS_ASSERT_TRUE(kModuleSource.find("field::restorePendingAt(wallet_paths.storage)", list) != std::string::npos);
    const auto guard = kModuleSource.find("FieldWalletModule::refuseIfNotOperational(");
    LOGOS_ASSERT_TRUE(kModuleSource.find("restoreRefusal(op, restore_gate_.status())", guard) != std::string::npos);
}

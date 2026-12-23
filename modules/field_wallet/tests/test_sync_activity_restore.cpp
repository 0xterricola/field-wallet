// Final-correction regressions: private sync freshness (sync_freshness.h),
// explorer links (explorer_link.h) and the restore block batch
// (wallet_config_schema.h), plus source checks of how the module uses them.

#include <logos_test.h>

#include <atomic>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <string>

#include <unistd.h>

#include <nlohmann/json.hpp>

#include "explorer_link.h"
#include "restore_guard.h"
#include "sync_freshness.h"
#include "wallet_config_schema.h"

namespace {
namespace fs = std::filesystem;

const std::string kModuleSource =
#include "fw_module_source.inc"
    ;

struct Folder {
    fs::path path;
    Folder()
    {
        static std::atomic<int> n{0};
        const fs::path raw = fs::temp_directory_path() /
            ("field-syncfresh-" + std::to_string(::getpid()) + "-" + std::to_string(n++));
        fs::remove_all(raw);
        fs::create_directories(raw);
        path = fs::canonical(raw);
    }
    ~Folder() { std::error_code e; fs::remove_all(path, e); }
};

std::string body(const std::string& signature)
{
    const auto start = kModuleSource.find(signature);
    if (start == std::string::npos)
        return {};
    const auto end = kModuleSource.find("\nstd::string FieldWalletModule::", start + 1);
    return kModuleSource.substr(start, end - start);
}

const std::string kOfficialZone =
    "52a0e23142834d7fd34215a14622015982d3c0b2e5c0252a74addf9bb6671bcb";
const std::string kHash(64, 'a');
} // namespace

LOGOS_TEST(sync_freshness_success_and_failure_preserve_last_good_time)
{
    Folder dir;
    field::SyncFreshnessStore store;
    store.initialize(dir.path.string());
    const std::string w = "/w/one/storage.json";
    LOGOS_ASSERT_EQ(field::syncFreshnessState(store.read(w, kOfficialZone), 1000), std::string("never"));
    LOGOS_ASSERT(store.recordFailure(w, kOfficialZone, 1000, "chain_sync_failed"));
    LOGOS_ASSERT_EQ(field::syncFreshnessState(store.read(w, kOfficialZone), 1001), std::string("failed"));
    LOGOS_ASSERT(store.recordSuccess(w, kOfficialZone, 2000, 77));
    auto f = store.read(w, kOfficialZone);
    LOGOS_ASSERT_EQ(f.last_synced_ms, 2000);
    LOGOS_ASSERT_EQ(f.last_synced_block, 77);
    LOGOS_ASSERT_EQ(field::syncFreshnessState(f, 2500), std::string("synced"));
    // A later failure keeps the last good time and block.
    LOGOS_ASSERT(store.recordFailure(w, kOfficialZone, 3000, "sync_persistence_unverified"));
    f = store.read(w, kOfficialZone);
    LOGOS_ASSERT_EQ(f.last_synced_ms, 2000);
    LOGOS_ASSERT_EQ(f.last_synced_block, 77);
    LOGOS_ASSERT_EQ(field::syncFreshnessState(f, 3001), std::string("failed"));
    const auto j = field::syncFreshnessJson(f, 3001);
    LOGOS_ASSERT_EQ(j["lastSyncedMs"].get<int64_t>(), 2000);
    LOGOS_ASSERT_EQ(j["lastFailureCode"].get<std::string>(), std::string("sync_persistence_unverified"));
    // Old success without failure: stale, never fresh.
    LOGOS_ASSERT(store.recordSuccess(w, kOfficialZone, 4000, 80));
    LOGOS_ASSERT_EQ(field::syncFreshnessState(store.read(w, kOfficialZone),
                                              4000 + field::kSyncStaleAfterMs + 1),
                    std::string("stale"));
}

LOGOS_TEST(sync_freshness_is_per_wallet_and_zone_and_survives_restart)
{
    Folder dir;
    {
        field::SyncFreshnessStore store;
        store.initialize(dir.path.string());
        LOGOS_ASSERT(store.recordSuccess("/w/a", kOfficialZone, 10, 5));
    }
    field::SyncFreshnessStore reopened;
    reopened.initialize(dir.path.string());
    LOGOS_ASSERT_EQ(reopened.read("/w/a", kOfficialZone).last_synced_ms, 10);
    // Another wallet, or the same wallet on another zone: never synced.
    LOGOS_ASSERT_EQ(reopened.read("/w/b", kOfficialZone).last_synced_ms, 0);
    LOGOS_ASSERT_EQ(reopened.read("/w/a", std::string(64, 'b')).last_synced_ms, 0);
    // Unreadable file: never synced, never fresh.
    std::ofstream(dir.path / field::kSyncFreshnessFile) << "not json";
    LOGOS_ASSERT_EQ(field::syncFreshnessState(reopened.read("/w/a", kOfficialZone), 11),
                    std::string("never"));
    // Invalid inputs record nothing.
    LOGOS_ASSERT(!reopened.recordSuccess("", kOfficialZone, 10, 1));
    LOGOS_ASSERT(!reopened.recordSuccess("/w/a", kOfficialZone, 10, -1));
    field::SyncFreshnessStore uninitialized;
    LOGOS_ASSERT(!uninitialized.recordSuccess("/w/a", kOfficialZone, 10, 1));
}

LOGOS_TEST(module_records_freshness_only_for_a_verified_sync)
{
    const std::string run = body("std::string FieldWalletModule::wallet_sync(");
    LOGOS_ASSERT(!run.empty());
    const auto success = run.find("sync_freshness_.recordSuccess(");
    LOGOS_ASSERT(success != std::string::npos);
    // Success only after the tip sync, the verified save and the partial exit.
    LOGOS_ASSERT(run.find("syncWalletToChainTipInBatches(") < run.find("modules().lez_core.save("));
    LOGOS_ASSERT(run.find("syncSavedWalletStorage(") < success);
    const auto partial = run.find("\"sync_partial\"");
    LOGOS_ASSERT(partial != std::string::npos && partial < success);
    LOGOS_ASSERT(run.find("if (!at_tip) {") < partial);
    // The bounded mode comes only from wallet_auto_sync, which keeps the guard.
    const std::string autoSync = body("std::string FieldWalletModule::wallet_auto_sync(");
    LOGOS_ASSERT(autoSync.find("refuseIfNotOperational(\"wallet_auto_sync\")") != std::string::npos);
    LOGOS_ASSERT(autoSync.find("return wallet_sync(expected_storage_path);") != std::string::npos);
    // Serialized with fee review and execution; context checked.
    LOGOS_ASSERT(run.find("ExclusiveOperation exclusive(transaction_state_)") != std::string::npos);
    LOGOS_ASSERT(run.find("\"wallet_context_changed\"") != std::string::npos);
    LOGOS_ASSERT(run.find("\"wallet_sync_incomplete\"") != std::string::npos);
    // Reads never record: balance and status only read the store.
    for (const char* reader : {"std::string FieldWalletModule::wallet_status(",
                               "std::string FieldWalletModule::wallet_get_balance(",
                               "std::string FieldWalletModule::provider_get_balance("}) {
        const std::string b = body(reader);
        LOGOS_ASSERT(!b.empty());
        LOGOS_ASSERT(b.find("recordSuccess") == std::string::npos);
        LOGOS_ASSERT(b.find("recordFailure") == std::string::npos);
    }
}

LOGOS_TEST(explorer_link_only_for_the_verified_official_zone_and_exact_hashes)
{
    LOGOS_ASSERT_EQ(field::explorerTransactionUrl(kOfficialZone, kHash).value_or(""),
                    "https://explorer.testnet.lez.logos.co/transaction/" + kHash);
    // Unrelated or unverified zones get no link.
    LOGOS_ASSERT(!field::explorerTransactionPrefix(std::string(64, 'b')));
    LOGOS_ASSERT(!field::explorerTransactionPrefix(""));
    // Exact 64 lowercase hex, no 0x prefix.
    LOGOS_ASSERT(!field::explorerTransactionUrl(kOfficialZone, "0x" + std::string(62, 'a')));
    LOGOS_ASSERT(!field::explorerTransactionUrl(kOfficialZone, std::string(63, 'a')));
    LOGOS_ASSERT(!field::explorerTransactionUrl(kOfficialZone, std::string(65, 'a')));
    LOGOS_ASSERT(!field::explorerTransactionUrl(kOfficialZone, std::string(64, 'A')));
    LOGOS_ASSERT(!field::explorerTransactionUrl(kOfficialZone, std::string(63, 'a') + "g"));
    LOGOS_ASSERT(!field::explorerTransactionUrl(kOfficialZone, ""));
    // The module reports the prefix only from its verified zone.
    const std::string status = body("std::string FieldWalletModule::wallet_status(");
    LOGOS_ASSERT(status.find("field::explorerTransactionPrefix(verified_zone_id_)") != std::string::npos);
}

LOGOS_TEST(restore_config_uses_small_batches_and_is_written_before_the_handle_opens)
{
    const auto fresh = field::walletConfigForV04(nlohmann::json::object(), "https://s");
    LOGOS_ASSERT_EQ(fresh["seq_block_poll_max_amount"].get<int>(), field::kDefaultBlockPollMaxAmount);
    const auto restore = field::walletConfigForNewRestore("https://s");
    LOGOS_ASSERT_EQ(restore["seq_block_poll_max_amount"].get<int>(), field::kRestoreBlockPollMaxAmount);
    LOGOS_ASSERT(field::kRestoreBlockPollMaxAmount >= 1 && field::kRestoreBlockPollMaxAmount <= 10);
    LOGOS_ASSERT_EQ(restore["sequencer"]["sequencer_addr"].get<std::string>(), std::string("https://s"));

    // The procedure runs writeConfig before createVault (the handle open):
    // the vault step sees the restore batch in config.
    Folder dir;
    const fs::path anchor = dir.path;
    const fs::path folder = anchor / "wallets" / "r";
    bool saw_batch = false;
    field::RestoreSteps steps;
    steps.writeConfig = [&] {
        fs::create_directories(folder);
        std::ofstream(folder / "config.json") << restore.dump();
        return true;
    };
    steps.createVault = [&] {
        std::ifstream in(folder / "config.json");
        const auto cfg = nlohmann::json::parse(in, nullptr, false);
        saw_batch = !cfg.is_discarded() &&
            cfg.value("seq_block_poll_max_amount", 0) == field::kRestoreBlockPollMaxAmount;
        return false;   // stop here: a failed restore stays preserved and marked
    };
    steps.restoreKeys = [] { return false; };
    steps.saveStorage = [] { return false; };
    steps.syncChain = [] { return false; };
    const auto run = field::runRestoreProcedure(anchor, folder, steps);
    LOGOS_ASSERT(saw_batch);
    LOGOS_ASSERT(run.outcome != field::RestoreOutcome::Completed);
    LOGOS_ASSERT(field::restorePendingAt((folder / "storage.json").string()));

    // The module's restore passes the restore flag in writeConfig, before createVault;
    // creation keeps LEZ's default.
    const std::string restoreBody = body("std::string FieldWalletModule::wallet_restore_named(");
    const auto cfg = restoreBody.find("/*for_new_restore=*/true");
    LOGOS_ASSERT(cfg != std::string::npos);
    LOGOS_ASSERT(cfg < restoreBody.find("steps.createVault"));
    LOGOS_ASSERT(body("std::string FieldWalletModule::wallet_create_named(").find("for_new_restore") ==
                 std::string::npos);
}

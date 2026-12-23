#include <logos_test.h>

#include <atomic>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <map>
#include <optional>
#include <string>
#include <vector>

#include <unistd.h>

#include "restore_guard.h"

namespace {

namespace fs = std::filesystem;

const std::string kModuleSource =
#include "fw_module_source.inc"
    ;

struct Crash {};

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
    // A normal, valid wallet: config and encrypted storage, no marker.
    fs::path wallet(const std::string& name, const std::string& storage = "{\"vault\":\"valid\"}") const
    {
        const fs::path folder = wallets / name;
        fs::create_directories(folder);
        std::ofstream(folder / "config.json") << "{}";
        std::ofstream(folder / "storage.json") << storage;
        return folder;
    }
};

std::string read(const fs::path& path)
{
    std::ifstream in(path, std::ios::binary);
    return {std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>()};
}

void write(const fs::path& path, const std::string& contents)
{
    std::ofstream(path, std::ios::binary) << contents;
}

// Fake LEZ steps writing the files the real ones write, in the same order.
struct FakeLez {
    fs::path folder;
    bool sync_ok = true;
    bool crash_inside_restore = false;
    field::RestoreSteps steps(std::function<void(field::RestoreBoundary)> boundary = {})
    {
        field::RestoreSteps s;
        s.writeConfig = [this] { write(folder / "config.json", "{\"seq\":1}"); return true; };
        s.createVault = [this] { write(folder / "storage.json", "random-seed-vault"); return true; };
        s.restoreKeys = [this] {
            write(folder / "storage.json", "restored-keys-partial");
            if (crash_inside_restore)
                throw Crash{};
            write(folder / "storage.json", "restored-keys");
            return true;
        };
        s.saveStorage = [this] { write(folder / "storage.json", "restored-and-saved"); return true; };
        s.syncChain = [this] { return sync_ok; };
        s.boundary = std::move(boundary);
        return s;
    }
};

// Everything in a folder, by relative path: contents of regular files, the
// target of symlinks, "<dir>" for directories. Used to prove nothing changed.
std::map<std::string, std::string> snapshot(const fs::path& folder)
{
    std::map<std::string, std::string> out;
    if (!fs::exists(fs::symlink_status(folder)))
        return out;
    for (auto it = fs::recursive_directory_iterator(folder); it != fs::recursive_directory_iterator(); ++it) {
        const std::string rel = fs::relative(it->path(), folder).string();
        const fs::file_status st = it->symlink_status();
        if (fs::is_symlink(st))
            out[rel] = "<link>" + fs::read_symlink(it->path()).string();
        else if (fs::is_directory(st))
            out[rel] = "<dir>";
        else
            out[rel] = read(it->path());
    }
    return out;
}

std::string body(const std::string& method)
{
    const std::size_t start = kModuleSource.find("std::string FieldWalletModule::" + method + "(");
    if (start == std::string::npos)
        return {};
    // Up to the next member definition, whatever its return type.
    std::size_t end = std::string::npos;
    for (const char* next : {"\nstd::string FieldWalletModule::", "\nbool FieldWalletModule::",
                             "\nvoid FieldWalletModule::"}) {
        const std::size_t found = kModuleSource.find(next, start + 1);
        if (found < end)
            end = found;
    }
    return kModuleSource.substr(start, end - start);
}

// The module's restore settles the gate and the sync flag in one place.
const char* const kSettle =
    "field::settleRestore(restore_gate_, sync_incomplete_, sync_before_restore, run.outcome);";

// The module's restore sequence around the tested procedure, as in
// wallet_restore_named (checked against the source below): take the gate,
// remember the flag, mark the session incomplete, run, map an exception to
// an unfinished outcome, settle. A fresh create is refused unless the gate
// is idle and reports syncComplete = !sync_incomplete_; fee review and every
// preparation path refuse while sync_incomplete_ is set.
struct RestoreSession {
    field::RestoreGate gate;
    bool sync_incomplete = false;
    std::optional<field::RestoreOutcome> attempt(const fs::path& anchor, const fs::path& folder,
                                                 const field::RestoreSteps& steps)
    {
        if (!gate.begin())
            return std::nullopt;
        const bool before = sync_incomplete;
        sync_incomplete = true;
        field::RestoreRun run;
        try {
            run = field::runRestoreProcedure(anchor, folder, steps);
        } catch (...) {
            run = {field::RestoreOutcome::Unfinished, "wallet_restore_failed"};
        }
        field::settleRestore(gate, sync_incomplete, before, run.outcome);
        return run.outcome;
    }
    bool createAllowed() const { return gate.status() == field::RestoreGate::Status::Idle; }
    bool reportedSyncComplete() const { return !sync_incomplete; }
    bool feeReviewAllowed() const { return !sync_incomplete; }
};

} // namespace

LOGOS_TEST(restore_gate_refuses_concurrent_restores_and_latches_unfinished_outcomes)
{
    field::RestoreGate gate;
    LOGOS_ASSERT_TRUE(gate.begin());
    LOGOS_ASSERT_FALSE(gate.begin());
    gate.abandonBeforeLez();
    LOGOS_ASSERT_TRUE(gate.status() == field::RestoreGate::Status::Idle);
    LOGOS_ASSERT_TRUE(gate.begin());
    gate.markUnfinished();
    LOGOS_ASSERT_FALSE(gate.begin());
    gate.succeed();
    LOGOS_ASSERT_TRUE(gate.status() == field::RestoreGate::Status::Unfinished);
}

// A crash at every boundary, then a restart: the folder is classified and
// kept, and any encrypted storage is exactly what the crash left.
LOGOS_TEST(crash_at_every_restore_boundary_preserves_storage_after_restart)
{
    using B = field::RestoreBoundary;
    using S = field::RestoreState;
    struct Case { B boundary; S expected; bool storage; };
    const std::vector<Case> cases = {
        {B::MarkerPrepared, S::Interrupted, false},
        {B::ConfigWritten, S::Interrupted, false},
        {B::BeforeLez, S::Incomplete, false},           // before upstream restore starts
        {B::VaultCreated, S::Incomplete, true},         // after encrypted storage creation
        {B::KeysRestored, S::Incomplete, true},
        {B::Saved, S::Incomplete, true},                // after successful save
        {B::MarkedPersisted, S::CompletedUnconfirmed, true},  // after storage synchronization
        {B::ChainSynced, S::CompletedUnconfirmed, true},
        {B::BeforeUnmark, S::CompletedUnconfirmed, true},     // before marker removal
        {B::AfterUnmark, S::None, true},                      // after marker removal
    };
    for (const Case& c : cases) {
        RestoreSandbox box;
        const fs::path unrelated = box.wallet("unrelated", "unrelated-vault");
        FakeLez lez{box.wallets / "restored"};
        bool crashed = false;
        try {
            field::runRestoreProcedure(box.anchor, lez.folder, lez.steps([&](B at) {
                if (at == c.boundary)
                    throw Crash{};
            }));
        } catch (const Crash&) {
            crashed = true;
        }
        LOGOS_ASSERT_TRUE(crashed);
        const std::string storage_at_crash =
            fs::exists(lez.folder / "storage.json") ? read(lez.folder / "storage.json") : "";

        // Restart: inspect repeatedly. Inspection never changes anything.
        for (int restart = 0; restart < 3; ++restart) {
            const field::RestoreInspection inspection = field::inspectRestore(lez.folder);
            LOGOS_ASSERT_TRUE(inspection.state == c.expected);
            LOGOS_ASSERT_EQ(fs::exists(lez.folder / "storage.json"), c.storage);
            if (c.storage)
                LOGOS_ASSERT_EQ(read(lez.folder / "storage.json"), storage_at_crash);
        }
        // Nothing is ever removed, whatever the state.
        LOGOS_ASSERT_TRUE(fs::exists(lez.folder));
        if (c.storage)
            LOGOS_ASSERT_EQ(read(lez.folder / "storage.json"), storage_at_crash);
        LOGOS_ASSERT_EQ(read(unrelated / "storage.json"), std::string("unrelated-vault"));
    }
}

LOGOS_TEST(crash_inside_upstream_restore_keeps_the_partial_vault_marked_incomplete)
{
    RestoreSandbox box;
    FakeLez lez{box.wallets / "restored"};
    lez.crash_inside_restore = true;
    bool crashed = false;
    try {
        field::runRestoreProcedure(box.anchor, lez.folder, lez.steps());
    } catch (const Crash&) {
        crashed = true;
    }
    LOGOS_ASSERT_TRUE(crashed);
    LOGOS_ASSERT_TRUE(field::inspectRestore(lez.folder).state == field::RestoreState::Incomplete);
    LOGOS_ASSERT_EQ(read(lez.folder / "storage.json"), std::string("restored-keys-partial"));
    LOGOS_ASSERT_TRUE(field::restorePendingAt((lez.folder / "storage.json").string()));
}

LOGOS_TEST(failed_steps_never_remove_anything)
{
    // Each step failing in turn: the folder stays, marked, storage intact.
    for (int failing = 0; failing < 4; ++failing) {
        RestoreSandbox box;
        FakeLez lez{box.wallets / "restored"};
        field::RestoreSteps steps = lez.steps();
        auto fail = [](auto original) { return [original] { original(); return false; }; };
        if (failing == 0) steps.createVault = fail(steps.createVault);
        if (failing == 1) steps.restoreKeys = fail(steps.restoreKeys);
        if (failing == 2) steps.saveStorage = fail(steps.saveStorage);
        if (failing == 3) steps.writeConfig = fail(steps.writeConfig);
        const field::RestoreRun run = field::runRestoreProcedure(box.anchor, lez.folder, steps);
        LOGOS_ASSERT_TRUE(run.outcome == (failing == 3 ? field::RestoreOutcome::Interrupted
                                                       : field::RestoreOutcome::Unfinished));
        LOGOS_ASSERT_TRUE(field::restorePendingAt((lez.folder / "storage.json").string()));
        if (failing != 3)
            LOGOS_ASSERT_TRUE(fs::exists(lez.folder / "storage.json"));
    }
}

LOGOS_TEST(completed_restore_clears_only_its_marker)
{
    RestoreSandbox box;
    FakeLez lez{box.wallets / "restored"};
    const field::RestoreRun run = field::runRestoreProcedure(box.anchor, lez.folder, lez.steps());
    LOGOS_ASSERT_TRUE(run.outcome == field::RestoreOutcome::Completed);
    LOGOS_ASSERT_FALSE(field::restorePendingAt((lez.folder / "storage.json").string()));
    LOGOS_ASSERT_FALSE(field::syncIncompleteAt((lez.folder / "storage.json").string()));
    LOGOS_ASSERT_EQ(read(lez.folder / "storage.json"), std::string("restored-and-saved"));
    LOGOS_ASSERT_TRUE(fs::exists(lez.folder / "config.json"));
}

LOGOS_TEST(failed_chain_sync_is_recorded_not_reported_as_complete)
{
    RestoreSandbox box;
    FakeLez lez{box.wallets / "restored"};
    lez.sync_ok = false;
    const field::RestoreRun run = field::runRestoreProcedure(box.anchor, lez.folder, lez.steps());
    LOGOS_ASSERT_TRUE(run.outcome == field::RestoreOutcome::CompletedSyncIncomplete);
    const std::string storage = (lez.folder / "storage.json").string();
    LOGOS_ASSERT_FALSE(field::restorePendingAt(storage));
    LOGOS_ASSERT_TRUE(field::syncIncompleteAt(storage));
    LOGOS_ASSERT_EQ(read(lez.folder / "storage.json"), std::string("restored-and-saved"));
}

LOGOS_TEST(completed_restore_interrupted_before_unmark_stays_quarantined_and_intact)
{
    using B = field::RestoreBoundary;
    for (B crash_at : {B::Saved, B::MarkedPersisted, B::ChainSynced, B::BeforeUnmark}) {
        RestoreSandbox box;
        FakeLez lez{box.wallets / "restored"};
        try {
            field::runRestoreProcedure(box.anchor, lez.folder, lez.steps([&](B at) {
                if (at == crash_at)
                    throw Crash{};
            }));
        } catch (const Crash&) {
        }
        const std::string storage = read(lez.folder / "storage.json");
        const auto before = snapshot(lez.folder);
        // Repeated recovery attempts: nothing can make it usable or lose it.
        for (int attempt = 0; attempt < 3; ++attempt) {
            LOGOS_ASSERT_TRUE(field::restorePendingAt((lez.folder / "storage.json").string()));
            LOGOS_ASSERT_TRUE(field::inspectRestore(lez.folder).state != field::RestoreState::None);
            LOGOS_ASSERT_EQ(read(lez.folder / "storage.json"), storage);
            LOGOS_ASSERT_TRUE(snapshot(lez.folder) == before);
        }
    }
}

LOGOS_TEST(forged_copied_or_stale_markers_never_promote_a_vault)
{
    RestoreSandbox box;
    // An incomplete vault holding create_new's random seed.
    FakeLez lez{box.wallets / "incomplete"};
    try {
        field::runRestoreProcedure(box.anchor, lez.folder, lez.steps([](field::RestoreBoundary at) {
            if (at == field::RestoreBoundary::VaultCreated)
                throw Crash{};
        }));
    } catch (const Crash&) {
    }
    const fs::path unrelated = box.wallet("unrelated", "unrelated-vault");
    // A legitimately completed restore's marker, copied onto the incomplete vault.
    FakeLez done{box.wallets / "done"};
    try {
        field::runRestoreProcedure(box.anchor, done.folder, done.steps([](field::RestoreBoundary at) {
            if (at == field::RestoreBoundary::BeforeUnmark)
                throw Crash{};
        }));
    } catch (const Crash&) {
    }
    const std::vector<std::string> markers = {
        field::restoreMarkerContents(field::RestorePhase::Persisted),
        field::restoreMarkerContents(field::RestorePhase::Synced),
        read(done.folder / field::kRestorePendingFile)};
    for (const std::string& marker : markers) {
        write(lez.folder / field::kRestorePendingFile, marker);
        // Storage replaced after the marker was written.
        write(lez.folder / "storage.json", "random-seed-vault");
        LOGOS_ASSERT_TRUE(field::restorePendingAt((lez.folder / "storage.json").string()));
        LOGOS_ASSERT_TRUE(field::inspectRestore(lez.folder).state != field::RestoreState::None);
        LOGOS_ASSERT_EQ(read(lez.folder / "storage.json"), std::string("random-seed-vault"));
    }
    LOGOS_ASSERT_EQ(read(unrelated / "storage.json"), std::string("unrelated-vault"));
    // The module offers no way to promote a quarantined vault.
    LOGOS_ASSERT_TRUE(kModuleSource.find("finishCompletedRestore") == std::string::npos);
    LOGOS_ASSERT_TRUE(kModuleSource.find("wallet_resolve_restore") == std::string::npos);
}

LOGOS_TEST(sync_state_is_published_before_the_wallet_and_before_any_retry)
{
    for (const std::string method : {"wallet_open", "wallet_switch"}) {
        const std::string b = body(method);
        const auto incomplete = b.find("sync_incomplete_ = field::syncIncompleteAt(storage_path);");
        const auto open = b.find("wallet_open_ = true;");
        const auto retry = b.find("retryIncompleteSync(storage_path)");
        LOGOS_ASSERT_TRUE(incomplete != std::string::npos && open != std::string::npos &&
                          retry != std::string::npos);
        LOGOS_ASSERT_TRUE(incomplete < open && open < retry);
        // Cleared only by a proven retry.
        LOGOS_ASSERT_TRUE(b.find("sync_incomplete_ = !retryIncompleteSync(storage_path);") != std::string::npos);
    }
    const std::string restore = body("wallet_restore_named");
    const auto begin = restore.find("restore_gate_.begin()");
    const auto before = restore.find("const bool sync_before_restore = sync_incomplete_;");
    const auto marked = restore.find("sync_incomplete_ = true;");
    const auto procedure = restore.find("field::runRestoreProcedure(");
    const auto settle = restore.find(kSettle);
    LOGOS_ASSERT_TRUE(begin != std::string::npos && before != std::string::npos &&
                      marked != std::string::npos && procedure != std::string::npos &&
                      settle != std::string::npos);
    LOGOS_ASSERT_TRUE(begin < before && before < marked && marked < procedure && procedure < settle);
}

// Daybreak CONDITIONAL GO: every successful response that reports an open
// wallet carries the authoritative sync state, including the early
// same-wallet answers of open and switch, which a nested call during the
// first open's sync retry also receives. The UI treats a missing field as
// unverified, so an omission would show a false warning, never hide one.
LOGOS_TEST(every_open_wallet_response_reports_the_sync_state)
{
    const std::string needle = "out[\"state\"] = \"open\";";
    int responses = 0;
    for (std::size_t pos = kModuleSource.find(needle); pos != std::string::npos;
         pos = kModuleSource.find(needle, pos + 1)) {
        const std::size_t from = kModuleSource.rfind("return ", pos);
        const std::size_t to = kModuleSource.find("return ", pos);
        const std::string response = kModuleSource.substr(from, to - from);
        LOGOS_ASSERT_TRUE(response.find("out[\"syncComplete\"] = ") != std::string::npos);
        ++responses;
    }
    // status, create_named, restore_named, create, open (early and main),
    // switch (early and main).
    LOGOS_ASSERT_EQ(responses, 8);
    for (const std::string method : {"wallet_open", "wallet_switch"}) {
        const std::string b = body(method);
        // The early same-wallet answer reads the flag that open publishes
        // before wallet_open_, so it can never report an unproven sync.
        const auto early = b.find("out[\"syncComplete\"] = !sync_incomplete_;");
        const auto main_open = b.find("wallet_open_ = true;");
        LOGOS_ASSERT_TRUE(early != std::string::npos && main_open != std::string::npos);
        LOGOS_ASSERT_TRUE(early < main_open);
    }
}

// Daybreak final: a restore that fails before LEZ is called must not leave
// the session's sync flag set for the next wallet created in the process;
// any failure after LEZ was called keeps the conservative state.
LOGOS_TEST(pre_lez_restore_failure_leaves_no_stale_sync_state)
{
    using O = field::RestoreOutcome;
    struct PreLez { const char* name; O expected; };
    for (const PreLez c : {PreLez{"marker", O::NotStarted}, PreLez{"config", O::Interrupted},
                           PreLez{"lez-marker", O::Interrupted}}) {
        RestoreSandbox box;
        RestoreSession session;
        fs::path folder = box.wallets / "restored";
        FakeLez lez{folder};
        field::RestoreSteps steps = lez.steps();
        if (std::string(c.name) == "marker") {
            // The prepared marker cannot be written: its parent is a file.
            write(box.anchor / "blocker", "not a directory");
            folder = box.anchor / "blocker" / "restored";
        } else if (std::string(c.name) == "config") {
            steps.writeConfig = [] { return false; };
        } else {
            // The marker path turns into a directory, so the "lez" phase
            // cannot be recorded and LEZ is never called.
            steps.writeConfig = [&] {
                fs::remove(folder / field::kRestorePendingFile);
                fs::create_directories(folder / field::kRestorePendingFile / "x");
                return true;
            };
        }
        int lez_calls = 0;
        auto created = steps.createVault;
        steps.createVault = [&, created] { ++lez_calls; return created(); };

        const auto outcome = session.attempt(box.anchor, folder, steps);
        LOGOS_ASSERT_TRUE(outcome.has_value() && *outcome == c.expected);
        LOGOS_ASSERT_EQ(lez_calls, 0);
        // Same process, no restart: a fresh wallet may be created, reports a
        // complete sync and is eligible for fee review.
        LOGOS_ASSERT_TRUE(session.createAllowed());
        LOGOS_ASSERT_TRUE(session.reportedSyncComplete());
        LOGOS_ASSERT_TRUE(session.feeReviewAllowed());
        // Repeated pre-LEZ failures change nothing, and a later restore can
        // still start.
        LOGOS_ASSERT_TRUE(session.attempt(box.anchor, folder, steps).has_value());
        LOGOS_ASSERT_FALSE(session.sync_incomplete);
        LOGOS_ASSERT_TRUE(session.gate.begin());
    }
}

LOGOS_TEST(post_lez_restore_failure_keeps_conservative_sync_state)
{
    for (int failing = 0; failing < 4; ++failing) {
        RestoreSandbox box;
        RestoreSession session;
        FakeLez lez{box.wallets / "restored"};
        field::RestoreSteps steps = lez.steps();
        if (failing == 0) steps.createVault = [] { return false; };
        if (failing == 1) steps.restoreKeys = [] { return false; };
        if (failing == 2) steps.saveStorage = [] { return false; };
        if (failing == 3) lez.crash_inside_restore = true;  // exception inside LEZ
        const auto outcome = session.attempt(box.anchor, lez.folder, steps);
        LOGOS_ASSERT_TRUE(outcome.has_value() && *outcome == field::RestoreOutcome::Unfinished);
        LOGOS_ASSERT_TRUE(session.sync_incomplete);
        LOGOS_ASSERT_FALSE(session.reportedSyncComplete());
        LOGOS_ASSERT_FALSE(session.feeReviewAllowed());
        // Latched until restart: no create, no further restore.
        LOGOS_ASSERT_FALSE(session.createAllowed());
        LOGOS_ASSERT_FALSE(session.attempt(box.anchor, box.wallets / "again", lez.steps()).has_value());
        LOGOS_ASSERT_TRUE(session.sync_incomplete);
        LOGOS_ASSERT_TRUE(field::restorePendingAt((lez.folder / "storage.json").string()));
    }
    // A completed restore whose chain sync is unproven stays incomplete; a
    // proven one is complete.
    for (const bool sync_ok : {false, true}) {
        RestoreSandbox box;
        RestoreSession session;
        FakeLez lez{box.wallets / "restored"};
        lez.sync_ok = sync_ok;
        session.attempt(box.anchor, lez.folder, lez.steps());
        LOGOS_ASSERT_EQ(session.sync_incomplete, !sync_ok);
        LOGOS_ASSERT_TRUE(session.createAllowed());
    }
    // The module follows this sequence.
    const std::string restore = body("wallet_restore_named");
    const auto procedure = restore.find("field::runRestoreProcedure(");
    const auto exception = restore.find("run = {field::RestoreOutcome::Unfinished, \"wallet_restore_failed\"};");
    const auto settle = restore.find(kSettle);
    LOGOS_ASSERT_TRUE(procedure < exception && exception < settle && settle != std::string::npos);
    // The gate is settled nowhere else in the restore.
    for (const char* direct : {"restore_gate_.abandonBeforeLez()", "restore_gate_.markUnfinished()",
                               "restore_gate_.succeed()", "sync_incomplete_ = !sync_complete"})
        LOGOS_ASSERT_TRUE(restore.find(direct) == std::string::npos);
    // A fresh create reports the session flag and fee review refuses on it.
    LOGOS_ASSERT_TRUE(body("wallet_create").find("out[\"syncComplete\"] = !sync_incomplete_;") != std::string::npos);
    LOGOS_ASSERT_TRUE(body("wallet_create_named").find("out[\"syncComplete\"] = !sync_incomplete_;") != std::string::npos);
    LOGOS_ASSERT_TRUE(body("wallet_review_transfer").find("if (sync_incomplete_)") != std::string::npos);
}

LOGOS_TEST(planted_markers_never_cost_a_valid_wallet)
{
    for (const auto phase : {field::RestorePhase::Prepared, field::RestorePhase::Lez,
                             field::RestorePhase::Persisted, field::RestorePhase::Synced}) {
        RestoreSandbox box;
        const fs::path valid = box.wallet("valid");
        const fs::path other = box.wallet("other", "other-vault");
        write(valid / field::kRestorePendingFile, field::restoreMarkerContents(phase));

        const field::RestoreInspection inspection = field::inspectRestore(valid);
        LOGOS_ASSERT_TRUE(inspection.state != field::RestoreState::None);
        LOGOS_ASSERT_TRUE(inspection.state != field::RestoreState::Interrupted);
        LOGOS_ASSERT_EQ(read(valid / "storage.json"), std::string("{\"vault\":\"valid\"}"));
        LOGOS_ASSERT_TRUE(fs::exists(valid / "config.json"));
        LOGOS_ASSERT_EQ(read(other / "storage.json"), std::string("other-vault"));
    }
}

LOGOS_TEST(malformed_markers_are_unreadable_and_change_nothing)
{
    const std::vector<std::string> contents = {
        "", "restoring\n", "field-restore-v1\nphase=done\n", "field-restore-v1\nphase=lez",
        std::string(200, 'x'), "field-restore-v2\nphase=synced\n"};
    for (const std::string& marker : contents) {
        RestoreSandbox box;
        const fs::path valid = box.wallet("valid");
        write(valid / field::kRestorePendingFile, marker);
        LOGOS_ASSERT_TRUE(field::inspectRestore(valid).state == field::RestoreState::Unreadable);
        LOGOS_ASSERT_EQ(read(valid / "storage.json"), std::string("{\"vault\":\"valid\"}"));
        LOGOS_ASSERT_EQ(read(valid / field::kRestorePendingFile), marker);
    }
    // A directory or symlink at the marker path also blocks, and is never acted on.
    RestoreSandbox box;
    const fs::path dir = box.wallet("dir");
    fs::create_directories(dir / field::kRestorePendingFile);
    const fs::path link = box.wallet("link");
    write(box.outside / "marker", field::restoreMarkerContents(field::RestorePhase::Synced));
    fs::create_symlink(box.outside / "marker", link / field::kRestorePendingFile);
    for (const fs::path& folder : {dir, link}) {
        LOGOS_ASSERT_TRUE(field::restorePendingAt((folder / "storage.json").string()));
        LOGOS_ASSERT_TRUE(field::inspectRestore(folder).state == field::RestoreState::Unreadable);
        LOGOS_ASSERT_TRUE(fs::exists(folder / "storage.json"));
    }
    LOGOS_ASSERT_TRUE(fs::exists(box.outside / "marker"));
}

// Daybreak CONDITIONAL GO: a "prepared" marker copied into an unrelated
// folder makes it look like Field's own interrupted restore, so no state may
// authorize removing anything. Field offers no recovery action at all.
LOGOS_TEST(quarantined_restores_have_no_recovery_action_and_are_never_modified)
{
    RestoreSandbox box;
    // Field's own interrupted restore: config and marker only.
    FakeLez lez{box.wallets / "interrupted"};
    try {
        field::runRestoreProcedure(box.anchor, lez.folder, lez.steps([](field::RestoreBoundary at) {
            if (at == field::RestoreBoundary::ConfigWritten)
                throw Crash{};
        }));
    } catch (const Crash&) {
    }
    LOGOS_ASSERT_TRUE(field::inspectRestore(lez.folder).state == field::RestoreState::Interrupted);
    const std::string prepared = read(lez.folder / field::kRestorePendingFile);

    // An unrelated config-only folder (someone's own settings, or a wallet
    // whose storage lives elsewhere) with the prepared marker copied in: it
    // is indistinguishable from the interrupted restore above.
    const fs::path unrelated_config = box.wallets / "unrelated-config";
    fs::create_directories(unrelated_config);
    write(unrelated_config / "config.json", "{\"user\":\"settings\"}");
    write(unrelated_config / field::kRestorePendingFile, prepared);
    LOGOS_ASSERT_TRUE(field::inspectRestore(unrelated_config).state == field::RestoreState::Interrupted);

    // The same copied marker beside encrypted storage, and an untouched
    // unrelated config-only folder without any marker.
    const fs::path vault = box.wallet("vault", "encrypted-vault");
    write(vault / field::kRestorePendingFile, prepared);
    const fs::path plain_config = box.wallets / "plain-config";
    fs::create_directories(plain_config);
    write(plain_config / "config.json", "{}");

    const auto all = snapshot(box.base);
    for (int attempt = 0; attempt < 3; ++attempt) {
        for (const fs::path& folder : {lez.folder, unrelated_config, vault})
            LOGOS_ASSERT_TRUE(field::restorePendingAt((folder / "storage.json").string()));
        LOGOS_ASSERT_FALSE(field::restorePendingAt((plain_config / "storage.json").string()));
        LOGOS_ASSERT_TRUE(field::inspectRestore(plain_config).state == field::RestoreState::None);
        LOGOS_ASSERT_TRUE(snapshot(box.base) == all);
    }
    LOGOS_ASSERT_EQ(read(vault / "storage.json"), std::string("encrypted-vault"));
    LOGOS_ASSERT_EQ(read(unrelated_config / "config.json"), std::string("{\"user\":\"settings\"}"));

    // The module exposes no recovery action and removes nothing in a
    // quarantined folder; its only removals are a create's own failure
    // cleanup and the sync marker after a proven retry.
    LOGOS_ASSERT_TRUE(kModuleSource.find("wallet_resolve_restore") == std::string::npos);
    LOGOS_ASSERT_TRUE(kModuleSource.find("discardInterruptedRestore") == std::string::npos);
    LOGOS_ASSERT_TRUE(kModuleSource.find("finishCompletedRestore") == std::string::npos);
    for (const std::string method : {"wallet_list_saved", "wallet_restore_named", "wallet_open",
                                     "wallet_switch", "wallet_create_named"}) {
        const std::string b = body(method);
        LOGOS_ASSERT_TRUE(b.find("removeRegularFileUnder") == std::string::npos);
        LOGOS_ASSERT_TRUE(b.find("removeEmptyDirectoryUnder") == std::string::npos);
        LOGOS_ASSERT_TRUE(b.find("remove_all") == std::string::npos);
    }
}

LOGOS_TEST(recovery_actions_never_follow_symlinks_out_of_the_data_folder)
{
    RestoreSandbox box;
    // A wallet folder that is a symlink to an outside folder with a
    // completed-looking restore and an interrupted-looking one.
    fs::create_directories(box.outside / "victim");
    write(box.outside / "victim" / "storage.json", "victim-vault");
    write(box.outside / "victim" / field::kRestorePendingFile,
          field::restoreMarkerContents(field::RestorePhase::Persisted));
    fs::create_symlink(box.outside / "victim", box.wallets / "aliased");
    fs::create_directories(box.outside / "victim2");
    write(box.outside / "victim2" / "config.json", "{}");
    write(box.outside / "victim2" / field::kRestorePendingFile,
          field::restoreMarkerContents(field::RestorePhase::Prepared));
    fs::create_symlink(box.outside / "victim2", box.wallets / "aliased2");

    LOGOS_ASSERT_TRUE(field::inspectRestore(box.wallets / "aliased2").state != field::RestoreState::None);
    LOGOS_ASSERT_EQ(read(box.outside / "victim" / "storage.json"), std::string("victim-vault"));
    LOGOS_ASSERT_TRUE(fs::exists(box.outside / "victim" / field::kRestorePendingFile));
    LOGOS_ASSERT_FALSE(fs::exists(box.outside / "victim" / field::kSyncIncompleteFile));
    LOGOS_ASSERT_TRUE(fs::exists(box.outside / "victim2" / "config.json"));
    LOGOS_ASSERT_TRUE(fs::exists(box.outside / "victim2" / field::kRestorePendingFile));
}

LOGOS_TEST(module_never_deletes_restores_and_refuses_quarantined_names)
{
    // No automatic cleanup anywhere in the module.
    LOGOS_ASSERT_TRUE(kModuleSource.find("sweep") == std::string::npos);
    LOGOS_ASSERT_TRUE(kModuleSource.find("sweepUnfinishedRestores") == std::string::npos);
    // The restore runs the tested procedure and refuses a quarantined name
    // before anything else is checked or written.
    const std::string restore = body("wallet_restore_named");
    const auto quarantined = restore.find("wallet_restore_quarantined");
    const auto exists = restore.find("wallet_already_exists");
    const auto run = restore.find("field::runRestoreProcedure(");
    LOGOS_ASSERT_TRUE(quarantined != std::string::npos && exists != std::string::npos &&
                      run != std::string::npos && quarantined < exists && exists < run);
    LOGOS_ASSERT_TRUE(restore.find("field::kRestoreCallTimeoutMs") != std::string::npos);
    LOGOS_ASSERT_TRUE(restore.find("removeWallet") == std::string::npos);
    LOGOS_ASSERT_TRUE(body("wallet_create_named").find("wallet_restore_quarantined") != std::string::npos);
    // Quarantined wallets are never opened or switched to.
    LOGOS_ASSERT_TRUE(body("wallet_open").find("field::restorePendingAt(storage_path)") != std::string::npos);
    LOGOS_ASSERT_TRUE(body("wallet_switch").find("field::restorePendingAt(storage_path)") != std::string::npos);
    // Nothing ever changes a quarantined folder.
    LOGOS_ASSERT_TRUE(kModuleSource.find("wallet_resolve_restore") == std::string::npos);
    LOGOS_ASSERT_TRUE(body("wallet_list_saved").find("restoreState") != std::string::npos);
}

LOGOS_TEST(chain_sync_is_proven_only_by_reaching_a_positive_tip)
{
    constexpr int64_t ok = 0;
    // Unreachable chain: upstream reports height 0 and sync_to_block(0) succeeds.
    LOGOS_ASSERT_FALSE(field::chainSyncProven(true, 0, true, ok, ok, true, 0));
    LOGOS_ASSERT_FALSE(field::chainSyncProven(true, -1, true, ok, ok, true, 5));
    LOGOS_ASSERT_FALSE(field::chainSyncProven(false, 3797, true, ok, ok, true, 3797));
    LOGOS_ASSERT_FALSE(field::chainSyncProven(true, 3797, false, ok, ok, true, 3797));
    LOGOS_ASSERT_FALSE(field::chainSyncProven(true, 3797, true, 7, ok, true, 3797));
    LOGOS_ASSERT_FALSE(field::chainSyncProven(true, 3797, true, ok, ok, false, 3797));
    // The sync call claims success but the wallet did not reach the tip.
    LOGOS_ASSERT_FALSE(field::chainSyncProven(true, 3797, true, ok, ok, true, 3737));
    LOGOS_ASSERT_TRUE(field::chainSyncProven(true, 3797, true, ok, ok, true, 3797));
    LOGOS_ASSERT_TRUE(field::chainSyncProven(true, 3797, true, ok, ok, true, 3800));

    // Both the restore and the reopen retry use the proven sync.
    const auto helper = kModuleSource.find("bool syncWalletToChainTip(");
    LOGOS_ASSERT_TRUE(helper != std::string::npos);
    const std::string h = kModuleSource.substr(helper, 1200);
    LOGOS_ASSERT_TRUE(h.find("tip <= 0") != std::string::npos);
    LOGOS_ASSERT_TRUE(h.find("get_last_synced_block(") != std::string::npos);
    LOGOS_ASSERT_TRUE(h.find("field::chainSyncProven(") != std::string::npos);
    LOGOS_ASSERT_TRUE(body("wallet_restore_named").find("syncWalletToChainTip(") != std::string::npos);
    const auto retry = kModuleSource.find("bool FieldWalletModule::retryIncompleteSync(");
    LOGOS_ASSERT_TRUE(kModuleSource.substr(retry, 900).find("syncWalletToChainTip(") != std::string::npos);
    // No other caller syncs to an unchecked height.
    std::size_t calls = 0;
    for (auto at = kModuleSource.find("lez_core.sync_to_block("); at != std::string::npos;
         at = kModuleSource.find("lez_core.sync_to_block(", at + 1))
        ++calls;
    LOGOS_ASSERT_EQ(calls, std::size_t(2));
}

LOGOS_TEST(unproven_chain_sync_blocks_every_transaction_preparation_path)
{
    for (const std::string method : {
             "wallet_prepare_public_transfer", "provider_propose_public_transfer",
             "provider_propose_private_to_public_transfer",
             "provider_propose_public_to_private_transfer",
             "provider_propose_private_to_private_transfer", "wallet_review_transfer",
             "wallet_execute_transaction", "wallet_execute_transaction_keycard",
             "approval_execute_transaction", "approval_execute_transaction_keycard"}) {
        const std::string b = body(method);
        LOGOS_ASSERT_FALSE(b.empty());
        LOGOS_ASSERT_TRUE(b.find("if (sync_incomplete_)") != std::string::npos);
        LOGOS_ASSERT_TRUE(b.find("syncIncompleteRefusal(") != std::string::npos);
    }
    for (const std::string method : {"wallet_get_balance", "wallet_get_receive_details",
                                     "wallet_list_accounts", "wallet_status"})
        LOGOS_ASSERT_TRUE(body(method).find("out[\"syncComplete\"] = !sync_incomplete_;") != std::string::npos);
    for (const std::string method : {"wallet_open", "wallet_switch"})
        LOGOS_ASSERT_TRUE(body(method).find("!retryIncompleteSync(storage_path)") != std::string::npos);
    const std::string restore = body("wallet_restore_named");
    LOGOS_ASSERT_TRUE(restore.find(kSettle) != std::string::npos);
}

LOGOS_TEST(wallet_creation_refuses_existing_destinations_and_removes_nothing)
{
    // Shared wallet: created only where discovery finds nothing at all.
    const std::string create = body("wallet_create");
    const auto shared = create.find("sharedWalletState(*paths)");
    const auto config = create.find("writeWalletConfig(");
    LOGOS_ASSERT_TRUE(shared != std::string::npos && config != std::string::npos && shared < config);
    LOGOS_ASSERT_TRUE(create.find("\"wallet_storage_unsafe\"") != std::string::npos);
    // Every state but "absent" (available, incomplete, error) refuses.
    LOGOS_ASSERT_TRUE(create.find("if (shared_state != \"absent\") {") != std::string::npos);
    // Named wallet: any entry at the folder refuses; the folder is reserved
    // exclusively before the config is written.
    const std::string named = body("wallet_create_named");
    const auto entry = named.find("walletEntryState(");
    const auto reserve = named.find("field::createDirectoryExclusivelyUnder(");
    const auto named_config = named.find("writeWalletConfig(");
    LOGOS_ASSERT_TRUE(entry != std::string::npos && reserve != std::string::npos &&
                      named_config != std::string::npos && entry < reserve && reserve < named_config);
    // No cleanup after a partial or ambiguous creation.
    LOGOS_ASSERT_TRUE(create.find("removeWallet") == std::string::npos);
    LOGOS_ASSERT_TRUE(named.find("removeWallet") == std::string::npos);
    // A new config is created exclusively and never merged with what is there.
    const std::size_t start = kModuleSource.find("bool writeWalletConfig(");
    const std::size_t end = kModuleSource.find("\n}\n", start);
    const std::string writer = kModuleSource.substr(start, end - start);
    LOGOS_ASSERT_TRUE(writer.find("field::createFileDurablyUnder(") != std::string::npos);
    LOGOS_ASSERT_TRUE(writer.find("ifstream") == std::string::npos);
    LOGOS_ASSERT_TRUE(writer.find("writeFileDurablyUnder(") == std::string::npos);
    // Discovery never follows a symlink at the shared wallet and reports it.
    LOGOS_ASSERT_TRUE(kModuleSource.find("std::filesystem::exists(default_paths") == std::string::npos);
    LOGOS_ASSERT_TRUE(body("wallet_list_saved").find("\"sharedWalletState\"") != std::string::npos);
}

// A restore whose genesis-to-tip scan fails inside Core (StorageError, which
// Core also returns for RPC failures such as an oversized block-range
// response) is named as a chain-scan failure, kept unfinished with the
// folder preserved, and never retried automatically. Core's own message is
// not passed on.
LOGOS_TEST(restore_chain_scan_failure_is_named_preserved_and_not_retried)
{
    const std::string restore = body("wallet_restore_named");
    const auto unfinished = restore.find("case field::RestoreOutcome::Unfinished:");
    LOGOS_ASSERT_TRUE(unfinished != std::string::npos);
    const auto named = restore.find("\"wallet_restore_chain_scan_failed\"", unfinished);
    LOGOS_ASSERT_TRUE(named != std::string::npos);
    LOGOS_ASSERT_TRUE(restore.find("== kWalletFfiStorageError", unfinished) < named);
    LOGOS_ASSERT_TRUE(restore.find("out[\"restartRequired\"] = true;", named) != std::string::npos);
    LOGOS_ASSERT_TRUE(kModuleSource.find("constexpr int64_t kWalletFfiStorageError = 7;") != std::string::npos);
    // Exactly one restore call; no loop around it; no raised limits.
    std::size_t calls = 0, at = 0;
    while ((at = restore.find("lez_core.restore_storage(", at)) != std::string::npos) { ++calls; ++at; }
    LOGOS_ASSERT_EQ(calls, std::size_t(1));
    for (const char* forbidden : {"max_response", "retry", "for (int attempt"})
        LOGOS_ASSERT_TRUE(restore.find(forbidden) == std::string::npos);
}

#include <logos_test.h>

#include "fee_review.h"
#include "transaction_state.h"

#include <atomic>
#include <chrono>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <string>
#include <thread>

#include <nlohmann/json.hpp>

// Execution serialization, the durable Executing barrier, unsent-abort,
// restart recovery and conservative outcome classification.

namespace {

using field::TransactionRequestStatus;
using nlohmann::json;

std::filesystem::path freshDir(const std::string& name)
{
    const auto dir = std::filesystem::temp_directory_path() / name;
    std::error_code ec;
    std::filesystem::remove_all(dir, ec);
    return dir;
}

// A directory in place of the journal file: every save fails.
struct BlockedJournal {
    std::filesystem::path path;
    std::string saved;
    bool existed = false;
    explicit BlockedJournal(std::filesystem::path p) : path(std::move(p))
    {
        std::ifstream in(path, std::ios::binary);
        if (in) {
            existed = true;
            saved.assign(std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>());
        }
        in.close();
        std::filesystem::remove(path);
        std::filesystem::create_directories(path);
    }
    ~BlockedJournal()
    {
        std::filesystem::remove_all(path);
        if (existed)
            std::ofstream(path, std::ios::binary) << saved;
    }
};

const char* kStorage = "/wallet/a/storage.json";

std::uint64_t pending(field::TransactionState& state, char who = 'a')
{
    return *state.createWalletPublicTransfer(
        std::string(64, who), std::string(64, 'b'),
        "e8030000000000000000000000000000", field::SigningSource::Software, kStorage);
}

json report()
{
    return {{"fee_state", {{"height", "1667"}}}, {"cycles", "123456"},
            {"fee_at_head", "900"}, {"reserve_at_head", "1000"}, {"wire_bytes", "512"},
            {"revert_reason", nullptr}, {"headroom_blocks", "4"}, {"headroom_reserve", "0"}};
}

json fee(const std::string& max_fee = "1200")
{
    return {{"kind", "public"}, {"payer", "Payer1111"}, {"gas_limit", "200000"},
            {"tip", "5"}, {"max_fee", max_fee}};
}

std::string dryRun(const json& f = fee())
{
    return json{{"success", true}, {"tx_hash", ""}, {"error", ""},
                {"is_dry_run", true}, {"dry_run", report()}, {"fee", f}}.dump();
}

std::string failure(const std::string& error)
{
    return json{{"success", false}, {"tx_hash", ""}, {"error", error},
                {"is_dry_run", false}, {"dry_run", nullptr}, {"fee", nullptr}}.dump();
}

field::FeeReview reviewed()
{
    return *field::parseFeeReview(dryRun()).review;
}

void cleanup(const std::filesystem::path& dir)
{
    std::error_code ec;
    std::filesystem::remove_all(dir, ec);
}

} // namespace

LOGOS_TEST(exclusive_slot_never_blocks_and_refuses_reentry)
{
    field::TransactionState state;
    {
        field::ExclusiveOperation first(state);
        LOGOS_ASSERT_TRUE(first.acquired());
        LOGOS_ASSERT_TRUE(state.exclusiveBusy());
        // Re-entrant attempt on the same thread (a nested inbound call while
        // LEZ Core is busy): refused at once, no deadlock.
        field::ExclusiveOperation nested(state);
        LOGOS_ASSERT_FALSE(nested.acquired());

        // Another thread is refused immediately as well, not queued.
        std::atomic<bool> other_acquired{true};
        const auto started = std::chrono::steady_clock::now();
        std::thread other([&] {
            field::ExclusiveOperation attempt(state);
            other_acquired = attempt.acquired();
        });
        other.join();
        LOGOS_ASSERT_FALSE(other_acquired.load());
        LOGOS_ASSERT_TRUE(std::chrono::steady_clock::now() - started < std::chrono::seconds(2));
        // The refused guards did not release the holder's slot.
        LOGOS_ASSERT_TRUE(state.exclusiveBusy());
    }
    LOGOS_ASSERT_FALSE(state.exclusiveBusy());
    field::ExclusiveOperation next(state);
    LOGOS_ASSERT_TRUE(next.acquired());
}

LOGOS_TEST(distinct_requests_cannot_execute_concurrently)
{
    const auto dir = freshDir("field_wallet_serial_distinct");
    field::TransactionState state;
    state.initialize(dir);
    const auto first = pending(state, 'a');
    const auto second = pending(state, 'c');

    // Thread A holds the slot through its barrier, refresh and submit.
    std::atomic<bool> a_in{false}, release{false}, b_acquired{true};
    std::atomic<bool> a_acquired{false}, a_began{false};
    std::thread a([&] {
        field::ExclusiveOperation slot(state);
        a_acquired = slot.acquired();
        a_began = a_acquired && state.beginExecution(first);
        a_in = true;
        while (!release)
            std::this_thread::yield();
    });
    while (!a_in)
        std::this_thread::yield();
    std::thread b([&] {
        field::ExclusiveOperation slot(state);
        b_acquired = slot.acquired();
    });
    b.join();
    release = true;
    a.join();
    LOGOS_ASSERT_TRUE(a_acquired.load());
    LOGOS_ASSERT_TRUE(a_began.load());
    LOGOS_ASSERT_FALSE(b_acquired.load());
    // B never reached its barrier: its request is untouched.
    LOGOS_ASSERT_TRUE(state.find(second)->status == TransactionRequestStatus::Pending);
    cleanup(dir);
}

LOGOS_TEST(executing_request_cannot_be_cancelled_rejected_or_rereviewed)
{
    const auto dir = freshDir("field_wallet_serial_mutation");
    field::TransactionState state;
    state.initialize(dir);
    const auto id = pending(state);
    LOGOS_ASSERT_TRUE(state.attachFeeReview(id, kStorage, reviewed()));
    LOGOS_ASSERT_TRUE(state.beginExecution(id));

    LOGOS_ASSERT_FALSE(state.cancelWalletPending(id));
    LOGOS_ASSERT_FALSE(state.reject(id));
    LOGOS_ASSERT_FALSE(state.attachFeeReview(id, kStorage, reviewed()));
    LOGOS_ASSERT_FALSE(state.beginExecution(id));
    LOGOS_ASSERT_TRUE(state.find(id)->status == TransactionRequestStatus::Executing);
    cleanup(dir);
}

LOGOS_TEST(unsent_execution_returns_to_pending_durably)
{
    const auto dir = freshDir("field_wallet_serial_abort");
    {
        field::TransactionState state;
        state.initialize(dir);
        const auto id = pending(state);
        LOGOS_ASSERT_TRUE(state.beginExecution(id));
        LOGOS_ASSERT_TRUE(state.abortUnsentExecution(id));
        LOGOS_ASSERT_TRUE(state.find(id)->status == TransactionRequestStatus::Pending);
        // Only from Executing.
        LOGOS_ASSERT_FALSE(state.abortUnsentExecution(id));
    }
    field::TransactionState restarted;
    restarted.initialize(dir);
    const auto all = restarted.all();
    LOGOS_ASSERT_EQ(all.size(), std::size_t(1));
    LOGOS_ASSERT_TRUE(all[0].status == TransactionRequestStatus::Pending);
    LOGOS_ASSERT_TRUE(restarted.cancelWalletPending(all[0].id));
    cleanup(dir);
}

LOGOS_TEST(unrecordable_abort_stays_blocked_after_restart)
{
    const auto dir = freshDir("field_wallet_serial_abort_fail");
    std::uint64_t id = 0;
    {
        field::TransactionState state;
        state.initialize(dir);
        id = pending(state);
        LOGOS_ASSERT_TRUE(state.beginExecution(id));
        BlockedJournal blocked(dir / "transactions.json");
        LOGOS_ASSERT_FALSE(state.abortUnsentExecution(id));
        LOGOS_ASSERT_TRUE(state.find(id)->status == TransactionRequestStatus::Executing);
    }
    field::TransactionState restarted;
    restarted.initialize(dir);
    LOGOS_ASSERT_TRUE(restarted.ready());
    LOGOS_ASSERT_TRUE(restarted.find(id)->status == TransactionRequestStatus::Indeterminate);
    LOGOS_ASSERT_FALSE(restarted.beginExecution(id));
    LOGOS_ASSERT_FALSE(restarted.abortUnsentExecution(id));
    cleanup(dir);
}

LOGOS_TEST(unrecordable_outcome_after_the_barrier_is_never_retried)
{
    const auto dir = freshDir("field_wallet_serial_outcome_fail");
    std::uint64_t id = 0;
    {
        field::TransactionState state;
        state.initialize(dir);
        id = pending(state);
        // The barrier is durable before the (simulated) broadcast call.
        LOGOS_ASSERT_TRUE(state.beginExecution(id));
        BlockedJournal blocked(dir / "transactions.json");
        LOGOS_ASSERT_FALSE(state.markSucceeded(id, "{\"tx_hash\":\"ab\"}"));
        LOGOS_ASSERT_FALSE(state.markIndeterminate(id, "{}"));
        LOGOS_ASSERT_FALSE(state.markExecutionFailed(id, "{}"));
        // Still Executing in memory: no second attempt in this process.
        LOGOS_ASSERT_FALSE(state.beginExecution(id));
    }
    field::TransactionState restarted;
    restarted.initialize(dir);
    LOGOS_ASSERT_TRUE(restarted.find(id)->status == TransactionRequestStatus::Indeterminate);
    LOGOS_ASSERT_FALSE(restarted.beginExecution(id));
    LOGOS_ASSERT_FALSE(restarted.cancelWalletPending(id));
    cleanup(dir);
}

LOGOS_TEST(quarantined_execution_is_never_returned_to_pending)
{
    const auto dir = freshDir("field_wallet_serial_quarantine");
    field::TransactionState state;
    state.initialize(dir);
    const auto id = pending(state);
    LOGOS_ASSERT_TRUE(state.beginExecution(id));
    LOGOS_ASSERT_TRUE(state.quarantine(id, "{\"tx_hash\":\"ab\"}"));
    LOGOS_ASSERT_FALSE(state.abortUnsentExecution(id));
    LOGOS_ASSERT_TRUE(state.find(id)->status == TransactionRequestStatus::Executing);
    cleanup(dir);
}

LOGOS_TEST(unverified_submit_failures_are_indeterminate)
{
    using field::ExecutionOutcome;
    auto submit = [](const std::string& error) {
        return json{{"success", false}, {"tx_hash", ""}, {"error", error}, {"is_dry_run", false}}.dump();
    };
    for (const char* code : {"12", "21", "8", "99", "24"})
        LOGOS_ASSERT_TRUE(field::classifyExecutionOutcome(
            true, submit(std::string("transfer_public: wallet FFI error ") + code)).outcome ==
            ExecutionOutcome::Indeterminate);
    for (const char* code : {"10", "11", "25", "26"})
        LOGOS_ASSERT_TRUE(field::classifyExecutionOutcome(
            true, submit(std::string("transfer_public: wallet FFI error ") + code)).outcome ==
            ExecutionOutcome::Rejected);
    LOGOS_ASSERT_TRUE(field::classifyExecutionOutcome(false, "").outcome == ExecutionOutcome::Indeterminate);
}

LOGOS_TEST(final_fee_refresh_is_classified_conservatively)
{
    using field::RefreshOutcome;
    const auto review = reviewed();
    auto classify = [&](bool ok, const std::string& payload) {
        return field::classifyRefreshOutcome(ok, payload, review);
    };

    // Unverified: transport failure, unparseable, not a dry run, or a hash.
    LOGOS_ASSERT_TRUE(classify(false, dryRun()).outcome == RefreshOutcome::Indeterminate);
    LOGOS_ASSERT_TRUE(classify(true, "").outcome == RefreshOutcome::Indeterminate);
    LOGOS_ASSERT_TRUE(classify(true, "not json").outcome == RefreshOutcome::Indeterminate);
    json not_dry = json::parse(dryRun());
    not_dry["is_dry_run"] = false;
    LOGOS_ASSERT_TRUE(classify(true, not_dry.dump()).outcome == RefreshOutcome::Indeterminate);
    json hashed = json::parse(dryRun());
    hashed["tx_hash"] = "ab12";
    const auto with_hash = classify(true, hashed.dump());
    LOGOS_ASSERT_TRUE(with_hash.outcome == RefreshOutcome::Indeterminate);
    LOGOS_ASSERT_EQ(with_hash.code, std::string("dry_run_returned_tx_hash"));
    for (const char* code : {"8", "21", "99"})
        LOGOS_ASSERT_TRUE(classify(true, failure(std::string("transfer_public: wallet FFI error ") + code)).outcome ==
                          RefreshOutcome::Indeterminate);

    // Provably not sent: local dry-run failures and dry runs Field rejects.
    for (const char* code : {"10", "11", "12", "25", "26"})
        LOGOS_ASSERT_TRUE(classify(true, failure(std::string("transfer_public: wallet FFI error ") + code)).outcome ==
                          RefreshOutcome::NotSent);
    const auto raised = classify(true, dryRun(fee("1500")));
    LOGOS_ASSERT_TRUE(raised.outcome == RefreshOutcome::NotSent);
    LOGOS_ASSERT_EQ(raised.code, std::string("fee_review_changed"));
    LOGOS_ASSERT_FALSE(raised.reason.empty());

    // Unchanged (or lower) fee: proceed.
    const auto same = classify(true, dryRun());
    LOGOS_ASSERT_TRUE(same.outcome == RefreshOutcome::Proceed);
    LOGOS_ASSERT_TRUE(same.review.has_value());
    LOGOS_ASSERT_TRUE(classify(true, dryRun(fee("1100"))).outcome == RefreshOutcome::Proceed);
}

#include <logos_test.h>

#include "fee_review.h"
#include "public_fee_safety.h"
#include "transaction_state.h"

#include <filesystem>
#include <fstream>
#include <iterator>
#include <string>

#include <nlohmann/json.hpp>

// The initial fee preview: zero-tip parameters, conservative classification,
// review validation before persisting, and the barrier/journal transitions
// the module drives around the simulation.

namespace {

using field::RefreshOutcome;
using field::TransactionRequestStatus;
using nlohmann::json;

const std::string kSender(64, 'a');
const std::string kSenderBase58 = "CVDFLCAjXhVWiPXH9nTCTpCgVzmDVoiPzNJYuccr1dqB";
const char* kStorage = "/wallet/a/storage.json";

json report(const std::string& height = "1667")
{
    json r = {{"cycles", "123456"}, {"fee_at_head", "900"}, {"reserve_at_head", "1000"},
              {"wire_bytes", "512"}, {"revert_reason", nullptr}, {"headroom_blocks", "4"},
              {"headroom_reserve", "0"}};
    if (!height.empty())
        r["fee_state"] = {{"height", height}};
    return r;
}

json fee(const std::string& payer = kSenderBase58, const std::string& tip = "0")
{
    return {{"kind", "public"}, {"payer", payer}, {"gas_limit", "200000"},
            {"tip", tip}, {"max_fee", "1200"}};
}

std::string dryRun(const json& f = fee(), const json& r = report())
{
    return json{{"success", true}, {"tx_hash", ""}, {"error", ""},
                {"is_dry_run", true}, {"dry_run", r}, {"fee", f}}.dump();
}

std::string failure(const std::string& error)
{
    return json{{"success", false}, {"tx_hash", ""}, {"error", error},
                {"is_dry_run", false}, {"dry_run", nullptr}, {"fee", nullptr}}.dump();
}

field::TransactionRequest request()
{
    field::TransactionRequest r;
    r.origin = field::TransactionOrigin::Wallet;
    r.kind = field::TransactionRequestKind::PublicNativeTransfer;
    r.account_kind = field::AccountKind::Public;
    r.signing_source = field::SigningSource::Software;
    r.account_id = kSender;
    r.destination_account_id = std::string(64, 'b');
    r.amount_le16_hex = "e8030000000000000000000000000000";
    return r;
}

std::string validate(const std::string& payload, const std::string& tip = "0")
{
    const auto parsed = field::classifyPreviewOutcome(true, payload);
    if (parsed.outcome != RefreshOutcome::Proceed)
        return "not_a_review";
    const char* error = field::previewFeeSafetyError(request(), *parsed.review, tip);
    return error ? error : "";
}

std::filesystem::path freshDir(const std::string& name)
{
    const auto dir = std::filesystem::temp_directory_path() / name;
    std::error_code ec;
    std::filesystem::remove_all(dir, ec);
    return dir;
}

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

std::uint64_t pending(field::TransactionState& state)
{
    return *state.createWalletPublicTransfer(
        kSender, std::string(64, 'b'), "e8030000000000000000000000000000",
        field::SigningSource::Software, kStorage);
}

field::FeeReview review()
{
    return *field::classifyPreviewOutcome(true, dryRun()).review;
}

void cleanup(const std::filesystem::path& dir)
{
    std::error_code ec;
    std::filesystem::remove_all(dir, ec);
}

} // namespace

LOGOS_TEST(preview_pins_the_users_tip_defaulting_to_zero)
{
    const json params = json::parse(field::publicPreviewFeeParamsJson());
    LOGOS_ASSERT_EQ(params.size(), std::size_t(1));
    LOGOS_ASSERT_EQ(params["tip"].get<std::string>(), std::string("0"));
    const json tipped = json::parse(field::previewFeeParamsJson("250"));
    LOGOS_ASSERT_EQ(tipped.size(), std::size_t(1));
    LOGOS_ASSERT_EQ(tipped["tip"].get<std::string>(), std::string("250"));
    LOGOS_ASSERT_EQ(json::parse(field::previewFeeParamsJson())["tip"].get<std::string>(),
                    std::string("0"));
}

LOGOS_TEST(preview_is_validated_before_it_is_persisted)
{
    LOGOS_ASSERT_EQ(validate(dryRun()), std::string());
    json priv = {{"kind", "private"}, {"payer", kSenderBase58}, {"reserve", "3000"},
                 {"tip", "0"}, {"refund_to", nullptr}};
    json priv_report = report();
    priv_report["fee_at_head"] = "0";
    priv_report["reserve_at_head"] = "0";
    priv_report["headroom_reserve"] = "3000";
    LOGOS_ASSERT_EQ(validate(dryRun(priv, priv_report)), std::string("fee_kind_unsupported"));
    // The review must declare exactly the tip the user chose.
    LOGOS_ASSERT_EQ(validate(dryRun(fee(kSenderBase58, "5"))), std::string("fee_tip_mismatch"));
    LOGOS_ASSERT_EQ(validate(dryRun(fee(kSenderBase58, "5")), "5"), std::string());
    LOGOS_ASSERT_EQ(validate(dryRun(), "5"), std::string("fee_tip_mismatch"));
    LOGOS_ASSERT_EQ(validate(dryRun(fee(kSender))), std::string("fee_payer_mismatch"));
    LOGOS_ASSERT_EQ(validate(dryRun(fee("11111111111111111111111111111112"))),
                    std::string("fee_payer_mismatch"));
    LOGOS_ASSERT_EQ(validate(dryRun(fee(), report(""))), std::string("fee_state_height_unavailable"));
    json head_over = report();
    head_over["fee_at_head"] = "1001";
    LOGOS_ASSERT_EQ(validate(dryRun(fee(), head_over)), std::string("fee_reserve_inconsistent"));
    // No fee policy approval exists: a supported route's valid preview passes.
    LOGOS_ASSERT_TRUE(field::previewFeeSafetyError(request(), review(), "0") == nullptr);
}

LOGOS_TEST(preview_outcomes_are_classified_conservatively)
{
    auto outcome = [](bool ok, const std::string& payload) {
        return field::classifyPreviewOutcome(ok, payload).outcome;
    };
    // Possibly broadcast: transport failure, empty or malformed reply, no
    // proof of a dry run, a hash, or an unverified failure.
    LOGOS_ASSERT_TRUE(outcome(false, dryRun()) == RefreshOutcome::Indeterminate);
    LOGOS_ASSERT_TRUE(outcome(true, "") == RefreshOutcome::Indeterminate);
    LOGOS_ASSERT_TRUE(outcome(true, "{\"truncated\":") == RefreshOutcome::Indeterminate);
    json not_dry = json::parse(dryRun());
    not_dry["is_dry_run"] = false;
    LOGOS_ASSERT_TRUE(outcome(true, not_dry.dump()) == RefreshOutcome::Indeterminate);
    json hashed = json::parse(dryRun());
    hashed["tx_hash"] = "ab12";
    const auto with_hash = field::classifyPreviewOutcome(true, hashed.dump());
    LOGOS_ASSERT_TRUE(with_hash.outcome == RefreshOutcome::Indeterminate);
    LOGOS_ASSERT_EQ(with_hash.code, std::string("dry_run_returned_tx_hash"));
    for (const char* code : {"8", "21", "99"})
        LOGOS_ASSERT_TRUE(outcome(true, failure(std::string("transfer_public: wallet FFI error ") + code)) ==
                          RefreshOutcome::Indeterminate);
    LOGOS_ASSERT_TRUE(outcome(true, failure("transfer_public: unknown fee_params_json key")) ==
                      RefreshOutcome::Indeterminate);
    LOGOS_ASSERT_EQ(field::classifyPreviewOutcome(false, "").code, std::string("fee_review_unverified"));
    // Provably not sent.
    for (const char* code : {"10", "11", "12", "25", "26"})
        LOGOS_ASSERT_TRUE(outcome(true, failure(std::string("transfer_public: wallet FFI error ") + code)) ==
                          RefreshOutcome::NotSent);
    json reverting = report();
    reverting["revert_reason"] = "boom";
    LOGOS_ASSERT_TRUE(outcome(true, dryRun(fee(), reverting)) == RefreshOutcome::NotSent);
    LOGOS_ASSERT_EQ(field::classifyPreviewOutcome(true, dryRun(fee(), reverting)).code,
                    std::string("fee_review_would_revert"));
    // An explicit admission failure keeps the same not-sent outcome.
    reverting["revert_reason"] = "A delivery named X, whose account is declared public but not admitted";
    const auto unadmitted = field::classifyPreviewOutcome(true, dryRun(fee(), reverting));
    LOGOS_ASSERT_TRUE(unadmitted.outcome == RefreshOutcome::NotSent);
    LOGOS_ASSERT_EQ(unadmitted.code, std::string("fee_review_public_actor_not_admitted"));
    // A good dry run.
    LOGOS_ASSERT_TRUE(outcome(true, dryRun()) == RefreshOutcome::Proceed);
}

LOGOS_TEST(unsent_preview_returns_to_pending_with_its_review_atomically)
{
    const auto dir = freshDir("field_wallet_preview_complete");
    std::uint64_t id = 0;
    {
        field::TransactionState state;
        state.initialize(dir);
        id = pending(state);
        LOGOS_ASSERT_TRUE(state.beginExecution(id));   // barrier before the dry run
        // Only from Executing, for the request's own wallet.
        LOGOS_ASSERT_FALSE(state.completeUnsentPreview(id, "/other/storage.json", review()));
        LOGOS_ASSERT_TRUE(state.completeUnsentPreview(id, kStorage, review()));
        LOGOS_ASSERT_TRUE(state.find(id)->status == TransactionRequestStatus::Pending);
        LOGOS_ASSERT_TRUE(state.find(id)->fee_review.has_value());
        LOGOS_ASSERT_FALSE(state.completeUnsentPreview(id, kStorage, review()));
    }
    field::TransactionState restarted;
    restarted.initialize(dir);
    LOGOS_ASSERT_TRUE(restarted.find(id)->status == TransactionRequestStatus::Pending);
    LOGOS_ASSERT_EQ(restarted.find(id)->fee_review->fee.tip, std::string("0"));
    cleanup(dir);
}

LOGOS_TEST(interrupted_preview_is_never_executed_after_restart)
{
    const auto dir = freshDir("field_wallet_preview_interrupted");
    std::uint64_t id = 0;
    {
        field::TransactionState state;
        state.initialize(dir);
        id = pending(state);
        LOGOS_ASSERT_TRUE(state.beginExecution(id));
        // The simulation never returns (crash, kill): no further write.
    }
    field::TransactionState restarted;
    restarted.initialize(dir);
    LOGOS_ASSERT_TRUE(restarted.find(id)->status == TransactionRequestStatus::Indeterminate);
    LOGOS_ASSERT_FALSE(restarted.beginExecution(id));
    LOGOS_ASSERT_FALSE(restarted.completeUnsentPreview(id, kStorage, review()));
    cleanup(dir);
}

LOGOS_TEST(unsaveable_preview_completion_stays_blocked)
{
    const auto dir = freshDir("field_wallet_preview_unsaved");
    std::uint64_t id = 0;
    {
        field::TransactionState state;
        state.initialize(dir);
        id = pending(state);
        LOGOS_ASSERT_TRUE(state.beginExecution(id));
        BlockedJournal blocked(dir / "transactions.json");
        LOGOS_ASSERT_FALSE(state.completeUnsentPreview(id, kStorage, review()));
        LOGOS_ASSERT_FALSE(state.abortUnsentExecution(id));
        LOGOS_ASSERT_TRUE(state.find(id)->status == TransactionRequestStatus::Executing);
    }
    field::TransactionState restarted;
    restarted.initialize(dir);
    LOGOS_ASSERT_TRUE(restarted.find(id)->status == TransactionRequestStatus::Indeterminate);
    cleanup(dir);
}

LOGOS_TEST(ambiguous_preview_keeps_its_hash_and_is_blocked)
{
    const auto dir = freshDir("field_wallet_preview_hash");
    field::TransactionState state;
    state.initialize(dir);
    const auto id = pending(state);
    LOGOS_ASSERT_TRUE(state.beginExecution(id));
    json hashed = json::parse(dryRun());
    hashed["tx_hash"] = std::string(64, 'c');
    // What the module does on an Indeterminate preview.
    LOGOS_ASSERT_TRUE(state.markIndeterminate(id, hashed.dump()));
    const auto stored = state.find(id);
    LOGOS_ASSERT_TRUE(stored->status == TransactionRequestStatus::Indeterminate);
    LOGOS_ASSERT_EQ(*field::pollableTxHash(*stored), std::string(64, 'c'));
    LOGOS_ASSERT_FALSE(state.beginExecution(id));
    LOGOS_ASSERT_FALSE(state.completeUnsentPreview(id, kStorage, review()));
    LOGOS_ASSERT_FALSE(state.cancelWalletPending(id));

    // A quarantined preview (journal unwritable) is never completed either.
    const auto second = *state.createWalletPublicTransfer(
        std::string(64, 'd'), std::string(64, 'b'), "e8030000000000000000000000000000",
        field::SigningSource::Software, kStorage);
    LOGOS_ASSERT_TRUE(state.beginExecution(second));
    LOGOS_ASSERT_TRUE(state.quarantine(second, hashed.dump()));
    LOGOS_ASSERT_FALSE(state.completeUnsentPreview(second, kStorage, review()));
    LOGOS_ASSERT_FALSE(state.abortUnsentExecution(second));
    cleanup(dir);
}

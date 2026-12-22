#include <logos_test.h>

#include "transaction_state.h"
#include "transfer_identity.h"

#include <filesystem>
#include <fstream>
#include <optional>
#include <string>

#include <nlohmann/json.hpp>

// Equivalent-transfer protection: a new request ID for the same transfer
// must not bypass the protection on an unresolved or submitted one.

namespace {

using field::SigningSource;
using field::TransactionRequest;
using field::TransactionRequestKind;
using field::TransactionRequestStatus;
using field::TransactionState;

const char* kWalletA = "/wallet/a/storage.json";
const char* kWalletB = "/wallet/b/storage.json";
const char* kAmount = "e8030000000000000000000000000000";   // 1000
const char* kOtherAmount = "e9030000000000000000000000000000";

std::filesystem::path freshDir(const std::string& name)
{
    const auto dir = std::filesystem::temp_directory_path() / name;
    std::error_code ec;
    std::filesystem::remove_all(dir, ec);
    std::filesystem::create_directories(dir, ec);
    return dir;
}

void cleanup(const std::filesystem::path& dir)
{
    std::error_code ec;
    std::filesystem::remove_all(dir, ec);
}

struct Prepared {
    std::optional<std::uint64_t> id;
    std::optional<std::uint64_t> equivalent;
};

Prepared prepare(TransactionState& state,
                 const std::string& recipient = std::string(64, 'b'),
                 const std::string& amount = kAmount,
                 const std::string& wallet = kWalletA,
                 const std::string& sender = std::string(64, 'a'),
                 SigningSource source = SigningSource::Software)
{
    Prepared out;
    out.id = state.createWalletPublicTransfer(sender, recipient, amount, source, wallet,
                                              &out.equivalent);
    return out;
}

TransactionRequest request(const std::string& wallet = kWalletA)
{
    TransactionRequest r;
    r.wallet_storage_path = wallet;
    r.kind = TransactionRequestKind::PublicNativeTransfer;
    r.account_id = std::string(64, 'a');
    r.destination_account_id = std::string(64, 'b');
    r.amount_le16_hex = kAmount;
    return r;
}

const std::string kHashResult =
    "{\"success\":true,\"tx_hash\":\"" + std::string(64, 'c') + "\"}";

} // namespace

LOGOS_TEST(transfer_identity_is_canonical_and_separates_every_component)
{
    const auto base = *field::transferIdentity(request(), "zone");
    TransactionRequest upper = request();
    upper.account_id = std::string(64, 'A');
    upper.destination_account_id = std::string(64, 'B');
    upper.amount_le16_hex = "E8030000000000000000000000000000";
    upper.origin = field::TransactionOrigin::Provider;
    upper.signing_source = SigningSource::Keycard;
    // Case, origin and signing source do not make a different transfer.
    LOGOS_ASSERT_TRUE(*field::transferIdentity(upper, "ZONE") == base);
    LOGOS_ASSERT_EQ(base.asset, std::string("native"));
    LOGOS_ASSERT_EQ(base.route, std::string("public"));

    LOGOS_ASSERT_FALSE(*field::transferIdentity(request(kWalletB), "zone") == base);
    LOGOS_ASSERT_FALSE(*field::transferIdentity(request(), "other-zone") == base);
    TransactionRequest changed = request();
    changed.account_id = std::string(64, 'd');
    LOGOS_ASSERT_FALSE(*field::transferIdentity(changed, "zone") == base);
    changed = request();
    changed.destination_account_id = std::string(64, 'e');
    LOGOS_ASSERT_FALSE(*field::transferIdentity(changed, "zone") == base);
    changed = request();
    changed.amount_le16_hex = kOtherAmount;
    LOGOS_ASSERT_FALSE(*field::transferIdentity(changed, "zone") == base);
    changed = request();
    changed.kind = TransactionRequestKind::PublicToOwnedPrivateNativeTransfer;
    LOGOS_ASSERT_FALSE(*field::transferIdentity(changed, "zone") == base);

    // A request without a wallet scope has no identity.
    LOGOS_ASSERT_FALSE(field::transferIdentity(request(""), "zone").has_value());
}

LOGOS_TEST(only_executing_submitted_and_indeterminate_outcomes_block)
{
    LOGOS_ASSERT_TRUE(field::blocksEquivalentTransfer(TransactionRequestStatus::Executing));
    LOGOS_ASSERT_TRUE(field::blocksEquivalentTransfer(TransactionRequestStatus::Succeeded));
    LOGOS_ASSERT_TRUE(field::blocksEquivalentTransfer(TransactionRequestStatus::Indeterminate));
    LOGOS_ASSERT_FALSE(field::blocksEquivalentTransfer(TransactionRequestStatus::Pending));
    LOGOS_ASSERT_FALSE(field::blocksEquivalentTransfer(TransactionRequestStatus::Rejected));
    LOGOS_ASSERT_FALSE(field::blocksEquivalentTransfer(TransactionRequestStatus::ExecutionFailed));
    LOGOS_ASSERT_FALSE(field::blocksEquivalentTransfer(TransactionRequestStatus::Included));
}

LOGOS_TEST(preparation_refuses_equivalents_of_executing_submitted_and_indeterminate)
{
    const auto dir = freshDir("fw_equivalent_states");
    TransactionState state;
    state.initialize(dir);

    // Executing.
    const auto a = prepare(state);
    LOGOS_ASSERT_TRUE(a.id.has_value());
    LOGOS_ASSERT_TRUE(state.beginExecution(*a.id));
    auto again = prepare(state);
    LOGOS_ASSERT_FALSE(again.id.has_value());
    LOGOS_ASSERT_TRUE(again.equivalent == a.id);

    // Submitted (Succeeded).
    LOGOS_ASSERT_TRUE(state.markSucceeded(*a.id, kHashResult));
    again = prepare(state);
    LOGOS_ASSERT_FALSE(again.id.has_value());
    LOGOS_ASSERT_TRUE(again.equivalent == a.id);

    // Indeterminate, on another recipient.
    const auto c = prepare(state, std::string(64, 'c'));
    LOGOS_ASSERT_TRUE(c.id.has_value());
    LOGOS_ASSERT_TRUE(state.beginExecution(*c.id));
    LOGOS_ASSERT_TRUE(state.markIndeterminate(*c.id, "lost"));
    again = prepare(state, std::string(64, 'c'));
    LOGOS_ASSERT_FALSE(again.id.has_value());
    LOGOS_ASSERT_TRUE(again.equivalent == c.id);
    // Case differences are the same transfer.
    again = prepare(state, std::string(64, 'C'), "E8030000000000000000000000000000");
    LOGOS_ASSERT_TRUE(again.equivalent == c.id);
    LOGOS_ASSERT_FALSE(again.id.has_value());

    // No false collisions: another wallet, recipient, amount or sender.
    LOGOS_ASSERT_TRUE(prepare(state, std::string(64, 'b'), kAmount, kWalletB).id.has_value());
    LOGOS_ASSERT_TRUE(prepare(state, std::string(64, 'e')).id.has_value());
    LOGOS_ASSERT_TRUE(prepare(state, std::string(64, 'b'), kOtherAmount).id.has_value());
    LOGOS_ASSERT_TRUE(prepare(state, std::string(64, 'b'), kAmount, kWalletA,
                              std::string(64, 'd')).id.has_value());
    cleanup(dir);
}

LOGOS_TEST(reconciled_or_provably_unsent_outcomes_do_not_block)
{
    const auto dir = freshDir("fw_equivalent_resolved");
    TransactionState state;
    state.initialize(dir);

    // Provably unsent: back to Pending, then reused, never blocked.
    const auto a = prepare(state);
    LOGOS_ASSERT_TRUE(state.beginExecution(*a.id));
    LOGOS_ASSERT_TRUE(state.abortUnsentExecution(*a.id));
    auto again = prepare(state);
    LOGOS_ASSERT_TRUE(again.id == a.id);

    // Rejected before execution.
    LOGOS_ASSERT_TRUE(state.beginExecution(*a.id));
    LOGOS_ASSERT_TRUE(state.markExecutionFailed(*a.id, "rejected"));
    again = prepare(state);
    LOGOS_ASSERT_TRUE(again.id.has_value());
    LOGOS_ASSERT_FALSE(again.equivalent.has_value());

    // Submitted, then reconciled by a status poll (Included): an
    // intentional repeat payment may proceed.
    const auto b = prepare(state, std::string(64, 'c'));
    LOGOS_ASSERT_TRUE(state.beginExecution(*b.id));
    LOGOS_ASSERT_TRUE(state.markSucceeded(*b.id, kHashResult));
    LOGOS_ASSERT_FALSE(prepare(state, std::string(64, 'c')).id.has_value());
    LOGOS_ASSERT_TRUE(state.markIncluded(*b.id));
    LOGOS_ASSERT_TRUE(prepare(state, std::string(64, 'c')).id.has_value());

    // Cancelled pending requests do not block either.
    const auto d = prepare(state, std::string(64, 'e'));
    LOGOS_ASSERT_TRUE(state.cancelWalletPending(*d.id));
    LOGOS_ASSERT_TRUE(prepare(state, std::string(64, 'e')).id.has_value());
    cleanup(dir);
}

LOGOS_TEST(equivalent_request_prepared_earlier_cannot_execute_once_one_is_unresolved)
{
    const auto dir = freshDir("fw_equivalent_earlier");
    TransactionState state;
    state.initialize(dir);

    // Two equivalent pending requests (not identical, so not reused).
    const auto a = prepare(state);
    const auto b = prepare(state, std::string(64, 'B'));
    const auto k = prepare(state, std::string(64, 'b'), kAmount, kWalletA,
                           std::string(64, 'a'), SigningSource::Keycard);
    LOGOS_ASSERT_TRUE(a.id.has_value() && b.id.has_value() && k.id.has_value());
    LOGOS_ASSERT_TRUE(*a.id != *b.id && *a.id != *k.id);
    LOGOS_ASSERT_FALSE(state.equivalentUnresolvedTransfer(*b.id).has_value());

    // While A is executing, neither may begin (the check and the
    // transition are one locked step), whatever its signing source.
    LOGOS_ASSERT_TRUE(state.beginExecution(*a.id));
    LOGOS_ASSERT_FALSE(state.beginExecution(*b.id));
    LOGOS_ASSERT_FALSE(state.beginExecution(*k.id));
    LOGOS_ASSERT_TRUE(state.equivalentUnresolvedTransfer(*b.id) == a.id);
    LOGOS_ASSERT_TRUE(state.find(*b.id)->status == TransactionRequestStatus::Pending);

    // Still refused once A's outcome is unknown, and also after submission.
    LOGOS_ASSERT_TRUE(state.markIndeterminate(*a.id, "lost"));
    LOGOS_ASSERT_FALSE(state.beginExecution(*b.id));
    LOGOS_ASSERT_TRUE(state.find(*b.id)->status == TransactionRequestStatus::Pending);
    // The blocked request can still be cancelled; it never sent anything.
    LOGOS_ASSERT_TRUE(state.cancelWalletPending(*b.id));
    cleanup(dir);
}

LOGOS_TEST(lost_submission_response_blocks_equivalents_after_restart_and_reopen)
{
    const auto dir = freshDir("fw_equivalent_restart");
    std::uint64_t lost = 0;
    {
        TransactionState state;
        state.initialize(dir);
        const auto a = prepare(state);
        lost = *a.id;
        // Journaled Executing, then the process ends before any outcome.
        LOGOS_ASSERT_TRUE(state.beginExecution(lost));
    }
    {
        // Restart: recovered as Indeterminate, which still blocks.
        TransactionState state;
        state.initialize(dir);
        LOGOS_ASSERT_TRUE(state.find(lost)->status == TransactionRequestStatus::Indeterminate);
        const auto again = prepare(state);
        LOGOS_ASSERT_FALSE(again.id.has_value());
        LOGOS_ASSERT_TRUE(again.equivalent == lost);
        // Other wallets are unaffected.
        LOGOS_ASSERT_TRUE(prepare(state, std::string(64, 'b'), kAmount, kWalletB).id.has_value());
    }
    {
        // Reopening again (a second restart) keeps the protection.
        TransactionState state;
        state.initialize(dir);
        LOGOS_ASSERT_TRUE(prepare(state).equivalent == lost);
    }
    cleanup(dir);
}

LOGOS_TEST(quarantine_records_block_equivalents_even_without_a_journal_entry)
{
    const auto dir = freshDir("fw_equivalent_quarantine");
    {
        nlohmann::json records = nlohmann::json::array();
        records.push_back({{"id", 99}, {"walletStoragePath", kWalletA},
                           {"accountId", std::string(64, 'a')},
                           {"destinationAccountId", std::string(64, 'b')},
                           {"amountLe16Hex", kAmount}, {"evidence", "lost"}});
        std::ofstream(dir / "transactions.quarantine.json") << records.dump();
    }
    TransactionState state;
    state.initialize(dir);
    LOGOS_ASSERT_TRUE(state.ready());
    LOGOS_ASSERT_EQ(state.unmatchedQuarantineCount(), std::size_t(1));
    const auto again = prepare(state);
    LOGOS_ASSERT_FALSE(again.id.has_value());
    LOGOS_ASSERT_TRUE(again.equivalent == std::optional<std::uint64_t>(99));
    LOGOS_ASSERT_TRUE(prepare(state, std::string(64, 'e')).id.has_value());

    // A request quarantined in this process blocks whatever its journal says.
    const auto q = prepare(state, std::string(64, 'f'));
    LOGOS_ASSERT_TRUE(state.quarantine(*q.id, "{\"tx_hash\":\"ab\"}"));
    LOGOS_ASSERT_TRUE(state.find(*q.id)->status == TransactionRequestStatus::Pending);
    const auto f = prepare(state, std::string(64, 'f'));
    LOGOS_ASSERT_FALSE(f.id.has_value());
    LOGOS_ASSERT_TRUE(f.equivalent == q.id);
    cleanup(dir);
}

// Deliberate repeat (Dec 20 candidate, ef37cfb): a wallet-owned software
// payment may repeat an ordinary submitted or indeterminate transfer, but
// only as a new request with its own review and approval. The earlier
// request is preserved and never sent again.
LOGOS_TEST(wallet_repeat_policy_preserves_original_and_requires_new_request_on_every_route)
{
    const std::string sender(64, 'a'), recipient(64, 'b');
    for (int route = 0; route < 4; ++route) {
        const auto dir = freshDir("fw_intentional_repeat_" + std::to_string(route));
        const auto create = [&](TransactionState& state) -> std::optional<std::uint64_t> {
            switch (route) {
                case 0: return state.createWalletPublicTransfer(sender, recipient,
                    kAmount, SigningSource::Software, kWalletA, nullptr, true);
                case 1: return state.createWalletShieldingTransfer(sender, recipient,
                    kAmount, kWalletA, nullptr, true);
                case 2: return state.createWalletPrivateTransfer(sender, recipient,
                    kAmount, kWalletA, nullptr, true);
                default: return state.createWalletDeshieldingTransfer(sender, recipient,
                    kAmount, kWalletA, nullptr, true);
            }
        };
        std::uint64_t original = 0, second = 0;
        {
            TransactionState state;
            state.initialize(dir);
            const auto a = create(state);
            LOGOS_ASSERT_TRUE(a.has_value());
            original = *a;
            LOGOS_ASSERT_TRUE(create(state) == a);          // pending draft reuse
            LOGOS_ASSERT_TRUE(state.beginExecution(original, true));
            LOGOS_ASSERT_FALSE(create(state).has_value());  // active conflict
            LOGOS_ASSERT_TRUE(state.markIndeterminate(original, "lost"));
            LOGOS_ASSERT_FALSE(state.beginExecution(original, true)); // never retried
        }
        {
            TransactionState state;
            state.initialize(dir);
            const auto a = create(state);
            LOGOS_ASSERT_TRUE(a.has_value() && *a != original);
            second = *a;
            // Disclosed to the review, not hidden: the default policy still
            // names the unresolved original.
            LOGOS_ASSERT_TRUE(state.equivalentUnresolvedTransfer(second) == original);
            LOGOS_ASSERT_FALSE(state.equivalentUnresolvedTransfer(second, true).has_value());
            LOGOS_ASSERT_FALSE(state.find(second)->fee_review.has_value());
            LOGOS_ASSERT_TRUE(state.beginExecution(second, true));
            LOGOS_ASSERT_TRUE(state.abortUnsentExecution(second)); // proved unsent
            LOGOS_ASSERT_TRUE(state.beginExecution(second, true));
            LOGOS_ASSERT_TRUE(state.markSucceeded(second, kHashResult));
            LOGOS_ASSERT_FALSE(state.beginExecution(second, true));
            LOGOS_ASSERT_FALSE(state.beginExecution(original, true));
            LOGOS_ASSERT_TRUE(state.find(original)->status == TransactionRequestStatus::Indeterminate);
            LOGOS_ASSERT_EQ(state.find(original)->result, std::string("lost"));
            const auto third = create(state);
            LOGOS_ASSERT_TRUE(third.has_value() && *third != original && *third != second);
            LOGOS_ASSERT_FALSE(state.find(*third)->fee_review.has_value());
            LOGOS_ASSERT_TRUE(state.cancelWalletPending(*third));
        }
        cleanup(dir);
    }
}

LOGOS_TEST(wallet_repeat_policy_never_bypasses_quarantine_or_nonsoftware_scope)
{
    const auto dir = freshDir("fw_repeat_quarantine");
    TransactionState state;
    state.initialize(dir);
    const std::string sender(64, 'a'), recipient(64, 'b');
    const auto a = prepare(state);
    LOGOS_ASSERT_TRUE(a.id.has_value());
    LOGOS_ASSERT_TRUE(state.quarantine(*a.id, kHashResult));
    LOGOS_ASSERT_FALSE(state.createWalletPublicTransfer(sender, recipient, kAmount,
        SigningSource::Software, kWalletA, nullptr, true).has_value());
    LOGOS_ASSERT_FALSE(state.beginExecution(*a.id, true));
    const auto b = prepare(state, std::string(64, 'e'));
    LOGOS_ASSERT_TRUE(b.id.has_value());
    LOGOS_ASSERT_TRUE(state.beginExecution(*b.id));
    LOGOS_ASSERT_TRUE(state.markIndeterminate(*b.id, "lost"));
    // Keycard (non-software) keeps the conservative policy.
    LOGOS_ASSERT_FALSE(state.createWalletPublicTransfer(sender, std::string(64, 'e'), kAmount,
        SigningSource::Keycard, kWalletA, nullptr, true).has_value());
    // Without the repeat flag (provider paths) the original still blocks.
    LOGOS_ASSERT_FALSE(state.createWalletPublicTransfer(sender, std::string(64, 'e'), kAmount,
        SigningSource::Software, kWalletA, nullptr).has_value());
    cleanup(dir);
}

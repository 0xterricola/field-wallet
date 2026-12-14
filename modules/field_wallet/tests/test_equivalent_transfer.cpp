#include <logos_test.h>

#include "transaction_state.h"
#include "token_initialization_plan.h"
#include "execution_eligibility.h"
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

LOGOS_TEST(token_initialization_journal_round_trip)
{
    field::TransactionRequestStore store;

    const auto id = store.createWalletTokenInitializeHolding(
        std::string(64, 'a'),
        std::string(64, 'b'),
        std::string(64, 'c'),
        kWalletA);

    LOGOS_ASSERT_TRUE(id.has_value());

    const auto raw = field::transactionStoreToJsonString(store);
    auto doc = nlohmann::json::parse(raw);

    LOGOS_ASSERT_EQ(doc["version"].get<int>(), 8);

    const auto restored = field::transactionStoreFromJsonString(raw);
    LOGOS_ASSERT_TRUE(restored.has_value());

    const auto request = restored->find(*id);
    LOGOS_ASSERT_TRUE(request.has_value());
    LOGOS_ASSERT_TRUE(request->kind ==
        TransactionRequestKind::TokenInitializeHolding);
    LOGOS_ASSERT_TRUE(field::isValidTokenInitializationRequest(*request));
    LOGOS_ASSERT_EQ(request->token_definition_id, std::string(64, 'b'));
    LOGOS_ASSERT_EQ(request->token_program_id, std::string(64, 'c'));
    LOGOS_ASSERT_TRUE(request->amount_le16_hex.empty());
    LOGOS_ASSERT_TRUE(request->destination_account_id.empty());

    // Eligible for guarded testnet execution (still behind the master
    // switch and isolated testnet authorization).
    LOGOS_ASSERT_TRUE(field::checkExecutionEligibility(
        *request, field::TransactionOrigin::Wallet, false, nullptr)
        .has_value());

    auto changed = *request;
    changed.token_definition_id = std::string(64, 'd');
    LOGOS_ASSERT_FALSE(field::executionRequestUnchanged(*request, changed));

    changed = *request;
    changed.token_program_id = std::string(64, 'd');
    LOGOS_ASSERT_FALSE(field::executionRequestUnchanged(*request, changed));

    doc["version"] = 6;
    LOGOS_ASSERT_FALSE(field::transactionStoreFromJsonString(doc.dump())
        .has_value());
}

LOGOS_TEST(token_initialization_rejects_invalid_journal_fields)
{
    field::TransactionRequestStore store;

    const auto id = store.createWalletTokenInitializeHolding(
        std::string(64, 'a'),
        std::string(64, 'b'),
        std::string(64, 'c'),
        kWalletA);

    LOGOS_ASSERT_TRUE(id.has_value());

    const auto original = nlohmann::json::parse(
        field::transactionStoreToJsonString(store));

    const auto reject = [&](const char* key, const std::string& value) {
        auto doc = original;
        doc["requests"][0][key] = value;
        return !field::transactionStoreFromJsonString(doc.dump()).has_value();
    };

    LOGOS_ASSERT_TRUE(reject("tokenDefinitionId", ""));
    LOGOS_ASSERT_TRUE(reject("tokenProgramId", std::string(64, '0')));
    LOGOS_ASSERT_TRUE(reject("tokenDefinitionId", std::string(64, 'a')));
    LOGOS_ASSERT_TRUE(reject("amountLe16Hex", kAmount));
    LOGOS_ASSERT_TRUE(reject("destinationAccountId", std::string(64, 'd')));
    LOGOS_ASSERT_TRUE(reject("signingSource", "keycard"));
    LOGOS_ASSERT_TRUE(reject("accountKind", "private"));
    LOGOS_ASSERT_TRUE(reject("origin", "provider"));
    LOGOS_ASSERT_TRUE(reject("walletStoragePath", ""));

    auto missing = original;
    missing["requests"][0].erase("tokenProgramId");
    LOGOS_ASSERT_FALSE(field::transactionStoreFromJsonString(missing.dump())
        .has_value());
}

LOGOS_TEST(token_initialization_reserves_actor_and_survives_restart)
{
    const auto dir = freshDir("field-token-initialization-restart");
    const std::string account(64, 'a');
    const std::string definition(64, 'b');
    const std::string program(64, 'c');
    const std::string other_definition(64, 'd');

    std::uint64_t request_id = 0;

    {
        TransactionState state;
        state.initialize(dir);
        LOGOS_ASSERT_TRUE(state.ready());

        const auto id = state.createWalletTokenInitializeHolding(
            account, definition, program, kWalletA);

        LOGOS_ASSERT_TRUE(id.has_value());
        request_id = *id;

        const auto reused = state.createWalletTokenInitializeHolding(
            account, definition, program, kWalletA);

        LOGOS_ASSERT_TRUE(reused.has_value());
        LOGOS_ASSERT_EQ(*reused, request_id);

        std::optional<std::uint64_t> blocking;

        LOGOS_ASSERT_FALSE(state.createWalletTokenInitializeHolding(
            account, other_definition, program, kWalletA, &blocking)
            .has_value());

        LOGOS_ASSERT_TRUE(blocking.has_value());
        LOGOS_ASSERT_EQ(*blocking, request_id);

        LOGOS_ASSERT_TRUE(state.quarantine(request_id, kHashResult));
    }

    {
        TransactionState state;
        state.initialize(dir);
        LOGOS_ASSERT_TRUE(state.ready());

        std::optional<std::uint64_t> blocking;

        LOGOS_ASSERT_FALSE(state.createWalletTokenInitializeHolding(
            account, definition, program, kWalletA, &blocking)
            .has_value());

        LOGOS_ASSERT_TRUE(blocking.has_value());
        LOGOS_ASSERT_EQ(*blocking, request_id);

        LOGOS_ASSERT_FALSE(state.createWalletTokenInitializeHolding(
            account, other_definition, program, kWalletA)
            .has_value());

        LOGOS_ASSERT_FALSE(state.cancelWalletPending(request_id));

        LOGOS_ASSERT_TRUE(state.createWalletTokenInitializeHolding(
            account, definition, program, kWalletB).has_value());

        LOGOS_ASSERT_TRUE(state.createWalletTokenInitializeHolding(
            std::string(64, 'e'), definition, program, kWalletA)
            .has_value());
    }

    cleanup(dir);
}

LOGOS_TEST(token_initialization_plan_pins_native_arguments)
{
    field::TransactionRequestStore store;

    const std::string account(64, 'a');
    const std::string definition(64, 'b');

    const auto id = store.createWalletTokenInitializeHolding(
        account, definition, std::string(64, 'c'), kWalletA);

    LOGOS_ASSERT_TRUE(id.has_value());

    const auto request = store.find(*id);
    LOGOS_ASSERT_TRUE(request.has_value());

    const auto plan = field::buildTokenInitializationPlan(
        *request, std::string(64, 'd'));

    LOGOS_ASSERT_TRUE(plan.has_value());
    LOGOS_ASSERT_EQ(plan->account_ids.size(), std::size_t(2));
    LOGOS_ASSERT_EQ(plan->account_ids[0], account);
    LOGOS_ASSERT_EQ(plan->account_ids[1], definition);
    LOGOS_ASSERT_EQ(plan->root_mention, std::uint64_t(0));
    LOGOS_ASSERT_EQ(plan->signing_requirements.size(), std::size_t(2));
    LOGOS_ASSERT_TRUE(plan->signing_requirements[0]);
    LOGOS_ASSERT_FALSE(plan->signing_requirements[1]);
    LOGOS_ASSERT_EQ(plan->payer_account_id, account);
    LOGOS_ASSERT_EQ(plan->actor_program_ids.size(), std::size_t(2));
    LOGOS_ASSERT_EQ(plan->actor_program_ids[0],
                    std::string(std::string(64, 'c')));
    LOGOS_ASSERT_EQ(plan->actor_program_ids[1],
                    std::string(std::string(64, 'c')));
    LOGOS_ASSERT_EQ(plan->message.size(), std::size_t(33));
    LOGOS_ASSERT_EQ(int(plan->message[0]), 1);

    for (std::size_t i = 1; i < plan->message.size(); ++i)
        LOGOS_ASSERT_EQ(int(plan->message[i]), 187);

    LOGOS_ASSERT_FALSE(field::buildTokenInitializationPlan(
        *request, "unknown-zone").has_value());

    auto foreign = *request;
    foreign.token_program_id = std::string(64, 'e');

    const auto alternate = field::buildTokenInitializationPlan(
        foreign, std::string(64, 'd'));

    LOGOS_ASSERT_TRUE(alternate.has_value());
    LOGOS_ASSERT_EQ(alternate->actor_program_ids[0],
                    foreign.token_program_id);
    LOGOS_ASSERT_EQ(alternate->actor_program_ids[1],
                    foreign.token_program_id);
}

LOGOS_TEST(token_transfer_journal_v8_round_trip)
{
    field::TransactionRequestStore store;

    const auto id = store.createWalletTokenTransfer(
        std::string(64, '1'),
        std::string(64, '2'),
        std::string(64, '3'),
        std::string(64, '4'),
        std::string(32, 'f'),
        kWalletA);

    LOGOS_ASSERT_TRUE(id.has_value());

    auto doc = nlohmann::json::parse(
        field::transactionStoreToJsonString(store));

    LOGOS_ASSERT_EQ(doc["version"].get<int>(), 8);

    const auto restored =
        field::transactionStoreFromJsonString(doc.dump());

    LOGOS_ASSERT_TRUE(restored.has_value());

    const auto request = restored->find(*id);

    LOGOS_ASSERT_TRUE(request.has_value());
    LOGOS_ASSERT_TRUE(request->kind ==
        field::TransactionRequestKind::TokenTransfer);
    LOGOS_ASSERT_EQ(request->account_id, std::string(64, '1'));
    LOGOS_ASSERT_EQ(request->destination_account_id, std::string(64, '2'));
    LOGOS_ASSERT_EQ(request->token_definition_id, std::string(64, '3'));
    LOGOS_ASSERT_EQ(request->token_program_id, std::string(64, '4'));
    LOGOS_ASSERT_EQ(request->amount_le16_hex, std::string(32, 'f'));

    doc["version"] = 7;

    LOGOS_ASSERT_FALSE(
        field::transactionStoreFromJsonString(doc.dump()).has_value());
}

LOGOS_TEST(token_transfer_journal_rejects_invalid_fields)
{
    field::TransactionRequestStore store;

    const auto id = store.createWalletTokenTransfer(
        std::string(64, '1'), std::string(64, '2'),
        std::string(64, '3'), std::string(64, '4'),
        std::string(32, 'f'), kWalletA);

    LOGOS_ASSERT_TRUE(id.has_value());

    const auto original = nlohmann::json::parse(
        field::transactionStoreToJsonString(store));

    for (const auto& key : {
            "tokenDefinitionId", "tokenProgramId",
            "destinationAccountId", "amountLe16Hex"}) {
        auto doc = original;
        doc["requests"][0][key] = "";

        LOGOS_ASSERT_FALSE(
            field::transactionStoreFromJsonString(doc.dump()).has_value());
    }

    auto doc = original;
    doc["requests"][0]["signingSource"] = "keycard";

    LOGOS_ASSERT_FALSE(
        field::transactionStoreFromJsonString(doc.dump()).has_value());
}

LOGOS_TEST(token_transfer_identity_separates_assets)
{
    field::TransactionRequestStore store;

    const auto id = store.createWalletTokenTransfer(
        std::string(64, '1'), std::string(64, '2'),
        std::string(64, '3'), std::string(64, '4'),
        std::string(32, 'f'), kWalletA);

    LOGOS_ASSERT_TRUE(id.has_value());

    const auto request = store.find(*id);
    LOGOS_ASSERT_TRUE(request.has_value());

    const auto identity = field::transferIdentity(*request, "");
    LOGOS_ASSERT_TRUE(identity.has_value());

    auto other = *request;
    other.token_definition_id = std::string(64, '5');

    const auto other_identity = field::transferIdentity(other, "");
    LOGOS_ASSERT_TRUE(other_identity.has_value());
    LOGOS_ASSERT_FALSE(*identity == *other_identity);

    other = *request;
    other.kind = field::TransactionRequestKind::PublicNativeTransfer;
    other.token_definition_id.clear();
    other.token_program_id.clear();

    const auto native_identity = field::transferIdentity(other, "");
    LOGOS_ASSERT_TRUE(native_identity.has_value());
    LOGOS_ASSERT_FALSE(*identity == *native_identity);
}

LOGOS_TEST(token_transfer_survives_restart)
{
    const auto dir = freshDir("field-token-transfer-restart");

    const std::string sender(64, '1');
    const std::string recipient(64, '2');
    const std::string definition(64, '3');
    const std::string program(64, '4');
    const std::string amount(32, 'f');

    std::uint64_t request_id = 0;

    {
        TransactionState state;
        state.initialize(dir);
        LOGOS_ASSERT_TRUE(state.ready());

        const auto id = state.createWalletTokenTransfer(
            sender, recipient, definition, program, amount, kWalletA);

        LOGOS_ASSERT_TRUE(id.has_value());
        request_id = *id;

        const auto reused = state.createWalletTokenTransfer(
            sender, recipient, definition, program, amount, kWalletA);

        LOGOS_ASSERT_TRUE(reused == id);
        LOGOS_ASSERT_TRUE(state.quarantine(request_id, kHashResult));
    }

    {
        TransactionState state;
        state.initialize(dir);
        LOGOS_ASSERT_TRUE(state.ready());

        const auto recovered = state.find(request_id);
        LOGOS_ASSERT_TRUE(recovered.has_value());
        LOGOS_ASSERT_TRUE(recovered->status ==
            TransactionRequestStatus::Indeterminate);

        std::optional<std::uint64_t> blocking;

        LOGOS_ASSERT_FALSE(state.createWalletTokenTransfer(
            sender, recipient, definition, program,
            amount, kWalletA, &blocking).has_value());

        LOGOS_ASSERT_TRUE(blocking.has_value());
        LOGOS_ASSERT_EQ(*blocking, request_id);

        LOGOS_ASSERT_FALSE(state.cancelWalletPending(request_id));

        LOGOS_ASSERT_TRUE(state.createWalletTokenTransfer(
            sender, recipient, definition, program,
            amount, kWalletB).has_value());
    }

    cleanup(dir);
}

LOGOS_TEST(token_transfer_orphan_quarantine_blocks_equivalent)
{
    const auto dir = freshDir("field-token-transfer-orphan");

    const std::string sender(64, '1');
    const std::string recipient(64, '2');
    const std::string definition(64, '3');
    const std::string program(64, '4');
    const std::string amount(32, 'f');

    nlohmann::json records = nlohmann::json::array();

    records.push_back({
        {"id", 99},
        {"kind", "token_transfer"},
        {"walletStoragePath", kWalletA},
        {"accountId", sender},
        {"destinationAccountId", recipient},
        {"tokenDefinitionId", definition},
        {"tokenProgramId", program},
        {"amountLe16Hex", amount},
        {"evidence", "lost"}
    });

    std::ofstream(dir / "transactions.quarantine.json")
        << records.dump();

    TransactionState state;
    state.initialize(dir);

    LOGOS_ASSERT_TRUE(state.ready());
    LOGOS_ASSERT_EQ(state.unmatchedQuarantineCount(), std::size_t(1));

    std::optional<std::uint64_t> blocking;

    LOGOS_ASSERT_FALSE(state.createWalletTokenTransfer(
        sender, recipient, definition, program,
        amount, kWalletA, &blocking).has_value());

    LOGOS_ASSERT_TRUE(blocking ==
        std::optional<std::uint64_t>(99));

    LOGOS_ASSERT_TRUE(state.createWalletTokenTransfer(
        sender, recipient, definition, program,
        amount, kWalletB).has_value());

    cleanup(dir);
}

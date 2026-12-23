#include <functional>
#include <limits>
#include <logos_test.h>

#include "transaction_request_repository.h"
#include "transaction_request_persistence.h"
#include "transaction_state.h"
#include "wallet_recovery_policy.h"
#include "transaction_signing_policy.h"
#include "builtin_program_artifacts.h"
#include "builtin_program_reference.h"
#include "program_call_review.h"
#include "../../../sdk/cpp/examples/testimonial-demo/src/testimonial_encoding.hpp"

#include <filesystem>
#include <fstream>
#include <iterator>
#include <string>

namespace {

// Puts a directory where a journal file lives (or will live), so replacing
// it fails, and restores the original contents afterwards.
struct BlockedFile {
    std::filesystem::path path;
    std::string saved;
    bool existed = false;
    explicit BlockedFile(std::filesystem::path p) : path(std::move(p))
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
    ~BlockedFile()
    {
        std::filesystem::remove_all(path);
        if (existed)
            std::ofstream(path, std::ios::binary) << saved;
    }
};

std::filesystem::path cleanDir(
    const std::string& name)
{
    const auto dir =
        std::filesystem::temp_directory_path() /
        name;

    std::error_code ec;
    std::filesystem::remove_all(dir, ec);

    return dir;
}

} // namespace

LOGOS_TEST(transaction_repository_round_trips_requests) {
    const auto dir =
        cleanDir(
            "field_transaction_repo_round_trip");

    field::TransactionRequestStore store;

    const auto id =
        store.createPublicTransfer(
            "module|5:app_a|0:",
            "app_a",
            "",
            "account-a",
            "account-b",
            "01", field::SigningSource::Software);

    LOGOS_ASSERT_TRUE(id.has_value());
    LOGOS_ASSERT_TRUE(
        store.beginExecution(*id));
    LOGOS_ASSERT_TRUE(
        store.markIndeterminate(
            *id,
            "unknown"));

    field::TransactionRequestRepository repo(
        dir / "transactions.json");

    LOGOS_ASSERT_TRUE(repo.save(store));

    const auto loaded = repo.load();

    LOGOS_ASSERT_TRUE(
        loaded.status ==
        field::TransactionLoadStatus::Loaded);

    const auto request =
        loaded.store.find(*id);

    LOGOS_ASSERT_TRUE(request.has_value());

    LOGOS_ASSERT_TRUE(
        request->status ==
        field::TransactionRequestStatus::
            Indeterminate);

    LOGOS_ASSERT_EQ(
        request->result,
        std::string("unknown"));

    std::error_code ec;
    std::filesystem::remove_all(dir, ec);
}

LOGOS_TEST(transaction_state_persists_requests_and_ids) {
    const auto dir =
        cleanDir(
            "field_transaction_state_ids");

    field::TransactionState first;
    first.initialize(dir);

    const auto first_id =
        first.createPublicTransfer(
            "module|5:app_a|0:",
            "app_a",
            "",
            "account-a",
            "account-b",
            "01", field::SigningSource::Software);

    LOGOS_ASSERT_TRUE(first_id.has_value());
    LOGOS_ASSERT_EQ(
        *first_id,
        static_cast<std::uint64_t>(1));

    field::TransactionState second;
    second.initialize(dir);

    LOGOS_ASSERT_TRUE(
        second.find(*first_id).has_value());

    const auto second_id =
        second.createPublicTransfer(
            "module|5:app_a|0:",
            "app_a",
            "",
            "account-a",
            "account-c",
            "02", field::SigningSource::Software);

    LOGOS_ASSERT_TRUE(second_id.has_value());
    LOGOS_ASSERT_EQ(
        *second_id,
        static_cast<std::uint64_t>(2));

    std::error_code ec;
    std::filesystem::remove_all(dir, ec);
}

namespace {
field::TransactionRequest programCall(const std::string& caller, const std::string& program,
                                      const std::string& instruction)
{
    field::TransactionRequest request;
    request.kind = field::TransactionRequestKind::PublicProgramCallReview;
    request.caller_key = "module|" + std::to_string(caller.size()) + ":" + caller + "|0:";
    request.module_name = caller;
    request.wallet_storage_path = "/disposable/apps/wallet.json";
    request.account_id = std::string(64, 'a');
    request.account_kind = field::AccountKind::Public;
    request.signing_source = field::SigningSource::Software;
    request.program_zone_id = std::string(field::kTestimonialTestnetV1.zone);
    request.program_id = program;
    request.program_instruction_hex = instruction;
    return request;
}
} // namespace

// App-neutral: the Testimonial app and an unrelated app each queue one call to
// their own program; both survive a restart byte for byte, each blocks only
// its own duplicate, and neither can enter execution.
LOGOS_TEST(program_call_reviews_survive_restart_and_block_only_their_own_duplicate)
{
    const auto dir = cleanDir("field_program_call_restart");
    const auto testimonial = programCall("testimonial", std::string(field::kTestimonialTestnetV1.program),
        *field::testimonial::encodeInstruction("a test post", "test", 123));
    const auto poll = programCall("poll_vote", std::string(64, '9'), "01" + std::string(64, '5') + "02");

    field::TransactionState first;
    first.initialize(dir);
    const auto a = first.createProgramCallReview(testimonial);
    const auto b = first.createProgramCallReview(poll);
    LOGOS_ASSERT_TRUE(a.id.has_value() && b.id.has_value() && *a.id != *b.id);
    const auto duplicate = first.createProgramCallReview(testimonial);
    LOGOS_ASSERT_FALSE(duplicate.id.has_value());
    LOGOS_ASSERT_EQ(std::string(duplicate.code), std::string("program_proposal_pending"));
    auto differentAccount = testimonial;
    differentAccount.account_id = std::string(64, 'b');
    LOGOS_ASSERT_FALSE(first.createProgramCallReview(differentAccount).id.has_value());
    // The same app may have open reviews for different programs.
    auto secondProgram = poll;
    secondProgram.program_id = std::string(64, '8');
    LOGOS_ASSERT_TRUE(first.createProgramCallReview(secondProgram).id.has_value());

    field::TransactionState restarted;
    restarted.initialize(dir);
    LOGOS_ASSERT_TRUE(restarted.ready());
    for (const auto& [id, original] : {std::pair{*a.id, testimonial}, std::pair{*b.id, poll}}) {
        const auto restored = restarted.find(id);
        LOGOS_ASSERT_TRUE(restored.has_value());
        LOGOS_ASSERT_TRUE(restored->kind == field::TransactionRequestKind::PublicProgramCallReview);
        LOGOS_ASSERT_EQ(restored->program_id, original.program_id);
        LOGOS_ASSERT_EQ(restored->program_zone_id, original.program_zone_id);
        LOGOS_ASSERT_EQ(restored->program_instruction_hex, original.program_instruction_hex);
        LOGOS_ASSERT_EQ(restored->caller_key, original.caller_key);
        LOGOS_ASSERT_FALSE(restarted.beginExecution(id));
    }
    LOGOS_ASSERT_FALSE(restarted.createProgramCallReview(testimonial).id.has_value());

    std::ifstream in(dir / "transactions.json");
    const std::string raw(std::istreambuf_iterator<char>{in},
                          std::istreambuf_iterator<char>{});
    const auto saved = nlohmann::json::parse(raw);
    LOGOS_ASSERT_EQ(saved["version"].get<int>(), 8);
    LOGOS_ASSERT_EQ(saved["requests"][0]["kind"].get<std::string>(), std::string("public_program_call_review"));
    // Malformed generic records are refused on load.
    for (const auto& [key, value] : std::vector<std::pair<std::string, std::string>>{
             {"programZoneId", std::string(64, '0')}, {"programZoneId", "abc"},
             {"programId", std::string(64, '0')}, {"programId", std::string(64, 'A')},
             {"programInstructionHex", ""}, {"programInstructionHex", "abc"},
             {"programInstructionHex", "ZZ"},
             {"programInstructionHex", std::string(2 * field::kProgramInstructionMaxBytes + 2, 'a')}}) {
        auto tampered = saved;
        tampered["requests"][0][key] = value;
        LOGOS_ASSERT_FALSE(field::transactionStoreFromJsonString(tampered.dump()).has_value());
    }
    {   // A v8 record may not carry the v7 keys, nor a program call with amounts.
        auto tampered = saved;
        tampered["requests"][0]["testimonialZoneId"] = tampered["requests"][0]["programZoneId"];
        LOGOS_ASSERT_FALSE(field::transactionStoreFromJsonString(tampered.dump()).has_value());
        tampered = saved;
        tampered["requests"][0]["amountLe16Hex"] = std::string(32, '1');
        LOGOS_ASSERT_FALSE(field::transactionStoreFromJsonString(tampered.dump()).has_value());
        tampered = saved;
        tampered["requests"][0]["status"] = "executing";
        LOGOS_ASSERT_FALSE(field::transactionStoreFromJsonString(tampered.dump()).has_value());
        tampered = saved;
        tampered["requests"][0]["origin"] = "wallet";
        LOGOS_ASSERT_FALSE(field::transactionStoreFromJsonString(tampered.dump()).has_value());
    }

    std::error_code ec;
    std::filesystem::remove_all(dir, ec);
}

// A v7 journal's Testimonial review (the only app-origin program call then)
// loads losslessly as the generic kind and is rewritten as v8; the v7 names
// are accepted only in a v7 journal and the v8 names only from v8.
LOGOS_TEST(v7_testimonial_review_migrates_losslessly_to_the_generic_kind)
{
    const auto instruction = *field::testimonial::encodeInstruction("legacy post", "", 99);
    const auto request = programCall("testimonial", std::string(field::kTestimonialTestnetV1.program),
                                     instruction);
    field::TransactionRequestStore store;
    LOGOS_ASSERT_TRUE(store.createProgramCallReview(request).has_value());
    auto v8 = nlohmann::json::parse(field::transactionStoreToJsonString(store));
    auto v7 = v8;
    v7["version"] = 7;
    auto& record = v7["requests"][0];
    record["kind"] = "testimonial_review";
    record["testimonialZoneId"] = record["programZoneId"];
    record["testimonialProgramId"] = record["programId"];
    record["testimonialInstructionHex"] = record["programInstructionHex"];
    record.erase("programZoneId");
    record.erase("programId");
    record.erase("programInstructionHex");

    const auto migrated = field::transactionStoreFromJsonString(v7.dump());
    LOGOS_ASSERT_TRUE(migrated.has_value());
    const auto all = migrated->all();
    LOGOS_ASSERT_EQ(all.size(), std::size_t(1));
    LOGOS_ASSERT_TRUE(all[0].kind == field::TransactionRequestKind::PublicProgramCallReview);
    LOGOS_ASSERT_EQ(all[0].program_instruction_hex, instruction);
    LOGOS_ASSERT_EQ(all[0].program_id, std::string(field::kTestimonialTestnetV1.program));
    LOGOS_ASSERT_EQ(all[0].caller_key, request.caller_key);
    // Rewritten as v8 with the generic names.
    const auto rewritten = nlohmann::json::parse(field::transactionStoreToJsonString(*migrated));
    LOGOS_ASSERT_EQ(rewritten["version"].get<int>(), 8);
    LOGOS_ASSERT_EQ(rewritten["requests"][0]["programInstructionHex"].get<std::string>(), instruction);
    LOGOS_ASSERT_FALSE(rewritten["requests"][0].contains("testimonialInstructionHex"));

    auto mixed = v7;   // v7 kind name with the v8 field names
    mixed["requests"][0]["programZoneId"] = mixed["requests"][0]["testimonialZoneId"];
    LOGOS_ASSERT_FALSE(field::transactionStoreFromJsonString(mixed.dump()).has_value());
    auto oldNameInV8 = v8;   // the v7 kind name in a v8 journal
    oldNameInV8["requests"][0]["kind"] = "testimonial_review";
    LOGOS_ASSERT_FALSE(field::transactionStoreFromJsonString(oldNameInV8.dump()).has_value());
    auto newNameInV7 = v7;   // the v8 kind name in a v7 journal
    newNameInV7["requests"][0]["kind"] = "public_program_call_review";
    LOGOS_ASSERT_FALSE(field::transactionStoreFromJsonString(newNameInV7.dump()).has_value());
}

LOGOS_TEST(testimonial_source_refuses_wrong_zone_and_mismatched_chain_header)
{
    const auto& pin = field::kTestimonialTestnetV1;
    unsigned reads = 0;
    bool context = true;
    const auto read = [&](std::string_view) -> std::optional<std::string> {
        ++reads;
        // Structurally valid loader header with a wrong image identity.
        const std::string header = "00" + std::string(64, '0') +
            std::string(pin.segment_accounts[0]) + "01";
        return nlohmann::json{{"nonce", "0"}, {"actor_states",
            nlohmann::json::array({{{"program", std::string(pin.loader)},
                {"data", header}}})}}.dump();
    };
    const auto current = [&] { return context; };
    LOGOS_ASSERT_EQ(std::string(field::verifyBuiltinProgramSource(
        std::string(64, 'f'), pin.program, read, current)),
        std::string("not_registered"));
    LOGOS_ASSERT_EQ(reads, 0u);
    LOGOS_ASSERT_EQ(std::string(field::verifyBuiltinProgramSource(
        pin.zone, pin.program, read, current)),
        std::string("artifact_mismatch"));
    LOGOS_ASSERT_EQ(reads, 1u);
    context = false;
    LOGOS_ASSERT_EQ(std::string(field::verifyBuiltinProgramSource(
        pin.zone, pin.program, read, current)),
        std::string("context_unavailable"));
    LOGOS_ASSERT_EQ(reads, 1u);
}

LOGOS_TEST(transaction_state_recovers_executing_as_indeterminate) {
    const auto dir =
        cleanDir(
            "field_transaction_state_recovery");

    field::TransactionState first;
    first.initialize(dir);

    const auto id =
        first.createPublicTransfer(
            "module|5:app_a|0:",
            "app_a",
            "",
            "account-a",
            "account-b",
            "01", field::SigningSource::Software);

    LOGOS_ASSERT_TRUE(id.has_value());
    LOGOS_ASSERT_TRUE(
        first.beginExecution(*id));

    field::TransactionState second;
    second.initialize(dir);

    const auto recovered =
        second.find(*id);

    LOGOS_ASSERT_TRUE(
        recovered.has_value());

    LOGOS_ASSERT_TRUE(
        recovered->status ==
        field::TransactionRequestStatus::
            Indeterminate);

    LOGOS_ASSERT_EQ(
        recovered->result,
        std::string(
            "recovered_after_restart"));

    // Recovery itself must also have been persisted.
    field::TransactionState third;
    third.initialize(dir);

    const auto persisted =
        third.find(*id);

    LOGOS_ASSERT_TRUE(
        persisted.has_value());

    LOGOS_ASSERT_TRUE(
        persisted->status ==
        field::TransactionRequestStatus::
            Indeterminate);

    std::error_code ec;
    std::filesystem::remove_all(dir, ec);
}

LOGOS_TEST(transaction_state_fails_closed_on_corrupt_store) {
    const auto dir =
        cleanDir(
            "field_transaction_state_corrupt");

    std::filesystem::create_directories(dir);

    {
        std::ofstream output(
            dir / "transactions.json");
        output << "{not-json";
    }

    field::TransactionState state;
    state.initialize(dir);

    LOGOS_ASSERT_TRUE(
        state.status() ==
        field::TransactionStateStatus::
            InvalidStore);

    LOGOS_ASSERT_FALSE(
        state.createPublicTransfer(
            "module|5:app_a|0:",
            "app_a",
            "",
            "account-a",
            "account-b",
            "01", field::SigningSource::Software).has_value());

    std::error_code ec;
    std::filesystem::remove_all(dir, ec);
}


LOGOS_TEST(transaction_signing_source_keycard_round_trip) {
    field::TransactionRequestStore store;

    const auto id = store.createPublicTransfer(
        "module|5:app_a|0:",
        "app_a",
        "",
        "account-a",
        "account-b",
        "01",
        field::SigningSource::Keycard);

    LOGOS_ASSERT_TRUE(id.has_value());

    const auto raw = field::transactionStoreToJsonString(store);
    const auto json = nlohmann::json::parse(raw);

    LOGOS_ASSERT_EQ(json["version"].get<int>(), 8);
    LOGOS_ASSERT_EQ(
        json["requests"][0]["signingSource"].get<std::string>(),
        std::string("keycard"));

    const auto restored = field::transactionStoreFromJsonString(raw);

    LOGOS_ASSERT_TRUE(restored.has_value());

    const auto request = restored->find(*id);

    LOGOS_ASSERT_TRUE(request.has_value());
    LOGOS_ASSERT_TRUE(
        request->signing_source == field::SigningSource::Keycard);
}

LOGOS_TEST(transaction_signing_source_software_round_trip) {
    field::TransactionRequestStore store;

    const auto id = store.createPublicTransfer(
        "module|5:app_a|0:",
        "app_a",
        "",
        "account-a",
        "account-b",
        "01",
        field::SigningSource::Software);

    LOGOS_ASSERT_TRUE(id.has_value());

    const auto restored = field::transactionStoreFromJsonString(
        field::transactionStoreToJsonString(store));

    LOGOS_ASSERT_TRUE(restored.has_value());

    const auto request = restored->find(*id);

    LOGOS_ASSERT_TRUE(request.has_value());
    LOGOS_ASSERT_TRUE(
        request->signing_source == field::SigningSource::Software);
}

LOGOS_TEST(transaction_signing_source_legacy_v1_is_unknown) {
    field::TransactionRequestStore store;

    const auto id = store.createPublicTransfer(
        "module|5:app_a|0:",
        "app_a",
        "",
        "account-a",
        "account-b",
        "01",
        field::SigningSource::Software);

    LOGOS_ASSERT_TRUE(id.has_value());

    auto json = nlohmann::json::parse(
        field::transactionStoreToJsonString(store));

    json["version"] = 1;
    json["requests"][0].erase("signingSource");

    const auto restored =
        field::transactionStoreFromJsonString(json.dump());

    LOGOS_ASSERT_TRUE(restored.has_value());

    const auto request = restored->find(*id);

    LOGOS_ASSERT_TRUE(request.has_value());
    LOGOS_ASSERT_TRUE(
        request->signing_source == field::SigningSource::Unknown);
}

LOGOS_TEST(transaction_signing_source_invalid_v2_rejected) {
    field::TransactionRequestStore store;

    const auto id = store.createPublicTransfer(
        "module|5:app_a|0:",
        "app_a",
        "",
        "account-a",
        "account-b",
        "01",
        field::SigningSource::Keycard);

    LOGOS_ASSERT_TRUE(id.has_value());

    const auto original = nlohmann::json::parse(
        field::transactionStoreToJsonString(store));

    auto missing = original;
    missing["requests"][0].erase("signingSource");

    LOGOS_ASSERT_FALSE(
        field::transactionStoreFromJsonString(
            missing.dump()).has_value());

    auto invalid = original;
    invalid["requests"][0]["signingSource"] = "unsupported";

    LOGOS_ASSERT_FALSE(
        field::transactionStoreFromJsonString(
            invalid.dump()).has_value());

    auto wrong_type = original;
    wrong_type["requests"][0]["signingSource"] = 123;

    LOGOS_ASSERT_FALSE(
        field::transactionStoreFromJsonString(
            wrong_type.dump()).has_value());
}


LOGOS_TEST(transaction_signing_policy_enforces_hardware_boundary) {
    using field::SigningSource;

    LOGOS_ASSERT_EQ(
        std::string(field::signingRouteError(
            SigningSource::Unknown, false)),
        std::string("signing_source_unknown"));

    LOGOS_ASSERT_EQ(
        std::string(field::signingRouteError(
            SigningSource::Unknown, true)),
        std::string("signing_source_unknown"));

    LOGOS_ASSERT_TRUE(
        field::signingRouteError(
            SigningSource::Software, false) == nullptr);

    LOGOS_ASSERT_EQ(
        std::string(field::signingRouteError(
            SigningSource::Software, true)),
        std::string("signing_source_mismatch"));

    LOGOS_ASSERT_EQ(
        std::string(field::signingRouteError(
            SigningSource::Keycard, false)),
        std::string("hardware_signing_required"));

    LOGOS_ASSERT_TRUE(
        field::signingRouteError(
            SigningSource::Keycard, true) == nullptr);
}

LOGOS_TEST(transaction_keycard_authority_survives_restart_and_blocks_software) {
    const auto dir =
        cleanDir("field_transaction_keycard_authority");

    field::TransactionState first;
    first.initialize(dir);

    const auto id = first.createPublicTransfer(
        "module|5:app_a|0:",
        "app_a",
        "",
        "account-a",
        "account-b",
        "01",
        field::SigningSource::Keycard);

    LOGOS_ASSERT_TRUE(id.has_value());

    field::TransactionState restarted;
    restarted.initialize(dir);

    const auto request = restarted.find(*id);
    LOGOS_ASSERT_TRUE(request.has_value());

    LOGOS_ASSERT_TRUE(
        request->signing_source == field::SigningSource::Keycard);

    LOGOS_ASSERT_EQ(
        std::string(field::signingRouteError(
            request->signing_source, false)),
        std::string("hardware_signing_required"));

    std::error_code ec;
    std::filesystem::remove_all(dir, ec);
}


LOGOS_TEST(transaction_origin_v3_defaults_to_provider) {
    field::TransactionRequestStore store;

    const auto id = store.createPublicTransfer(
        "module|5:app_a|0:",
        "app_a", "",
        "account-a", "account-b",
        "01000000000000000000000000000000",
        field::SigningSource::Software);

    LOGOS_ASSERT_TRUE(id.has_value());

    auto json = nlohmann::json::parse(
        field::transactionStoreToJsonString(store));

    LOGOS_ASSERT_EQ(json["version"].get<int>(), 8);
    LOGOS_ASSERT_EQ(
        json["requests"][0]["origin"].get<std::string>(),
        std::string("provider"));

    json["version"] = 3;
    json["requests"][0].erase("walletStoragePath");

    const auto restored =
        field::transactionStoreFromJsonString(json.dump());

    LOGOS_ASSERT_TRUE(restored.has_value());
    LOGOS_ASSERT_TRUE(
        restored->find(*id)->origin ==
        field::TransactionOrigin::Provider);
}

LOGOS_TEST(transaction_origin_v2_migrates_to_provider) {
    field::TransactionRequestStore store;

    const auto id = store.createPublicTransfer(
        "module|5:app_a|0:",
        "app_a", "",
        "account-a", "account-b",
        "01000000000000000000000000000000",
        field::SigningSource::Software);

    LOGOS_ASSERT_TRUE(id.has_value());

    auto json = nlohmann::json::parse(
        field::transactionStoreToJsonString(store));

    json["version"] = 2;
    json["requests"][0].erase("origin");

    const auto restored =
        field::transactionStoreFromJsonString(json.dump());

    LOGOS_ASSERT_TRUE(restored.has_value());
    LOGOS_ASSERT_TRUE(
        restored->find(*id)->origin ==
        field::TransactionOrigin::Provider);
}

LOGOS_TEST(transaction_origin_v3_rejects_invalid_origin) {
    field::TransactionRequestStore store;

    const auto id = store.createPublicTransfer(
        "module|5:app_a|0:",
        "app_a", "",
        "account-a", "account-b",
        "01000000000000000000000000000000",
        field::SigningSource::Software);

    LOGOS_ASSERT_TRUE(id.has_value());

    const auto baseline = nlohmann::json::parse(
        field::transactionStoreToJsonString(store));

    auto missing = baseline;
    missing["requests"][0].erase("origin");

    LOGOS_ASSERT_FALSE(
        field::transactionStoreFromJsonString(
            missing.dump()).has_value());

    auto invalid = baseline;
    invalid["requests"][0]["origin"] = "administrator";

    LOGOS_ASSERT_FALSE(
        field::transactionStoreFromJsonString(
            invalid.dump()).has_value());

    auto wrong_type = baseline;
    wrong_type["requests"][0]["origin"] = 123;

    LOGOS_ASSERT_FALSE(
        field::transactionStoreFromJsonString(
            wrong_type.dump()).has_value());
}


LOGOS_TEST(transaction_wallet_origin_round_trip) {
    field::TransactionRequestStore store;

    const auto id = store.createWalletPublicTransfer(
        std::string(64, 'a'),
        std::string(64, 'b'),
        "01000000000000000000000000000000",
        field::SigningSource::Software);

    LOGOS_ASSERT_TRUE(id.has_value());

    const auto raw = field::transactionStoreToJsonString(store);
    const auto restored =
        field::transactionStoreFromJsonString(raw);

    LOGOS_ASSERT_TRUE(restored.has_value());

    const auto request = restored->find(*id);
    LOGOS_ASSERT_TRUE(request.has_value());

    LOGOS_ASSERT_TRUE(
        request->origin == field::TransactionOrigin::Wallet);

    LOGOS_ASSERT_TRUE(
        request->signing_source == field::SigningSource::Software);

    LOGOS_ASSERT_TRUE(request->caller_key.empty());
    LOGOS_ASSERT_TRUE(request->module_name.empty());
}

LOGOS_TEST(transaction_wallet_origin_rejects_provider_identity) {
    field::TransactionRequestStore store;

    const auto id = store.createWalletPublicTransfer(
        std::string(64, 'a'),
        std::string(64, 'b'),
        "01000000000000000000000000000000",
        field::SigningSource::Software);

    LOGOS_ASSERT_TRUE(id.has_value());

    auto json = nlohmann::json::parse(
        field::transactionStoreToJsonString(store));

    json["requests"][0]["callerKey"] =
        "module|5:app_a|0:";
    json["requests"][0]["moduleName"] = "app_a";

    LOGOS_ASSERT_FALSE(
        field::transactionStoreFromJsonString(
            json.dump()).has_value());
}

LOGOS_TEST(transaction_wallet_origin_rejects_unknown_signer) {
    field::TransactionRequestStore store;

    LOGOS_ASSERT_FALSE(
        store.createWalletPublicTransfer(
            std::string(64, 'a'),
            std::string(64, 'b'),
            "01000000000000000000000000000000",
            field::SigningSource::Unknown).has_value());
}


LOGOS_TEST(transaction_wallet_restore_rejects_invalid_fields) {
    field::TransactionRequestStore store;

    const auto id = store.createWalletPublicTransfer(
        std::string(64, 'a'),
        std::string(64, 'b'),
        "01000000000000000000000000000000",
        field::SigningSource::Software);

    LOGOS_ASSERT_TRUE(id.has_value());

    const auto baseline = nlohmann::json::parse(
        field::transactionStoreToJsonString(store));

    auto rejects = [&](const nlohmann::json& candidate) {
        return !field::transactionStoreFromJsonString(
            candidate.dump()).has_value();
    };

    auto bad_sender = baseline;
    bad_sender["requests"][0]["accountId"] = "invalid";
    LOGOS_ASSERT_TRUE(rejects(bad_sender));

    auto bad_recipient = baseline;
    bad_recipient["requests"][0]["destinationAccountId"] = "invalid";
    LOGOS_ASSERT_TRUE(rejects(bad_recipient));

    auto zero_amount = baseline;
    zero_amount["requests"][0]["amountLe16Hex"] =
        std::string(32, '0');
    LOGOS_ASSERT_TRUE(rejects(zero_amount));

    auto invalid_amount = baseline;
    invalid_amount["requests"][0]["amountLe16Hex"] = "01";
    LOGOS_ASSERT_TRUE(rejects(invalid_amount));

    auto unknown_signer = baseline;
    unknown_signer["requests"][0]["signingSource"] = "unknown";
    LOGOS_ASSERT_TRUE(rejects(unknown_signer));

    auto wrong_kind = baseline;
    wrong_kind["requests"][0]["kind"] =
        "private_to_public_native_transfer";
    LOGOS_ASSERT_TRUE(rejects(wrong_kind));
}


LOGOS_TEST(wallet_recovery_lists_only_pending_wallet_requests) {
    field::TransactionRequestStore store;

    const auto walletId = store.createWalletPublicTransfer(
        std::string(64, 'a'),
        std::string(64, 'b'),
        "01000000000000000000000000000000",
        field::SigningSource::Software);

    const auto providerId = store.createPublicTransfer(
        "module|5:app_a|0:",
        "app_a",
        "",
        std::string(64, 'a'),
        std::string(64, 'b'),
        "01000000000000000000000000000000",
        field::SigningSource::Software);

    LOGOS_ASSERT_TRUE(walletId.has_value());
    LOGOS_ASSERT_TRUE(providerId.has_value());

    const auto wallet = store.find(*walletId);
    const auto provider = store.find(*providerId);

    LOGOS_ASSERT_TRUE(wallet.has_value());
    LOGOS_ASSERT_TRUE(provider.has_value());

    LOGOS_ASSERT_TRUE(field::isPendingWalletRequest(*wallet));
    LOGOS_ASSERT_FALSE(field::isPendingWalletRequest(*provider));
}

LOGOS_TEST(wallet_recovery_excludes_nonpending_requests) {
    field::TransactionRequest request;

    request.origin = field::TransactionOrigin::Wallet;
    request.status = field::TransactionRequestStatus::Pending;

    LOGOS_ASSERT_TRUE(field::isPendingWalletRequest(request));

    request.status = field::TransactionRequestStatus::Rejected;
    LOGOS_ASSERT_FALSE(field::isPendingWalletRequest(request));

    request.status = field::TransactionRequestStatus::Succeeded;
    LOGOS_ASSERT_FALSE(field::isPendingWalletRequest(request));

    request.status = field::TransactionRequestStatus::Executing;
    LOGOS_ASSERT_FALSE(field::isPendingWalletRequest(request));

    request.status = field::TransactionRequestStatus::ExecutionFailed;
    LOGOS_ASSERT_FALSE(field::isPendingWalletRequest(request));

    request.status = field::TransactionRequestStatus::Indeterminate;
    LOGOS_ASSERT_FALSE(field::isPendingWalletRequest(request));
}

LOGOS_TEST(wallet_recovery_survives_restart) {
    const auto dir = cleanDir(
        "field_wallet_pending_recovery");

    field::TransactionState first;
    first.initialize(dir);

    const auto id = first.createWalletPublicTransfer(
        std::string(64, 'a'),
        std::string(64, 'b'),
        "e8030000000000000000000000000000",
        field::SigningSource::Software);

    LOGOS_ASSERT_TRUE(id.has_value());

    field::TransactionState restarted;
    restarted.initialize(dir);

    std::size_t pendingWalletCount = 0;

    for (const auto& request : restarted.all()) {
        if (!field::isPendingWalletRequest(request))
            continue;

        ++pendingWalletCount;

        LOGOS_ASSERT_EQ(request.id, *id);
        LOGOS_ASSERT_EQ(
            request.amount_le16_hex,
            std::string("e8030000000000000000000000000000"));
    }

    LOGOS_ASSERT_EQ(
        pendingWalletCount,
        static_cast<std::size_t>(1));

    std::error_code ec;
    std::filesystem::remove_all(dir, ec);
}


LOGOS_TEST(wallet_prepare_reuses_identical_pending_request) {
    const auto dir = cleanDir(
        "field_wallet_idempotent_pending");

    field::TransactionState state;
    state.initialize(dir);

    const std::string sender(64, 'a');
    const std::string recipient(64, 'b');
    const std::string amount =
        "e8030000000000000000000000000000";

    const auto first = state.createWalletPublicTransfer(
        sender, recipient, amount,
        field::SigningSource::Software);

    const auto second = state.createWalletPublicTransfer(
        sender, recipient, amount,
        field::SigningSource::Software);

    LOGOS_ASSERT_TRUE(first.has_value());
    LOGOS_ASSERT_TRUE(second.has_value());
    LOGOS_ASSERT_EQ(*first, *second);

    LOGOS_ASSERT_EQ(
        state.all().size(),
        static_cast<std::size_t>(1));

    std::error_code ec;
    std::filesystem::remove_all(dir, ec);
}

LOGOS_TEST(wallet_prepare_scopes_pending_to_storage_path) {
    const auto dir = cleanDir("field_wallet_pending_scope");
    field::TransactionState state;
    state.initialize(dir);

    const std::string sender(64, 'a');
    const std::string recipient(64, 'b');
    const std::string amount =
        "01000000000000000000000000000000";

    const auto first = state.createWalletPublicTransfer(
        sender, recipient, amount,
        field::SigningSource::Software, "/wallets/one/storage.json");
    const auto second = state.createWalletPublicTransfer(
        sender, recipient, amount,
        field::SigningSource::Software, "/wallets/two/storage.json");

    LOGOS_ASSERT_TRUE(first.has_value());
    LOGOS_ASSERT_TRUE(second.has_value());
    LOGOS_ASSERT_TRUE(*first != *second);
    LOGOS_ASSERT_TRUE(field::isWalletRequestForStorage(
        *state.find(*first), "/wallets/one/storage.json"));
    LOGOS_ASSERT_FALSE(field::isWalletRequestForStorage(
        *state.find(*first), "/wallets/two/storage.json"));

    field::TransactionState restarted;
    restarted.initialize(dir);
    const auto repeated = restarted.createWalletPublicTransfer(
        sender, recipient, amount,
        field::SigningSource::Software, "/wallets/one/storage.json");
    LOGOS_ASSERT_TRUE(repeated.has_value());
    LOGOS_ASSERT_EQ(*first, *repeated);
    LOGOS_ASSERT_EQ(restarted.find(*first)->wallet_storage_path,
                    std::string("/wallets/one/storage.json"));

    std::error_code ec;
    std::filesystem::remove_all(dir, ec);
}

LOGOS_TEST(wallet_v3_pending_has_no_storage_scope) {
    field::TransactionRequestStore store;
    const auto id = store.createWalletPublicTransfer(
        std::string(64, 'a'), std::string(64, 'b'),
        "01000000000000000000000000000000",
        field::SigningSource::Software);
    LOGOS_ASSERT_TRUE(id.has_value());

    auto json = nlohmann::json::parse(
        field::transactionStoreToJsonString(store));
    json["version"] = 3;
    json["requests"][0].erase("walletStoragePath");
    const auto restored =
        field::transactionStoreFromJsonString(json.dump());
    LOGOS_ASSERT_TRUE(restored.has_value());
    LOGOS_ASSERT_FALSE(field::isWalletRequestForStorage(
        *restored->find(*id), "/wallets/one/storage.json"));
}

LOGOS_TEST(provider_pending_is_scoped_across_restart) {
    const auto dir = cleanDir("field_provider_pending_scope");
    field::TransactionState first;
    first.initialize(dir);
    const auto id = first.createPublicTransfer(
        "module|5:app_a|0:", "app_a", "",
        std::string(64, 'a'), std::string(64, 'b'),
        "01000000000000000000000000000000",
        field::SigningSource::Software,
        "/wallets/one/storage.json");
    LOGOS_ASSERT_TRUE(id.has_value());

    field::TransactionState restarted;
    restarted.initialize(dir);
    const auto request = restarted.find(*id);
    LOGOS_ASSERT_TRUE(request.has_value());
    LOGOS_ASSERT_TRUE(field::isProviderRequestForStorage(
        *request, "/wallets/one/storage.json"));
    LOGOS_ASSERT_FALSE(field::isProviderRequestForStorage(
        *request, "/wallets/two/storage.json"));

    std::error_code ec;
    std::filesystem::remove_all(dir, ec);
}

LOGOS_TEST(provider_v3_pending_is_unbound) {
    field::TransactionRequestStore store;
    const auto id = store.createPublicTransfer(
        "module|5:app_a|0:", "app_a", "",
        std::string(64, 'a'), std::string(64, 'b'),
        "01000000000000000000000000000000",
        field::SigningSource::Software);
    LOGOS_ASSERT_TRUE(id.has_value());

    auto json = nlohmann::json::parse(
        field::transactionStoreToJsonString(store));
    json["version"] = 3;
    json["requests"][0].erase("walletStoragePath");
    const auto restored =
        field::transactionStoreFromJsonString(json.dump());
    LOGOS_ASSERT_TRUE(restored.has_value());
    LOGOS_ASSERT_FALSE(field::isProviderRequestForStorage(
        *restored->find(*id), "/wallets/one/storage.json"));
}

LOGOS_TEST(wallet_prepare_reuses_pending_after_restart) {
    const auto dir = cleanDir(
        "field_wallet_idempotent_restart");

    const std::string sender(64, 'a');
    const std::string recipient(64, 'b');
    const std::string amount =
        "e8030000000000000000000000000000";

    field::TransactionState firstState;
    firstState.initialize(dir);

    const auto first = firstState.createWalletPublicTransfer(
        sender, recipient, amount,
        field::SigningSource::Software);

    LOGOS_ASSERT_TRUE(first.has_value());

    field::TransactionState restarted;
    restarted.initialize(dir);

    const auto second = restarted.createWalletPublicTransfer(
        sender, recipient, amount,
        field::SigningSource::Software);

    LOGOS_ASSERT_TRUE(second.has_value());
    LOGOS_ASSERT_EQ(*first, *second);

    LOGOS_ASSERT_EQ(
        restarted.all().size(),
        static_cast<std::size_t>(1));

    std::error_code ec;
    std::filesystem::remove_all(dir, ec);
}

LOGOS_TEST(wallet_prepare_distinguishes_amount_and_signer) {
    const auto dir = cleanDir(
        "field_wallet_idempotent_identity");

    field::TransactionState state;
    state.initialize(dir);

    const std::string sender(64, 'a');
    const std::string recipient(64, 'b');

    const auto first = state.createWalletPublicTransfer(
        sender, recipient,
        "01000000000000000000000000000000",
        field::SigningSource::Software);

    const auto differentAmount =
        state.createWalletPublicTransfer(
            sender, recipient,
            "02000000000000000000000000000000",
            field::SigningSource::Software);

    const auto differentSigner =
        state.createWalletPublicTransfer(
            sender, recipient,
            "01000000000000000000000000000000",
            field::SigningSource::Keycard);

    LOGOS_ASSERT_TRUE(first.has_value());
    LOGOS_ASSERT_TRUE(differentAmount.has_value());
    LOGOS_ASSERT_TRUE(differentSigner.has_value());

    LOGOS_ASSERT_TRUE(*first != *differentAmount);
    LOGOS_ASSERT_TRUE(*first != *differentSigner);

    std::error_code ec;
    std::filesystem::remove_all(dir, ec);
}

LOGOS_TEST(wallet_prepare_never_reuses_provider_request) {
    const auto dir = cleanDir(
        "field_wallet_idempotent_provider");

    field::TransactionState state;
    state.initialize(dir);

    const std::string sender(64, 'a');
    const std::string recipient(64, 'b');
    const std::string amount =
        "01000000000000000000000000000000";

    const auto provider = state.createPublicTransfer(
        "module|5:app_a|0:",
        "app_a",
        "",
        sender,
        recipient,
        amount,
        field::SigningSource::Software);

    LOGOS_ASSERT_TRUE(provider.has_value());

    const auto wallet = state.createWalletPublicTransfer(
        sender, recipient, amount,
        field::SigningSource::Software);

    LOGOS_ASSERT_TRUE(wallet.has_value());
    LOGOS_ASSERT_TRUE(*provider != *wallet);

    const auto repeated = state.createWalletPublicTransfer(
        sender, recipient, amount,
        field::SigningSource::Software);

    LOGOS_ASSERT_TRUE(repeated.has_value());
    LOGOS_ASSERT_EQ(*wallet, *repeated);

    std::error_code ec;
    std::filesystem::remove_all(dir, ec);
}


LOGOS_TEST(wallet_cancel_pending_request_persists_after_restart) {
    const auto dir = cleanDir(
        "field_wallet_cancel_restart");

    const std::string sender(64, 'a');
    const std::string recipient(64, 'b');
    const std::string amount =
        "e8030000000000000000000000000000";

    field::TransactionState state;
    state.initialize(dir);

    const auto id = state.createWalletPublicTransfer(
        sender, recipient, amount,
        field::SigningSource::Software);

    LOGOS_ASSERT_TRUE(id.has_value());
    LOGOS_ASSERT_TRUE(state.cancelWalletPending(*id));

    const auto cancelled = state.find(*id);
    LOGOS_ASSERT_TRUE(cancelled.has_value());
    LOGOS_ASSERT_TRUE(
        cancelled->status ==
        field::TransactionRequestStatus::Rejected);

    field::TransactionState restarted;
    restarted.initialize(dir);

    const auto restored = restarted.find(*id);
    LOGOS_ASSERT_TRUE(restored.has_value());
    LOGOS_ASSERT_TRUE(
        restored->origin == field::TransactionOrigin::Wallet);
    LOGOS_ASSERT_TRUE(
        restored->status ==
        field::TransactionRequestStatus::Rejected);

    std::error_code ec;
    std::filesystem::remove_all(dir, ec);
}

LOGOS_TEST(wallet_cancel_never_changes_provider_request) {
    const auto dir = cleanDir(
        "field_wallet_cancel_provider");

    field::TransactionState state;
    state.initialize(dir);

    const auto id = state.createPublicTransfer(
        "module|5:app_a|0:",
        "app_a",
        "",
        std::string(64, 'a'),
        std::string(64, 'b'),
        "01000000000000000000000000000000",
        field::SigningSource::Software);

    LOGOS_ASSERT_TRUE(id.has_value());

    LOGOS_ASSERT_FALSE(state.cancelWalletPending(*id));

    const auto provider = state.find(*id);
    LOGOS_ASSERT_TRUE(provider.has_value());
    LOGOS_ASSERT_TRUE(
        provider->origin == field::TransactionOrigin::Provider);
    LOGOS_ASSERT_TRUE(
        provider->status ==
        field::TransactionRequestStatus::Pending);

    std::error_code ec;
    std::filesystem::remove_all(dir, ec);
}

LOGOS_TEST(wallet_cancel_requires_pending_and_allows_new_request) {
    const auto dir = cleanDir(
        "field_wallet_cancel_and_reprepare");

    field::TransactionState state;
    state.initialize(dir);

    const std::string sender(64, 'a');
    const std::string recipient(64, 'b');
    const std::string amount =
        "01000000000000000000000000000000";

    const auto original = state.createWalletPublicTransfer(
        sender, recipient, amount,
        field::SigningSource::Software);

    LOGOS_ASSERT_TRUE(original.has_value());
    LOGOS_ASSERT_TRUE(state.cancelWalletPending(*original));

    LOGOS_ASSERT_FALSE(
        state.cancelWalletPending(*original));

    LOGOS_ASSERT_FALSE(
        state.cancelWalletPending(999999));

    const auto replacement = state.createWalletPublicTransfer(
        sender, recipient, amount,
        field::SigningSource::Software);

    LOGOS_ASSERT_TRUE(replacement.has_value());
    LOGOS_ASSERT_TRUE(*original != *replacement);

    const auto oldRequest = state.find(*original);
    LOGOS_ASSERT_TRUE(oldRequest.has_value());
    LOGOS_ASSERT_TRUE(
        oldRequest->status ==
        field::TransactionRequestStatus::Rejected);

    std::error_code ec;
    std::filesystem::remove_all(dir, ec);
}

LOGOS_TEST(failed_execution_record_never_starts_execution) {
    const auto dir = cleanDir("field_wallet_begin_persist_fail");
    field::TransactionState state;
    state.initialize(dir);
    const auto id = state.createWalletPublicTransfer(
        std::string(64, 'a'), std::string(64, 'b'),
        "e8030000000000000000000000000000", field::SigningSource::Software);
    LOGOS_ASSERT_TRUE(id.has_value());

    {
        // The journal cannot be replaced, so no write can complete.
        BlockedFile blocked(dir / "transactions.json");
        LOGOS_ASSERT_FALSE(state.beginExecution(*id));
        // Memory keeps the prior state: nothing was sent, nothing claims to be.
        LOGOS_ASSERT_TRUE(state.find(*id)->status == field::TransactionRequestStatus::Pending);
    }

    // Once writes work again, execution can start exactly once.
    LOGOS_ASSERT_TRUE(state.beginExecution(*id));
    LOGOS_ASSERT_FALSE(state.beginExecution(*id));

    std::error_code ec;
    std::filesystem::remove_all(dir, ec);
}

LOGOS_TEST(quarantined_request_is_never_executed_cancelled_or_reviewed) {
    const auto dir = cleanDir("field_wallet_quarantine");
    field::TransactionState state;
    state.initialize(dir);
    const auto id = state.createWalletPublicTransfer(
        std::string(64, 'a'), std::string(64, 'b'),
        "e8030000000000000000000000000000", field::SigningSource::Software);
    LOGOS_ASSERT_TRUE(id.has_value());

    LOGOS_ASSERT_TRUE(state.quarantine(*id, "{\"tx_hash\":\"ab\"}"));
    LOGOS_ASSERT_TRUE(state.isQuarantined(*id));
    LOGOS_ASSERT_FALSE(state.beginExecution(*id));
    LOGOS_ASSERT_FALSE(state.cancelWalletPending(*id));
    LOGOS_ASSERT_FALSE(state.reject(*id));
    LOGOS_ASSERT_TRUE(state.find(*id)->status == field::TransactionRequestStatus::Pending);

    std::error_code ec;
    std::filesystem::remove_all(dir, ec);
}

namespace {

std::optional<std::uint64_t> pendingTransfer(field::TransactionState& state, char who)
{
    return state.createWalletPublicTransfer(
        std::string(64, who), std::string(64, 'b'),
        "e8030000000000000000000000000000", field::SigningSource::Software);
}

} // namespace

LOGOS_TEST(unjournaled_possible_broadcast_stays_blocked_after_restart) {
    const auto dir = cleanDir("field_wallet_quarantine_restart");
    {
        field::TransactionState state;
        state.initialize(dir);
        const auto id = pendingTransfer(state, 'a');
        LOGOS_ASSERT_TRUE(id.has_value());

        // The journal cannot be written; the sidecar can.
        BlockedFile blocked(dir / "transactions.json");
        LOGOS_ASSERT_FALSE(state.beginExecution(*id));
        LOGOS_ASSERT_TRUE(state.quarantine(*id, "{\"tx_hash\":\"ab\"}"));
    }

    // After a restart the journal still says Pending; the sidecar wins.
    field::TransactionState restarted;
    restarted.initialize(dir);
    LOGOS_ASSERT_TRUE(restarted.ready());
    const auto all = restarted.all();
    LOGOS_ASSERT_EQ(all.size(), std::size_t(1));
    LOGOS_ASSERT_TRUE(all[0].status == field::TransactionRequestStatus::Indeterminate);
    LOGOS_ASSERT_FALSE(restarted.beginExecution(all[0].id));
    LOGOS_ASSERT_EQ(restarted.unmatchedQuarantineCount(), std::size_t(0));

    // The recovery was journaled, and applying the sidecar again is harmless.
    field::TransactionState again;
    again.initialize(dir);
    LOGOS_ASSERT_TRUE(again.ready());
    LOGOS_ASSERT_TRUE(again.all()[0].status == field::TransactionRequestStatus::Indeterminate);

    std::error_code ec;
    std::filesystem::remove_all(dir, ec);
}

LOGOS_TEST(unrecordable_possible_broadcast_halts_all_execution) {
    const auto dir = cleanDir("field_wallet_quarantine_unsafe");
    field::TransactionState state;
    state.initialize(dir);
    const auto first = pendingTransfer(state, 'a');
    const auto second = pendingTransfer(state, 'c');
    LOGOS_ASSERT_TRUE(first.has_value() && second.has_value());

    {
        BlockedFile journal(dir / "transactions.json");
        BlockedFile sidecar(dir / "transactions.quarantine.json");
        LOGOS_ASSERT_FALSE(state.quarantine(*first, "{}"));
        LOGOS_ASSERT_TRUE(state.executionUnsafe());
    }

    // Even after storage recovers, nothing executes in this process.
    LOGOS_ASSERT_FALSE(state.beginExecution(*second));

    std::error_code ec;
    std::filesystem::remove_all(dir, ec);
}

LOGOS_TEST(quarantine_sidecar_fails_closed_and_never_misapplies) {
    const auto dir = cleanDir("field_wallet_quarantine_sidecar");
    {
        field::TransactionState state;
        state.initialize(dir);
        LOGOS_ASSERT_TRUE(pendingTransfer(state, 'a').has_value());
    }

    // A record for a request the journal does not hold (different details)
    // is never applied to another request, but it is counted.
    {
        std::ofstream out(dir / "transactions.quarantine.json");
        out << R"([{"id": 1, "accountId": "ffff", "destinationAccountId": "", )"
               R"("amountLe16Hex": "", "walletStoragePath": "", "evidence": "{}"}])";
    }
    field::TransactionState mismatched;
    mismatched.initialize(dir);
    LOGOS_ASSERT_TRUE(mismatched.ready());
    LOGOS_ASSERT_TRUE(mismatched.all()[0].status == field::TransactionRequestStatus::Pending);
    LOGOS_ASSERT_EQ(mismatched.unmatchedQuarantineCount(), std::size_t(1));

    // An unreadable sidecar fails initialization closed.
    {
        std::ofstream out(dir / "transactions.quarantine.json", std::ios::trunc);
        out << "[{\"id\": 1, \"evid";
    }
    field::TransactionState corrupt;
    corrupt.initialize(dir);
    LOGOS_ASSERT_FALSE(corrupt.ready());

    std::error_code ec;
    std::filesystem::remove_all(dir, ec);
}

// Dec 20 candidate transaction acceptance: an unrecorded submission keeps its
// hash as quarantine evidence across a restart, and ID exhaustion never wraps.
namespace {
void expectHashRecoveredAfterRestart(
    const char* name,
    const std::function<std::optional<std::uint64_t>(field::TransactionState&)>& create)
{
    const auto dir = cleanDir(name);
    const std::string hash(64, 'c');
    const std::string result =
        "{\"success\":true,\"tx_hash\":\"" + hash + "\",\"error\":\"\"}";
    {
        field::TransactionState state;
        state.initialize(dir);
        const auto id = create(state);
        LOGOS_ASSERT_TRUE(id.has_value());
        LOGOS_ASSERT_TRUE(state.beginExecution(*id));

        BlockedFile blocked(dir / "transactions.json");
        LOGOS_ASSERT_FALSE(state.markSucceeded(*id, result));
        LOGOS_ASSERT_TRUE(state.quarantine(*id, result));
    }

    field::TransactionState restarted;
    restarted.initialize(dir);
    LOGOS_ASSERT_TRUE(restarted.ready());
    const auto all = restarted.all();
    LOGOS_ASSERT_EQ(all.size(), std::size_t(1));
    LOGOS_ASSERT_TRUE(all[0].status == field::TransactionRequestStatus::Indeterminate);
    LOGOS_ASSERT_EQ(restarted.unmatchedQuarantineCount(), std::size_t(0));
    const auto polled = field::pollableTxHash(all[0]);
    LOGOS_ASSERT_TRUE(polled.has_value() && *polled == hash);
    LOGOS_ASSERT_FALSE(restarted.beginExecution(all[0].id));

    // Journaled: a second restart keeps the evidence and changes nothing.
    field::TransactionState again;
    again.initialize(dir);
    const auto kept = field::pollableTxHash(again.all()[0]);
    LOGOS_ASSERT_TRUE(kept.has_value() && *kept == hash);

    std::error_code ec;
    std::filesystem::remove_all(dir, ec);
}
}
LOGOS_TEST(unjournaled_submission_keeps_its_hash_for_recovery_on_every_native_route) {
    const std::string wallet = "/w/storage.json";
    expectHashRecoveredAfterRestart("fw_hash_public", [](field::TransactionState& s) {
        return pendingTransfer(s, 'a');
    });
    expectHashRecoveredAfterRestart("fw_hash_shielding", [&](field::TransactionState& s) {
        return s.createWalletShieldingTransfer(
            std::string(64, 'a'), std::string(64, 'b'),
            "e8030000000000000000000000000000", wallet);
    });
    expectHashRecoveredAfterRestart("fw_hash_private", [&](field::TransactionState& s) {
        return s.createWalletPrivateTransfer(
            std::string(64, 'a'), std::string(64, 'b'),
            "e8030000000000000000000000000000", wallet);
    });
}
LOGOS_TEST(transaction_id_exhaustion_survives_journal_reload) {
    field::TransactionRequestStore store;
    const auto first = store.createPublicTransfer(
        "module|5:app_a|0:", "app_a", "", "account-a", "account-b",
        "01", field::SigningSource::Software);
    LOGOS_ASSERT_TRUE(first.has_value());
    auto high = *store.find(*first);
    const auto maximum = std::numeric_limits<std::uint64_t>::max();
    high.id = maximum - 1;
    LOGOS_ASSERT_TRUE(store.restore(high));
    const auto last = store.createPublicTransfer(
        "module|5:app_a|0:", "app_a", "", "account-a", "account-c",
        "02", field::SigningSource::Software);
    LOGOS_ASSERT_TRUE(last.has_value());
    LOGOS_ASSERT_EQ(*last, maximum);
    auto restored = field::transactionStoreFromJsonString(
        field::transactionStoreToJsonString(store));
    LOGOS_ASSERT_TRUE(restored.has_value());
    LOGOS_ASSERT_TRUE(restored->find(maximum).has_value());
    LOGOS_ASSERT_TRUE(restored->find(*first).has_value());
    LOGOS_ASSERT_EQ(restored->size(), store.size());
    // All direct allocation routes must refuse exhaustion without wrap.
    for (int i = 0; i < 2; ++i) {
        LOGOS_ASSERT_FALSE(restored->createPublicTransfer(
            "module|5:app_a|0:", "app_a", "", "account-a", "account-c",
            "02", field::SigningSource::Software).has_value());
        LOGOS_ASSERT_FALSE(restored->createPrivateToPublicTransfer(
            "module|5:app_a|0:", "app_a", "", "account-a", "account-c",
            "02", field::SigningSource::Software).has_value());
        LOGOS_ASSERT_FALSE(restored->createPublicToOwnedPrivateTransfer(
            "module|5:app_a|0:", "app_a", "", "account-a", "account-c",
            "02", field::SigningSource::Software).has_value());
        LOGOS_ASSERT_FALSE(restored->createPrivateToOwnedPrivateTransfer(
            "module|5:app_a|0:", "app_a", "", "account-a", "account-c",
            "02", field::SigningSource::Software).has_value());
        LOGOS_ASSERT_FALSE(restored->createWalletPublicTransfer(
            std::string(64, 'a'), std::string(64, 'b'),
            "01000000000000000000000000000000",
            field::SigningSource::Software, "/wallet").has_value());
        LOGOS_ASSERT_FALSE(restored->createWalletShieldingTransfer(
            std::string(64, 'a'), std::string(64, 'b'),
            "01000000000000000000000000000000", "/wallet").has_value());
    }
    LOGOS_ASSERT_EQ(restored->size(), store.size());
    // Restoration need not be in ascending ID order.
    field::TransactionRequestStore reversed;
    LOGOS_ASSERT_TRUE(reversed.restore(*store.find(maximum)));
    LOGOS_ASSERT_TRUE(reversed.restore(*store.find(*first)));
    LOGOS_ASSERT_FALSE(reversed.createPublicTransfer(
        "module|5:app_a|0:", "app_a", "", "account-a", "account-c",
        "02", field::SigningSource::Software).has_value());
}

#include <logos_test.h>

#include "execution_eligibility.h"
#include "public_initial_key.h"
#include "transaction_request_persistence.h"
#include "transaction_state.h"
#include "transfer_identity.h"
#include "wallet_preparation_policy.h"

#include <filesystem>
#include <optional>
#include <string>

#include <nlohmann/json.hpp>

// First-credit public transfers: a wallet request may carry the
// destination's canonical initial key (journal v6).

namespace {

using field::SigningSource;
using field::TransactionRequest;
using field::TransactionState;

// LEZ v0.4.1 vector (account.rs): Schnorr commitment [7; 32] derives this id.
const std::string kDest = "05632aee65b44d0049d2bdef740a5528d4174a379147586752b5a3943a7bf809";
std::string sevensKey()
{
    std::string key = "00";
    for (int i = 0; i < 32; ++i)
        key += "07";
    return key;
}
// Commitment [0; 32] derives this id (and is a valid key for it only).
const std::string kZerosDest = "e666cd3bcd05908ab5672ea9bfb3a9d9a8c6d9ddcee1df08911e85f97741a25d";
const std::string kSender(64, 'a');
const char* kWallet = "/wallet/a/storage.json";
const char* kAmount = "e8030000000000000000000000000000";

std::filesystem::path freshDir(const std::string& name)
{
    const auto dir = std::filesystem::temp_directory_path() / name;
    std::error_code ec;
    std::filesystem::remove_all(dir, ec);
    std::filesystem::create_directories(dir, ec);
    return dir;
}

std::optional<std::uint64_t> prepare(TransactionState& state, const std::string& key,
                                     std::optional<std::uint64_t>* equivalent = nullptr)
{
    return state.createWalletPublicTransfer(kSender, kDest, kAmount, SigningSource::Software,
                                            kWallet, equivalent, key);
}

const std::string kModuleSource =
#include "fw_module_source.inc"
    ;

} // namespace

LOGOS_TEST(initial_key_must_be_canonical_and_derive_the_destination)
{
    const auto commitment = field::verifiedInitialKeyCommitment(sevensKey(), kDest);
    LOGOS_ASSERT_TRUE(commitment.has_value());
    LOGOS_ASSERT_EQ(*commitment, sevensKey().substr(2));   // 64 hex for LEZ Core
    LOGOS_ASSERT_TRUE(field::verifiedInitialKeyCommitment(std::string(66, '0'), kZerosDest).has_value());

    for (const std::string& bad : {
             std::string(66, '0'),                 // another account's key
             "01" + sevensKey().substr(2),         // unknown key type
             sevensKey().substr(2),                // bare commitment
             sevensKey() + "00",
             std::string()}) {
        LOGOS_ASSERT_FALSE(field::verifiedInitialKeyCommitment(bad, kDest).has_value());
    }
    LOGOS_ASSERT_TRUE(field::destinationInitialKeyValid("", kDest));
    LOGOS_ASSERT_FALSE(field::destinationInitialKeyValid(std::string(66, '0'), kDest));
}

LOGOS_TEST(requests_carry_only_verified_initial_keys)
{
    field::TransactionRequestStore store;
    LOGOS_ASSERT_TRUE(store.createWalletPublicTransfer(
        kSender, kDest, kAmount, SigningSource::Software, kWallet, sevensKey()).has_value());
    LOGOS_ASSERT_FALSE(store.createWalletPublicTransfer(
        kSender, kDest, kAmount, SigningSource::Software, kWallet, std::string(66, '0')).has_value());

    TransactionRequest request = *store.find(1);
    LOGOS_ASSERT_EQ(request.destination_initial_key, sevensKey());
    LOGOS_ASSERT_TRUE(field::isValidWalletExecutionRequest(request));
    // A mutated key (or destination) no longer verifies and is refused.
    TransactionRequest mutated = request;
    mutated.destination_initial_key = std::string(66, '0');
    LOGOS_ASSERT_FALSE(field::isValidWalletExecutionRequest(mutated));
    LOGOS_ASSERT_EQ(std::string(field::executionEligibilityError(
                        mutated, field::TransactionOrigin::Wallet, false)),
                    std::string("initial_key_unverified"));
    mutated = request;
    mutated.destination_account_id = kZerosDest;
    LOGOS_ASSERT_FALSE(field::isValidWalletExecutionRequest(mutated));
    // Execution re-reads the request: a changed key is a changed request.
    mutated = request;
    mutated.destination_initial_key.clear();
    LOGOS_ASSERT_FALSE(field::executionRequestUnchanged(request, mutated));
    LOGOS_ASSERT_TRUE(field::executionRequestUnchanged(request, request));
}

LOGOS_TEST(journal_v6_round_trips_keys_and_loads_legacy_journals)
{
    field::TransactionRequestStore store;
    store.createWalletPublicTransfer(kSender, kDest, kAmount, SigningSource::Software, kWallet,
                                     sevensKey());
    store.createWalletPublicTransfer(kSender, kDest, kAmount, SigningSource::Software, kWallet);
    const std::string raw = field::transactionStoreToJsonString(store);
    auto doc = nlohmann::json::parse(raw);
    LOGOS_ASSERT_EQ(doc["version"].get<int>(), 6);

    const auto loaded = field::transactionStoreFromJsonString(raw);
    LOGOS_ASSERT_TRUE(loaded.has_value());
    LOGOS_ASSERT_EQ(loaded->find(1)->destination_initial_key, sevensKey());
    LOGOS_ASSERT_EQ(loaded->find(2)->destination_initial_key, std::string());

    // Legacy journals (no key field) load with no key (v1-v3 shapes are
    // covered by the existing journal tests).
    for (int version = 4; version <= 5; ++version) {
        auto legacy = doc;
        legacy["version"] = version;
        for (auto& r : legacy["requests"]) {
            r.erase("destinationInitialKey");
            if (version < 5) r.erase("feeReview");
        }
        const auto old = field::transactionStoreFromJsonString(legacy.dump());
        LOGOS_ASSERT_TRUE(old.has_value());
        LOGOS_ASSERT_EQ(old->find(1)->destination_initial_key, std::string());
    }

    // v6 must carry the field, and a mismatched or malformed key is refused.
    auto missing = doc;
    missing["requests"][0].erase("destinationInitialKey");
    LOGOS_ASSERT_FALSE(field::transactionStoreFromJsonString(missing.dump()).has_value());
    for (const nlohmann::json& bad : {nlohmann::json(std::string(66, '0')),
                                      nlohmann::json(sevensKey().substr(2)),
                                      nlohmann::json("01" + sevensKey().substr(2)),
                                      nlohmann::json(7)}) {
        auto tampered = doc;
        tampered["requests"][0]["destinationInitialKey"] = bad;
        LOGOS_ASSERT_FALSE(field::transactionStoreFromJsonString(tampered.dump()).has_value());
    }
}

LOGOS_TEST(initial_key_survives_restart_and_binds_pending_reuse)
{
    const auto dir = freshDir("fw_initial_key_restart");
    std::uint64_t keyed = 0;
    {
        TransactionState state;
        state.initialize(dir);
        const auto id = prepare(state, sevensKey());
        LOGOS_ASSERT_TRUE(id.has_value());
        keyed = *id;
        // Identical keyed request is reused; the address-only one is not.
        LOGOS_ASSERT_TRUE(prepare(state, sevensKey()) == id);
        const auto plain = prepare(state, "");
        LOGOS_ASSERT_TRUE(plain.has_value() && *plain != keyed);
        LOGOS_ASSERT_FALSE(prepare(state, std::string(66, '0')).has_value());
    }
    TransactionState reopened;
    reopened.initialize(dir);
    LOGOS_ASSERT_EQ(reopened.find(keyed)->destination_initial_key, sevensKey());
    std::error_code ec;
    std::filesystem::remove_all(dir, ec);
}

LOGOS_TEST(duplicate_protection_ignores_how_the_recipient_is_identified)
{
    TransactionRequest plain;
    plain.wallet_storage_path = kWallet;
    plain.kind = field::TransactionRequestKind::PublicNativeTransfer;
    plain.account_id = kSender;
    plain.destination_account_id = kDest;
    plain.amount_le16_hex = kAmount;
    TransactionRequest keyed = plain;
    keyed.destination_initial_key = sevensKey();
    LOGOS_ASSERT_TRUE(*field::transferIdentity(plain, "zone") == *field::transferIdentity(keyed, "zone"));

    const auto dir = freshDir("fw_initial_key_equivalent");
    TransactionState state;
    state.initialize(dir);
    const auto a = prepare(state, sevensKey());
    const auto b = prepare(state, "");
    LOGOS_ASSERT_TRUE(a.has_value() && b.has_value());
    // Executing the keyed request blocks the address-only one and new
    // preparations of either form; and the reverse.
    LOGOS_ASSERT_TRUE(state.beginExecution(*a));
    LOGOS_ASSERT_FALSE(state.beginExecution(*b));
    std::optional<std::uint64_t> equivalent;
    LOGOS_ASSERT_FALSE(prepare(state, "", &equivalent).has_value());
    LOGOS_ASSERT_TRUE(equivalent == a);
    equivalent.reset();
    LOGOS_ASSERT_FALSE(prepare(state, sevensKey(), &equivalent).has_value());
    LOGOS_ASSERT_TRUE(equivalent == a);
    LOGOS_ASSERT_TRUE(state.markIndeterminate(*a, "lost"));
    LOGOS_ASSERT_FALSE(state.beginExecution(*b));
    std::error_code ec;
    std::filesystem::remove_all(dir, ec);
}

LOGOS_TEST(preview_dry_run_and_submission_share_the_initial_key_route)
{
    const std::size_t call = kModuleSource.find("std::string publicTransferCall(");
    LOGOS_ASSERT_TRUE(call != std::string::npos);
    const std::string body = kModuleSource.substr(call, 1400);
    LOGOS_ASSERT_TRUE(body.find("transfer_public_with_initial_key(") != std::string::npos);
    LOGOS_ASSERT_TRUE(body.find("request.account_id, *commitment,") != std::string::npos);
    LOGOS_ASSERT_TRUE(body.find("if (!commitment.has_value())\n        return {};") != std::string::npos);

    // The fee preview and the eligible execution path both use it.
    const std::size_t simulate = kModuleSource.find("std::string simulateLezTransfer(");
    const std::size_t run = kModuleSource.find("std::string runEligibleTransfer(");
    LOGOS_ASSERT_TRUE(kModuleSource.find("publicTransferCall(logos_modules, request, fee_params_json, true, error)",
                                         simulate) < run);
    LOGOS_ASSERT_TRUE(kModuleSource.find("publicTransferCall(logos_modules, request, fee_params_json, dry_run, error)",
                                         run) != std::string::npos);
    // No other direct transfer_public call remains.
    std::size_t direct = 0, at = 0;
    while ((at = kModuleSource.find("lez_core.transfer_public(", at)) != std::string::npos) {
        ++direct;
        ++at;
    }
    LOGOS_ASSERT_EQ(direct, std::size_t(1));

    // The new entry point verifies the key before preparation, and both
    // entry points share one preparation body (authorization included).
    const std::size_t entry = kModuleSource.find(
        "std::string FieldWalletModule::wallet_prepare_public_transfer_with_initial_key(");
    const std::string entry_body = kModuleSource.substr(entry, 1200);
    LOGOS_ASSERT_TRUE(entry_body.find("initial_key_mismatch") <
                      entry_body.find("preparePublicTransferRequest("));
    const std::size_t shared = kModuleSource.find("std::string FieldWalletModule::preparePublicTransferRequest(");
    LOGOS_ASSERT_TRUE(kModuleSource.find("isTrustedApprovalCaller(caller)", shared) <
                      kModuleSource.find("createWalletPublicTransfer(", shared));
}

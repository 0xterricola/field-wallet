#include <logos_test.h>

#include "execution_eligibility.h"
#include "fee_review.h"
#include "public_fee_safety.h"
#include "transaction_request_persistence.h"
#include "transaction_state.h"
#include "transaction_status_view.h"

#include <filesystem>
#include <optional>
#include <string>

#include <nlohmann/json.hpp>

// T30-C: wallet-owned deshielding, owned private -> owned admitted public
// (LEZ Core transfer_deshielded; FFI PrivateOwned -> PublicNoSign,
// CreditDelivery::Automatic). It shares the T30-B private-sender machinery.

namespace {

using field::AccountKind;
using field::FeeReview;
using field::SigningSource;
using field::TransactionRequest;
using field::TransactionRequestKind;
using field::TransactionState;
using nlohmann::json;

const std::string kSender(64, 'a');      // owned private
const std::string kRecipient(64, 'b');   // owned public
const char* kWallet = "/wallet/a/storage.json";
const char* kAmount = "e8030000000000000000000000000000";   // 1000

TransactionRequest deshieldingRequest()
{
    TransactionRequest r;
    r.id = 1;
    r.origin = field::TransactionOrigin::Wallet;
    r.kind = TransactionRequestKind::PrivateToPublicNativeTransfer;
    r.account_kind = AccountKind::Private;
    r.signing_source = SigningSource::Software;
    r.wallet_storage_path = kWallet;
    r.account_id = kSender;
    r.destination_account_id = kRecipient;
    r.amount_le16_hex = kAmount;
    return r;
}

// A private dry run as LEZ Core reports it for transfer_deshielded: the same
// privacy-preserving report and private fee as transfer_private_owned.
std::string privateDryRun(const std::string& reserve = "5000", const std::string& height = "100",
                          const json& refund = nullptr, const std::string& tip = "0",
                          const std::string& at_head = "4000",
                          std::string payer = std::string())
{
    if (payer.empty())
        payer = *field::detail::base58AccountId(kSender);
    const json fee = {{"kind", "private"}, {"payer", payer}, {"reserve", reserve},
                      {"tip", tip}, {"refund_to", refund}};
    const json report = {{"fee_state", {{"height", height}}}, {"cycles", "1000"},
                         {"fee_at_head", at_head}, {"reserve_at_head", "0"},
                         {"wire_bytes", "4096"}, {"revert_reason", nullptr},
                         {"headroom_blocks", "4"}, {"exec_ceiling", "20"},
                         {"stor_ceiling", "20"}, {"headroom_reserve", "5000"},
                         {"claims", "0"}, {"swept", "0"}};
    return json{{"success", true}, {"tx_hash", ""}, {"error", ""}, {"is_dry_run", true},
                {"dry_run", report}, {"fee", fee}}.dump();
}

FeeReview review(const std::string& payload)
{
    return *field::parseFeeReview(payload).review;
}

field::FeeSafetyPolicy policy()
{
    return field::executionFeeSafetyPolicy(TransactionRequestKind::PrivateToPublicNativeTransfer);
}

std::filesystem::path freshDir(const std::string& name)
{
    const auto dir = std::filesystem::temp_directory_path() / name;
    std::error_code ec;
    std::filesystem::remove_all(dir, ec);
    std::filesystem::create_directories(dir, ec);
    return dir;
}

std::string refusal(const TransactionRequest& r)
{
    const char* e = field::executionEligibilityError(r, field::TransactionOrigin::Wallet, false);
    return e ? std::string(e) : std::string();
}

const std::string kModuleSource =
#include "fw_module_source.inc"
    ;

std::string functionBody(const std::string& signature)
{
    const std::size_t start = kModuleSource.find(signature);
    if (start == std::string::npos)
        return {};
    const std::size_t end = kModuleSource.find("\nstd::string FieldWalletModule::", start + 1);
    return kModuleSource.substr(start, end == std::string::npos ? std::string::npos : end - start);
}

std::size_t countOf(const std::string& haystack, const std::string& needle)
{
    std::size_t count = 0;
    for (std::size_t at = haystack.find(needle); at != std::string::npos;
         at = haystack.find(needle, at + 1))
        ++count;
    return count;
}

} // namespace

LOGOS_TEST(deshielding_is_eligible_only_for_owned_wallet_software_requests)
{
    LOGOS_ASSERT_TRUE(field::kDeshieldingSubmissionEnabled);
    LOGOS_ASSERT_TRUE(field::supportedExecutionRoute(
        TransactionRequestKind::PrivateToPublicNativeTransfer));
    LOGOS_ASSERT_TRUE(field::isValidWalletDeshieldingRequest(deshieldingRequest()));
    LOGOS_ASSERT_TRUE(field::isValidWalletPrivateSourceRequest(deshieldingRequest()));
    LOGOS_ASSERT_FALSE(field::isValidWalletPrivateTransferRequest(deshieldingRequest()));
    LOGOS_ASSERT_EQ(refusal(deshieldingRequest()), std::string());

    auto r = deshieldingRequest();
    r.account_kind = AccountKind::Public;                    // public sender
    LOGOS_ASSERT_EQ(refusal(r), std::string("wallet_request_invalid"));
    r = deshieldingRequest();
    r.destination_account_id = kSender;                      // self transfer
    LOGOS_ASSERT_EQ(refusal(r), std::string("wallet_request_invalid"));
    r = deshieldingRequest();
    r.destination_initial_key = std::string(64, 'c');        // first-credit deshielding
    LOGOS_ASSERT_EQ(refusal(r), std::string("wallet_request_invalid"));
    r = deshieldingRequest();
    r.token_definition_id = std::string(64, 'd');            // token transfer
    LOGOS_ASSERT_EQ(refusal(r), std::string("wallet_request_invalid"));
    r = deshieldingRequest();
    r.amount_le16_hex = std::string(32, '0');                // zero amount
    LOGOS_ASSERT_EQ(refusal(r), std::string("wallet_request_invalid"));
    r = deshieldingRequest();
    r.signing_source = SigningSource::Keycard;
    LOGOS_ASSERT_EQ(refusal(r), std::string("keycard_execution_unsupported"));
    LOGOS_ASSERT_EQ(std::string(field::executionEligibilityError(
                        deshieldingRequest(), field::TransactionOrigin::Wallet, true)),
                    std::string("keycard_execution_unsupported"));
    r = deshieldingRequest();
    r.wallet_storage_path.clear();
    LOGOS_ASSERT_FALSE(field::isValidWalletDeshieldingRequest(r));
}

LOGOS_TEST(deshielding_keeps_legacy_provider_requests_unexecutable)
{
    field::TransactionRequestStore store;
    const auto id = store.createPrivateToPublicTransfer(
        "module|5:app_a|0:", "app_a", "", kSender, kRecipient, kAmount,
        SigningSource::Software, kWallet);
    LOGOS_ASSERT_TRUE(id.has_value());
    const auto provider = store.find(*id);
    LOGOS_ASSERT_TRUE(provider.has_value());
    LOGOS_ASSERT_TRUE(provider->origin == field::TransactionOrigin::Provider);
    LOGOS_ASSERT_FALSE(field::isValidWalletDeshieldingRequest(*provider));
    // Neither entry point executes a provider request of this kind.
    LOGOS_ASSERT_EQ(std::string(field::executionEligibilityError(
                        *provider, field::TransactionOrigin::Provider, false)),
                    std::string("provider_execution_unsupported"));
    LOGOS_ASSERT_EQ(std::string(field::executionEligibilityError(
                        *provider, field::TransactionOrigin::Wallet, false)),
                    std::string("provider_execution_unsupported"));
    // And it still round-trips through the journal with its legacy shape.
    const auto loaded = field::transactionStoreFromJsonString(
        field::transactionStoreToJsonString(store));
    LOGOS_ASSERT_TRUE(loaded.has_value());
    const auto restored = loaded->find(*id);
    LOGOS_ASSERT_TRUE(restored.has_value());
    LOGOS_ASSERT_TRUE(restored->origin == field::TransactionOrigin::Provider);
    LOGOS_ASSERT_EQ(restored->module_name, std::string("app_a"));
}

LOGOS_TEST(deshielding_requests_persist_and_reuse_pending)
{
    field::TransactionRequestStore store;
    const auto id = store.createWalletDeshieldingTransfer(kSender, kRecipient, kAmount, kWallet);
    LOGOS_ASSERT_TRUE(id.has_value());
    LOGOS_ASSERT_FALSE(store.createWalletDeshieldingTransfer(
        kSender, kSender, kAmount, kWallet).has_value());
    LOGOS_ASSERT_FALSE(store.createWalletDeshieldingTransfer(
        kSender, kRecipient, std::string(32, '0'), kWallet).has_value());
    LOGOS_ASSERT_FALSE(store.createWalletDeshieldingTransfer(
        kSender, kRecipient, kAmount, "").has_value());

    const auto loaded = field::transactionStoreFromJsonString(
        field::transactionStoreToJsonString(store));
    LOGOS_ASSERT_TRUE(loaded.has_value());
    const auto restored = loaded->find(*id);
    LOGOS_ASSERT_TRUE(restored.has_value());
    LOGOS_ASSERT_TRUE(field::isValidWalletDeshieldingRequest(*restored));
    LOGOS_ASSERT_EQ(std::string(field::transactionKindName(restored->kind)),
                    std::string("private_to_public_native_transfer"));
    LOGOS_ASSERT_TRUE(field::transferRouteFor(restored->kind) ==
                      field::TransferRoute::PrivacyPreserving);

    const auto dir = freshDir("fw_deshielding_reuse");
    TransactionState state;
    state.initialize(dir);
    const auto a = state.createWalletDeshieldingTransfer(kSender, kRecipient, kAmount, kWallet);
    LOGOS_ASSERT_TRUE(a.has_value());
    LOGOS_ASSERT_TRUE(state.createWalletDeshieldingTransfer(kSender, kRecipient, kAmount, kWallet) == a);
    // The same accounts as a private transfer are a different route.
    LOGOS_ASSERT_TRUE(state.createWalletPrivateTransfer(kSender, kRecipient, kAmount, kWallet) != a);
    std::error_code ec;
    std::filesystem::remove_all(dir, ec);
}

LOGOS_TEST(deshielding_duplicates_are_blocked_and_hashes_are_kept)
{
    const auto dir = freshDir("fw_deshielding_duplicates");
    TransactionState state;
    state.initialize(dir);
    const auto a = state.createWalletDeshieldingTransfer(kSender, kRecipient, kAmount, kWallet);
    LOGOS_ASSERT_TRUE(a.has_value());
    LOGOS_ASSERT_TRUE(state.attachFeeReview(*a, kWallet, review(privateDryRun())));
    LOGOS_ASSERT_TRUE(state.beginExecution(*a));
    std::optional<std::uint64_t> equivalent;
    LOGOS_ASSERT_FALSE(state.createWalletDeshieldingTransfer(
        kSender, kRecipient, kAmount, kWallet, &equivalent).has_value());
    LOGOS_ASSERT_TRUE(equivalent == a);

    // An accepted submission whose declared reserve was re-priced keeps its
    // hash, stays submitted (never retried) and reports the discrepancy.
    const std::string hash(64, 'c');
    auto submitted = json::parse(privateDryRun("6000"));
    submitted["tx_hash"] = hash;
    submitted["is_dry_run"] = false;
    LOGOS_ASSERT_TRUE(state.markSucceeded(*a, submitted.dump()));
    const auto request = state.find(*a);
    LOGOS_ASSERT_TRUE(request.has_value());
    LOGOS_ASSERT_TRUE(field::pollableTxHash(*request) == hash);
    LOGOS_ASSERT_EQ(field::submittedFeeDiscrepancy(*request), std::string("fee_exceeds_review"));
    LOGOS_ASSERT_FALSE(state.beginExecution(*a));
    equivalent.reset();
    LOGOS_ASSERT_FALSE(state.createWalletDeshieldingTransfer(
        kSender, kRecipient, kAmount, kWallet, &equivalent).has_value());
    LOGOS_ASSERT_TRUE(equivalent == a);

    // An ambiguous outcome is blocked the same way.
    const auto b = state.createWalletDeshieldingTransfer(kSender, kRecipient, "01000000000000000000000000000000", kWallet);
    LOGOS_ASSERT_TRUE(b.has_value());
    LOGOS_ASSERT_TRUE(state.beginExecution(*b));
    LOGOS_ASSERT_TRUE(state.markIndeterminate(*b, "lost"));
    equivalent.reset();
    LOGOS_ASSERT_FALSE(state.createWalletDeshieldingTransfer(
        kSender, kRecipient, "01000000000000000000000000000000", kWallet, &equivalent).has_value());
    LOGOS_ASSERT_TRUE(equivalent == b);
    std::error_code ec;
    std::filesystem::remove_all(dir, ec);
}

LOGOS_TEST(deshielding_requires_a_sender_paid_private_fee)
{
    const auto r = deshieldingRequest();
    LOGOS_ASSERT_TRUE(field::usesPrivateSenderFee(r.kind));
    LOGOS_ASSERT_TRUE(field::feeRouteSupported(policy()));
    LOGOS_ASSERT_TRUE(field::previewFeeSafetyError(r, review(privateDryRun()), "0") == nullptr);
    LOGOS_ASSERT_TRUE(field::reviewedFeeSafetyError(r, review(privateDryRun()), policy()) == nullptr);

    const auto code = [&](const std::string& payload) {
        const char* e = field::previewFeeSafetyError(r, review(payload), "0");
        return e ? std::string(e) : std::string();
    };
    // A tip the user did not choose is refused; the chosen one passes.
    LOGOS_ASSERT_EQ(code(privateDryRun("5000", "100", nullptr, "1")), std::string("fee_tip_mismatch"));
    LOGOS_ASSERT_TRUE(field::previewFeeSafetyError(
                          r, review(privateDryRun("5000", "100", nullptr, "1")), "1") == nullptr);
    // The surplus must return to the sender privately, never to the recipient.
    LOGOS_ASSERT_EQ(code(privateDryRun("5000", "100", *field::detail::base58AccountId(kRecipient))),
                    std::string("fee_refund_unsupported"));
    // The public recipient never pays.
    LOGOS_ASSERT_EQ(code(privateDryRun("5000", "100", nullptr, "0", "4000",
                                       *field::detail::base58AccountId(kRecipient))),
                    std::string("fee_payer_mismatch"));
    LOGOS_ASSERT_EQ(code(privateDryRun("3000", "100", nullptr, "0", "4000")),
                    std::string("fee_reserve_inconsistent"));
    const std::string publicFee = json{{"success", true}, {"tx_hash", ""}, {"error", ""},
        {"is_dry_run", true},
        {"dry_run", json::parse(privateDryRun())["dry_run"]},
        {"fee", {{"kind", "public"}, {"payer", *field::detail::base58AccountId(kRecipient)},
                 {"gas_limit", "1000"}, {"tip", "0"}, {"max_fee", "5000"}}}}.dump();
    LOGOS_ASSERT_EQ(code(publicFee), std::string("fee_kind_unsupported"));
    LOGOS_ASSERT_TRUE(field::reviewedFeeSafetyError(
                          r, review(privateDryRun("10000001", "100", nullptr, "0", "4000")), policy()) == nullptr);

    // Final check: amount + reviewed reserve from the private balance.
    const FeeReview reviewed = review(privateDryRun("5000", "100"));
    const auto check = [&](const std::string& fresh, const std::string& balance) {
        const char* e = field::publicFeeSafetyError(r, reviewed, review(fresh), balance, policy());
        return e ? std::string(e) : std::string();
    };
    LOGOS_ASSERT_EQ(check(privateDryRun("5000", "101"), "6000"), std::string());
    LOGOS_ASSERT_EQ(check(privateDryRun("5000", "101"), "5999"),
                    std::string("insufficient_balance_for_fee"));
    LOGOS_ASSERT_EQ(check(privateDryRun("5001", "101"), "100000"), std::string("fee_exceeds_review"));
    // No review age: a later final dry run passes; a height behind the
    // review does not.
    LOGOS_ASSERT_EQ(check(privateDryRun("5000", "200"), "100000"), std::string());
    LOGOS_ASSERT_EQ(check(privateDryRun("5000", "99"), "100000"), std::string("fee_state_regressed"));
    // Balance is checked against the final dry run's reserve (what upstream
    // reprices from), not the higher reviewed one: 1000 + 4800 = 5800.
    LOGOS_ASSERT_EQ(check(privateDryRun("4800", "101"), "5800"), std::string());
    LOGOS_ASSERT_EQ(check(privateDryRun("4800", "101"), "5799"),
                    std::string("insufficient_balance_for_fee"));

    // Pinned parameters: the sender pays privately; no public maximum exists.
    const auto params = json::parse(field::pinnedFeeParamsJson(
        reviewed, field::transferRouteFor(r.kind)));
    LOGOS_ASSERT_EQ(params["payer"].get<std::string>(), *field::detail::base58AccountId(kSender));
    LOGOS_ASSERT_TRUE(params["payer_is_public"] == false);
    LOGOS_ASSERT_TRUE(!params.contains("max_fee") && !params.contains("refund_to"));
}

LOGOS_TEST(deshielding_execution_inventory_matches_route)
{
    const auto r = deshieldingRequest();
    const auto error = [&](std::optional<AccountKind> source, std::optional<AccountKind> recipient) {
        const char* e = field::softwareExecutionAccountKindError(r, source, recipient);
        return e ? std::string(e) : std::string();
    };
    LOGOS_ASSERT_TRUE(error(AccountKind::Private, AccountKind::Public).empty());
    LOGOS_ASSERT_EQ(error(AccountKind::Public, AccountKind::Public),
                    std::string("account_kind_mismatch"));
    LOGOS_ASSERT_EQ(error(std::nullopt, AccountKind::Public),
                    std::string("account_kind_mismatch"));
    // Foreign (absent from the software inventory) and private recipients.
    LOGOS_ASSERT_EQ(error(AccountKind::Private, std::nullopt),
                    std::string("recipient_route_mismatch"));
    LOGOS_ASSERT_EQ(error(AccountKind::Private, AccountKind::Private),
                    std::string("recipient_route_mismatch"));
    auto invalid = r;
    invalid.destination_initial_key = std::string(64, 'c');
    LOGOS_ASSERT_EQ(std::string(field::softwareExecutionAccountKindError(
                        invalid, AccountKind::Private, AccountKind::Public)),
                    std::string("wallet_request_invalid"));
}

LOGOS_TEST(deshielding_is_wired_through_preparation_review_and_execution)
{
    // Submission: own switch, own validation, private proof timeout.
    const std::size_t run = kModuleSource.find("std::string runEligibleTransfer(");
    const std::string eligible = kModuleSource.substr(run, 4500);
    const std::size_t at = eligible.find("lez_core.transfer_deshielded(");
    LOGOS_ASSERT_TRUE(at != std::string::npos);
    LOGOS_ASSERT_TRUE(eligible.find("!field::isValidWalletDeshieldingRequest(request)") < at);
    LOGOS_ASSERT_TRUE(eligible.find("dry_run ? 0 : kDeshieldingProofTimeoutMs") != std::string::npos);
    LOGOS_ASSERT_TRUE(eligible.find("constexpr int kDeshieldingProofTimeoutMs = 15 * 60 * 1000;") !=
                      std::string::npos);

    // Preparation: owned private source, owned software public recipient,
    // software signer, current sync and admission.
    const std::string prep = functionBody(
        "std::string FieldWalletModule::wallet_prepare_deshielding_transfer(");
    LOGOS_ASSERT_FALSE(prep.empty());
    LOGOS_ASSERT_TRUE(prep.find("source->account_kind != field::AccountKind::Private") != std::string::npos);
    LOGOS_ASSERT_TRUE(prep.find("destination->account_kind != field::AccountKind::Public") != std::string::npos);
    LOGOS_ASSERT_TRUE(prep.find("destination_account_id == keycard_account_id_") != std::string::npos);
    LOGOS_ASSERT_TRUE(prep.find("*signing_source != field::SigningSource::Software") != std::string::npos);
    LOGOS_ASSERT_TRUE(prep.find("syncIncompleteRefusal") != std::string::npos);
    LOGOS_ASSERT_TRUE(prep.find("refuse(\"private_sync_stale\")") != std::string::npos);
    LOGOS_ASSERT_TRUE(prep.find("refuse(\"recipient_not_admitted\")") != std::string::npos);
    LOGOS_ASSERT_TRUE(prep.find("createWalletDeshieldingTransfer(") != std::string::npos);
    LOGOS_ASSERT_TRUE(prep.find("isTrustedApprovalCaller") != std::string::npos);

    // Admission is the read-only public-state existence check in the zone.
    const std::size_t adm = kModuleSource.find("bool FieldWalletModule::deshieldingRecipientAdmitted(");
    LOGOS_ASSERT_TRUE(adm != std::string::npos);
    const std::string admission = kModuleSource.substr(adm, 1400);
    LOGOS_ASSERT_TRUE(admission.find("get_account_public(") != std::string::npos);
    LOGOS_ASSERT_TRUE(admission.find("classifyPublicAccountQuery(") != std::string::npos);
    LOGOS_ASSERT_TRUE(admission.find("field::AccountReadiness::Ready") != std::string::npos);
    LOGOS_ASSERT_TRUE(admission.find("zone_before.empty()") != std::string::npos);

    // Inventory check is route-aware (private -> public for deshielding).
    const std::size_t inv = kModuleSource.find("bool FieldWalletModule::privateTransferStateCurrent(");
    const std::string inventory = kModuleSource.substr(inv, 1800);
    LOGOS_ASSERT_TRUE(inventory.find("isValidWalletPrivateSourceRequest(request)") != std::string::npos);
    LOGOS_ASSERT_TRUE(inventory.find("? field::AccountKind::Public : field::AccountKind::Private") !=
                      std::string::npos);
    LOGOS_ASSERT_TRUE(inventory.find("destination->account_kind == expected_destination") !=
                      std::string::npos);

    // Review: route gate, state, sync, admission, private sender-paid preview.
    const std::string reviewBody = functionBody("std::string FieldWalletModule::wallet_review_transfer_with_tip(");
    LOGOS_ASSERT_TRUE(reviewBody.find("field::isValidWalletDeshieldingRequest(*request)") != std::string::npos);
    LOGOS_ASSERT_TRUE(reviewBody.find("deshielding && !deshieldingRecipientAdmitted(*request)") !=
                      std::string::npos);
    LOGOS_ASSERT_TRUE(reviewBody.find("params[\"payer_is_public\"] = false;") != std::string::npos);

    // Execution: wallet validity, admission before the barrier and again
    // after the final dry run, private balance, hash-preserving discrepancy.
    const std::string exec = functionBody(
        "std::string FieldWalletModule::approval_execute_transaction_impl(");
    LOGOS_ASSERT_TRUE(exec.find("!field::isValidWalletDeshieldingRequest(*request) &&") != std::string::npos);
    LOGOS_ASSERT_EQ(countOf(exec, "deshielding && !deshieldingRecipientAdmitted(*request)"), std::size_t(2));
    const std::size_t barrier = exec.find("transaction_state_.beginExecution(request_id)");
    LOGOS_ASSERT_TRUE(exec.find("deshielding && !deshieldingRecipientAdmitted(*request)") < barrier);
    LOGOS_ASSERT_TRUE(exec.find("fee_error = \"recipient_not_admitted\";") > barrier);
    LOGOS_ASSERT_TRUE(exec.find("const bool private_transfer = deshielding ||") != std::string::npos);
    LOGOS_ASSERT_TRUE(exec.find("get_balance(request->account_id, !private_transfer, &balance_error)") !=
                      std::string::npos);
    LOGOS_ASSERT_TRUE(exec.find("if (fee_check != field::FeeCheck::Match && private_transfer) {") !=
                      std::string::npos);
    LOGOS_ASSERT_EQ(countOf(exec, "testnetGate()"), std::size_t(3));

    // Capability is route-specific in wallet status.
    LOGOS_ASSERT_TRUE(kModuleSource.find("{\"deshieldingSubmissionEnabled\",") != std::string::npos);
}

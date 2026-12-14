#include <logos_test.h>

#include "execution_eligibility.h"
#include "fee_review.h"
#include "public_fee_safety.h"
#include "restore_guard.h"
#include "transaction_status_view.h"
#include "transaction_request_persistence.h"
#include "transaction_state.h"

#include <filesystem>
#include <optional>
#include <string>

#include <nlohmann/json.hpp>

// T30-B: wallet-owned owned-private -> owned-private transfers.

namespace {

using field::FeeReview;
using field::SigningSource;
using field::TransactionRequest;
using field::TransactionRequestKind;
using field::TransactionState;
using nlohmann::json;

const std::string kSender(64, 'a');
const std::string kRecipient(64, 'b');
const char* kWallet = "/wallet/a/storage.json";
const char* kAmount = "e8030000000000000000000000000000";   // 1000

TransactionRequest privateRequest()
{
    TransactionRequest r;
    r.id = 1;
    r.origin = field::TransactionOrigin::Wallet;
    r.kind = TransactionRequestKind::PrivateToOwnedPrivateNativeTransfer;
    r.account_kind = field::AccountKind::Private;
    r.signing_source = SigningSource::Software;
    r.wallet_storage_path = kWallet;
    r.account_id = kSender;
    r.destination_account_id = kRecipient;
    r.amount_le16_hex = kAmount;
    return r;
}

// A private dry run as LEZ Core reports it (lez_core_ffi_marshalling.cpp):
// public-only report fields are zero, the reserve is in the fee.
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
    const auto parsed = field::parseFeeReview(payload);
    return *parsed.review;
}

const field::FeeSafetyPolicy policy() { return field::executionFeeSafetyPolicy(
    TransactionRequestKind::PrivateToOwnedPrivateNativeTransfer); }

std::filesystem::path freshDir(const std::string& name)
{
    const auto dir = std::filesystem::temp_directory_path() / name;
    std::error_code ec;
    std::filesystem::remove_all(dir, ec);
    std::filesystem::create_directories(dir, ec);
    return dir;
}

const std::string kModuleSource =
#include "fw_module_source.inc"
    ;

} // namespace

LOGOS_TEST(private_route_is_eligible_only_for_owned_wallet_software_requests)
{
    LOGOS_ASSERT_TRUE(field::supportedExecutionRoute(
        TransactionRequestKind::PrivateToOwnedPrivateNativeTransfer));
    // Deshielding (T30-C) is a separate route with its own validation.
    LOGOS_ASSERT_TRUE(field::supportedExecutionRoute(
        TransactionRequestKind::PrivateToPublicNativeTransfer));
    const auto wallet = field::TransactionOrigin::Wallet;
    LOGOS_ASSERT_TRUE(field::executionEligibilityError(privateRequest(), wallet, false) == nullptr);

    auto r = privateRequest();
    r.account_kind = field::AccountKind::Public;          // not a private sender
    LOGOS_ASSERT_EQ(std::string(field::executionEligibilityError(r, wallet, false)),
                    std::string("wallet_request_invalid"));
    r = privateRequest();
    r.destination_account_id = kSender;                     // self transfer
    LOGOS_ASSERT_EQ(std::string(field::executionEligibilityError(r, wallet, false)),
                    std::string("wallet_request_invalid"));
    r = privateRequest();
    r.signing_source = SigningSource::Keycard;
    LOGOS_ASSERT_EQ(std::string(field::executionEligibilityError(r, wallet, false)),
                    std::string("keycard_execution_unsupported"));
    r = privateRequest();
    r.origin = field::TransactionOrigin::Provider;
    LOGOS_ASSERT_EQ(std::string(field::executionEligibilityError(r, wallet, false)),
                    std::string("provider_execution_unsupported"));
    r = privateRequest();
    r.kind = TransactionRequestKind::PrivateToPublicNativeTransfer;   // T30-C deshielding
    LOGOS_ASSERT_FALSE(field::isValidWalletPrivateTransferRequest(r));
    LOGOS_ASSERT_TRUE(field::isValidWalletDeshieldingRequest(r));
    r = privateRequest();
    r.wallet_storage_path.clear();
    LOGOS_ASSERT_FALSE(field::isValidWalletPrivateTransferRequest(r));
}

LOGOS_TEST(private_requests_persist_and_reuse_pending_like_shielding)
{
    field::TransactionRequestStore store;
    const auto id = store.createWalletPrivateTransfer(kSender, kRecipient, kAmount, kWallet);
    LOGOS_ASSERT_TRUE(id.has_value());
    LOGOS_ASSERT_FALSE(store.createWalletPrivateTransfer(kSender, kSender, kAmount, kWallet).has_value());
    LOGOS_ASSERT_FALSE(store.createWalletPrivateTransfer(
        kSender, kRecipient, std::string(32, '0'), kWallet).has_value());

    const auto loaded = field::transactionStoreFromJsonString(
        field::transactionStoreToJsonString(store));
    LOGOS_ASSERT_TRUE(loaded.has_value());
    const auto restored = loaded->find(*id);
    LOGOS_ASSERT_TRUE(restored.has_value());
    LOGOS_ASSERT_TRUE(field::isValidWalletPrivateTransferRequest(*restored));
    LOGOS_ASSERT_TRUE(restored->account_kind == field::AccountKind::Private);
}

LOGOS_TEST(private_duplicates_are_blocked_while_one_is_unresolved)
{
    const auto dir = freshDir("fw_private_transfer_equivalent");
    TransactionState state;
    state.initialize(dir);
    const auto a = state.createWalletPrivateTransfer(kSender, kRecipient, kAmount, kWallet);
    LOGOS_ASSERT_TRUE(a.has_value());
    LOGOS_ASSERT_TRUE(state.createWalletPrivateTransfer(kSender, kRecipient, kAmount, kWallet) == a);
    LOGOS_ASSERT_TRUE(state.beginExecution(*a));
    std::optional<std::uint64_t> equivalent;
    LOGOS_ASSERT_FALSE(state.createWalletPrivateTransfer(
        kSender, kRecipient, kAmount, kWallet, &equivalent).has_value());
    LOGOS_ASSERT_TRUE(equivalent == a);
    LOGOS_ASSERT_TRUE(state.markIndeterminate(*a, "lost"));
    equivalent.reset();
    LOGOS_ASSERT_FALSE(state.createWalletPrivateTransfer(
        kSender, kRecipient, kAmount, kWallet, &equivalent).has_value());
    LOGOS_ASSERT_TRUE(equivalent == a);
    std::error_code ec;
    std::filesystem::remove_all(dir, ec);
}

LOGOS_TEST(private_fee_review_accepts_only_sender_paid_zero_tip_unrefunded_fees)
{
    const auto r = privateRequest();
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
    LOGOS_ASSERT_EQ(code(privateDryRun("5000", "100", *field::detail::base58AccountId(kRecipient))),
                    std::string("fee_refund_unsupported"));
    LOGOS_ASSERT_EQ(code(privateDryRun("5000", "100", nullptr, "0", "4000",
                                       *field::detail::base58AccountId(kRecipient))),
                    std::string("fee_payer_mismatch"));
    LOGOS_ASSERT_EQ(code(privateDryRun("3000", "100", nullptr, "0", "4000")),
                    std::string("fee_reserve_inconsistent"));   // reserve below head fee
    // A public fee never passes for the private route, and vice versa.
    const std::string publicFee = json{{"success", true}, {"tx_hash", ""}, {"error", ""},
        {"is_dry_run", true},
        {"dry_run", json::parse(privateDryRun())["dry_run"]},
        {"fee", {{"kind", "public"}, {"payer", *field::detail::base58AccountId(kSender)},
                 {"gas_limit", "1000"}, {"tip", "0"}, {"max_fee", "5000"}}}}.dump();
    LOGOS_ASSERT_EQ(code(publicFee), std::string("fee_kind_unsupported"));
    auto pub = r;
    pub.kind = TransactionRequestKind::PublicNativeTransfer;
    pub.account_kind = field::AccountKind::Public;
    LOGOS_ASSERT_EQ(std::string(field::previewFeeSafetyError(pub, review(privateDryRun()), "0")),
                    std::string("fee_kind_unsupported"));
    // No reserve limit: a large reviewed reserve is the user's decision.
    LOGOS_ASSERT_TRUE(field::reviewedFeeSafetyError(
                          r, review(privateDryRun("10000001", "100", nullptr, "0", "4000")), policy()) == nullptr);
    // An unsupported route fails closed.
    LOGOS_ASSERT_EQ(std::string(field::reviewedFeeSafetyError(r, review(privateDryRun()), {})),
                    std::string("fee_route_unsupported"));
}

LOGOS_TEST(private_final_check_refuses_stale_repriced_and_unfunded_transfers)
{
    const auto r = privateRequest();
    const FeeReview reviewed = review(privateDryRun("5000", "100"));
    const auto check = [&](const std::string& fresh, const std::string& balance) {
        const char* e = field::publicFeeSafetyError(r, reviewed, review(fresh), balance, policy());
        return e ? std::string(e) : std::string();
    };
    // amount 1000 + reserve 5000 = 6000.
    LOGOS_ASSERT_EQ(check(privateDryRun("5000", "101"), "6000"), std::string());
    LOGOS_ASSERT_EQ(check(privateDryRun("4800", "101"), "6000"), std::string());   // lower reserve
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
    LOGOS_ASSERT_EQ(check(privateDryRun("5000", "101", nullptr, "1"), "100000"),
                    std::string("fee_review_changed"));
    LOGOS_ASSERT_EQ(check(privateDryRun("5000", "101"), "not-a-number"),
                    std::string("balance_unavailable"));

    // The final dry run itself: a higher reserve is a changed fee, never sent.
    const auto refresh = field::classifyRefreshOutcome(true, privateDryRun("5001", "101"), reviewed);
    LOGOS_ASSERT_TRUE(refresh.outcome == field::RefreshOutcome::NotSent);
    LOGOS_ASSERT_EQ(refresh.code, std::string("fee_review_changed"));
}

LOGOS_TEST(private_submission_pins_the_reviewed_private_fee_and_flags_ambiguity)
{
    const FeeReview reviewed = review(privateDryRun());
    const auto params = json::parse(field::pinnedFeeParamsJson(
        reviewed, field::transferRouteFor(TransactionRequestKind::PrivateToOwnedPrivateNativeTransfer)));
    LOGOS_ASSERT_EQ(params["payer"].get<std::string>(), *field::detail::base58AccountId(kSender));
    LOGOS_ASSERT_TRUE(params["payer_is_public"] == false);
    LOGOS_ASSERT_EQ(params["tip"].get<std::string>(), std::string("0"));
    LOGOS_ASSERT_TRUE(!params.contains("max_fee") && !params.contains("gas_limit"));
    LOGOS_ASSERT_TRUE(!params.contains("refund_to"));

    // A transport failure or ambiguous reply is indeterminate, never retried.
    LOGOS_ASSERT_TRUE(field::classifyExecutionOutcome(false, "").outcome ==
                      field::ExecutionOutcome::Indeterminate);
    LOGOS_ASSERT_TRUE(field::classifyExecutionOutcome(
                          true, json{{"success", false}, {"tx_hash", ""},
                                     {"error", "transfer_private_owned: wallet FFI error 8"},
                                     {"is_dry_run", false}, {"dry_run", nullptr},
                                     {"fee", nullptr}}.dump()).outcome ==
                      field::ExecutionOutcome::Indeterminate);
    // A submitted private fee above the review is flagged.
    const auto higher = json::parse(privateDryRun("6000"))["fee"];
    LOGOS_ASSERT_TRUE(field::checkSubmittedFee(reviewed, higher) != field::FeeCheck::Match);
    LOGOS_ASSERT_TRUE(field::checkSubmittedFee(reviewed, json::parse(privateDryRun())["fee"]) ==
                      field::FeeCheck::Match);
}

LOGOS_TEST(private_route_is_wired_through_preview_execution_and_ownership_checks)
{
    const std::size_t run = kModuleSource.find("std::string runEligibleTransfer(");
    const std::string eligible = kModuleSource.substr(run, 3000);
    LOGOS_ASSERT_TRUE(eligible.find("isValidWalletPrivateTransferRequest(request)") != std::string::npos);
    LOGOS_ASSERT_TRUE(eligible.find("dry_run ? 0 : kPrivateTransferProofTimeoutMs") != std::string::npos);

    const std::size_t prep = kModuleSource.find(
        "std::string FieldWalletModule::wallet_prepare_private_transfer(");
    LOGOS_ASSERT_TRUE(prep != std::string::npos);
    const std::string body = kModuleSource.substr(prep, 4000);
    LOGOS_ASSERT_TRUE(body.find("source->account_kind != field::AccountKind::Private") != std::string::npos);
    LOGOS_ASSERT_TRUE(body.find("destination->account_kind != field::AccountKind::Private") != std::string::npos);
    LOGOS_ASSERT_TRUE(body.find("syncIncompleteRefusal") != std::string::npos);
    LOGOS_ASSERT_TRUE(body.find("createWalletPrivateTransfer(") != std::string::npos);

    // Preview pays from the sender privately; execution reads the private balance.
    LOGOS_ASSERT_TRUE(kModuleSource.find("params[\"payer_is_public\"] = false;") != std::string::npos);
    LOGOS_ASSERT_TRUE(kModuleSource.find(
        "get_balance(request->account_id, !private_transfer, &balance_error)") != std::string::npos);
    LOGOS_ASSERT_TRUE(kModuleSource.find("fee_error = \"private_accounts_unverified\";") != std::string::npos);
}

LOGOS_TEST(private_sync_prerequisite_is_the_chain_cursor_not_the_restore_marker)
{
    const int64_t lag = field::kPrivateSyncMaxLagBlocks;
    LOGOS_ASSERT_TRUE(field::privateSyncCurrent(true, 100, true, 100, lag));
    LOGOS_ASSERT_TRUE(field::privateSyncCurrent(true, 100, true, 98, lag));
    LOGOS_ASSERT_FALSE(field::privateSyncCurrent(true, 100, true, 97, lag));   // behind
    LOGOS_ASSERT_FALSE(field::privateSyncCurrent(true, 100, true, 0, lag));    // never synced
    LOGOS_ASSERT_FALSE(field::privateSyncCurrent(true, 100, true, 101, lag));  // ahead of tip
    LOGOS_ASSERT_FALSE(field::privateSyncCurrent(false, 100, true, 100, lag)); // no tip
    LOGOS_ASSERT_FALSE(field::privateSyncCurrent(true, 0, true, 0, lag));      // unreachable chain
    LOGOS_ASSERT_FALSE(field::privateSyncCurrent(true, 100, false, 100, lag)); // no cursor
    LOGOS_ASSERT_FALSE(field::privateSyncCurrent(true, 100, true, -1, lag));

    // The check reads LEZ Core's tip and cursor, and runs at review, before
    // the execution barrier and again after the final dry run.
    const std::size_t helper = kModuleSource.find("bool FieldWalletModule::privateStateSynced()");
    LOGOS_ASSERT_TRUE(helper != std::string::npos);
    const std::string body = kModuleSource.substr(helper, 900);
    LOGOS_ASSERT_TRUE(body.find("get_current_block_height(") != std::string::npos);
    LOGOS_ASSERT_TRUE(body.find("get_last_synced_block(") != std::string::npos);
    LOGOS_ASSERT_TRUE(body.find("sync_to_block(") == std::string::npos);  // read only
    std::size_t count = 0;
    for (std::size_t at = kModuleSource.find("private_transfer && !privateStateSynced()");
         at != std::string::npos;
         at = kModuleSource.find("private_transfer && !privateStateSynced()", at + 1))
        ++count;
    LOGOS_ASSERT_EQ(count, std::size_t(3));
    LOGOS_ASSERT_TRUE(kModuleSource.find("fee_error = \"private_sync_stale\";") != std::string::npos);
}

LOGOS_TEST(private_fee_discrepancy_keeps_the_hash_and_is_tracked_apart_from_status)
{
    const auto dir = freshDir("fw_private_discrepancy");
    TransactionState state;
    state.initialize(dir);
    const auto created = state.createWalletPrivateTransfer(kSender, kRecipient, kAmount, kWallet);
    LOGOS_ASSERT_TRUE(created.has_value());
    const std::uint64_t id = *created;
    const FeeReview reviewed = review(privateDryRun());
    LOGOS_ASSERT_TRUE(state.attachFeeReview(id, kWallet, reviewed));
    LOGOS_ASSERT_TRUE(state.beginExecution(id));

    // LEZ re-priced the reserve at submission and accepted the transaction.
    const std::string hash(64, 'c');
    auto submitted = json::parse(privateDryRun("6000"));
    submitted["tx_hash"] = hash;
    submitted["is_dry_run"] = false;
    LOGOS_ASSERT_TRUE(state.markSucceeded(id, submitted.dump()));

    const auto request = state.find(id);
    LOGOS_ASSERT_TRUE(request.has_value());
    LOGOS_ASSERT_TRUE(request->status == field::TransactionRequestStatus::Succeeded);
    LOGOS_ASSERT_TRUE(field::pollableTxHash(*request) == hash);
    LOGOS_ASSERT_EQ(field::submittedFeeDiscrepancy(*request), std::string("fee_exceeds_review"));
    LOGOS_ASSERT_EQ(field::walletRequestSummary(*request)["feeDiscrepancy"].get<std::string>(),
                    std::string("fee_exceeds_review"));

    // Still blocks an equivalent transfer and is never executed again.
    std::optional<std::uint64_t> equivalent;
    LOGOS_ASSERT_FALSE(state.createWalletPrivateTransfer(
        kSender, kRecipient, kAmount, kWallet, &equivalent).has_value());
    LOGOS_ASSERT_TRUE(equivalent == id);
    LOGOS_ASSERT_FALSE(state.beginExecution(id));

    // A matching fee, and the other routes, report no discrepancy.
    auto same = *request;
    same.result = privateDryRun();
    LOGOS_ASSERT_EQ(field::submittedFeeDiscrepancy(same), std::string());
    auto pub = *request;
    pub.kind = TransactionRequestKind::PublicNativeTransfer;
    LOGOS_ASSERT_EQ(field::submittedFeeDiscrepancy(pub), std::string());

    // Wiring: only the private route takes this path; public and shielding
    // keep the indeterminate record for a fee above the review.
    const std::size_t at = kModuleSource.find("if (fee_check != field::FeeCheck::Match && private_transfer) {");
    LOGOS_ASSERT_TRUE(at != std::string::npos);
    const std::string branch = kModuleSource.substr(at, 1800);
    LOGOS_ASSERT_TRUE(branch.find("out[\"txHash\"] = outcome.tx_hash;") <
                      branch.find("transaction_state_.markSucceeded(request_id, lez_result)"));
    LOGOS_ASSERT_TRUE(branch.find("\"persistence_failed\"") != std::string::npos);
    LOGOS_ASSERT_TRUE(branch.find("out[\"feeDiscrepancy\"]") != std::string::npos);
    LOGOS_ASSERT_TRUE(kModuleSource.find("transaction_state_.markIndeterminate(request_id, lez_result);",
                                         at + branch.size() / 2) != std::string::npos);
    std::error_code ec;
    std::filesystem::remove_all(dir, ec);
}

LOGOS_TEST(private_reserve_is_never_pinned_as_a_maximum)
{
    // Nothing pins the reserve into the submission: upstream takes no
    // maximum for a private fee and re-prices the reserve when it submits.
    const auto params = json::parse(field::pinnedFeeParamsJson(
        review(privateDryRun()),
        field::transferRouteFor(TransactionRequestKind::PrivateToOwnedPrivateNativeTransfer)));
    LOGOS_ASSERT_TRUE(!params.contains("max_fee") && !params.contains("reserve"));
}

LOGOS_TEST(private_execution_inventory_matches_route)
{
    using field::AccountKind;
    const auto r = privateRequest();
    const auto error = [&](std::optional<AccountKind> source,
                           std::optional<AccountKind> recipient) {
        const char* e = field::softwareExecutionAccountKindError(
            r, source, recipient);
        return e ? std::string(e) : std::string();
    };

    LOGOS_ASSERT_TRUE(error(AccountKind::Private, AccountKind::Private).empty());
    LOGOS_ASSERT_EQ(error(AccountKind::Public, AccountKind::Private),
                    std::string("account_kind_mismatch"));
    LOGOS_ASSERT_EQ(error(std::nullopt, AccountKind::Private),
                    std::string("account_kind_mismatch"));
    LOGOS_ASSERT_EQ(error(AccountKind::Private, AccountKind::Public),
                    std::string("recipient_route_mismatch"));
    LOGOS_ASSERT_EQ(error(AccountKind::Private, std::nullopt),
                    std::string("recipient_route_mismatch"));

    auto invalid = r;
    invalid.account_kind = AccountKind::Public;
    LOGOS_ASSERT_TRUE(field::softwareExecutionAccountKindError(
        invalid, AccountKind::Public, AccountKind::Private) != nullptr);

    invalid = r;
    invalid.origin = field::TransactionOrigin::Provider;
    LOGOS_ASSERT_TRUE(field::softwareExecutionAccountKindError(
        invalid, AccountKind::Private, AccountKind::Private) != nullptr);

    auto public_request = r;
    public_request.account_kind = AccountKind::Public;
    public_request.kind = TransactionRequestKind::PublicNativeTransfer;
    LOGOS_ASSERT_TRUE(field::softwareExecutionAccountKindError(
        public_request, AccountKind::Public, std::nullopt) == nullptr);
    LOGOS_ASSERT_TRUE(field::softwareExecutionAccountKindError(
        public_request, AccountKind::Private, std::nullopt) != nullptr);

    public_request.kind =
        TransactionRequestKind::PublicToOwnedPrivateNativeTransfer;
    LOGOS_ASSERT_TRUE(field::softwareExecutionAccountKindError(
        public_request, AccountKind::Public, AccountKind::Private) == nullptr);

    LOGOS_ASSERT_TRUE(kModuleSource.find(
        "field::softwareExecutionAccountKindError(") != std::string::npos);
}

#include <logos_test.h>

#include "execution_eligibility.h"
#include "public_fee_safety.h"
#include "restore_guard.h"
#include "transaction_request_persistence.h"
#include "transaction_state.h"

#include <filesystem>
#include <optional>
#include <string>

// Wallet-owned private-source routes: owned private -> owned private
// (transfer_private_owned) and deshielding, owned private -> owned public
// (transfer_deshielded). The sender pays a private fee inside the proof.

namespace {

using field::AccountKind;
using field::FeeKind;
using field::FeeReview;
using field::SigningSource;
using field::TransactionOrigin;
using field::TransactionRequest;
using field::TransactionRequestKind;
using field::TransactionRequestStatus;
using field::TransactionState;

const std::string kModuleSource =
#include "fw_module_source.inc"
    ;

const std::string kSender(64, 'a');
// LEZ Core bytes32ToBase58 of 32 bytes 0xaa (as in test_public_fee_safety).
const std::string kSenderBase58 = "CVDFLCAjXhVWiPXH9nTCTpCgVzmDVoiPzNJYuccr1dqB";
const std::string kRecipient(64, 'b');
const char* kWallet = "/wallet/a/storage.json";
const char* kAmount = "e8030000000000000000000000000000";   // 1000

TransactionRequest privateRequest(TransactionRequestKind kind =
                                      TransactionRequestKind::PrivateToOwnedPrivateNativeTransfer)
{
    TransactionRequest r;
    r.id = 1;
    r.origin = TransactionOrigin::Wallet;
    r.kind = kind;
    r.account_kind = AccountKind::Private;
    r.signing_source = SigningSource::Software;
    r.wallet_storage_path = kWallet;
    r.account_id = kSender;
    r.destination_account_id = kRecipient;
    r.amount_le16_hex = kAmount;
    return r;
}

FeeReview privateReview(const std::string& reserve = "5000",
                        const std::string& height = "100",
                        const std::string& at_head = "4000")
{
    FeeReview v;
    v.fee.kind = FeeKind::Private;
    v.fee.payer = kSenderBase58;
    v.fee.tip = "0";
    v.fee.reserve = reserve;
    v.report.fee_state_height = height;
    v.report.fee_at_head = at_head;
    v.report.reserve_at_head = "0";
    v.report.headroom_blocks = "4";
    v.report.headroom_reserve = reserve;
    v.report.cycles = "1000";
    v.report.wire_bytes = "4096";
    return v;
}

std::string err(const char* code) { return code ? code : ""; }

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

std::string between(const std::string& from, const std::string& to)
{
    const auto a = kModuleSource.find(from);
    if (a == std::string::npos)
        return {};
    const auto b = kModuleSource.find(to, a + from.size());
    return kModuleSource.substr(a, b == std::string::npos ? std::string::npos : b - a);
}

std::string functionBody(const std::string& signature)
{
    const auto start = kModuleSource.find(signature);
    if (start == std::string::npos)
        return {};
    const auto end = kModuleSource.find("\n}\n", start);
    return kModuleSource.substr(start, end - start);
}

} // namespace

LOGOS_TEST(private_source_requests_are_wallet_owned_private_and_software_signed)
{
    for (const auto kind : {TransactionRequestKind::PrivateToOwnedPrivateNativeTransfer,
                            TransactionRequestKind::PrivateToPublicNativeTransfer}) {
        const auto r = privateRequest(kind);
        LOGOS_ASSERT_TRUE(field::isValidWalletPrivateSourceRequest(r));

        auto pub = r;   pub.account_kind = AccountKind::Public;
        auto key = r;   key.signing_source = SigningSource::Keycard;
        auto unscoped = r; unscoped.wallet_storage_path.clear();
        auto self = r;  self.destination_account_id = kSender;
        auto zero = r;  zero.amount_le16_hex = std::string(32, '0');
        auto prov = r;  prov.origin = TransactionOrigin::Provider;
        auto caller = r; caller.caller_key = "module:app";
        for (const auto& bad : {pub, key, unscoped, self, zero, prov, caller})
            LOGOS_ASSERT_FALSE(field::isValidWalletPrivateSourceRequest(bad));
    }
    // Shielding and public sends are not private-source routes.
    auto shield = privateRequest(TransactionRequestKind::PublicToOwnedPrivateNativeTransfer);
    shield.account_kind = AccountKind::Public;
    LOGOS_ASSERT_FALSE(field::isValidWalletPrivateSourceRequest(shield));
}

LOGOS_TEST(private_source_requests_persist_reuse_and_block_equivalents)
{
    const auto dir = freshDir("fw_private_source_state");
    {
        TransactionState state;
        state.initialize(dir);
        std::optional<std::uint64_t> equivalent;

        const auto p = state.createWalletPrivateTransfer(kSender, kRecipient, kAmount, kWallet);
        const auto d = state.createWalletDeshieldingTransfer(kSender, kRecipient, kAmount, kWallet);
        LOGOS_ASSERT_TRUE(p.has_value());
        LOGOS_ASSERT_TRUE(d.has_value());
        LOGOS_ASSERT_TRUE(*p != *d);   // different routes, different requests
        // An identical pending request is reused, never duplicated.
        LOGOS_ASSERT_TRUE(state.createWalletPrivateTransfer(kSender, kRecipient, kAmount, kWallet) == p);
        LOGOS_ASSERT_TRUE(state.createWalletDeshieldingTransfer(kSender, kRecipient, kAmount, kWallet) == d);
        // Invalid shapes are refused.
        LOGOS_ASSERT_FALSE(state.createWalletPrivateTransfer(kSender, kSender, kAmount, kWallet).has_value());
        LOGOS_ASSERT_FALSE(state.createWalletDeshieldingTransfer(kSender, kRecipient, kAmount, "").has_value());

        // Once one may have been broadcast, an equivalent one is blocked.
        LOGOS_ASSERT_TRUE(state.beginExecution(*p));
        LOGOS_ASSERT_TRUE(state.markIndeterminate(*p, "lost"));
        LOGOS_ASSERT_FALSE(state.createWalletPrivateTransfer(
            kSender, kRecipient, kAmount, kWallet, &equivalent).has_value());
        LOGOS_ASSERT_TRUE(equivalent == p);
    }
    {
        // Both survive a restart with their route and private sender.
        TransactionState reopened;
        reopened.initialize(dir);
        int found = 0;
        for (const auto& r : reopened.all()) {
            LOGOS_ASSERT_TRUE(field::isValidWalletPrivateSourceRequest(r));
            LOGOS_ASSERT_TRUE(r.account_kind == AccountKind::Private);
            ++found;
        }
        LOGOS_ASSERT_EQ(found, 2);
    }
    cleanup(dir);
}

LOGOS_TEST(private_fee_review_is_sender_paid_zero_tip_and_unrefunded)
{
    const auto r = privateRequest();
    const auto policy = field::executionFeeSafetyPolicy(r.kind);
    LOGOS_ASSERT_EQ(err(field::previewFeeSafetyError(r, privateReview())), std::string());
    LOGOS_ASSERT_EQ(err(field::reviewedFeeSafetyError(r, privateReview(), policy)), std::string());

    auto public_kind = privateReview();   public_kind.fee.kind = FeeKind::Public;
    auto tipped = privateReview();        tipped.fee.tip = "1";
    auto refunded = privateReview();      refunded.fee.refund_to = kSenderBase58;
    auto other_payer = privateReview();   other_payer.fee.payer = "111";
    auto no_height = privateReview();     no_height.report.fee_state_height.clear();
    auto under_head = privateReview("3000");   // reserve below the fee at head
    auto zero_reserve = privateReview("0", "100", "0");
    LOGOS_ASSERT_EQ(err(field::previewFeeSafetyError(r, public_kind)), std::string("fee_kind_unsupported"));
    LOGOS_ASSERT_EQ(err(field::previewFeeSafetyError(r, tipped)), std::string("fee_tip_unsupported"));
    LOGOS_ASSERT_EQ(err(field::previewFeeSafetyError(r, refunded)), std::string("fee_refund_unsupported"));
    LOGOS_ASSERT_EQ(err(field::previewFeeSafetyError(r, other_payer)), std::string("fee_payer_mismatch"));
    LOGOS_ASSERT_EQ(err(field::previewFeeSafetyError(r, no_height)), std::string("fee_state_height_unavailable"));
    LOGOS_ASSERT_EQ(err(field::previewFeeSafetyError(r, under_head)), std::string("fee_reserve_inconsistent"));
    LOGOS_ASSERT_EQ(err(field::previewFeeSafetyError(r, zero_reserve)), std::string("fee_reserve_inconsistent"));

    // A private review has no max_fee, and none is required of it.
    LOGOS_ASSERT_TRUE(privateReview().fee.max_fee.empty());
    // An unknown route's policy is not approved.
    LOGOS_ASSERT_EQ(err(field::reviewedFeeSafetyError(r, privateReview(), {})),
                    std::string("fee_policy_unapproved"));
}

LOGOS_TEST(private_final_check_has_no_field_ceiling_but_binds_the_review)
{
    const auto r = privateRequest();   // amount 1000
    const auto policy = field::executionFeeSafetyPolicy(r.kind);
    const auto check = [&](const FeeReview& reviewed, const FeeReview& fresh,
                           const std::string& balance) {
        return err(field::publicFeeSafetyError(r, reviewed, fresh, balance, policy));
    };
    const auto reviewed = privateReview("5000", "100");

    // Any reserve the user approved is acceptable; Field adds no ceiling.
    const auto large = privateReview("900000000000", "100", "800000000000");
    LOGOS_ASSERT_EQ(check(large, large, "900000001000"), std::string());

    LOGOS_ASSERT_EQ(check(reviewed, privateReview("5000", "101"), "6000"), std::string());
    LOGOS_ASSERT_EQ(check(reviewed, privateReview("4500", "101"), "6000"), std::string("fee_review_changed"));
    // The final dry run must match the reserve in either direction.
    LOGOS_ASSERT_EQ(check(reviewed, privateReview("5001", "101"), "9000"), std::string("fee_review_changed"));
    // A fee state older than the review's cannot confirm it.
    LOGOS_ASSERT_EQ(check(reviewed, privateReview("5000", "99"), "9000"), std::string("fee_state_regressed"));
    // Amount + final reserve must fit the private balance.
    LOGOS_ASSERT_EQ(check(reviewed, privateReview("5000", "101"), "5999"),
                    std::string("insufficient_balance_for_fee"));
    LOGOS_ASSERT_EQ(check(reviewed, privateReview("5000", "101"), ""), std::string("balance_unavailable"));
    // The fee's terms may not change between review and submission.
    auto tipped = privateReview("5000", "101");   tipped.fee.tip = "1";
    auto refund = privateReview("5000", "101");   refund.fee.refund_to = kSenderBase58;
    auto as_public = privateReview("5000", "101"); as_public.fee.kind = FeeKind::Public;
    auto payer = privateReview("5000", "101");    payer.fee.payer = "111";
    LOGOS_ASSERT_EQ(check(reviewed, tipped, "9000"), std::string("fee_review_changed"));
    LOGOS_ASSERT_EQ(check(reviewed, refund, "9000"), std::string("fee_review_changed"));
    LOGOS_ASSERT_EQ(check(reviewed, as_public, "9000"), std::string("fee_review_changed"));
    LOGOS_ASSERT_EQ(check(reviewed, payer, "9000"), std::string("fee_payer_mismatch"));

    // Deshielding is priced the same way.
    const auto d = privateRequest(TransactionRequestKind::PrivateToPublicNativeTransfer);
    LOGOS_ASSERT_EQ(err(field::publicFeeSafetyError(
                        d, reviewed, privateReview("5000", "101"), "6000",
                        field::executionFeeSafetyPolicy(d.kind))),
                    std::string());
}

LOGOS_TEST(private_reserve_is_pinned_as_headroom_never_as_a_maximum)
{
    const auto params = nlohmann::json::parse(field::pinnedFeeParamsJson(
        privateReview(), field::transferRouteFor(privateRequest().kind)));
    LOGOS_ASSERT_TRUE(params.is_object());
    LOGOS_ASSERT_FALSE(params.contains("max_fee"));
    LOGOS_ASSERT_EQ(params["tip"].get<std::string>(), std::string("0"));
    // The review shown to the user marks a private reserve as not a maximum.
    const std::string review = functionBody("std::string FieldWalletModule::wallet_review_transfer_with_buffer(");
    LOGOS_ASSERT_TRUE(review.find(
        "shown[\"chargeIsMaximum\"] = review.fee.kind == field::FeeKind::Public;") != std::string::npos);
}

LOGOS_TEST(private_sync_requirement_reads_the_chain_cursor)
{
    const auto lag = field::kPrivateSyncMaxLagBlocks;
    LOGOS_ASSERT_TRUE(field::privateSyncCurrent(true, 100, true, 100, lag));
    LOGOS_ASSERT_TRUE(field::privateSyncCurrent(true, 100, true, 98, lag));
    LOGOS_ASSERT_FALSE(field::privateSyncCurrent(true, 100, true, 97, lag));
    LOGOS_ASSERT_FALSE(field::privateSyncCurrent(true, 100, true, 101, lag));
    LOGOS_ASSERT_FALSE(field::privateSyncCurrent(false, 100, true, 100, lag));
    LOGOS_ASSERT_FALSE(field::privateSyncCurrent(true, 100, false, 100, lag));
    LOGOS_ASSERT_FALSE(field::privateSyncCurrent(true, 0, true, 0, lag));
}

LOGOS_TEST(receive_link_capture_requires_the_initialization_block_even_within_freshness_window)
{
    LOGOS_ASSERT_TRUE(field::privateSyncCurrent(true, 100, true, 98, field::kPrivateSyncMaxLagBlocks));
    LOGOS_ASSERT_FALSE(field::receiveLinkPrivateSyncCurrent(true, 100, true, 98, 99));
    LOGOS_ASSERT_TRUE(field::receiveLinkPrivateSyncCurrent(true, 100, true, 99, 99));
    LOGOS_ASSERT_TRUE(field::receiveLinkPrivateSyncCurrent(true, 100, true, 100, 99));
    LOGOS_ASSERT_FALSE(field::receiveLinkPrivateSyncCurrent(true, 100, true, 101, 99));
    LOGOS_ASSERT_FALSE(field::receiveLinkPrivateSyncCurrent(true, 100, false, 100, 99));
    LOGOS_ASSERT_FALSE(field::receiveLinkPrivateSyncCurrent(false, 100, true, 100, 99));
    LOGOS_ASSERT_FALSE(field::receiveLinkPrivateSyncCurrent(true, 100, true, 100, 101));
    LOGOS_ASSERT_FALSE(field::receiveLinkPrivateSyncCurrent(true, 100, true, -1, 0));
}

LOGOS_TEST(receive_link_payer_poll_syncs_before_capture_and_draft_rechecks_fresh_holder)
{
    const auto poll=functionBody("std::string FieldWalletModule::wallet_poll_transaction(");
    const auto lock=poll.find("field::ExclusiveOperation exclusive(transaction_state_)");
    const auto receipt=poll.find("receiveLinkReceiptWithinReview(");
    const auto sync=poll.find("ensureReceiveLinkPrivateState(wallet_scope,zone,init_block,true)");
    const auto capture=poll.find("captureReceiveLink(");
    const auto check=poll.find("receiveLinkStateCurrent(init_block)");
    const auto record=poll.find("recordReceiveLinkCapture(");
    for(const auto at:{lock,receipt,sync,capture,check,record})LOGOS_ASSERT_TRUE(at!=std::string::npos);
    LOGOS_ASSERT_TRUE(lock<receipt&&receipt<sync&&sync<capture&&capture<check&&check<record);
    const auto ensure=functionBody("const char* FieldWalletModule::ensureReceiveLinkPrivateState(");
    const auto batch=ensure.find("syncWalletToChainTipInBatches(walletRuntime(),15000,&progress,true)");
    const auto save=ensure.find("lez_core.save(&save_error,15000)");
    const auto persist=ensure.find("syncSavedWalletStorage(walletRuntime(),wallet)");
    for(const auto at:{batch,save,persist})LOGOS_ASSERT_TRUE(at!=std::string::npos);
    LOGOS_ASSERT_TRUE(batch<save&&save<persist&&persist<ensure.rfind("receiveLinkStateCurrent(minimum_block)"));
    LOGOS_ASSERT_TRUE(ensure.find("activeWalletScope()==wallet&&providerGrantZone()==zone")!=std::string::npos);
    LOGOS_ASSERT_TRUE(ensure.find("walletRuntime().lez_core.hasWalletLock()")!=std::string::npos);
    const auto prep=functionBody("std::string FieldWalletModule::wallet_prepare_token_receive_link(");
    const auto prep_sync=prep.find("ensureReceiveLinkPrivateState(scope,zone,0,false)");
    const auto holder=prep.find("privateTokenReceiveLinkSetupState(");
    const auto draft=prep.find("createProgramCallReview(q)");
    for(const auto at:{prep_sync,holder,draft})LOGOS_ASSERT_TRUE(at!=std::string::npos);
    LOGOS_ASSERT_TRUE(prep_sync<holder&&holder<draft);
}

LOGOS_TEST(private_routes_are_rechecked_before_the_barrier_and_the_submission)
{
    const std::string impl = functionBody(
        "std::string FieldWalletModule::approval_execute_transaction_impl(");
    LOGOS_ASSERT_FALSE(impl.empty());
    const auto inventory = impl.find("field::softwareExecutionAccountKindError(");
    const auto state = impl.find("if (private_transfer && !privateStateCurrent())");
    const auto synced = impl.find("if (private_transfer && !privateStateSynced())");
    const auto admitted = impl.find("if (deshielding && !deshieldingRecipientAdmitted(*request))");
    const auto barrier = impl.find("transaction_state_.beginExecution(request_id, true)");
    const auto balance = impl.find("get_balance(request->account_id, !private_transfer, &balance_error)");
    const auto recheck = impl.find("if (!fee_error && private_transfer && !privateStateSynced())");
    const auto readmit = impl.find("if (!fee_error && deshielding && !deshieldingRecipientAdmitted(*request))");
    const auto submit = impl.find("pinned_fee_params,\n        false, error);");
    for (const auto at : {inventory, state, synced, admitted, barrier, balance, recheck, readmit, submit})
        LOGOS_ASSERT_TRUE(at != std::string::npos);
    LOGOS_ASSERT_TRUE(inventory < state && state < synced && synced < admitted && admitted < barrier);
    LOGOS_ASSERT_TRUE(barrier < balance && balance < recheck && recheck < readmit && readmit < submit);

    // The review runs the same prerequisites before its barrier, and pays the
    // fee from the private sender.
    const std::string review = functionBody("std::string FieldWalletModule::wallet_review_transfer_with_buffer(");
    const auto r_state = review.find("if (private_transfer && !privateTransferStateCurrent(*request))");
    const auto r_sync = review.find("if (private_transfer && !privateStateSynced())");
    const auto r_admit = review.find("if (deshielding && !deshieldingRecipientAdmitted(*request))");
    const auto r_barrier = review.find("transaction_state_.beginExecution(request_id, true)");
    const auto r_payer = review.find("params[\"payer_is_public\"] = false;");
    for (const auto at : {r_state, r_sync, r_admit, r_barrier, r_payer})
        LOGOS_ASSERT_TRUE(at != std::string::npos);
    LOGOS_ASSERT_TRUE(r_state < r_barrier && r_sync < r_barrier && r_admit < r_barrier);

    // Preparation reads accounts from LEZ Core, requires a synchronized
    // private state and an admitted deshielding recipient.
    const std::string prep = functionBody("std::string FieldWalletModule::preparePrivateSourceTransfer(");
    LOGOS_ASSERT_TRUE(prep.find("loadOwnedAccounts(walletRuntime(), inventory_error, keycard_account_id_)") != std::string::npos);
    LOGOS_ASSERT_TRUE(prep.find("return refuse(\"private_sync_stale\");") != std::string::npos);
    LOGOS_ASSERT_TRUE(prep.find("if (deshielding && !deshieldingRecipientAdmitted(proposed))") != std::string::npos);
    LOGOS_ASSERT_TRUE(prep.find("field::isTrustedApprovalCaller(caller)") != std::string::npos);
}

LOGOS_TEST(public_send_keeps_its_unsigned_review_and_approved_maximum)
{
    // Main's Public Send stays reviewed without signing: never dry run in
    // wallet_review_transfer, executed only at the approved maximum.
    const std::string review = functionBody("std::string FieldWalletModule::wallet_review_transfer_with_buffer(");
    LOGOS_ASSERT_TRUE(review.find("\"public_review_requires_user_maximum\"") != std::string::npos);
    const auto r = privateRequest();
    const std::string approved = "5000";
    LOGOS_ASSERT_EQ(err(field::approvedMaximumBindingError(r, &approved)),
                    std::string("execution_route_unsupported"));
    LOGOS_ASSERT_EQ(err(field::approvedMaximumBindingError(r, nullptr)), std::string());
}

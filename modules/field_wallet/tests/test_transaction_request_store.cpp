#include <logos_test.h>

#include "transaction_request_store.h"
#include "approval_request_policy.h"

LOGOS_TEST(transaction_request_store_creates_public_transfer) {
    field::TransactionRequestStore store;

    const auto id =
        store.createPublicTransfer(
            "module|5:app_a|0:",
            "app_a",
            "",
            "account-a",
            "account-b",
            "01000000000000000000000000000000", field::SigningSource::Software);

    LOGOS_ASSERT_TRUE(id.has_value());

    const auto request =
        store.find(*id);

    LOGOS_ASSERT_TRUE(request.has_value());

    LOGOS_ASSERT_EQ(
        request->account_id,
        std::string("account-a"));

    LOGOS_ASSERT_EQ(
        request->destination_account_id,
        std::string("account-b"));

    LOGOS_ASSERT_TRUE(
        request->account_kind ==
        field::AccountKind::Public);
}

LOGOS_TEST(transaction_request_store_assigns_unique_ids) {
    field::TransactionRequestStore store;

    const auto first =
        store.createPublicTransfer(
            "module|5:app_a|0:",
            "app_a",
            "",
            "account-a",
            "account-b",
            "01", field::SigningSource::Software);

    const auto second =
        store.createPublicTransfer(
            "module|5:app_a|0:",
            "app_a",
            "",
            "account-a",
            "account-c",
            "02", field::SigningSource::Software);

    LOGOS_ASSERT_TRUE(first.has_value());
    LOGOS_ASSERT_TRUE(second.has_value());

    LOGOS_ASSERT_FALSE(*first == *second);
}

LOGOS_TEST(transaction_request_store_rejects_missing_fields) {
    field::TransactionRequestStore store;

    LOGOS_ASSERT_FALSE(
        store.createPublicTransfer(
            "",
            "app_a",
            "",
            "account-a",
            "account-b",
            "01", field::SigningSource::Software).has_value());

    LOGOS_ASSERT_FALSE(
        store.createPublicTransfer(
            "module|5:app_a|0:",
            "app_a",
            "",
            "",
            "account-b",
            "01", field::SigningSource::Software).has_value());

    LOGOS_ASSERT_FALSE(
        store.createPublicTransfer(
            "module|5:app_a|0:",
            "app_a",
            "",
            "account-a",
            "",
            "01", field::SigningSource::Software).has_value());
}

LOGOS_TEST(transaction_request_store_removes_request) {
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
    LOGOS_ASSERT_TRUE(store.remove(*id));
    LOGOS_ASSERT_FALSE(store.find(*id).has_value());
}

LOGOS_TEST(transaction_request_store_marks_request_succeeded) {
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
        store.markSucceeded(
            *id,
            "lez-result"));

    const auto request =
        store.find(*id);

    LOGOS_ASSERT_TRUE(request.has_value());

    LOGOS_ASSERT_TRUE(
        request->status ==
        field::TransactionRequestStatus::Succeeded);

    LOGOS_ASSERT_EQ(
        request->result,
        std::string("lez-result"));
}

LOGOS_TEST(transaction_request_store_rejects_pending_request) {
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
    LOGOS_ASSERT_TRUE(store.reject(*id));

    const auto request =
        store.find(*id);

    LOGOS_ASSERT_TRUE(request.has_value());

    LOGOS_ASSERT_TRUE(
        request->status ==
        field::TransactionRequestStatus::Rejected);
}

LOGOS_TEST(transaction_request_store_terminal_request_cannot_change_again) {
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
        store.markSucceeded(*id, "done"));

    LOGOS_ASSERT_FALSE(store.reject(*id));

    LOGOS_ASSERT_FALSE(
        store.markSucceeded(*id, "again"));
}

LOGOS_TEST(transaction_request_store_creates_private_to_public_transfer) {
    field::TransactionRequestStore store;

    const auto id =
        store.createPrivateToPublicTransfer(
            "module|5:app_a|0:",
            "app_a",
            "",
            "private-account",
            "public-account",
            "01", field::SigningSource::Software);

    LOGOS_ASSERT_TRUE(id.has_value());

    const auto request =
        store.find(*id);

    LOGOS_ASSERT_TRUE(request.has_value());

    LOGOS_ASSERT_TRUE(
        request->kind ==
        field::TransactionRequestKind::
            PrivateToPublicNativeTransfer);

    LOGOS_ASSERT_TRUE(
        request->account_kind ==
        field::AccountKind::Private);

    LOGOS_ASSERT_EQ(
        request->account_id,
        std::string("private-account"));

    LOGOS_ASSERT_EQ(
        request->destination_account_id,
        std::string("public-account"));
}

LOGOS_TEST(transaction_request_store_rejects_invalid_private_to_public_request) {
    field::TransactionRequestStore store;

    LOGOS_ASSERT_FALSE(
        store.createPrivateToPublicTransfer(
            "module|5:app_a|0:",
            "app_a",
            "",
            "",
            "public-account",
            "01", field::SigningSource::Software).has_value());

    LOGOS_ASSERT_FALSE(
        store.createPrivateToPublicTransfer(
            "module|5:app_a|0:",
            "app_a",
            "",
            "private-account",
            "",
            "01", field::SigningSource::Software).has_value());
}

LOGOS_TEST(transaction_request_store_creates_public_to_owned_private_transfer) {
    field::TransactionRequestStore store;

    const auto id =
        store.createPublicToOwnedPrivateTransfer(
            "module|5:app_a|0:",
            "app_a",
            "",
            "public-account",
            "private-account",
            "01", field::SigningSource::Software);

    LOGOS_ASSERT_TRUE(id.has_value());

    const auto request =
        store.find(*id);

    LOGOS_ASSERT_TRUE(request.has_value());

    LOGOS_ASSERT_TRUE(
        request->kind ==
        field::TransactionRequestKind::
            PublicToOwnedPrivateNativeTransfer);

    LOGOS_ASSERT_TRUE(
        request->account_kind ==
        field::AccountKind::Public);

    LOGOS_ASSERT_EQ(
        request->destination_account_id,
        std::string("private-account"));
}

LOGOS_TEST(transaction_request_store_rejects_invalid_public_to_owned_private_request) {
    field::TransactionRequestStore store;

    LOGOS_ASSERT_FALSE(
        store.createPublicToOwnedPrivateTransfer(
            "module|5:app_a|0:",
            "app_a",
            "",
            "",
            "private-account",
            "01", field::SigningSource::Software).has_value());

    LOGOS_ASSERT_FALSE(
        store.createPublicToOwnedPrivateTransfer(
            "module|5:app_a|0:",
            "app_a",
            "",
            "public-account",
            "",
            "01", field::SigningSource::Software).has_value());
}

LOGOS_TEST(transaction_request_store_execution_can_begin_only_once) {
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

    LOGOS_ASSERT_FALSE(
        store.beginExecution(*id));

    const auto request =
        store.find(*id);

    LOGOS_ASSERT_TRUE(request.has_value());

    LOGOS_ASSERT_TRUE(
        request->status ==
        field::TransactionRequestStatus::Executing);
}

LOGOS_TEST(transaction_request_store_success_requires_execution) {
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

    LOGOS_ASSERT_FALSE(
        store.markSucceeded(
            *id,
            "result"));
}

LOGOS_TEST(transaction_request_store_execution_failure_is_terminal) {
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
        store.markExecutionFailed(
            *id,
            "lez failure"));

    LOGOS_ASSERT_FALSE(
        store.beginExecution(*id));

    LOGOS_ASSERT_FALSE(
        store.markSucceeded(
            *id,
            "late success"));

    const auto request =
        store.find(*id);

    LOGOS_ASSERT_TRUE(request.has_value());

    LOGOS_ASSERT_TRUE(
        request->status ==
        field::TransactionRequestStatus::
            ExecutionFailed);
}

LOGOS_TEST(transaction_request_store_indeterminate_is_terminal) {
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
            "transport outcome unknown"));

    LOGOS_ASSERT_FALSE(
        store.beginExecution(*id));

    LOGOS_ASSERT_FALSE(
        store.markSucceeded(
            *id,
            "late result"));

    LOGOS_ASSERT_FALSE(
        store.markExecutionFailed(
            *id,
            "late failure"));

    const auto request = store.find(*id);

    LOGOS_ASSERT_TRUE(request.has_value());

    LOGOS_ASSERT_TRUE(
        request->status ==
        field::TransactionRequestStatus::
            Indeterminate);
}


LOGOS_TEST(transaction_wallet_rejects_invalid_inputs) {
    field::TransactionRequestStore store;

    const std::string sender(64, 'a');
    const std::string recipient(64, 'b');
    const std::string amount =
        "01000000000000000000000000000000";

    const auto signer = field::SigningSource::Software;

    LOGOS_ASSERT_FALSE(
        store.createWalletPublicTransfer(
            "not-an-account",
            recipient,
            amount,
            signer).has_value());

    LOGOS_ASSERT_FALSE(
        store.createWalletPublicTransfer(
            sender,
            "invalid-recipient",
            amount,
            signer).has_value());

    LOGOS_ASSERT_FALSE(
        store.createWalletPublicTransfer(
            sender,
            recipient,
            "01",
            signer).has_value());

    LOGOS_ASSERT_FALSE(
        store.createWalletPublicTransfer(
            sender,
            recipient,
            std::string(32, '0'),
            signer).has_value());

    LOGOS_ASSERT_FALSE(
        store.createWalletPublicTransfer(
            sender,
            recipient,
            std::string(31, '0') + "g",
            signer).has_value());

    LOGOS_ASSERT_FALSE(
        store.createWalletPublicTransfer(
            sender,
            recipient,
            amount,
            field::SigningSource::Unknown).has_value());

    LOGOS_ASSERT_TRUE(store.all().empty());
}

LOGOS_TEST(transaction_wallet_accepts_valid_public_transfer) {
    field::TransactionRequestStore store;

    const auto id = store.createWalletPublicTransfer(
        std::string(64, 'a'),
        std::string(64, 'b'),
        "01000000000000000000000000000000",
        field::SigningSource::Keycard);

    LOGOS_ASSERT_TRUE(id.has_value());

    const auto request = store.find(*id);

    LOGOS_ASSERT_TRUE(request.has_value());

    LOGOS_ASSERT_TRUE(
        request->origin ==
        field::TransactionOrigin::Wallet);

    LOGOS_ASSERT_TRUE(
        request->signing_source ==
        field::SigningSource::Keycard);

    LOGOS_ASSERT_TRUE(
        request->status ==
        field::TransactionRequestStatus::Pending);
}


LOGOS_TEST(wallet_execution_policy_accepts_valid_request) {
    field::TransactionRequestStore store;

    const auto id = store.createWalletPublicTransfer(
        std::string(64, 'a'),
        std::string(64, 'b'),
        "01000000000000000000000000000000",
        field::SigningSource::Software);

    LOGOS_ASSERT_TRUE(id.has_value());

    const auto request = store.find(*id);
    LOGOS_ASSERT_TRUE(request.has_value());

    LOGOS_ASSERT_TRUE(
        field::isValidWalletExecutionRequest(*request));
}

LOGOS_TEST(wallet_execution_policy_rejects_provider_origin) {
    field::TransactionRequest request;
    request.origin = field::TransactionOrigin::Provider;
    request.kind =
        field::TransactionRequestKind::PublicNativeTransfer;
    request.account_kind = field::AccountKind::Public;
    request.signing_source = field::SigningSource::Software;
    request.account_id = std::string(64, 'a');
    request.destination_account_id = std::string(64, 'b');
    request.amount_le16_hex =
        "01000000000000000000000000000000";

    LOGOS_ASSERT_FALSE(
        field::isValidWalletExecutionRequest(request));
}

LOGOS_TEST(wallet_execution_policy_rejects_invalid_identity) {
    field::TransactionRequest request;
    request.origin = field::TransactionOrigin::Wallet;
    request.kind =
        field::TransactionRequestKind::PublicNativeTransfer;
    request.account_kind = field::AccountKind::Public;
    request.signing_source = field::SigningSource::Software;
    request.account_id = std::string(64, 'a');
    request.destination_account_id = std::string(64, 'b');
    request.amount_le16_hex =
        "01000000000000000000000000000000";

    request.module_name = "some_dapp";

    LOGOS_ASSERT_FALSE(
        field::isValidWalletExecutionRequest(request));

    request.module_name.clear();
    request.caller_key = "module|8:some_dapp|0:";

    LOGOS_ASSERT_FALSE(
        field::isValidWalletExecutionRequest(request));
}

LOGOS_TEST(wallet_execution_policy_rejects_invalid_transfer) {
    field::TransactionRequest request;
    request.origin = field::TransactionOrigin::Wallet;
    request.kind =
        field::TransactionRequestKind::PublicNativeTransfer;
    request.account_kind = field::AccountKind::Public;
    request.signing_source = field::SigningSource::Keycard;
    request.account_id = std::string(64, 'a');
    request.destination_account_id = std::string(64, 'b');
    request.amount_le16_hex =
        "01000000000000000000000000000000";

    LOGOS_ASSERT_TRUE(
        field::isValidWalletExecutionRequest(request));

    request.amount_le16_hex = std::string(32, '0');

    LOGOS_ASSERT_FALSE(
        field::isValidWalletExecutionRequest(request));

    request.amount_le16_hex =
        "01000000000000000000000000000000";
    request.signing_source = field::SigningSource::Unknown;

    LOGOS_ASSERT_FALSE(
        field::isValidWalletExecutionRequest(request));
}


LOGOS_TEST(approval_policy_provider_and_wallet_origins) {
    field::TransactionRequestStore store;

    auto provider = store.createPublicTransfer(
        "module|5:app_a|0:", "app_a", "",
        std::string(64, 'a'), std::string(64, 'b'),
        "01000000000000000000000000000000",
        field::SigningSource::Software);

    auto wallet = store.createWalletPublicTransfer(
        std::string(64, 'a'), std::string(64, 'b'),
        "01000000000000000000000000000000",
        field::SigningSource::Software);

    LOGOS_ASSERT_TRUE(provider.has_value());
    LOGOS_ASSERT_TRUE(wallet.has_value());

    auto p = store.find(*provider);
    auto w = store.find(*wallet);

    LOGOS_ASSERT_TRUE(p.has_value());
    LOGOS_ASSERT_TRUE(w.has_value());

    LOGOS_ASSERT_TRUE(field::isPendingProviderApproval(*p));
    LOGOS_ASSERT_FALSE(field::isPendingProviderApproval(*w));
    LOGOS_ASSERT_FALSE(field::isProviderApprovalOrigin(*w));
}

LOGOS_TEST(approval_policy_excludes_completed_requests) {
    field::TransactionRequest request;
    request.origin = field::TransactionOrigin::Provider;
    request.status = field::TransactionRequestStatus::Pending;

    LOGOS_ASSERT_TRUE(field::isPendingProviderApproval(request));

    request.status = field::TransactionRequestStatus::Rejected;
    LOGOS_ASSERT_FALSE(field::isPendingProviderApproval(request));

    request.status = field::TransactionRequestStatus::Succeeded;
    LOGOS_ASSERT_FALSE(field::isPendingProviderApproval(request));

    request.status = field::TransactionRequestStatus::ExecutionFailed;
    LOGOS_ASSERT_FALSE(field::isPendingProviderApproval(request));
}


LOGOS_TEST(wallet_shielding_request_restores_without_execution) {
    field::TransactionRequestStore store;
    const auto id = store.createWalletShieldingTransfer(
        std::string(64, 'a'), std::string(64, 'b'),
        "e8030000000000000000000000000000", "/test/wallet");

    LOGOS_ASSERT_TRUE(id.has_value());
    const auto request = store.find(*id);
    LOGOS_ASSERT_TRUE(request.has_value());
    LOGOS_ASSERT_TRUE(field::isValidWalletShieldingRequest(*request));
    LOGOS_ASSERT_TRUE(request->origin == field::TransactionOrigin::Wallet);
    LOGOS_ASSERT_TRUE(request->kind ==
        field::TransactionRequestKind::PublicToOwnedPrivateNativeTransfer);
    LOGOS_ASSERT_TRUE(request->signing_source == field::SigningSource::Software);
    LOGOS_ASSERT_FALSE(field::isValidWalletExecutionRequest(*request));

    field::TransactionRequestStore restored;
    LOGOS_ASSERT_TRUE(restored.restore(*request));
    LOGOS_ASSERT_TRUE(restored.find(*id).has_value());
}

LOGOS_TEST(wallet_shielding_request_rejects_invalid_fields) {
    field::TransactionRequestStore store;
    const std::string sender(64, 'a');
    const std::string recipient(64, 'b');
    const std::string amount = "e8030000000000000000000000000000";

    LOGOS_ASSERT_FALSE(store.createWalletShieldingTransfer(
        sender, sender, amount, "/test/wallet").has_value());
    LOGOS_ASSERT_FALSE(store.createWalletShieldingTransfer(
        sender, recipient, std::string(32, '0'), "/test/wallet").has_value());
    LOGOS_ASSERT_FALSE(store.createWalletShieldingTransfer(
        sender, "invalid", amount, "/test/wallet").has_value());
    LOGOS_ASSERT_FALSE(store.createWalletShieldingTransfer(
        sender, recipient, amount, "").has_value());

    const auto id = store.createWalletShieldingTransfer(
        sender, recipient, amount, "/test/wallet");
    LOGOS_ASSERT_TRUE(id.has_value());
    auto request = *store.find(*id);

    request.signing_source = field::SigningSource::Keycard;
    LOGOS_ASSERT_FALSE(field::isValidWalletShieldingRequest(request));
    field::TransactionRequestStore restored;
    LOGOS_ASSERT_FALSE(restored.restore(request));

    request.signing_source = field::SigningSource::Software;
    request.account_kind = field::AccountKind::Private;
    LOGOS_ASSERT_FALSE(field::isValidWalletShieldingRequest(request));
    LOGOS_ASSERT_FALSE(restored.restore(request));
}

#include <logos_test.h>

#include "execution_eligibility.h"
#include "submission_gate.h"

namespace {

using field::AccountKind;
using field::SigningSource;
using field::TransactionOrigin;
using field::TransactionRequest;
using field::TransactionRequestKind;

TransactionRequest walletPublicTransfer()
{
    TransactionRequest r;
    r.origin = TransactionOrigin::Wallet;
    r.kind = TransactionRequestKind::PublicNativeTransfer;
    r.account_kind = AccountKind::Public;
    r.signing_source = SigningSource::Software;
    r.account_id = std::string(64, 'a');
    r.destination_account_id = std::string(64, 'b');
    r.amount_le16_hex = "e8030000000000000000000000000000";
    return r;
}

std::string refusal(const TransactionRequest& r, TransactionOrigin entry, bool keycard)
{
    const char* code = field::executionEligibilityError(r, entry, keycard);
    return code ? code : "";
}

} // namespace

LOGOS_TEST(eligibility_allows_only_wallet_software_public_to_public)
{
    const auto r = walletPublicTransfer();
    LOGOS_ASSERT_EQ(refusal(r, TransactionOrigin::Wallet, false), std::string());
    const char* error = "unset";
    const auto eligible = field::checkExecutionEligibility(
        r, TransactionOrigin::Wallet, false, &error);
    LOGOS_ASSERT_TRUE(eligible.has_value());
    LOGOS_ASSERT_TRUE(error == nullptr);
    LOGOS_ASSERT_EQ(eligible->request().account_id, r.account_id);
    LOGOS_ASSERT_TRUE(eligible->request().kind == TransactionRequestKind::PublicNativeTransfer);
}

LOGOS_TEST(eligibility_rejects_provider_execution)
{
    auto r = walletPublicTransfer();
    // Provider entry point, whatever the request says.
    LOGOS_ASSERT_EQ(refusal(r, TransactionOrigin::Provider, false),
                    std::string("provider_execution_unsupported"));
    // Provider request through the wallet entry point.
    r.origin = TransactionOrigin::Provider;
    LOGOS_ASSERT_EQ(refusal(r, TransactionOrigin::Wallet, false),
                    std::string("provider_execution_unsupported"));
    LOGOS_ASSERT_EQ(refusal(r, TransactionOrigin::Provider, false),
                    std::string("provider_execution_unsupported"));
    LOGOS_ASSERT_EQ(refusal(r, TransactionOrigin::Provider, true),
                    std::string("provider_execution_unsupported"));
}

LOGOS_TEST(eligibility_rejects_keycard_execution)
{
    auto r = walletPublicTransfer();
    // Keycard entry point with a software request.
    LOGOS_ASSERT_EQ(refusal(r, TransactionOrigin::Wallet, true),
                    std::string("keycard_execution_unsupported"));
    // Persisted Keycard authority, either entry point: no fallback signer.
    r.signing_source = SigningSource::Keycard;
    LOGOS_ASSERT_EQ(refusal(r, TransactionOrigin::Wallet, false),
                    std::string("keycard_execution_unsupported"));
    LOGOS_ASSERT_EQ(refusal(r, TransactionOrigin::Wallet, true),
                    std::string("keycard_execution_unsupported"));
}

LOGOS_TEST(eligibility_requires_persisted_software_authority)
{
    auto r = walletPublicTransfer();
    r.signing_source = SigningSource::Unknown;
    LOGOS_ASSERT_EQ(refusal(r, TransactionOrigin::Wallet, false),
                    std::string("signing_source_unsupported"));
}

LOGOS_TEST(eligibility_rejects_private_routes)
{
    // T30-B opens only wallet-owned owned-private -> owned-private (see
    // test_private_transfer.cpp); a public-shaped request of that kind is
    // still refused, and deshielding stays unsupported.
    {
        auto r = walletPublicTransfer();
        r.kind = TransactionRequestKind::PrivateToOwnedPrivateNativeTransfer;
        LOGOS_ASSERT_EQ(refusal(r, TransactionOrigin::Wallet, false),
                        std::string("wallet_request_invalid"));
    }
    for (const auto kind : {TransactionRequestKind::PrivateToPublicNativeTransfer}) {
        auto r = walletPublicTransfer();
        r.kind = kind;
        LOGOS_ASSERT_FALSE(field::supportedExecutionRoute(kind));
        LOGOS_ASSERT_EQ(refusal(r, TransactionOrigin::Wallet, false),
                        std::string("execution_route_unsupported"));
        const char* error = nullptr;
        LOGOS_ASSERT_FALSE(field::checkExecutionEligibility(
            r, TransactionOrigin::Wallet, false, &error).has_value());
    }
    // A public transfer recorded from a private account is not public-to-public.
    auto r = walletPublicTransfer();
    r.account_kind = AccountKind::Private;
    LOGOS_ASSERT_EQ(refusal(r, TransactionOrigin::Wallet, false),
                    std::string("execution_route_unsupported"));
}

LOGOS_TEST(eligibility_rejects_unknown_transaction_kinds)
{
    auto r = walletPublicTransfer();
    r.kind = static_cast<TransactionRequestKind>(97);
    LOGOS_ASSERT_FALSE(field::supportedExecutionRoute(r.kind));
    LOGOS_ASSERT_EQ(refusal(r, TransactionOrigin::Wallet, false),
                    std::string("execution_route_unsupported"));
}

LOGOS_TEST(eligibility_does_not_open_the_submission_gate)
{
    // An eligible request is still subject to the closed master switch.
    LOGOS_ASSERT_FALSE(field::kTransactionSubmissionEnabled);
    LOGOS_ASSERT_TRUE(field::checkExecutionEligibility(
        walletPublicTransfer(), TransactionOrigin::Wallet, false, nullptr).has_value());
    LOGOS_ASSERT_FALSE(field::kTransactionSubmissionEnabled);
}

LOGOS_TEST(eligibility_allows_valid_wallet_owned_shielding)
{
    auto r = walletPublicTransfer();
    r.kind = TransactionRequestKind::PublicToOwnedPrivateNativeTransfer;
    r.wallet_storage_path = "/test/wallet";

    LOGOS_ASSERT_TRUE(field::isValidWalletShieldingRequest(r));
    LOGOS_ASSERT_TRUE(field::supportedExecutionRoute(r.kind));

    const char* error = nullptr;
    const auto eligible = field::checkExecutionEligibility(
        r, TransactionOrigin::Wallet, false, &error);

    LOGOS_ASSERT_TRUE(eligible.has_value());
    LOGOS_ASSERT_TRUE(error == nullptr);
    LOGOS_ASSERT_TRUE(eligible->request().kind == r.kind);
    LOGOS_ASSERT_EQ(eligible->request().destination_account_id,
                    r.destination_account_id);
}

LOGOS_TEST(eligibility_refuses_invalid_shielding_authority)
{
    auto r = walletPublicTransfer();
    r.kind = TransactionRequestKind::PublicToOwnedPrivateNativeTransfer;
    r.wallet_storage_path = "/test/wallet";

    const auto denied = [](const TransactionRequest& request,
                           TransactionOrigin origin, bool keycard) {
        return !field::checkExecutionEligibility(
            request, origin, keycard, nullptr).has_value();
    };

    LOGOS_ASSERT_TRUE(denied(r, TransactionOrigin::Provider, false));
    LOGOS_ASSERT_TRUE(denied(r, TransactionOrigin::Wallet, true));

    auto invalid = r;
    invalid.signing_source = SigningSource::Keycard;
    LOGOS_ASSERT_TRUE(denied(invalid, TransactionOrigin::Wallet, false));

    invalid = r;
    invalid.account_kind = AccountKind::Private;
    LOGOS_ASSERT_TRUE(denied(invalid, TransactionOrigin::Wallet, false));

    invalid = r;
    invalid.wallet_storage_path.clear();
    LOGOS_ASSERT_TRUE(denied(invalid, TransactionOrigin::Wallet, false));

    invalid = r;
    invalid.destination_account_id = invalid.account_id;
    LOGOS_ASSERT_TRUE(denied(invalid, TransactionOrigin::Wallet, false));

    invalid = r;
    invalid.destination_initial_key = std::string(66, 'a');
    LOGOS_ASSERT_TRUE(denied(invalid, TransactionOrigin::Wallet, false));

    invalid = r;
    invalid.amount_le16_hex = std::string(32, '0');
    LOGOS_ASSERT_TRUE(denied(invalid, TransactionOrigin::Wallet, false));
}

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

LOGOS_TEST(eligibility_allows_only_wallet_owned_private_source_routes)
{
    for (const auto kind : {TransactionRequestKind::PrivateToPublicNativeTransfer,
                            TransactionRequestKind::PrivateToOwnedPrivateNativeTransfer}) {
        LOGOS_ASSERT_TRUE(field::supportedExecutionRoute(kind));

        // A wallet-owned, software-signed request from a private account.
        auto r = walletPublicTransfer();
        r.kind = kind;
        r.account_kind = AccountKind::Private;
        r.wallet_storage_path = "/test/wallet";
        LOGOS_ASSERT_EQ(refusal(r, TransactionOrigin::Wallet, false), std::string());
        LOGOS_ASSERT_TRUE(field::checkExecutionEligibility(
            r, TransactionOrigin::Wallet, false, nullptr).has_value());

        // Recorded from a public account, or with no wallet scope: invalid.
        auto from_public = r;
        from_public.account_kind = AccountKind::Public;
        LOGOS_ASSERT_EQ(refusal(from_public, TransactionOrigin::Wallet, false),
                        std::string("wallet_request_invalid"));
        auto unscoped = r;
        unscoped.wallet_storage_path.clear();
        LOGOS_ASSERT_EQ(refusal(unscoped, TransactionOrigin::Wallet, false),
                        std::string("wallet_request_invalid"));

        // Provider requests of these kinds are refused by origin.
        auto provider = r;
        provider.origin = TransactionOrigin::Provider;
        provider.caller_key = "module:app";
        provider.module_name = "app";
        LOGOS_ASSERT_EQ(refusal(provider, TransactionOrigin::Wallet, false),
                        std::string("provider_execution_unsupported"));

        // Keycard authority never runs a private-source route.
        auto keycard = r;
        keycard.signing_source = SigningSource::Keycard;
        LOGOS_ASSERT_EQ(refusal(keycard, TransactionOrigin::Wallet, false),
                        std::string("keycard_execution_unsupported"));

        // Self-transfers are not a route.
        auto self = r;
        self.destination_account_id = self.account_id;
        LOGOS_ASSERT_EQ(refusal(self, TransactionOrigin::Wallet, false),
                        std::string("wallet_request_invalid"));
    }
    // A public transfer recorded from a private account is not public-to-public.
    auto r = walletPublicTransfer();
    r.account_kind = AccountKind::Private;
    LOGOS_ASSERT_EQ(refusal(r, TransactionOrigin::Wallet, false),
                    std::string("execution_route_unsupported"));
}

LOGOS_TEST(software_account_kinds_bind_each_route_to_owned_accounts)
{
    auto r = walletPublicTransfer();
    r.wallet_storage_path = "/test/wallet";
    r.account_kind = AccountKind::Private;
    const auto Public = std::optional<AccountKind>(AccountKind::Public);
    const auto Private = std::optional<AccountKind>(AccountKind::Private);
    const std::optional<AccountKind> None;
    const auto err = [](const TransactionRequest& req, std::optional<AccountKind> s,
                        std::optional<AccountKind> d) {
        const char* code = field::softwareExecutionAccountKindError(req, s, d);
        return std::string(code ? code : "");
    };

    r.kind = TransactionRequestKind::PrivateToOwnedPrivateNativeTransfer;
    LOGOS_ASSERT_EQ(err(r, Private, Private), std::string());
    LOGOS_ASSERT_EQ(err(r, Private, Public), std::string("recipient_route_mismatch"));
    LOGOS_ASSERT_EQ(err(r, Private, None), std::string("recipient_route_mismatch"));
    LOGOS_ASSERT_EQ(err(r, Public, Private), std::string("account_kind_mismatch"));

    r.kind = TransactionRequestKind::PrivateToPublicNativeTransfer;
    LOGOS_ASSERT_EQ(err(r, Private, Public), std::string());
    LOGOS_ASSERT_EQ(err(r, Private, Private), std::string("recipient_route_mismatch"));
    LOGOS_ASSERT_EQ(err(r, Private, None), std::string("recipient_route_mismatch"));
    LOGOS_ASSERT_EQ(err(r, None, Public), std::string("account_kind_mismatch"));

    auto pub = walletPublicTransfer();
    LOGOS_ASSERT_EQ(err(pub, Public, Public), std::string());
    LOGOS_ASSERT_EQ(err(pub, Private, Public), std::string("account_kind_mismatch"));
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
    invalid.amount_le16_hex = std::string(32, '0');
    LOGOS_ASSERT_TRUE(denied(invalid, TransactionOrigin::Wallet, false));
}

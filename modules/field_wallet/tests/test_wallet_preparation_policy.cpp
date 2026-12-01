#include <logos_test.h>

#include "wallet_preparation_policy.h"

LOGOS_TEST(wallet_preparation_accepts_trusted_ui) {
    logos::LogosCaller caller;
    caller.kind = logos::CallerKind::Module;
    caller.name = "field_wallet_ui";

    LOGOS_ASSERT_TRUE(field::mayPrepareWalletPublicTransfer(
        caller,
        std::string(64, 'a'),
        std::string(64, 'b'),
        "01000000000000000000000000000000"));
}

LOGOS_TEST(wallet_preparation_rejects_untrusted_callers) {
    logos::LogosCaller caller;
    caller.kind = logos::CallerKind::Module;
    caller.name = "some_dapp";

    LOGOS_ASSERT_FALSE(field::mayPrepareWalletPublicTransfer(
        caller,
        std::string(64, 'a'),
        std::string(64, 'b'),
        "01000000000000000000000000000000"));

    caller.kind = logos::CallerKind::Host;
    caller.name = "field_wallet_ui";

    LOGOS_ASSERT_FALSE(field::mayPrepareWalletPublicTransfer(
        caller,
        std::string(64, 'a'),
        std::string(64, 'b'),
        "01000000000000000000000000000000"));
}

LOGOS_TEST(wallet_preparation_rejects_invalid_inputs) {
    logos::LogosCaller caller;
    caller.kind = logos::CallerKind::Module;
    caller.name = "field_wallet_ui";

    LOGOS_ASSERT_FALSE(field::mayPrepareWalletPublicTransfer(
        caller,
        "invalid",
        std::string(64, 'b'),
        "01000000000000000000000000000000"));

    LOGOS_ASSERT_FALSE(field::mayPrepareWalletPublicTransfer(
        caller,
        std::string(64, 'a'),
        "invalid",
        "01000000000000000000000000000000"));

    LOGOS_ASSERT_FALSE(field::mayPrepareWalletPublicTransfer(
        caller,
        std::string(64, 'a'),
        std::string(64, 'b'),
        std::string(32, '0')));

    LOGOS_ASSERT_FALSE(field::mayPrepareWalletPublicTransfer(
        caller,
        std::string(64, 'a'),
        std::string(64, 'b'),
        "01"));
}

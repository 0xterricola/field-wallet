#include <logos_test.h>

#include "approval_authorization.h"

LOGOS_TEST(field_wallet_ui_is_trusted_for_approvals) {
    logos::LogosCaller caller;
    caller.kind = logos::CallerKind::Module;
    caller.name = "field_wallet_ui";

    LOGOS_ASSERT_TRUE(
        field::isTrustedApprovalCaller(caller));
}

LOGOS_TEST(third_party_module_is_not_trusted_for_approvals) {
    logos::LogosCaller caller;
    caller.kind = logos::CallerKind::Module;
    caller.name = "some_dapp";

    LOGOS_ASSERT_FALSE(
        field::isTrustedApprovalCaller(caller));
}

LOGOS_TEST(similar_module_name_is_not_trusted_for_approvals) {
    logos::LogosCaller caller;
    caller.kind = logos::CallerKind::Module;
    caller.name = "field_wallet_ui_fake";

    LOGOS_ASSERT_FALSE(
        field::isTrustedApprovalCaller(caller));
}

LOGOS_TEST(host_is_not_trusted_for_approvals) {
    logos::LogosCaller caller;
    caller.kind = logos::CallerKind::Host;

    LOGOS_ASSERT_FALSE(
        field::isTrustedApprovalCaller(caller));
}

LOGOS_TEST(operator_is_not_trusted_for_approvals) {
    logos::LogosCaller caller;
    caller.kind = logos::CallerKind::Operator;
    caller.name = "field_wallet_ui";

    LOGOS_ASSERT_FALSE(
        field::isTrustedApprovalCaller(caller));
}

LOGOS_TEST(derived_caller_is_not_trusted_for_approvals) {
    logos::LogosCaller caller;
    caller.kind = logos::CallerKind::Derived;
    caller.parent = "field_wallet_ui";
    caller.leaf = "approval";

    LOGOS_ASSERT_FALSE(
        field::isTrustedApprovalCaller(caller));
}

LOGOS_TEST(unknown_caller_is_not_trusted_for_approvals) {
    logos::LogosCaller caller;

    LOGOS_ASSERT_FALSE(
        field::isTrustedApprovalCaller(caller));
}

LOGOS_TEST(testimonial_and_provider_modules_cannot_obtain_approval_authority) {
    for (const auto* name : {"testimonial", "testimonial_ui", "lez_core",
                            "logosctl", "sdk_probe", "json_rpc_bridge"}) {
        logos::LogosCaller caller;
        caller.kind = logos::CallerKind::Module;
        caller.name = name;
        // A spoofed instance string is not a caller name.
        caller.instance = "field_wallet_ui";
        LOGOS_ASSERT_FALSE(field::isTrustedApprovalCaller(caller));
    }
}

LOGOS_TEST(ambient_caller_kind_overrides_lookalike_approval_names) {
    // Official C++ SDK parser; a JSON document with an operator or host
    // identity cannot become a UI module merely by providing its name.
    for (const auto* raw : {R"({"kind":"operator","name":"field_wallet_ui"})",
                           R"({"kind":"host","name":"field_wallet_ui"})",
                           R"({"kind":"derived","parent":"field_wallet_ui","leaf":"approval"})",
                           R"({"kind":"future","name":"field_wallet_ui"})",
                           R"({"kind":"module","instance":"field_wallet_ui"})"}) {
        const auto caller=logos::parseCaller(raw);
        LOGOS_ASSERT_FALSE(field::isTrustedApprovalCaller(caller));
    }
    LOGOS_ASSERT_TRUE(field::isTrustedApprovalCaller(logos::parseCaller(
        R"({"kind":"module","name":"field_wallet_ui"})")));
}

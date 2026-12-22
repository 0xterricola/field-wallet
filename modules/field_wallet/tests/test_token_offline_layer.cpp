#include <logos_test.h>

// Fungible tokens: the offline planning layer, and the guarantee that no
// token transaction can be journaled, signed or submitted.

#include "execution_eligibility.h"
#include "token_initialization_plan.h"
#include "token_transfer_plan.h"

#include <string>
#include <tuple>
#include <vector>

namespace {

const std::string kModuleSource =
#include "fw_module_source.inc"
    ;

const std::string kHolder(64, 'a');
const std::string kDefinition = std::string(62, '0') + "0b";
const std::string kProgram(64, 'c');

std::string functionBody(const std::string& signature)
{
    const auto start = kModuleSource.find(signature);
    if (start == std::string::npos)
        return {};
    const auto end = kModuleSource.find("\n}\n", start);
    return kModuleSource.substr(start, end - start);
}

} // namespace

LOGOS_TEST(token_initialization_plan_matches_the_actor_abi)
{
    const auto plan = field::buildTokenInitializationPlan(kHolder, kDefinition, kProgram);
    LOGOS_ASSERT_TRUE(plan.has_value());
    // The holder's token actor signs and pays; the definition is declared.
    LOGOS_ASSERT_EQ(plan->account_ids.size(), std::size_t(2));
    LOGOS_ASSERT_EQ(plan->account_ids[0], kHolder);
    LOGOS_ASSERT_EQ(plan->account_ids[1], kDefinition);
    LOGOS_ASSERT_TRUE(plan->signing_requirements == (std::vector<bool>{true, false}));
    LOGOS_ASSERT_EQ(plan->payer_account_id, kHolder);
    LOGOS_ASSERT_EQ(plan->root_mention, std::uint64_t(0));
    LOGOS_ASSERT_TRUE(plan->actor_program_ids == (std::vector<std::string>{kProgram, kProgram}));
    // InitializeHolding: tag 1, then the 32-byte definition id.
    LOGOS_ASSERT_EQ(plan->message.size(), std::size_t(33));
    LOGOS_ASSERT_EQ(plan->message[0], std::uint8_t(1));
    for (std::size_t i = 1; i < 32; ++i)
        LOGOS_ASSERT_EQ(plan->message[i], std::uint8_t(0));
    LOGOS_ASSERT_EQ(plan->message[32], std::uint8_t(0x0b));
}

LOGOS_TEST(token_initialization_plan_refuses_unsafe_inputs)
{
    const std::vector<std::tuple<std::string, std::string, std::string>> bad{
        {"", kDefinition, kProgram},
        {std::string(64, 'A'), kDefinition, kProgram},
        {std::string(64, '0'), kDefinition, kProgram},
        {kHolder, kHolder, kProgram},
        {kHolder, kDefinition, kDefinition},
        {kHolder, kDefinition, kHolder},
        {kHolder, kDefinition, std::string(63, 'c')},
        {kHolder, kDefinition, "0x" + std::string(62, 'c')}};
    for (const auto& [holder, definition, program] : bad)
        LOGOS_ASSERT_FALSE(field::buildTokenInitializationPlan(holder, definition, program).has_value());
}

LOGOS_TEST(token_transfer_plan_is_offline_and_exact)
{
    const std::string recipient(64, 'e');
    const std::string amount = "e8030000000000000000000000000000";  // 1000, u128 LE
    const auto plan = field::buildTokenTransferPlan(kHolder, recipient, kDefinition, kProgram, amount);
    LOGOS_ASSERT_TRUE(plan.has_value());
    LOGOS_ASSERT_TRUE(plan->account_ids == (std::vector<std::string>{kHolder, recipient}));
    LOGOS_ASSERT_EQ(plan->message.size(), std::size_t(49));
    LOGOS_ASSERT_EQ(plan->message[0], std::uint8_t(2));
    LOGOS_ASSERT_EQ(plan->message[33], std::uint8_t(0xe8));
    LOGOS_ASSERT_EQ(plan->message[34], std::uint8_t(0x03));
    // Zero, self and malformed transfers are never planned.
    LOGOS_ASSERT_FALSE(field::buildTokenTransferPlan(kHolder, recipient, kDefinition, kProgram,
                                                     std::string(32, '0')).has_value());
    LOGOS_ASSERT_FALSE(field::buildTokenTransferPlan(kHolder, kHolder, kDefinition, kProgram, amount).has_value());
    LOGOS_ASSERT_FALSE(field::buildTokenTransferPlan(kHolder, recipient, kDefinition, kProgram, "e803").has_value());
}

LOGOS_TEST(token_routes_are_never_executable)
{
    // No token request kind exists, and nothing token-related reaches the
    // execution allowlist, the journal, signing or LEZ submission.
    const auto discover = functionBody("std::string FieldWalletModule::wallet_discover_token(");
    const auto impl = functionBody("nlohmann::json FieldWalletModule::discoverTokenImpl(");
    const auto preflight = functionBody("std::string FieldWalletModule::wallet_preflight_token_transfer(");
    LOGOS_ASSERT_FALSE(discover.empty());
    LOGOS_ASSERT_FALSE(impl.empty());
    LOGOS_ASSERT_FALSE(preflight.empty());
    for (const auto* body : {&discover, &impl, &preflight}) {
        for (const char* forbidden : {"send_generic_public_transaction", "send_program_deployment_transaction",
                                      "transaction_state_.create", "beginExecution", "markSucceeded",
                                      "markIndeterminate", "EligibleExecution", "fee_params",
                                      "\"previewSupported\", true", "\"executionSupported\", true"})
            LOGOS_ASSERT_TRUE(body->find(forbidden) == std::string::npos);
    }
    LOGOS_ASSERT_TRUE(discover.find("isTrustedApprovalCaller(logos::currentCaller())") != std::string::npos);
    LOGOS_ASSERT_TRUE(preflight.find("isTrustedApprovalCaller(logos::currentCaller())") != std::string::npos);
    LOGOS_ASSERT_TRUE(discover.find("ExclusiveOperation exclusive(transaction_state_)") != std::string::npos);
    LOGOS_ASSERT_TRUE(preflight.find("ExclusiveOperation exclusive(transaction_state_)") != std::string::npos);
    // Zone and wallet changes during the reads are refused.
    LOGOS_ASSERT_TRUE(impl.find("wallet_context_changed") != std::string::npos);
    LOGOS_ASSERT_TRUE(kModuleSource.find("TransactionRequestKind::Token") == std::string::npos);
}

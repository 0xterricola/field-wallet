#include <logos_test.h>

#include "execution_eligibility.h"
#include "fee_review.h"
#include "generic_public_result.h"
#include "public_fee_safety.h"
#include "token_initialization_plan.h"
#include "token_transfer_plan.h"
#include "transaction_state.h"
#include "transaction_status_view.h"

#include <filesystem>
#include <string>

#include <nlohmann/json.hpp>

// Holding initialization for a locally trusted token program (lez-programs
// 1a549ea9 token, actor_v04; deployment record c4a66918): preview, fee
// review and guarded testnet submission through the same isolated testnet
// authorization as every other route, with no token-specific fee ceiling.
// Token transfers use the same generic public execution route.

namespace {

using field::TransactionRequest;
using field::TransactionRequestKind;
using nlohmann::json;

const std::string kHolder(64, 'a');
// LEZ Core bytes32ToBase58 of 32 bytes 0xaa.
const std::string kHolderBase58 = "CVDFLCAjXhVWiPXH9nTCTpCgVzmDVoiPzNJYuccr1dqB";
// Token A definition and token program from the validated testnet deployment.
const std::string kDefinition = "044b4d1cae0af8fc3ab2adf709be6159f40e01bd2ebb04ffd6befb509fc537a8";
const std::string kProgram = "d7938095a321baf0b3acfd5837434c0694e32afeb3a948f1725fe3215997d6c9";

TransactionRequest initRequest()
{
    TransactionRequest r;
    r.id = 9;
    r.origin = field::TransactionOrigin::Wallet;
    r.kind = TransactionRequestKind::TokenInitializeHolding;
    r.account_kind = field::AccountKind::Public;
    r.signing_source = field::SigningSource::Software;
    r.wallet_storage_path = "/sandbox/wallet/storage.json";
    r.account_id = kHolder;
    r.token_definition_id = kDefinition;
    r.token_program_id = kProgram;
    return r;
}

TransactionRequest transferRequest()
{
    auto r = initRequest();
    r.kind = TransactionRequestKind::TokenTransfer;
    r.destination_account_id = std::string(64, 'b');
    r.amount_le16_hex = "ffffffffffffffffffffffffffffffff";
    return r;
}

// A generic public dry run as LEZ Core 691c504 reports it
// (genericTransactionResultToJson + addFeeOutcome): the transfer result's
// fields plus `secrets`. Fee figures near the published ~339720 base units.
json genericDryRun(const json& secrets = json::array(), const json& fee_override = nullptr)
{
    json fee = {{"kind", "public"}, {"payer", kHolderBase58}, {"gas_limit", "400000"},
                {"tip", "0"}, {"max_fee", "400000"}};
    if (!fee_override.is_null())
        fee = fee_override;
    const json report = {{"fee_state", {{"height", "16606"}}}, {"cycles", "123456"},
                         {"fee_at_head", "339720"}, {"reserve_at_head", "350000"},
                         {"wire_bytes", "512"}, {"revert_reason", nullptr},
                         {"headroom_blocks", "4"}, {"exec_ceiling", "20"},
                         {"stor_ceiling", "20"}, {"headroom_reserve", "0"},
                         {"claims", "0"}, {"swept", "0"}};
    return {{"success", true}, {"tx_hash", ""}, {"secrets", secrets}, {"error", ""},
            {"is_dry_run", true}, {"dry_run", report}, {"fee", fee}};
}

const std::string kModuleSource =
#include "fw_module_source.inc"
    ;

std::string functionBody(const std::string& signature)
{
    const std::size_t start = kModuleSource.find(signature);
    if (start == std::string::npos)
        return {};
    const std::size_t end = kModuleSource.find("\nstd::string ", start + 1);
    return kModuleSource.substr(start, end == std::string::npos ? std::string::npos : end - start);
}

} // namespace

LOGOS_TEST(token_initialization_submission_is_open_behind_the_testnet_gates)
{
    LOGOS_ASSERT_TRUE(field::kTokenInitializationPreviewEnabled);
    LOGOS_ASSERT_TRUE(field::kTokenInitializationSubmissionEnabled);
    LOGOS_ASSERT_TRUE(field::supportedExecutionRoute(TransactionRequestKind::TokenInitializeHolding));
    LOGOS_ASSERT_TRUE(field::executionEligibilityError(
                          initRequest(), field::TransactionOrigin::Wallet, false) == nullptr);
    // Provider and Keycard execution stay refused.
    LOGOS_ASSERT_TRUE(field::executionEligibilityError(
                          initRequest(), field::TransactionOrigin::Provider, false) != nullptr);
    LOGOS_ASSERT_TRUE(field::executionEligibilityError(
                          initRequest(), field::TransactionOrigin::Wallet, true) != nullptr);
    LOGOS_ASSERT_TRUE(field::supportedExecutionRoute(TransactionRequestKind::TokenTransfer));

    // The submission call follows the route switch; replies are sanitized.
    const std::string call = functionBody("std::string genericTokenCall(");
    LOGOS_ASSERT_FALSE(call.empty());
    LOGOS_ASSERT_TRUE(call.find("(!dry_run && !kTokenInitializationSubmissionEnabled)") != std::string::npos);
    LOGOS_ASSERT_TRUE(call.find("(!dry_run && !kTokenTransferSubmissionEnabled)") != std::string::npos);
    LOGOS_ASSERT_TRUE(call.find("field::redactGenericResultSecrets(") != std::string::npos);
    LOGOS_ASSERT_TRUE(call.find("send_generic_public_transaction(") != std::string::npos);
    LOGOS_ASSERT_TRUE(call.find("allow_revert") == std::string::npos);

    // Execution: the same master switch and isolated testnet authorization
    // (testnetGate) as every route, re-checked right before submission;
    // software signer; trusted, uninitialized holding re-verified.
    const std::string impl = functionBody(
        "std::string FieldWalletModule::approval_execute_transaction_impl(");
    const std::size_t token = impl.find("request->kind == field::TransactionRequestKind::TokenInitializeHolding");
    LOGOS_ASSERT_TRUE(token != std::string::npos);
    LOGOS_ASSERT_TRUE(impl.find("\"software_signer_required\"", token) != std::string::npos);
    LOGOS_ASSERT_TRUE(impl.find("!token_plan || !tokenStateCurrent()", token) != std::string::npos);
    LOGOS_ASSERT_TRUE(impl.find("fee_error = testnetGate();") != std::string::npos);
    LOGOS_ASSERT_TRUE(impl.find("fee_error = \"token_initialization_state_changed\";") != std::string::npos);
}

LOGOS_TEST(token_initialization_live_preview_fee_needs_no_special_ceiling)
{
    // Live preview with the patched LEZ Core actor authorization: estimated
    // fee 337168, reviewed maximum 683124 at block 16861.
    auto doc = genericDryRun(json::array(), {{"kind", "public"}, {"payer", kHolderBase58},
                             {"gas_limit", "400000"}, {"tip", "0"}, {"max_fee", "683124"}});
    doc["dry_run"]["fee_state"]["height"] = "16861";
    doc["dry_run"]["fee_at_head"] = "337168";
    doc["dry_run"]["reserve_at_head"] = "683124";
    const auto preview = field::classifyPreviewOutcome(true, doc.dump());
    LOGOS_ASSERT_TRUE(preview.outcome == field::RefreshOutcome::Proceed);
    const auto r = initRequest();
    LOGOS_ASSERT_TRUE(field::previewFeeSafetyError(r, *preview.review, "0") == nullptr);
    const auto policy = field::executionFeeSafetyPolicy(TransactionRequestKind::TokenInitializeHolding);
    LOGOS_ASSERT_TRUE(field::reviewedFeeSafetyError(r, *preview.review, policy) == nullptr);
    // Final check: only the maximum fee is debited (no amount).
    const auto final_check = [&](const std::string& balance) {
        const char* e = field::publicFeeSafetyError(r, *preview.review, *preview.review, balance, policy);
        return e ? std::string(e) : std::string();
    };
    LOGOS_ASSERT_EQ(final_check("683124"), std::string());
    LOGOS_ASSERT_EQ(final_check("683123"), std::string("insufficient_balance_for_fee"));
}

LOGOS_TEST(token_transfer_requires_wallet_software_and_exact_native_fee_only)
{
    const auto request = transferRequest();
    LOGOS_ASSERT_TRUE(field::kTokenTransferPreviewEnabled);
    LOGOS_ASSERT_TRUE(field::kTokenTransferSubmissionEnabled);
    LOGOS_ASSERT_TRUE(field::executionEligibilityError(
        request, field::TransactionOrigin::Wallet, false) == nullptr);
    LOGOS_ASSERT_TRUE(field::executionEligibilityError(
        request, field::TransactionOrigin::Provider, false) != nullptr);
    LOGOS_ASSERT_TRUE(field::executionEligibilityError(
        request, field::TransactionOrigin::Wallet, true) != nullptr);

    const auto preview = field::classifyPreviewOutcome(true, genericDryRun().dump());
    LOGOS_ASSERT_TRUE(preview.outcome == field::RefreshOutcome::Proceed);
    const auto policy = field::executionFeeSafetyPolicy(TransactionRequestKind::TokenTransfer);
    LOGOS_ASSERT_TRUE(field::previewFeeSafetyError(request, *preview.review, "0") == nullptr);
    LOGOS_ASSERT_TRUE(field::reviewedFeeSafetyError(request, *preview.review, policy) == nullptr);
    // The token debit is checked against the token holding; a native fee
    // balance must cover only the public maximum fee, even at u128::MAX.
    LOGOS_ASSERT_TRUE(field::publicFeeSafetyError(
        request, *preview.review, *preview.review, "400000", policy) == nullptr);
    LOGOS_ASSERT_EQ(std::string(field::publicFeeSafetyError(
        request, *preview.review, *preview.review, "399999", policy)),
        std::string("insufficient_balance_for_fee"));
    auto altered = *preview.review;
    altered.fee.max_fee = "400001";
    LOGOS_ASSERT_EQ(std::string(field::publicFeeSafetyError(
        request, *preview.review, altered, "999999", policy)),
        std::string("fee_review_changed"));
}

LOGOS_TEST(token_transfer_plan_preserves_full_width_amount_and_binding)
{
    const auto r = transferRequest();
    const auto plan = field::buildTokenTransferPlan(
        r.account_id, r.destination_account_id, r.token_definition_id,
        r.token_program_id, r.amount_le16_hex);
    LOGOS_ASSERT_TRUE(plan.has_value());
    LOGOS_ASSERT_TRUE((plan->account_ids ==
        std::vector<std::string>{r.account_id, r.destination_account_id}));
    LOGOS_ASSERT_TRUE((plan->signing_requirements == std::vector<bool>{true, false}));
    LOGOS_ASSERT_TRUE((plan->actor_program_ids ==
        std::vector<std::string>{r.token_program_id, r.token_program_id}));
    LOGOS_ASSERT_EQ(plan->payer_account_id, r.account_id);
    LOGOS_ASSERT_TRUE(plan->root_mention == 0);
    LOGOS_ASSERT_TRUE(plan->message.size() == 49 && plan->message[0] == 2);
    for (std::size_t i = 33; i < plan->message.size(); ++i)
        LOGOS_ASSERT_TRUE(plan->message[i] == 255);
}

LOGOS_TEST(token_transfer_activity_summary_preserves_request_identity)
{
    auto request = transferRequest();
    request.id = 42;
    const auto summary = field::walletRequestSummary(request);
    LOGOS_ASSERT_EQ(summary["kind"].get<std::string>(), std::string("token_transfer"));
    LOGOS_ASSERT_EQ(summary["accountId"].get<std::string>(), request.account_id);
    LOGOS_ASSERT_EQ(summary["destinationAccountId"].get<std::string>(),
                    request.destination_account_id);
    LOGOS_ASSERT_EQ(summary["tokenDefinitionId"].get<std::string>(),
                    request.token_definition_id);
    LOGOS_ASSERT_EQ(summary["tokenProgramId"].get<std::string>(),
                    request.token_program_id);
    LOGOS_ASSERT_EQ(summary["amountLe16Hex"].get<std::string>(),
                    request.amount_le16_hex);
    LOGOS_ASSERT_EQ(summary["outcome"].get<std::string>(), std::string("pending"));
    LOGOS_ASSERT_TRUE(summary["pollable"] == false);
}

LOGOS_TEST(token_transfer_entry_points_recheck_state_and_durable_barrier)
{
    const auto prep = functionBody(
        "std::string FieldWalletModule::wallet_prepare_token_transfer(");
    const auto review = functionBody(
        "std::string FieldWalletModule::wallet_review_transfer_with_tip(");
    const auto execute = functionBody(
        "std::string FieldWalletModule::approval_execute_transaction_impl(");
    LOGOS_ASSERT_TRUE(prep.find("tokenTransferStateError(candidate, zone)") != std::string::npos);
    LOGOS_ASSERT_TRUE(prep.find("transaction_state_.createWalletTokenTransfer(") != std::string::npos);
    LOGOS_ASSERT_TRUE(review.find("tokenTransferStateError(*request, token_zone)") != std::string::npos);
    const auto barrier = execute.find("transaction_state_.beginExecution(request_id)");
    const auto refresh = execute.find("runEligibleTransfer(modules(), *eligible, pinned_fee_params,");
    const auto recheck = execute.find("tokenTransferStateError(*request, token_zone)", refresh);
    const auto submit = execute.find("runEligibleTransfer(\n        modules(), *eligible,", recheck);
    LOGOS_ASSERT_TRUE(barrier < refresh && refresh < recheck && recheck < submit);
    LOGOS_ASSERT_TRUE(execute.find("classifyGenericSubmissionOutcome(error.ok(), lez_result)") !=
                      std::string::npos);
}

LOGOS_TEST(token_initialization_plan_matches_the_v04_token_abi)
{
    const auto plan = field::buildTokenInitializationPlan(initRequest(), std::string(64, 'd'));
    LOGOS_ASSERT_TRUE(plan.has_value());
    // Root mention 0: the holder's token actor, signed; the definition actor is
    // declared unsigned (lez-programs 1a549ea9 programs/token/src/initialize_holding.rs).
    LOGOS_ASSERT_TRUE(plan->root_mention == 0);
    LOGOS_ASSERT_TRUE((plan->account_ids == std::vector<std::string>{kHolder, kDefinition}));
    LOGOS_ASSERT_TRUE((plan->signing_requirements == std::vector<bool>{true, false}));
    LOGOS_ASSERT_TRUE((plan->actor_program_ids == std::vector<std::string>{kProgram, kProgram}));
    LOGOS_ASSERT_EQ(plan->payer_account_id, kHolder);
    // Message::InitializeHolding { definition } = tag 1 || 32 bytes; no amount.
    LOGOS_ASSERT_TRUE(plan->message.size() == 33 && plan->message[0] == 1);
    LOGOS_ASSERT_TRUE(plan->message[1] == 0x04 && plan->message[32] == 0xa8);
}

LOGOS_TEST(generic_public_result_requires_empty_secrets_and_redacts_others)
{
    const std::string clean = genericDryRun().dump();
    LOGOS_ASSERT_TRUE(field::genericPublicResultError(clean) == nullptr);
    LOGOS_ASSERT_EQ(field::redactGenericResultSecrets(clean), clean);

    const std::string secret(64, '7');
    const std::string leaking = genericDryRun(json::array({secret})).dump();
    LOGOS_ASSERT_EQ(std::string(field::genericPublicResultError(leaking)),
                    std::string("generic_result_secrets_unexpected"));
    const std::string redacted = field::redactGenericResultSecrets(leaking);
    LOGOS_ASSERT_TRUE(redacted.find(secret) == std::string::npos);
    LOGOS_ASSERT_TRUE(json::parse(redacted)["secrets"] == field::kRedactedSecrets);
    // A redacted reply never passes, and the rest of it is untouched.
    LOGOS_ASSERT_EQ(std::string(field::genericPublicResultError(redacted)),
                    std::string("generic_result_secrets_unexpected"));
    LOGOS_ASSERT_TRUE(json::parse(redacted)["fee"] == json::parse(leaking)["fee"]);

    auto missing = genericDryRun();
    missing.erase("secrets");
    LOGOS_ASSERT_EQ(std::string(field::genericPublicResultError(missing.dump())),
                    std::string("generic_result_secrets_missing"));
    LOGOS_ASSERT_EQ(std::string(field::genericPublicResultError("not json")),
                    std::string("generic_result_invalid"));
    auto wrong = genericDryRun("abc");
    LOGOS_ASSERT_EQ(std::string(field::genericPublicResultError(wrong.dump())),
                    std::string("generic_result_secrets_unexpected"));
    LOGOS_ASSERT_TRUE(json::parse(field::redactGenericResultSecrets(wrong.dump()))["secrets"] ==
                      field::kRedactedSecrets);

    // The existing classifier accepts the generic shape as a proven dry run.
    const auto preview = field::classifyPreviewOutcome(true, clean);
    LOGOS_ASSERT_TRUE(preview.outcome == field::RefreshOutcome::Proceed);
    LOGOS_ASSERT_TRUE(preview.review.has_value());
}

LOGOS_TEST(token_initialization_preview_charges_only_a_native_public_fee)
{
    const auto r = initRequest();
    const auto code = [&](const json& doc) {
        const auto preview = field::classifyPreviewOutcome(true, doc.dump());
        if (preview.outcome != field::RefreshOutcome::Proceed)
            return std::string("not_proceed:") + preview.code;
        const char* e = field::previewFeeSafetyError(r, *preview.review, "0");
        return e ? std::string(e) : std::string();
    };
    // A native public fee paid by the holder is accepted; there is no fee
    // ceiling for previews or execution.
    LOGOS_ASSERT_EQ(code(genericDryRun()), std::string());

    LOGOS_ASSERT_EQ(code(genericDryRun(json::array(), {{"kind", "private"}, {"payer", kHolderBase58},
                         {"reserve", "5000"}, {"tip", "0"}, {"refund_to", nullptr}})),
                    std::string("fee_kind_unsupported"));
    LOGOS_ASSERT_EQ(code(genericDryRun(json::array(), {{"kind", "public"},
                         {"payer", "FWX7CEBW3fkYDYgrJUVvuhDgEP1XEk7QmnVkAjAbaK2Y"},
                         {"gas_limit", "400000"}, {"tip", "0"}, {"max_fee", "400000"}})),
                    std::string("fee_payer_mismatch"));
    LOGOS_ASSERT_EQ(code(genericDryRun(json::array(), {{"kind", "public"}, {"payer", kHolderBase58},
                         {"gas_limit", "400000"}, {"tip", "1"}, {"max_fee", "400000"}})),
                    std::string("fee_tip_mismatch"));

    // The final check debits only the fee: no native amount is moved.
    const auto reviewed = *field::classifyPreviewOutcome(true, genericDryRun().dump()).review;
    const auto measured =
        field::executionFeeSafetyPolicy(TransactionRequestKind::TokenInitializeHolding);
    const auto final_check = [&](const std::string& balance) {
        const char* e = field::publicFeeSafetyError(r, reviewed, reviewed, balance, measured);
        return e ? std::string(e) : std::string();
    };
    LOGOS_ASSERT_EQ(final_check("400000"), std::string());
    LOGOS_ASSERT_EQ(final_check("399999"), std::string("insufficient_balance_for_fee"));
}

LOGOS_TEST(malformed_generic_results_are_sanitized_and_keep_their_hash)
{
    const std::string secret(64, '7');
    const std::string hash(64, 'c');
    // Truncated JSON with a secret: nothing but the hash is kept.
    const std::string truncated =
        "{\"success\":true,\"tx_hash\": \"" + hash + "\",\"secrets\":[\"" + secret + "\"";
    const std::string kept = field::redactGenericResultSecrets(truncated);
    LOGOS_ASSERT_TRUE(kept.find(secret) == std::string::npos);
    const auto doc = json::parse(kept);
    LOGOS_ASSERT_TRUE(doc["malformed_result"] == true);
    // Kept only as an unverified hash: never "tx_hash".
    LOGOS_ASSERT_FALSE(doc.contains("tx_hash"));
    LOGOS_ASSERT_EQ(doc[field::kUnverifiedTxHashKey].get<std::string>(), hash);
    // It never passes and classifies as unverified, reporting no hash.
    LOGOS_ASSERT_EQ(std::string(field::genericPublicResultError(kept)),
                    std::string("generic_result_secrets_missing"));
    const auto outcome = field::classifyExecutionOutcome(true, kept);
    LOGOS_ASSERT_TRUE(outcome.outcome == field::ExecutionOutcome::Indeterminate);
    LOGOS_ASSERT_TRUE(outcome.tx_hash.empty());
    LOGOS_ASSERT_TRUE(field::classifyPreviewOutcome(true, kept).outcome ==
                      field::RefreshOutcome::Indeterminate);

    // Not JSON at all, a JSON array, or a malformed hash: no hash kept.
    for (const std::string raw : {std::string("garbage ") + secret,
                                  "[\"" + secret + "\"]",
                                  "{\"tx_hash\":\"" + std::string(63, 'c') + "\",\"x\":" }) {
        const std::string out = field::redactGenericResultSecrets(raw);
        LOGOS_ASSERT_TRUE(out.find(secret) == std::string::npos);
        LOGOS_ASSERT_FALSE(json::parse(out).contains("tx_hash"));
        LOGOS_ASSERT_FALSE(json::parse(out).contains(field::kUnverifiedTxHashKey));
    }

    // Duplicate keys: the raw text is never returned, so a secret in a
    // shadowed duplicate cannot survive.
    const std::string duplicated =
        "{\"secrets\":[\"" + secret + "\"],\"secrets\":[],\"success\":true}";
    LOGOS_ASSERT_TRUE(field::redactGenericResultSecrets(duplicated).find(secret) ==
                      std::string::npos);

    // Unknown fields are dropped; known ones and the hash are kept.
    auto extra = genericDryRun();
    extra["debug_keys"] = json::array({secret});
    extra["tx_hash"] = hash;
    const auto cleaned = json::parse(field::redactGenericResultSecrets(extra.dump()));
    LOGOS_ASSERT_FALSE(cleaned.contains("debug_keys"));
    LOGOS_ASSERT_EQ(cleaned["tx_hash"].get<std::string>(), hash);
    LOGOS_ASSERT_TRUE(cleaned["fee"] == extra["fee"]);
}

LOGOS_TEST(token_initialization_review_keeps_trust_ownership_and_signer_checks)
{
    const std::string review = functionBody("std::string FieldWalletModule::wallet_review_transfer_with_tip(");
    LOGOS_ASSERT_FALSE(review.empty());
    // Trusted deployment, owned public holder, uninitialized holding, same zone.
    LOGOS_ASSERT_TRUE(review.find("discovered[\"programVerified\"] != true") != std::string::npos);
    LOGOS_ASSERT_TRUE(review.find("discovered[\"holdingStatus\"] != \"not_initialized\"") != std::string::npos);
    LOGOS_ASSERT_TRUE(review.find("discovered[\"zoneId\"] != token_zone") != std::string::npos);
    // Software signer, never the Keycard account.
    const std::size_t signer = review.find("const auto token_signer = resolveSigningSource(");
    LOGOS_ASSERT_TRUE(signer != std::string::npos);
    LOGOS_ASSERT_TRUE(review.find("\"software_signer_required\"", signer) != std::string::npos);
    LOGOS_ASSERT_TRUE(review.find("request->account_id == keycard_account_id_", signer) != std::string::npos);
    // Durable barrier before the dry run; secrets checked before the review is kept.
    const std::size_t barrier = review.find("transaction_state_.beginExecution(request_id)");
    const std::size_t secrets = review.find("field::genericPublicResultError(lez_result)");
    const std::size_t saved = review.find("transaction_state_.completeUnsentPreview(");
    LOGOS_ASSERT_TRUE(barrier < secrets && secrets < saved);
    LOGOS_ASSERT_TRUE(review.find("kTransactionSubmissionEnabled") == std::string::npos);

    // Preparation keeps trust, signer and duplicate protection.
    const std::string prep = functionBody(
        "std::string FieldWalletModule::wallet_prepare_token_initialization(");
    LOGOS_ASSERT_TRUE(prep.find("\"token_program_unverified\"") != std::string::npos);
    LOGOS_ASSERT_TRUE(prep.find("\"holding_not_initializable\"") != std::string::npos);
    LOGOS_ASSERT_TRUE(prep.find("\"software_signer_required\"") != std::string::npos);
    LOGOS_ASSERT_TRUE(prep.find("\"holding_request_conflict\"") != std::string::npos);

    // Execution re-checks the generic result too (defense in depth).
    LOGOS_ASSERT_TRUE(kModuleSource.find("fee_error = field::genericPublicResultError(refreshed);") !=
                      std::string::npos);
}

LOGOS_TEST(token_initialization_simulated_revert_is_refused_with_its_reason)
{
    // The live failure: LEZ Core 691c504 sends every generic mention with
    // authorizes = false, so the holder's token actor gets no grant and the
    // token program asserts (lez-programs 1a549ea9 initialize_holding.rs).
    // The dry run reports it in dry_run.revert_reason; nothing is sent.
    auto doc = genericDryRun();
    doc["dry_run"]["revert_reason"] = "guest panicked: holding account must authorize its initialization";
    const auto preview = field::classifyPreviewOutcome(true, doc.dump());
    LOGOS_ASSERT_TRUE(preview.outcome == field::RefreshOutcome::NotSent);
    LOGOS_ASSERT_EQ(preview.code, std::string("fee_review_would_revert"));
    LOGOS_ASSERT_EQ(preview.reason,
                    std::string("guest panicked: holding account must authorize its initialization"));

    // The admission revert keeps its specific code and also its reason.
    doc["dry_run"]["revert_reason"] =
        "A delivery named X, whose account is declared public but not admitted";
    const auto admission = field::classifyPreviewOutcome(true, doc.dump());
    LOGOS_ASSERT_EQ(admission.code, std::string("fee_review_public_actor_not_admitted"));
    LOGOS_ASSERT_TRUE(admission.reason.find("not admitted") != std::string::npos);

    // Review returns the reason only for a refused, restored dry run.
    const std::string review = functionBody("std::string FieldWalletModule::wallet_review_transfer_with_tip(");
    const std::size_t restore = review.find("transaction_state_.abortUnsentExecution(request_id);\n        out[\"ok\"] = false;");
    LOGOS_ASSERT_TRUE(restore != std::string::npos);
    LOGOS_ASSERT_TRUE(review.find("out[\"reason\"] = preview.reason;", restore) != std::string::npos);
}

LOGOS_TEST(revert_reasons_are_sanitized_before_display)
{
    LOGOS_ASSERT_EQ(field::sanitizedRevertReason("plain reason"), std::string("plain reason"));
    LOGOS_ASSERT_EQ(field::sanitizedRevertReason("a\nb\tc\x01"), std::string("a b c "));
    const std::string hex(64, 'f');
    LOGOS_ASSERT_EQ(field::sanitizedRevertReason("key " + hex + " end"), std::string("key <hex> end"));
    LOGOS_ASSERT_EQ(field::sanitizedRevertReason(std::string(63, 'a')), std::string(63, 'a'));
    const auto longest = field::sanitizedRevertReason(std::string(500, 'x'));
    LOGOS_ASSERT_TRUE(longest.size() == 200);
    LOGOS_ASSERT_EQ(longest.substr(197), std::string("..."));
}

LOGOS_TEST(refused_token_preview_leaves_one_pending_request)
{
    const auto dir = std::filesystem::temp_directory_path() / "fw_token_preview_recovery";
    std::error_code ec;
    std::filesystem::remove_all(dir, ec);
    std::filesystem::create_directories(dir, ec);

    const auto r = initRequest();
    field::TransactionState state;
    state.initialize(dir);
    const auto id = state.createWalletTokenInitializeHolding(
        r.account_id, r.token_definition_id, r.token_program_id, r.wallet_storage_path);
    LOGOS_ASSERT_TRUE(id.has_value());

    // Review: durable barrier, then a dry run that reverted (provably not sent).
    LOGOS_ASSERT_TRUE(state.beginExecution(*id));
    std::optional<std::uint64_t> blocking;
    LOGOS_ASSERT_FALSE(state.createWalletTokenInitializeHolding(
        r.account_id, r.token_definition_id, r.token_program_id, r.wallet_storage_path,
        &blocking).has_value());
    LOGOS_ASSERT_TRUE(blocking == id);
    LOGOS_ASSERT_TRUE(state.abortUnsentExecution(*id));

    // Back to Pending: preparing again returns the same request, and a fresh
    // state loaded from the journal sees exactly one.
    const auto again = state.createWalletTokenInitializeHolding(
        r.account_id, r.token_definition_id, r.token_program_id, r.wallet_storage_path);
    LOGOS_ASSERT_TRUE(again == id);
    field::TransactionState reloaded;
    reloaded.initialize(dir);
    std::size_t count = 0;
    for (const auto& request : reloaded.all())
        if (request.kind == TransactionRequestKind::TokenInitializeHolding) {
            ++count;
            LOGOS_ASSERT_TRUE(request.status == field::TransactionRequestStatus::Pending);
            LOGOS_ASSERT_TRUE(request.id == *id);
        }
    LOGOS_ASSERT_TRUE(count == 1);
    std::filesystem::remove_all(dir, ec);
}


namespace {

std::string recovered(const std::string& raw)
{
    return field::detail::txHashFromMalformed(raw);
}

} // namespace

LOGOS_TEST(malformed_hash_recovery_accepts_only_one_unambiguous_top_level_hash)
{
    const std::string a(64, 'a');
    const std::string b(64, 'b');
    const auto q = [](const std::string& v) { return "\"" + v + "\""; };

    // One top-level key, complete value (whitespace allowed): recovered.
    LOGOS_ASSERT_EQ(recovered("{\"success\":true,\"tx_hash\" : " + q(a) + ",\"secr"), a);
    // Only nested: not recovered.
    LOGOS_ASSERT_EQ(recovered("{\"fee\":{\"tx_hash\":" + q(a) + "},\"x\":"), std::string());
    LOGOS_ASSERT_EQ(recovered("{\"dry_run\":[{\"tx_hash\":" + q(a) + "}],\"x"), std::string());
    // Top-level plus a nested or a second top-level key: ambiguous.
    LOGOS_ASSERT_EQ(recovered("{\"tx_hash\":" + q(a) + ",\"fee\":{\"tx_hash\":" + q(b) + "},"),
                    std::string());
    LOGOS_ASSERT_EQ(recovered("{\"tx_hash\":" + q(a) + ",\"tx_hash\":" + q(b) + ",\"x"),
                    std::string());
    // Inside a string value it is text, not a key: the real key still wins.
    LOGOS_ASSERT_EQ(recovered("{\"error\":\"\\\"tx_hash\\\":" + std::string("\\\"") + b +
                              "\\\"\",\"tx_hash\":" + q(a) + ",\"x"),
                    a);
    // A string that only mentions it, with no real key: nothing.
    LOGOS_ASSERT_EQ(recovered("{\"error\":\"tx_hash " + a + "\",\"x"), std::string());
    // Truncated, short, non-hex or non-string values: nothing.
    LOGOS_ASSERT_EQ(recovered("{\"tx_hash\":\"" + a.substr(0, 40)), std::string());
    LOGOS_ASSERT_EQ(recovered("{\"tx_hash\":" + q(a.substr(0, 63)) + ",\"x"), std::string());
    LOGOS_ASSERT_EQ(recovered("{\"tx_hash\":" + q(std::string(64, 'z')) + ",\"x"), std::string());
    LOGOS_ASSERT_EQ(recovered("{\"tx_hash\":[" + q(a) + "],\"x"), std::string());
    LOGOS_ASSERT_EQ(recovered("{\"tx_hash\":null,\"x\":" + q(a)), std::string());
    // Not inside an object at all.
    LOGOS_ASSERT_EQ(recovered("\"tx_hash\":" + q(a)), std::string());
}

LOGOS_TEST(generic_submission_results_must_be_well_formed_public_results)
{
    const std::string hash(64, 'c');
    auto submitted = genericDryRun();
    submitted["is_dry_run"] = false;
    submitted["dry_run"] = nullptr;
    submitted["tx_hash"] = hash;
    const auto classify = [](const json& doc) {
        return field::classifyGenericSubmissionOutcome(
            true, field::redactGenericResultSecrets(doc.dump()));
    };

    // Clean: an ordinary accepted submission.
    const auto clean = classify(submitted);
    LOGOS_ASSERT_TRUE(clean.outcome == field::ExecutionOutcome::Accepted);
    LOGOS_ASSERT_EQ(clean.tx_hash, hash);

    // Secrets on an accepted submission: indeterminate, never success. The
    // well-formed top-level hash is kept so the request stays pollable.
    auto leaking = submitted;
    leaking["secrets"] = json::array({std::string(64, '7')});
    const auto leaked = classify(leaking);
    LOGOS_ASSERT_TRUE(leaked.outcome == field::ExecutionOutcome::Indeterminate);
    LOGOS_ASSERT_EQ(leaked.reason, std::string("generic_result_secrets_unexpected"));
    LOGOS_ASSERT_EQ(leaked.tx_hash, hash);

    // Secrets missing: indeterminate.
    auto missing = submitted;
    missing.erase("secrets");
    LOGOS_ASSERT_TRUE(classify(missing).outcome == field::ExecutionOutcome::Indeterminate);

    // A local rejection whose result is not well formed cannot prove that
    // nothing was sent: indeterminate, not rejected.
    json rejected = {{"success", false}, {"tx_hash", ""}, {"error", "send failed: wallet FFI error 26"},
                     {"is_dry_run", false}, {"dry_run", nullptr}, {"fee", nullptr}};
    rejected["secrets"] = json::array();
    LOGOS_ASSERT_TRUE(classify(rejected).outcome == field::ExecutionOutcome::Rejected);
    rejected["secrets"] = "x";
    LOGOS_ASSERT_TRUE(classify(rejected).outcome == field::ExecutionOutcome::Indeterminate);

    // Malformed: indeterminate with no reported hash, even when the text
    // holds one; the hash is kept only as unverified evidence.
    const std::string truncated = "{\"success\":true,\"tx_hash\":\"" + hash + "\",\"secre";
    const std::string sanitized = field::redactGenericResultSecrets(truncated);
    const auto malformed = field::classifyGenericSubmissionOutcome(true, sanitized);
    LOGOS_ASSERT_TRUE(malformed.outcome == field::ExecutionOutcome::Indeterminate);
    LOGOS_ASSERT_TRUE(malformed.tx_hash.empty());
    // Transport failure stays indeterminate.
    LOGOS_ASSERT_TRUE(field::classifyGenericSubmissionOutcome(false, "").outcome ==
                      field::ExecutionOutcome::Indeterminate);

    // The execution path uses this classifier for token submissions.
    const std::string impl = functionBody(
        "std::string FieldWalletModule::approval_execute_transaction_impl(");
    LOGOS_ASSERT_TRUE(impl.find("? field::classifyGenericSubmissionOutcome(error.ok(), lez_result)") !=
                      std::string::npos);
}

LOGOS_TEST(unverified_recovered_hash_is_never_polled_as_proof)
{
    const std::string hash(64, 'c');
    field::TransactionRequestStore store;
    const auto id = store.createWalletTokenInitializeHolding(
        kHolder, kDefinition, kProgram, "/sandbox/wallet/storage.json");
    LOGOS_ASSERT_TRUE(id.has_value());
    LOGOS_ASSERT_TRUE(store.beginExecution(*id));
    const std::string sanitized = field::redactGenericResultSecrets(
        "{\"success\":true,\"tx_hash\":\"" + hash + "\",\"secre");
    LOGOS_ASSERT_TRUE(store.markIndeterminate(*id, sanitized));

    const auto request = *store.find(*id);
    LOGOS_ASSERT_FALSE(field::pollableTxHash(request).has_value());
    // markIncluded needs a pollable hash: it can never be applied.
    LOGOS_ASSERT_FALSE(store.markIncluded(*id));
    const auto summary = field::walletRequestSummary(request);
    LOGOS_ASSERT_EQ(summary["kind"].get<std::string>(),
                    std::string("token_initialize_holding"));
    LOGOS_ASSERT_EQ(summary["destinationAccountId"].get<std::string>(), std::string());
    LOGOS_ASSERT_EQ(summary["amountLe16Hex"].get<std::string>(), std::string());
    LOGOS_ASSERT_EQ(summary["tokenDefinitionId"].get<std::string>(), kDefinition);
    LOGOS_ASSERT_EQ(summary["tokenProgramId"].get<std::string>(), kProgram);
    LOGOS_ASSERT_EQ(summary["txHash"].get<std::string>(), std::string());
    LOGOS_ASSERT_FALSE(summary["pollable"].get<bool>());
    LOGOS_ASSERT_EQ(summary["unverifiedTxHash"].get<std::string>(), hash);
    LOGOS_ASSERT_EQ(summary["outcome"].get<std::string>(), std::string("indeterminate"));
}

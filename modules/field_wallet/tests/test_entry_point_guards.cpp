#include <logos_test.h>

#include <cstdio>
#include <string>
#include <vector>

namespace {

// The module's own source, embedded at configure time (see CMakeLists.txt).
const std::string kModuleSource =
#include "fw_module_source.inc"
    ;

struct EntryPoint {
    std::string name;
    std::string body_start;
};

std::vector<EntryPoint> publicEntryPoints()
{
    std::vector<EntryPoint> found;
    const std::string marker = "\nstd::string FieldWalletModule::";
    std::size_t at = 0;
    while ((at = kModuleSource.find(marker, at)) != std::string::npos) {
        const std::size_t name_start = at + marker.size();
        const std::size_t name_end = kModuleSource.find('(', name_start);
        const std::string name = kModuleSource.substr(name_start, name_end - name_start);
        const std::size_t body = kModuleSource.find("\n{\n", name_end);
        at = name_end;
        if (name.rfind("wallet_", 0) != 0 && name.rfind("provider_", 0) != 0 &&
            name.rfind("approval_", 0) != 0)
            continue;
        found.push_back({name, kModuleSource.substr(body + 3, 200)});
    }
    return found;
}

} // namespace

LOGOS_TEST(every_entry_point_refuses_when_the_process_may_not_operate)
{
    const auto entries = publicEntryPoints();
    // Guard against the scan silently matching nothing.
    LOGOS_ASSERT_TRUE(entries.size() >= 39);
    for (const auto& entry : entries) {
        const std::string expected =
            "if (auto refused = refuseIfNotOperational(\"" + entry.name + "\"))";
        if (entry.body_start.find(expected) != 0 &&
            entry.body_start.find("    " + expected) != 0) {
            std::fprintf(stderr, "entry point without the operational guard: %s\n",
                         entry.name.c_str());
            LOGOS_ASSERT_TRUE(false);
        }
    }
}

LOGOS_TEST(operational_guard_requires_the_lock_and_completed_initialization)
{
    const std::size_t at = kModuleSource.find(
        "std::optional<std::string> FieldWalletModule::refuseIfNotOperational(");
    LOGOS_ASSERT_TRUE(at != std::string::npos);
    const std::string body = kModuleSource.substr(at, 600);
    LOGOS_ASSERT_TRUE(body.find("!instance_lock_.held() || instance_locked_out_") != std::string::npos);
    LOGOS_ASSERT_TRUE(body.find("account_persistence_.status()") != std::string::npos);
    LOGOS_ASSERT_TRUE(body.find("accountPersistenceRefusal(op, account_status)") != std::string::npos);
    // The lock is taken before any state is initialized, and a failure
    // returns before initialization.
    const std::size_t ready = kModuleSource.find("void FieldWalletModule::onContextReady()");
    const std::size_t lock = kModuleSource.find("instance_lock_.acquire(", ready);
    const std::size_t provider = kModuleSource.find("provider_state_.initialize(", ready);
    LOGOS_ASSERT_TRUE(lock != std::string::npos && provider != std::string::npos && lock < provider);
}

LOGOS_TEST(account_entry_points_use_the_tested_persistence_state)
{
    for (const std::string kind : {"public", "private"}) {
        const std::string method = "std::string FieldWalletModule::wallet_create_" + kind + "_account()";
        const std::size_t start = kModuleSource.find(method);
        LOGOS_ASSERT_TRUE(start != std::string::npos);
        const std::size_t end = kModuleSource.find(
            "\nstd::string FieldWalletModule::", start + method.size());
        const std::string body = kModuleSource.substr(start, end - start);
        LOGOS_ASSERT_TRUE(body.find("account_persistence_.createAndPersist(") != std::string::npos);
        LOGOS_ASSERT_TRUE(body.find("lez_core.create_account_" + kind) != std::string::npos);
        LOGOS_ASSERT_TRUE(body.find("lez_core.save(") != std::string::npos);
        LOGOS_ASSERT_TRUE(body.find("syncSavedWalletStorage(") != std::string::npos);
        LOGOS_ASSERT_TRUE(body.find("accountPersistenceRefusal(") != std::string::npos);
    }
}

LOGOS_TEST(account_inventory_endpoints_hold_a_verified_read_guard)
{
    for (const std::string method : {
             "wallet_status", "wallet_list_accounts", "wallet_get_balance",
             "wallet_sync",
             "provider_get_accounts", "provider_get_balance"}) {
        const auto start = kModuleSource.find("std::string FieldWalletModule::" + method + "(");
        LOGOS_ASSERT_TRUE(start != std::string::npos);
        const auto end = kModuleSource.find(
            "\nstd::string FieldWalletModule::", start + 1);
        const auto body = kModuleSource.substr(start, end - start);
        LOGOS_ASSERT_TRUE(body.find("account_persistence_.read()") != std::string::npos);
        LOGOS_ASSERT_TRUE(body.find("account_read.verified") != std::string::npos);
    }
}

namespace {

std::size_t occurrences(const std::string& haystack, const std::string& needle)
{
    std::size_t count = 0;
    for (std::size_t at = haystack.find(needle); at != std::string::npos;
         at = haystack.find(needle, at + needle.size()))
        ++count;
    return count;
}

} // namespace

LOGOS_TEST(module_never_removes_or_creates_wallet_paths_by_name)
{
    // Every removal goes through the anchored helpers (durable_file.h).
    LOGOS_ASSERT_EQ(occurrences(kModuleSource, "std::filesystem::remove("), std::size_t(0));
    LOGOS_ASSERT_EQ(occurrences(kModuleSource, "std::filesystem::remove_all("), std::size_t(0));
    LOGOS_ASSERT_EQ(occurrences(kModuleSource, "std::filesystem::rename("), std::size_t(0));
    LOGOS_ASSERT_EQ(occurrences(kModuleSource, "std::ofstream"), std::size_t(0));
    // Only two path-based directory creations remain, both for anchors:
    // the default wallet base folder and the module's own persistence folder.
    LOGOS_ASSERT_EQ(occurrences(kModuleSource, "create_directories("), std::size_t(2));
    LOGOS_ASSERT_TRUE(kModuleSource.find("fs::create_directories(base, ec);") != std::string::npos);
    LOGOS_ASSERT_TRUE(kModuleSource.find(
        "std::filesystem::create_directories(instancePersistencePath(), lock_dir_error);") != std::string::npos);
}


LOGOS_TEST(external_session_guard_precedes_wallet_mutation)
{
    struct GuardCase {
        const char* method;
        const char* boundary;
    };

    const GuardCase cases[] = {
        {"wallet_status", "defaultWalletPaths("},
        {"wallet_create", "writeWalletConfig("},
        {"wallet_create_named", "writeWalletConfig("},
        {"wallet_restore_named", "restore_gate_.begin("},
        {"wallet_open", "wallet_lock_.acquire("},
        {"wallet_switch", "wallet_lock_.acquire("}
    };

    for (const auto& entry : cases) {
        const auto start = kModuleSource.find(
            std::string("std::string FieldWalletModule::") +
            entry.method + "(");

        LOGOS_ASSERT_TRUE(start != std::string::npos);

        const auto end = kModuleSource.find(
            "\nstd::string FieldWalletModule::", start + 1);

        const auto body = kModuleSource.substr(start, end - start);

        const auto auth = body.find("isTrustedApprovalCaller(");
        const auto guard = body.find(
            "externalWalletRefusal(modules(), wallet_open_)");
        const auto boundary = body.find(entry.boundary);

        LOGOS_ASSERT_TRUE(auth != std::string::npos);
        LOGOS_ASSERT_TRUE(guard != std::string::npos);
        LOGOS_ASSERT_TRUE(boundary != std::string::npos);
        LOGOS_ASSERT_TRUE(auth < guard && guard < boundary);
    }
}

LOGOS_TEST(display_metadata_location_is_restricted_to_the_field_ui)
{
    const std::string marker = "\nstd::string FieldWalletModule::wallet_display_metadata_location()";
    const std::size_t at = kModuleSource.find(marker);
    LOGOS_ASSERT_TRUE(at != std::string::npos);
    const std::size_t end = kModuleSource.find("\nstd::string FieldWalletModule::", at + marker.size());
    const std::string body = kModuleSource.substr(at, end - at);
    LOGOS_ASSERT_TRUE(body.find("field::isTrustedApprovalCaller(logos::currentCaller())") != std::string::npos);
    LOGOS_ASSERT_TRUE(body.find("instancePersistencePath()") != std::string::npos);
    // No fallback to a host-wide location.
    LOGOS_ASSERT_TRUE(body.find("QStandardPaths") == std::string::npos);
    LOGOS_ASSERT_TRUE(body.find("getenv") == std::string::npos);
}

namespace {

std::string functionBody(const std::string& signature)
{
    const std::size_t at = kModuleSource.find(signature);
    if (at == std::string::npos)
        return {};
    const std::size_t open = kModuleSource.find("\n{\n", at);
    const std::size_t close = kModuleSource.find("\n}\n", open);
    return kModuleSource.substr(open, close - open);
}

std::size_t countOf(const std::string& text, const std::string& needle)
{
    std::size_t n = 0;
    for (std::size_t at = text.find(needle); at != std::string::npos;
         at = text.find(needle, at + needle.size()))
        ++n;
    return n;
}

} // namespace

LOGOS_TEST(execution_reaches_lez_only_through_the_eligibility_policy)
{
    const std::string impl = functionBody(
        "std::string FieldWalletModule::approval_execute_transaction_impl(");
    LOGOS_ASSERT_FALSE(impl.empty());

    const std::size_t gate = impl.find("if (!field::kTransactionSubmissionEnabled)");
    const std::size_t policy = impl.find("field::checkExecutionEligibility(");
    const std::size_t first_lez = impl.find("modules().lez_core.");
    const std::size_t first_transfer = impl.find("runEligibleTransfer(");
    LOGOS_ASSERT_TRUE(gate != std::string::npos);
    LOGOS_ASSERT_TRUE(policy != std::string::npos);
    LOGOS_ASSERT_TRUE(first_lez != std::string::npos);
    LOGOS_ASSERT_TRUE(first_transfer != std::string::npos);
    // The closed master switch comes first; the policy precedes every LEZ
    // call of the execution path, including the fee re-check dry run.
    LOGOS_ASSERT_TRUE(gate < policy);
    LOGOS_ASSERT_TRUE(policy < first_lez);
    LOGOS_ASSERT_TRUE(policy < first_transfer);
    // The execution path never uses the any-route preview simulation and
    // never calls a LEZ transfer directly.
    LOGOS_ASSERT_EQ(countOf(impl, "simulateLezTransfer("), std::size_t(0));
    LOGOS_ASSERT_EQ(countOf(impl, "lez_core.transfer_"), std::size_t(0));
    LOGOS_ASSERT_EQ(countOf(impl, "runEligibleTransfer("), std::size_t(2));
}

LOGOS_TEST(only_the_eligible_path_can_submit_supported_transfers)
{
    // Every LEZ transfer call in the module is in one of the two helpers.
    // (Wallet public transfers go through publicTransferCall, which picks
    // transfer_public or, for a verified first-credit key,
    // transfer_public_with_initial_key.)
    const std::string eligible = functionBody("std::string runEligibleTransfer(");
    const std::string simulate = functionBody("std::string simulateLezTransfer(");
    const std::string publicCall = functionBody("std::string publicTransferCall(");
    LOGOS_ASSERT_FALSE(eligible.empty());
    LOGOS_ASSERT_FALSE(simulate.empty());
    LOGOS_ASSERT_FALSE(publicCall.empty());
    const std::size_t total = countOf(kModuleSource, "lez_core.transfer_");
    LOGOS_ASSERT_EQ(countOf(eligible, "lez_core.transfer_") +
                        countOf(simulate, "lez_core.transfer_") +
                        countOf(publicCall, "lez_core.transfer_"),
                    total);
    LOGOS_ASSERT_EQ(countOf(publicCall, "lez_core.transfer_"), std::size_t(2));
    LOGOS_ASSERT_EQ(countOf(publicCall, "lez_core.transfer_public("), std::size_t(1));
    LOGOS_ASSERT_EQ(countOf(publicCall, "lez_core.transfer_public_with_initial_key("), std::size_t(1));
    // The eligible path takes the policy's token and permits only explicit routes.
    LOGOS_ASSERT_TRUE(eligible.find("const field::EligibleExecution& eligible") != std::string::npos ||
                      kModuleSource.find("const field::EligibleExecution& eligible,") != std::string::npos);
    LOGOS_ASSERT_EQ(countOf(eligible, "lez_core.transfer_"), std::size_t(3));
    LOGOS_ASSERT_EQ(countOf(eligible, "lez_core.transfer_shielded_owned("),
                    std::size_t(1));
    LOGOS_ASSERT_TRUE(eligible.find("!field::kShieldingSubmissionEnabled") !=
                      std::string::npos);
    // T30-B: the owned private route, behind its own switch and validation.
    LOGOS_ASSERT_EQ(countOf(eligible, "lez_core.transfer_private_owned("),
                    std::size_t(1));
    LOGOS_ASSERT_TRUE(eligible.find("!field::kPrivateTransferSubmissionEnabled") !=
                      std::string::npos);
    // T30-C: wallet-owned deshielding, behind its own switch and validation.
    LOGOS_ASSERT_EQ(countOf(eligible, "lez_core.transfer_deshielded("),
                    std::size_t(1));
    LOGOS_ASSERT_TRUE(eligible.find("!field::kDeshieldingSubmissionEnabled") !=
                      std::string::npos);
    LOGOS_ASSERT_TRUE(eligible.find("!field::isValidWalletDeshieldingRequest(request)") !=
                      std::string::npos);
    LOGOS_ASSERT_TRUE(eligible.find("!field::isValidWalletShieldingRequest(request)") !=
                      std::string::npos);
    LOGOS_ASSERT_EQ(countOf(eligible,
                    "fee_params_json, dry_run, &error,\n"
                    "            dry_run ? 0 : kShieldingProofTimeoutMs)"),
                    std::size_t(1));
    LOGOS_ASSERT_TRUE(eligible.find(
        "constexpr int kShieldingProofTimeoutMs = 15 * 60 * 1000;") !=
                      std::string::npos);
    LOGOS_ASSERT_EQ(countOf(eligible, "publicTransferCall("), std::size_t(1));
    // The preview simulation is always a dry run.
    LOGOS_ASSERT_EQ(countOf(simulate, "fee_params_json, true, &error)"), std::size_t(3));
    LOGOS_ASSERT_EQ(countOf(simulate, "publicTransferCall(logos_modules, request, fee_params_json, true, error)"),
                    std::size_t(1));
    LOGOS_ASSERT_EQ(countOf(simulate, "false"), std::size_t(0));
}

LOGOS_TEST(shielding_execution_revalidates_ownership_and_fee_policy)
{
    const std::string impl = functionBody(
        "std::string FieldWalletModule::approval_execute_transaction_impl(");
    LOGOS_ASSERT_FALSE(impl.empty());

    const auto ownership =
        impl.find("if (shielding && !shieldingStateCurrent())");
    const auto policy =
        impl.find("field::executionFeeSafetyPolicy(request->kind)");
    const auto barrier =
        impl.find("transaction_state_.beginExecution(request_id)");
    const auto feeCheck =
        impl.find("field::publicFeeSafetyError(");
    const auto recheck =
        impl.find("if (!fee_error && shielding && !shieldingStateCurrent())");
    const auto submit =
        impl.find("pinned_fee_params,\n        false, error, token_plan);");

    LOGOS_ASSERT_TRUE(ownership != std::string::npos);
    LOGOS_ASSERT_TRUE(policy != std::string::npos);
    LOGOS_ASSERT_TRUE(barrier != std::string::npos);
    LOGOS_ASSERT_TRUE(feeCheck != std::string::npos);
    LOGOS_ASSERT_TRUE(recheck != std::string::npos);
    LOGOS_ASSERT_TRUE(submit != std::string::npos);

    LOGOS_ASSERT_TRUE(ownership < barrier);
    LOGOS_ASSERT_TRUE(policy < barrier);
    LOGOS_ASSERT_TRUE(barrier < feeCheck);
    LOGOS_ASSERT_TRUE(feeCheck < recheck);
    LOGOS_ASSERT_TRUE(recheck < submit);

    LOGOS_ASSERT_TRUE(impl.find("recipient_route_mismatch") !=
                      std::string::npos);
    LOGOS_ASSERT_TRUE(impl.find("destination->account_kind == field::AccountKind::Private") !=
                      std::string::npos);
}

LOGOS_TEST(execution_is_serialized_behind_a_durable_barrier)
{
    const std::string impl = functionBody(
        "std::string FieldWalletModule::approval_execute_transaction_impl(");
    LOGOS_ASSERT_FALSE(impl.empty());

    const std::size_t policy = impl.find("field::checkExecutionEligibility(");
    const std::size_t slot = impl.find("field::ExclusiveOperation exclusive(transaction_state_);");
    const std::size_t first_lez = impl.find("modules().lez_core.");
    const std::size_t barrier = impl.find("transaction_state_.beginExecution(request_id)");
    const std::size_t first_transfer = impl.find("runEligibleTransfer(");
    LOGOS_ASSERT_TRUE(slot != std::string::npos);
    LOGOS_ASSERT_TRUE(barrier != std::string::npos);
    // Policy, then the exclusive slot, before any LEZ call.
    LOGOS_ASSERT_TRUE(policy < slot);
    LOGOS_ASSERT_TRUE(slot < first_lez);
    LOGOS_ASSERT_TRUE(slot < first_transfer);
    // The request is durably Executing before the final fee re-check (the
    // first call that could broadcast), and is begun exactly once.
    LOGOS_ASSERT_TRUE(barrier < first_transfer);
    LOGOS_ASSERT_EQ(countOf(impl, "beginExecution("), std::size_t(1));
    // The re-check outcome uses the conservative classifier; a provably
    // unsent result is the only way back to Pending.
    LOGOS_ASSERT_TRUE(impl.find("field::classifyRefreshOutcome(") != std::string::npos);
    // Back to Pending only after a proven dry run: on its NotSent outcome,
    // or when a check after it (balance, fee safety) refuses before submit.
    LOGOS_ASSERT_EQ(countOf(impl, "abortUnsentExecution("), std::size_t(2));
    const std::size_t not_sent = impl.find("field::RefreshOutcome::NotSent");
    const std::size_t first_abort = impl.find("abortUnsentExecution(");
    const std::size_t second_abort = impl.find("abortUnsentExecution(", first_abort + 1);
    LOGOS_ASSERT_TRUE(first_abort > not_sent);
    LOGOS_ASSERT_TRUE(second_abort > impl.find("field::publicFeeSafetyError("));
    LOGOS_ASSERT_TRUE(second_abort < impl.find("pinned_fee_params,\n        false, error, token_plan);"));
}

LOGOS_TEST(wallet_and_review_changes_take_the_exclusive_slot)
{
    // No wallet, zone or fee review change can interleave with an execution.
    for (const char* name : {"wallet_open", "wallet_switch", "wallet_create",
                             "wallet_create_named", "wallet_restore_named",
                             "wallet_bind_zone", "wallet_review_transfer_with_tip"}) {
        const std::string body = functionBody(
            std::string("std::string FieldWalletModule::") + name + "(");
        const std::size_t guard = body.find("refuseIfNotOperational(");
        const std::size_t caller = body.find("isTrustedApprovalCaller(");
        const std::size_t slot = body.find("field::ExclusiveOperation exclusive(transaction_state_);");
        const std::size_t first_lez = body.find("lez_core.");
        // Taken only by an authorized caller, so others cannot hold it.
        if (body.empty() || slot == std::string::npos || guard > slot ||
            caller == std::string::npos || caller > slot ||
            (first_lez != std::string::npos && slot > first_lez) ||
            body.find("if (!exclusive.acquired())") == std::string::npos) {
            std::fprintf(stderr, "entry point without the exclusive slot: %s\n", name);
            LOGOS_ASSERT_TRUE(false);
        }
    }
}

LOGOS_TEST(public_fee_safety_brackets_the_final_dry_run)
{
    const std::string impl = functionBody(
        "std::string FieldWalletModule::approval_execute_transaction_impl(");
    // The final dry run and the submission pass the same pinned parameters.
    LOGOS_ASSERT_EQ(countOf(impl, "runEligibleTransfer(modules(), *eligible, pinned_fee_params,\n                                true,"),
                    std::size_t(1));
    LOGOS_ASSERT_TRUE(impl.find("modules(), *eligible,\n        pinned_fee_params,\n        false, error, token_plan);") !=
                      std::string::npos);
    LOGOS_ASSERT_EQ(countOf(impl, "pinnedFeeParamsJson("), std::size_t(1));

    const std::size_t slot = impl.find("field::ExclusiveOperation exclusive(transaction_state_);");
    const std::size_t revalidate = impl.find("field::executionRequestUnchanged(");
    const std::size_t reviewed_check = impl.find("field::reviewedFeeSafetyError(");
    const std::size_t barrier = impl.find("transaction_state_.beginExecution(request_id)");
    const std::size_t dry_run = impl.find("runEligibleTransfer(modules(), *eligible, pinned_fee_params,\n                                true,");
    const std::size_t full_check = impl.find("field::publicFeeSafetyError(");
    const std::size_t submit = impl.find("pinned_fee_params,\n        false, error, token_plan);");
    LOGOS_ASSERT_TRUE(slot < revalidate);
    LOGOS_ASSERT_TRUE(revalidate < reviewed_check);
    LOGOS_ASSERT_TRUE(reviewed_check < barrier);
    LOGOS_ASSERT_TRUE(barrier < dry_run);
    LOGOS_ASSERT_TRUE(dry_run < full_check);
    LOGOS_ASSERT_TRUE(full_check < submit);
    // The production policy is the only one used.
    LOGOS_ASSERT_EQ(countOf(kModuleSource, "field::executionFeeSafetyPolicy(request->kind)"), std::size_t(1));
}

LOGOS_TEST(account_creation_takes_the_exclusive_slot_before_wallet_checks)
{
    for (const char* name : {"wallet_create_public_account", "wallet_create_private_account"}) {
        const std::string body = functionBody(
            std::string("std::string FieldWalletModule::") + name + "(");
        const std::size_t caller = body.find("isTrustedApprovalCaller(");
        const std::size_t slot = body.find("field::ExclusiveOperation exclusive(transaction_state_);");
        const std::size_t wallet_check = body.find("if (!wallet_open_)");
        const std::size_t first_lez = body.find("lez_core.");
        if (body.empty() || slot == std::string::npos || caller > slot ||
            wallet_check == std::string::npos || slot > wallet_check ||
            first_lez == std::string::npos || slot > first_lez) {
            std::fprintf(stderr, "account creation without the exclusive slot: %s\n", name);
            LOGOS_ASSERT_TRUE(false);
        }
    }
}

LOGOS_TEST(fee_preview_simulates_behind_the_barrier_with_the_users_tip)
{
    const std::string review = functionBody(
        "std::string FieldWalletModule::wallet_review_transfer_with_tip(");
    LOGOS_ASSERT_FALSE(review.empty());
    const std::size_t slot = review.find("field::ExclusiveOperation exclusive(transaction_state_);");
    const std::size_t route = review.find("fee_preview_route_unsupported");
    const std::size_t barrier = review.find("transaction_state_.beginExecution(request_id)");
    const std::size_t simulate = review.find("simulateLezTransfer(");
    const std::size_t classify = review.find("field::classifyPreviewOutcome(");
    const std::size_t validate = review.find("field::previewFeeSafetyError(");
    const std::size_t persist = review.find("completeUnsentPreview(");
    LOGOS_ASSERT_TRUE(slot < route);
    LOGOS_ASSERT_TRUE(route < barrier);
    // The barrier is durable before the simulation, never after it.
    LOGOS_ASSERT_TRUE(barrier < simulate);
    LOGOS_ASSERT_EQ(countOf(review, "beginExecution("), std::size_t(1));
    LOGOS_ASSERT_TRUE(simulate < classify);
    LOGOS_ASSERT_TRUE(classify < validate);
    LOGOS_ASSERT_TRUE(validate < persist);
    // The user's explicit, validated tip (zero by default), never wallet
    // defaults; the review is persisted only through the validated, atomic
    // completion, which checks the review declares that tip.
    LOGOS_ASSERT_TRUE(review.find("auto preview_params = field::previewFeeParamsJson(tip);") != std::string::npos &&
        review.find("params[\"payer\"] = request->account_id;") != std::string::npos &&
        review.find("params[\"payer_is_public\"] = true;") != std::string::npos &&
        review.find("simulateLezTransfer(\n        modules(), *request, preview_params, error, token_plan);") != std::string::npos &&
        review.find("transaction_state_.beginExecution(request_id)") <
            review.find("auto preview_params = field::previewFeeParamsJson(tip);") &&
        review.find("auto preview_params = field::previewFeeParamsJson(tip);") <
            review.find("simulateLezTransfer("));
    LOGOS_ASSERT_TRUE(review.find("if (!field::isValidTip(tip))") <
                      review.find("field::ExclusiveOperation exclusive(transaction_state_);"));
    LOGOS_ASSERT_TRUE(review.find("field::previewFeeSafetyError(*request, *preview.review, tip)") !=
                      std::string::npos);
    // The zero-tip entry point only delegates.
    const std::string plain = functionBody("std::string FieldWalletModule::wallet_review_transfer(");
    LOGOS_ASSERT_TRUE(plain.find("return wallet_review_transfer_with_tip(request_id, \"0\");") !=
                      std::string::npos);
    LOGOS_ASSERT_EQ(countOf(review, "attachFeeReview("), std::size_t(0));
    // No fee policy gates previews.
    LOGOS_ASSERT_EQ(countOf(review, "FeeSafetyPolicy"), std::size_t(0));
    // simulateLezTransfer has no other caller.
    LOGOS_ASSERT_EQ(countOf(kModuleSource, "simulateLezTransfer("), std::size_t(2));
}

LOGOS_TEST(wallet_status_mirrors_the_execution_gates_without_opening_them)
{
    const std::string status = functionBody(
        "std::string FieldWalletModule::wallet_status(");
    LOGOS_ASSERT_FALSE(status.empty());
    const std::size_t caller = status.find("field::isTrustedApprovalCaller(caller)");
    const std::size_t mirror = status.find("field::productionExecutionAvailability(testnetSubmissionEnvironment(");
    LOGOS_ASSERT_TRUE(caller != std::string::npos);
    LOGOS_ASSERT_TRUE(mirror != std::string::npos);
    // Published only to the trusted UI caller.
    LOGOS_ASSERT_TRUE(caller < mirror);
    // Read-only: status never reaches an execution or transfer path.
    LOGOS_ASSERT_EQ(countOf(status, "approval_execute_transaction_impl("), std::size_t(0));
    LOGOS_ASSERT_EQ(countOf(status, "runEligibleTransfer("), std::size_t(0));
    LOGOS_ASSERT_EQ(countOf(status, "beginExecution("), std::size_t(0));

    // The wallet-owned confirmation enters execution with the Wallet origin
    // and no PIN; the provider entry stays a separate origin.
    const std::string wallet = functionBody(
        "std::string FieldWalletModule::wallet_execute_transaction(");
    LOGOS_ASSERT_TRUE(wallet.find(
        "approval_execute_transaction_impl(\n        request_id,\n        nullptr,\n"
        "        field::TransactionOrigin::Wallet);") != std::string::npos);
}

LOGOS_TEST(equivalent_transfer_protection_guards_preparation_preview_and_execution)
{
    const std::string prepare = functionBody(
        "std::string FieldWalletModule::preparePublicTransferRequest(");
    LOGOS_ASSERT_TRUE(prepare.find("wallet_scope,\n            &equivalent,\n            destination_initial_key);") !=
                      std::string::npos);
    LOGOS_ASSERT_TRUE(prepare.find("\"equivalent_transfer_unresolved\"") != std::string::npos);

    for (const char* signature : {
             "std::string FieldWalletModule::wallet_review_transfer_with_tip(",
             "std::string FieldWalletModule::approval_execute_transaction_impl("}) {
        const std::string body = functionBody(signature);
        LOGOS_ASSERT_FALSE(body.empty());
        const std::size_t check = body.find("transaction_state_.equivalentUnresolvedTransfer(request_id)");
        const std::size_t barrier = body.find("transaction_state_.beginExecution(request_id)");
        LOGOS_ASSERT_TRUE(check != std::string::npos);
        LOGOS_ASSERT_TRUE(barrier != std::string::npos);
        // Reported before the barrier; the barrier itself re-checks atomically.
        LOGOS_ASSERT_TRUE(check < barrier);
        LOGOS_ASSERT_TRUE(countOf(body, "\"equivalent_transfer_unresolved\"") >= 2);
    }
}

LOGOS_TEST(testnet_environment_gate_follows_the_master_switch_on_every_execution)
{
    const std::string impl = functionBody(
        "std::string FieldWalletModule::approval_execute_transaction_impl(");
    const std::size_t master = impl.find("if (!field::kTransactionSubmissionEnabled)");
    const std::size_t testnet = impl.find("field::configuredSubmissionRefusal(");
    const std::size_t zone = impl.find("if (verified_zone_id_.empty())");
    const std::size_t policy = impl.find("field::checkExecutionEligibility(");
    LOGOS_ASSERT_TRUE(master != std::string::npos && testnet != std::string::npos);
    LOGOS_ASSERT_TRUE(master < testnet);
    LOGOS_ASSERT_TRUE(testnet < zone);
    LOGOS_ASSERT_TRUE(testnet < policy);
    LOGOS_ASSERT_EQ(countOf(impl, "field::configuredSubmissionRefusal("), std::size_t(1));
    // The same gate, including the live isolation checkpoint, runs at entry,
    // right before the durable barrier and right before submission (sharing
    // the post-dry-run return-to-Pending path).
    LOGOS_ASSERT_EQ(countOf(impl, "testnetGate()"), std::size_t(3));
    const std::size_t first_gate = impl.find("testnetGate()");
    const std::size_t second_gate = impl.find("testnetGate()", first_gate + 1);
    const std::size_t third_gate = impl.find("testnetGate()", second_gate + 1);
    LOGOS_ASSERT_TRUE(first_gate < zone);
    LOGOS_ASSERT_TRUE(second_gate < impl.find("transaction_state_.beginExecution(request_id)"));
    LOGOS_ASSERT_TRUE(second_gate > impl.find("field::reviewedFeeSafetyError("));
    LOGOS_ASSERT_TRUE(third_gate > impl.find("field::publicFeeSafetyError("));
    LOGOS_ASSERT_TRUE(third_gate < impl.find("pinned_fee_params,\n        false, error, token_plan);"));
    LOGOS_ASSERT_TRUE(impl.find("if (!fee_error)\n            fee_error = testnetGate();") != std::string::npos);
    // The environment is read afresh, never cached in the module.
    const std::string env = functionBody(
        "field::TestnetSubmissionEnvironment testnetSubmissionEnvironment(");
    LOGOS_ASSERT_TRUE(env.find("std::getenv(field::kTestnetSubmissionEnv)") != std::string::npos);
    LOGOS_ASSERT_TRUE(env.find("configuredDisposableRoot()") != std::string::npos);
    // The checkpoint is read from this session's environment and file.
    LOGOS_ASSERT_TRUE(env.find("std::getenv(field::kTestnetSessionEnv)") != std::string::npos);
    LOGOS_ASSERT_TRUE(env.find("field::readTestnetAuthorization(") != std::string::npos);
    LOGOS_ASSERT_TRUE(env.find("field::processAlive") != std::string::npos);
    // Only the build definition can open the master switch.
    LOGOS_ASSERT_EQ(countOf(kModuleSource, "FIELD_WALLET_TESTNET_SUBMISSION_BUILD"), std::size_t(0));
}


LOGOS_TEST(wallet_sync_is_authorized_serialized_and_persisted)
{
    const std::string body = functionBody(
        "std::string FieldWalletModule::wallet_sync(");
    LOGOS_ASSERT_FALSE(body.empty());

    const auto caller = body.find("field::isTrustedApprovalCaller(");
    const auto slot = body.find("field::ExclusiveOperation exclusive(");
    const auto scope = body.find("expected_storage_path != current_storage_path_");
    const auto sync = body.find("syncWalletToChainTipInBatches(");
    const auto save = body.find("modules().lez_core.save(");
    const auto durable = body.find("syncSavedWalletStorage(");

    for (const auto position : {caller, slot, scope, sync, save, durable})
        LOGOS_ASSERT_TRUE(position != std::string::npos);

    LOGOS_ASSERT_TRUE(caller < slot && slot < scope && scope < sync);
    LOGOS_ASSERT_TRUE(sync < save && save < durable);
    LOGOS_ASSERT_EQ(countOf(body, "lez_core.transfer_"), std::size_t(0));
    LOGOS_ASSERT_EQ(countOf(body, "syncWalletToChainTipInBatches("), std::size_t(1));
}


LOGOS_TEST(wallet_sync_batches_are_bounded_and_verified)
{
    const std::string body = functionBody(
        "bool syncWalletToChainTipInBatches(");
    LOGOS_ASSERT_FALSE(body.empty());
    LOGOS_ASSERT_TRUE(body.find("std::min(batch, tip - cursor)") !=
                      std::string::npos);
    LOGOS_ASSERT_TRUE(body.find("batch / 2") != std::string::npos);
    LOGOS_ASSERT_TRUE(body.find("batch == 1") != std::string::npos);
    LOGOS_ASSERT_TRUE(body.find("observed < target") != std::string::npos);
    LOGOS_ASSERT_TRUE(body.find("if (!error.ok())") != std::string::npos);
    LOGOS_ASSERT_TRUE(body.find("return cursor == tip;") !=
                      std::string::npos);
}

LOGOS_TEST(unjournaled_submission_results_are_kept_as_quarantine_evidence)
{
    // Every point where a submission result could not be journaled keeps
    // the raw result (with any transaction hash) in the quarantine sidecar,
    // so recovery after a restart can poll it.
    const std::string impl = functionBody(
        "std::string FieldWalletModule::approval_execute_transaction_impl(");
    const std::size_t submit = impl.find("pinned_fee_params,\n        false, error, token_plan);");
    LOGOS_ASSERT_TRUE(submit != std::string::npos);
    const std::string after = impl.substr(submit);
    LOGOS_ASSERT_EQ(countOf(after, "transaction_state_.quarantine(request_id, lez_result)"),
                    std::size_t(5));
}

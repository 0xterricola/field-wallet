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
        const std::size_t body = kModuleSource.find('{', name_end);
        if (body == std::string::npos) break;
        at = name_end;
        if (name.rfind("wallet_", 0) != 0 && name.rfind("provider_", 0) != 0 &&
            name.rfind("approval_", 0) != 0)
            continue;
        const auto first = kModuleSource.find_first_not_of(" \t\r\n", body + 1);
        found.push_back({name, first == std::string::npos ? std::string{} : kModuleSource.substr(first, 200)});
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
        // Accept the equally strict compact spelling used by new typed token
        // endpoints, including its immediate refusal return. Both must begin
        // the function body; no arbitrary search past another operation.
        const std::string compact =
            "if(auto r=refuseIfNotOperational(\"" + entry.name + "\"))return *r;";
        const std::string compact_refused =
            "if(auto refused=refuseIfNotOperational(\"" + entry.name + "\"))return *refused;";
        if (entry.body_start.find(expected) != 0 &&
            entry.body_start.find("    " + expected) != 0 &&
            entry.body_start.find(compact) != 0 &&
            entry.body_start.find("    " + compact) != 0 &&
            entry.body_start.find(compact_refused) != 0 &&
            entry.body_start.find("    " + compact_refused) != 0) {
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
    const std::string body = kModuleSource.substr(at, kModuleSource.find("\n}\n", at) - at);
    LOGOS_ASSERT_TRUE(body.find("!instance_lock_.held() || instance_locked_out_") != std::string::npos);
    LOGOS_ASSERT_TRUE(body.find("migration_blocked_") != std::string::npos);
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
             "wallet_get_receive_details", "wallet_sync",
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

LOGOS_TEST(receive_details_only_read_and_bind_the_answer_to_the_zone)
{
    const std::string name = "std::string FieldWalletModule::wallet_get_receive_details(";
    const auto start = kModuleSource.find(name);
    LOGOS_ASSERT_TRUE(start != std::string::npos);
    const auto end = kModuleSource.find("\nstd::string FieldWalletModule::", start + 1);
    const std::string b = kModuleSource.substr(start, end - start);

    // Owned, public, trusted caller, open wallet.
    for (const std::string guard : {"isTrustedApprovalCaller(", "if (!wallet_open_)",
                                    "field::findOwnedAccount(", "\"account_not_public\""})
        LOGOS_ASSERT_TRUE(b.find(guard) != std::string::npos);

    // Exactly the three official LEZ Core 0.8.1 reads, plus the inventory.
    std::size_t lez_calls = 0;
    for (std::size_t at = b.find("lez_core."); at != std::string::npos; at = b.find("lez_core.", at + 1))
        ++lez_calls;
    LOGOS_ASSERT_EQ(lez_calls, std::size_t(3));
    LOGOS_ASSERT_TRUE(b.find("lez_core.get_account_public(lower_id,") != std::string::npos);
    LOGOS_ASSERT_TRUE(b.find("lez_core.get_balance(lower_id, true,") != std::string::npos);
    LOGOS_ASSERT_TRUE(b.find("lez_core.get_public_account_initial_key(lower_id,") != std::string::npos);
    for (const std::string forbidden : {"transfer", "send", "save(", "sign", "beginExecution",
                                        "persistMutation", "create_account"})
        LOGOS_ASSERT_TRUE(b.find("lez_core." + forbidden) == std::string::npos &&
                          b.find(forbidden + "(") == std::string::npos);

    // LEZ Core is asked only with a verified zone, and the answer stands only
    // if the zone and the wallet are unchanged after the reads.
    const auto before = b.find("const std::string zone_before = verified_zone_id_;");
    const auto ask = b.find("if (!zone_before.empty() && !scope_before.empty()) {");
    const auto after = b.find("verified_zone_id_ == zone_before &&\n        activeWalletScope() == scope_before;");
    LOGOS_ASSERT_TRUE(before != std::string::npos && ask != std::string::npos && after != std::string::npos);
    LOGOS_ASSERT_TRUE(before < ask && ask < b.find("lez_core.get_account_public(lower_id,"));
    LOGOS_ASSERT_TRUE(b.find("reads.key_call_ok = key_error.ok();") < after);
    LOGOS_ASSERT_TRUE(after < b.find("field::classifyReceiveDetails(reads, lower_id)"));
}

LOGOS_TEST(local_devnet_checks_sit_before_every_effect)
{
    auto body = [](const std::string& name) {
        const auto start = kModuleSource.find("std::string FieldWalletModule::" + name + "(");
        LOGOS_ASSERT_TRUE(start != std::string::npos);
        const auto end = kModuleSource.find("\nstd::string FieldWalletModule::", start + 1);
        return kModuleSource.substr(start, end - start);
    };
    auto before = [](const std::string& b, const std::string& first, const std::string& second) {
        const auto a = b.find(first), c = b.find(second);
        return a != std::string::npos && c != std::string::npos && a < c;
    };

    // Open: no wallet path reaches LEZ Core before the devnet preflight.
    const std::string open = body("wallet_open");
    LOGOS_ASSERT_TRUE(before(open, "lifecycle.code", "devnetPreflight(walletRuntime(), config_path, storage_path, false)"));
    LOGOS_ASSERT_TRUE(before(open, "devnetPreflight(walletRuntime(), config_path, storage_path, false)",
                             "walletRuntime().lez_core.open("));
    LOGOS_ASSERT_TRUE(before(open, "devnetPreflight(", "std::filesystem::exists("));

    // Every submission decision (entry, barrier, submission) goes through the
    // shared environment, whose devnet branch re-runs the full preflight with
    // LEZ Core's loaded endpoint and returns before any testnet logic.
    const auto env_start = kModuleSource.find("field::TestnetSubmissionEnvironment testnetSubmissionEnvironment(");
    const std::string env = kModuleSource.substr(env_start, kModuleSource.find("\n}\n", env_start) - env_start);
    LOGOS_ASSERT_TRUE(before(env, "#if defined(FIELD_WALLET_LOCAL_DEVNET_BUILD)",
                             "devnetPreflight(logos_modules, config_path, storage_path, true)"));
    LOGOS_ASSERT_TRUE(before(env, "devnetPreflight(logos_modules, config_path, storage_path, true)",
                             "    return env;\n#endif"));
    LOGOS_ASSERT_TRUE(before(env, "    return env;\n#endif", "if constexpr (field::kTestnetReleaseBuild)"));
    LOGOS_ASSERT_TRUE(env.find("env.verified_zone_id.clear();") != std::string::npos);

    // The preflight observes the chain itself and checks the endpoint first.
    const auto pre_start = kModuleSource.find("const char* devnetPreflight(");
    const std::string pre = kModuleSource.substr(pre_start, kModuleSource.find("\n}\n", pre_start) - pre_start);
    for (const std::string step : {"field::strictDevnetRoot(", "field::devnetPinFrom(",
                                   "field::strictDevnetFile(*root, config_path)",
                                   "field::strictDevnetFile(*root, storage_path)",
                                   "get_sequencer_addr(", "field::observeChain(",
                                   "field::loopbackRpc("})
        LOGOS_ASSERT_TRUE(pre.find(step) != std::string::npos);
    LOGOS_ASSERT_TRUE(before(pre, "field::strictDevnetRoot(", "field::observeChain("));
    LOGOS_ASSERT_TRUE(before(pre, "devnet_chain_unobserved", "field::observeChain("));

    // Zone binding in devnet: observed, never a shipped pin.
    const auto zb = kModuleSource.find("void FieldWalletModule::refreshZoneBinding()");
    const std::string zone = kModuleSource.substr(zb, kModuleSource.find("\n}\n", zb) - zb);
    const auto devnet_at = zone.find("#if defined(FIELD_WALLET_LOCAL_DEVNET_BUILD)");
    LOGOS_ASSERT_TRUE(devnet_at != std::string::npos);
    const auto devnet_branch = zone.substr(devnet_at, zone.find("#else", devnet_at) - devnet_at);
    LOGOS_ASSERT_TRUE(before(devnet_branch, "field::observeChain(", "field::evaluateZoneBinding("));
    LOGOS_ASSERT_TRUE(devnet_branch.find("zonePinForSequencer") == std::string::npos);
    LOGOS_ASSERT_TRUE(devnet_branch.find("kZonePins") == std::string::npos);

    // Every other lifecycle and transaction route is refused outright.
    for (const auto& [name, op] : std::vector<std::pair<std::string, std::string>>{
             {"wallet_create_named", "create_named"}, {"wallet_restore_named", "restore_named"},
             {"wallet_create", "create"}, {"wallet_switch", "switch"},
             {"wallet_bind_zone", "bind_zone"},
             {"wallet_prepare_shielding_transfer", "prepare_shielding_transfer"},
             {"wallet_review_transfer_with_buffer", "review_transfer"}}) {
        const std::string b = body(name);
        // The two reviewed-route entries stay open only in the devnet
        // all-routes variant (disposable loopback chain, never packaged).
        const bool route = op == "prepare_shielding_transfer" || op == "review_transfer";
        const std::string guard = route
            ? "#if defined(FIELD_WALLET_LOCAL_DEVNET_BUILD) && !defined(FIELD_WALLET_LOCAL_DEVNET_ALL_ROUTES)\n"
            : "#if defined(FIELD_WALLET_LOCAL_DEVNET_BUILD)\n";
        const std::string refuse = guard +
            "    // Local devnet: one provisioned fixture wallet, Public Send only.\n"
            "    return devnetRouteDisabled(\"" + op + "\");\n#endif";
        LOGOS_ASSERT_TRUE(b.find(refuse) != std::string::npos);
        LOGOS_ASSERT_TRUE(before(b, "refuseIfNotOperational(", refuse));
        // Immediately after the operational check: nothing else runs first.
        const auto after = b.find("return *refused;", b.find("refuseIfNotOperational(")) + 16;
        const std::string between = b.substr(after, b.find(refuse) - after);
        LOGOS_ASSERT_TRUE(between.find_first_not_of(" \n") == std::string::npos);
    }
    const std::string impl = body("approval_execute_transaction_impl");
    LOGOS_ASSERT_TRUE(before(impl, "if (keycard_pin != nullptr)\n        return devnetRouteDisabled(\"execute_transaction\");",
                             "transaction_state_.beginExecution("));

    // Ordinary builds compile none of it: every devnet use is preprocessed out.
    for (const std::string use : {"devnetPreflight(", "devnetRouteDisabled(", "field::kDevnet",
                                  "field::observeChain(", "field::devnetPinFrom("}) {
        for (auto at = kModuleSource.find(use); at != std::string::npos; at = kModuleSource.find(use, at + 1)) {
            const auto opened = kModuleSource.rfind("#if defined(FIELD_WALLET_LOCAL_DEVNET_BUILD)", at);
            const auto closed = kModuleSource.rfind("#endif", at);
            const auto other = kModuleSource.rfind("#else", at);
            LOGOS_ASSERT_TRUE(opened != std::string::npos &&
                              (closed == std::string::npos || closed < opened) &&
                              (other == std::string::npos || other < opened));
        }
    }
    LOGOS_ASSERT_TRUE(kModuleSource.find("kLocalDevnetBuild") == std::string::npos);

    // The release marker exists only in the devnet preprocessor branch.
    const auto marker = kModuleSource.find("field::kDevnetBuildMarker");
    LOGOS_ASSERT_TRUE(marker != std::string::npos);
    const auto opened = kModuleSource.rfind("#if defined(FIELD_WALLET_LOCAL_DEVNET_BUILD)", marker);
    const auto closed = kModuleSource.rfind("#endif", marker);
    LOGOS_ASSERT_TRUE(opened != std::string::npos && (closed == std::string::npos || closed < opened));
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
        {"wallet_open", "walletRuntime().lez_core.open("},
        {"wallet_switch", "walletRuntime().lez_core.open("}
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
            "externalWalletRefusal(walletRuntime(), wallet_open_)");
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
    const std::size_t first_lez = impl.find("walletRuntime().lez_core.");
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
    const std::string eligible = functionBody("std::string runEligibleTransfer(");
    const std::string simulate = functionBody("std::string simulateLezTransfer(");
    LOGOS_ASSERT_FALSE(eligible.empty());
    LOGOS_ASSERT_FALSE(simulate.empty());
    const std::size_t total = countOf(kModuleSource, "lez_core.transfer_");
    LOGOS_ASSERT_EQ(countOf(eligible, "lez_core.transfer_") +
                        countOf(simulate, "lez_core.transfer_"),
                    total);
    // The eligible path takes the policy's token and permits only explicit
    // routes: transfer_public, and, for wallet-owned requests,
    // transfer_shielded_owned, transfer_private_owned and transfer_deshielded,
    // plus the foreign sends (transfer_shielded, transfer_private and a
    // second transfer_deshielded), each behind its own switch and validity.
    LOGOS_ASSERT_TRUE(eligible.find("const field::EligibleExecution& eligible") != std::string::npos ||
                      kModuleSource.find("const field::EligibleExecution& eligible,") != std::string::npos);
    LOGOS_ASSERT_EQ(countOf(eligible, "lez_core.transfer_"), std::size_t(7));
    LOGOS_ASSERT_EQ(countOf(eligible, "lez_core.transfer_shielded("), std::size_t(1));
    LOGOS_ASSERT_EQ(countOf(eligible, "lez_core.transfer_private("), std::size_t(1));
    LOGOS_ASSERT_TRUE(eligible.find("!field::kForeignPrivateSendSubmissionEnabled") != std::string::npos);
    LOGOS_ASSERT_TRUE(eligible.find("!field::kForeignDeshieldingSubmissionEnabled") != std::string::npos);
    LOGOS_ASSERT_TRUE(eligible.find("!field::isValidWalletForeignDeshieldingRequest(request)") != std::string::npos);
    LOGOS_ASSERT_TRUE(eligible.find("field::foreignRecipientKeysJson(request)") != std::string::npos);
    LOGOS_ASSERT_EQ(countOf(eligible, "lez_core.transfer_public("), std::size_t(1));
    LOGOS_ASSERT_EQ(countOf(eligible, "lez_core.transfer_shielded_owned("),
                    std::size_t(1));
    LOGOS_ASSERT_EQ(countOf(eligible, "lez_core.transfer_private_owned("),
                    std::size_t(1));
    LOGOS_ASSERT_EQ(countOf(eligible, "lez_core.transfer_deshielded("),
                    std::size_t(2));
    LOGOS_ASSERT_TRUE(eligible.find("!field::kPrivateTransferSubmissionEnabled") !=
                      std::string::npos);
    LOGOS_ASSERT_TRUE(eligible.find("!field::isValidWalletPrivateTransferRequest(request)") !=
                      std::string::npos);
    LOGOS_ASSERT_TRUE(eligible.find("!field::kDeshieldingSubmissionEnabled") !=
                      std::string::npos);
    LOGOS_ASSERT_TRUE(eligible.find("!field::isValidWalletDeshieldingRequest(request)") !=
                      std::string::npos);
    LOGOS_ASSERT_TRUE(eligible.find("!field::kShieldingSubmissionEnabled") !=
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
    // The preview simulation is always a dry run.
    LOGOS_ASSERT_EQ(countOf(simulate, "fee_params_json, true, &error)"), std::size_t(7));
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
        impl.find("transaction_state_.beginExecution(request_id, true)");
    const auto feeCheck =
        impl.find("field::publicFeeSafetyError(");
    const auto recheck =
        impl.find("if (!fee_error && shielding && !shieldingStateCurrent())");
    const auto submit =
        impl.find("pinned_fee_params,\n        false, error);");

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
    const std::size_t first_lez = impl.find("walletRuntime().lez_core.");
    const std::size_t barrier = impl.find("transaction_state_.beginExecution(request_id, true)");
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
    // Back to Pending only when nothing could have been sent: for Public
    // Send, an unsigned balance check before its single submission; for
    // reviewed routes, a proven dry run's NotSent outcome or a check after it
    // (balance, fee safety) refusing before submit.
    LOGOS_ASSERT_EQ(countOf(impl, "abortUnsentExecution("), std::size_t(4));
    const std::size_t not_sent = impl.find("field::RefreshOutcome::NotSent");
    const std::size_t first_abort = impl.find("abortUnsentExecution(");
    const std::size_t second_abort = impl.find("abortUnsentExecution(", first_abort + 1);
    const std::size_t third_abort = impl.find("abortUnsentExecution(", second_abort + 1);
    const std::size_t fourth_abort = impl.find("abortUnsentExecution(", third_abort + 1);
    LOGOS_ASSERT_TRUE(first_abort > impl.find("field::userMaximumReviewError("));
    LOGOS_ASSERT_TRUE(first_abort < first_transfer);
    // The additional refusal is a pure binding/fee read, before any FFI transfer.
    const auto modeled = impl.find("auto modeled=foreignPrivatePublicFee(*request);");
    LOGOS_ASSERT_TRUE(barrier < modeled && modeled < second_abort && second_abort < first_transfer);
    LOGOS_ASSERT_TRUE(third_abort > not_sent);
    LOGOS_ASSERT_TRUE(fourth_abort > impl.find("field::publicFeeSafetyError("));
    LOGOS_ASSERT_TRUE(fourth_abort < impl.find("pinned_fee_params,\n        false, error);"));
}

LOGOS_TEST(wallet_and_review_changes_take_the_exclusive_slot)
{
    // No wallet, zone or fee review change can interleave with an execution.
    for (const char* name : {"wallet_open", "wallet_switch", "wallet_create",
                             "wallet_create_named", "wallet_restore_named",
                             "wallet_bind_zone", "wallet_review_transfer_with_buffer"}) {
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
    LOGOS_ASSERT_EQ(countOf(impl, "runEligibleTransfer(walletRuntime(), *eligible, pinned_fee_params, true,"),
                    std::size_t(1));
    LOGOS_ASSERT_TRUE(impl.find("walletRuntime(), *eligible,\n        pinned_fee_params,\n        false, error);") !=
                      std::string::npos);
    LOGOS_ASSERT_EQ(countOf(impl, "pinnedFeeParamsJson("), std::size_t(1));

    const std::size_t slot = impl.find("field::ExclusiveOperation exclusive(transaction_state_);");
    const std::size_t revalidate = impl.find("field::executionRequestUnchanged(");
    const std::size_t reviewed_check = impl.find("field::reviewedFeeSafetyError(");
    const std::size_t barrier = impl.find("transaction_state_.beginExecution(request_id, true)");
    const std::size_t dry_run = impl.find("runEligibleTransfer(walletRuntime(), *eligible, pinned_fee_params, true,");
    const std::size_t full_check = impl.find("field::publicFeeSafetyError(");
    const std::size_t submit = impl.find("pinned_fee_params,\n        false, error);");
    LOGOS_ASSERT_TRUE(slot < revalidate);
    LOGOS_ASSERT_TRUE(revalidate < reviewed_check);
    LOGOS_ASSERT_TRUE(reviewed_check < barrier);
    LOGOS_ASSERT_TRUE(barrier < dry_run);
    LOGOS_ASSERT_TRUE(dry_run < full_check);
    LOGOS_ASSERT_TRUE(full_check < submit);
    // The production policy is the only one used.
    LOGOS_ASSERT_EQ(countOf(impl, "field::executionFeeSafetyPolicy(request->kind)"), std::size_t(1));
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

LOGOS_TEST(fee_preview_simulates_behind_the_barrier_with_a_zero_tip)
{
    const std::string review = functionBody(
        "std::string FieldWalletModule::wallet_review_transfer_with_buffer(");
    LOGOS_ASSERT_FALSE(review.empty());
    const std::size_t slot = review.find("field::ExclusiveOperation exclusive(transaction_state_);");
    const std::size_t route = review.find("fee_preview_route_unsupported");
    const std::size_t barrier = review.find("transaction_state_.beginExecution(request_id, true)");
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
    // An explicit zero tip, never wallet defaults; the review is persisted
    // only through the validated, atomic completion.
    LOGOS_ASSERT_TRUE(review.find("auto preview_params = field::publicPreviewFeeParamsJson();") != std::string::npos &&
        review.find("params[\"payer\"] = request->account_id;") != std::string::npos &&
        review.find("params[\"payer_is_public\"] = true;") != std::string::npos &&
        review.find("simulateLezTransfer(walletRuntime(), *request, preview_params, error);") != std::string::npos &&
        review.find("transaction_state_.beginExecution(request_id, true)") <
            review.find("auto preview_params = field::publicPreviewFeeParamsJson();") &&
        review.find("auto preview_params = field::publicPreviewFeeParamsJson();") <
            review.find("simulateLezTransfer("));
    // Bound and unbound foreign-private reviews use public reads only, not the
    // automatic FFI path (which can sign when a recovery binding exists).
    const auto foreign = review.find("if(foreign_shielding) {", barrier);
    const auto quote = review.find("foreignPrivatePublicFee(*request)", foreign);
    const auto other = review.find("} else {", quote);
    LOGOS_ASSERT_TRUE(barrier < foreign && foreign < quote && quote < other && other < simulate);
    LOGOS_ASSERT_EQ(countOf(review.substr(foreign,other-foreign), "simulateLezTransfer("), std::size_t(0));
    const auto helper = functionBody("std::optional<field::FeeReview> FieldWalletModule::foreignPrivatePublicFee(");
    LOGOS_ASSERT_FALSE(helper.empty());
    LOGOS_ASSERT_EQ(countOf(helper,"transfer_shielded("),std::size_t(0));
    LOGOS_ASSERT_EQ(countOf(helper,"simulateLezTransfer("),std::size_t(0));
    LOGOS_ASSERT_EQ(countOf(helper,"runEligibleTransfer("),std::size_t(0));
    LOGOS_ASSERT_TRUE(helper.find("field-sequencer-binding/1")!=std::string::npos);
    LOGOS_ASSERT_TRUE(helper.find("final_fees!=fees")!=std::string::npos);
    LOGOS_ASSERT_EQ(countOf(review, "attachFeeReview("), std::size_t(0));
    LOGOS_ASSERT_TRUE(review.find("shieldingReviewWithBuffer(") <
                      review.find("transaction_state_.completeUnsentPreview("));
    LOGOS_ASSERT_TRUE(review.find("field::publicFeeSafetyError(") <
                      review.find("transaction_state_.completeUnsentPreview("));
    // simulateLezTransfer has no other caller.
    LOGOS_ASSERT_EQ(countOf(kModuleSource, "simulateLezTransfer("), std::size_t(2));
}

LOGOS_TEST(wallet_status_mirrors_the_execution_gates_without_opening_them)
{
    const std::string status = functionBody(
        "std::string FieldWalletModule::wallet_status(");
    LOGOS_ASSERT_FALSE(status.empty());
    const std::size_t caller = status.find("field::isTrustedApprovalCaller(caller)");
    const std::size_t snapshot = status.find("const auto submissionEnvironment = testnetSubmissionEnvironment(");
    const std::size_t mirror = status.find("field::productionExecutionAvailability(submissionEnvironment)");
    const std::size_t adapter = status.find("publicAdapterBlocker(submissionEnvironment,");
    LOGOS_ASSERT_TRUE(caller != std::string::npos);
    LOGOS_ASSERT_TRUE(snapshot != std::string::npos);
    LOGOS_ASSERT_TRUE(mirror != std::string::npos);
    LOGOS_ASSERT_TRUE(adapter != std::string::npos);
    // One read-only environment mirrored only to the trusted UI caller.
    LOGOS_ASSERT_TRUE(caller < snapshot && snapshot < mirror && mirror < adapter);
    LOGOS_ASSERT_EQ(countOf(status, "testnetSubmissionEnvironment("), std::size_t(1));
    LOGOS_ASSERT_TRUE(status.find("{\"available\", false}", adapter) != std::string::npos);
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
        "std::string FieldWalletModule::wallet_prepare_public_transfer(");
    // Deliberate repeat: the wallet path passes the repeat flag, so only
    // executing and quarantined conflicts refuse a new request.
    LOGOS_ASSERT_TRUE(prepare.find("wallet_scope,\n            &equivalent,\n            true);") != std::string::npos);
    LOGOS_ASSERT_TRUE(prepare.find("\"equivalent_transfer_unresolved\"") != std::string::npos);

    for (const char* signature : {
             "std::string FieldWalletModule::wallet_review_transfer_with_buffer(",
             "std::string FieldWalletModule::approval_execute_transaction_impl("}) {
        const std::string body = functionBody(signature);
        LOGOS_ASSERT_FALSE(body.empty());
        const std::size_t check = body.find("transaction_state_.equivalentUnresolvedTransfer(request_id, true)");
        const std::size_t barrier = body.find("transaction_state_.beginExecution(request_id, true)");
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
    LOGOS_ASSERT_EQ(countOf(impl, "testnetGate()"), std::size_t(4));
    const std::size_t first_gate = impl.find("testnetGate()");
    const std::size_t second_gate = impl.find("testnetGate()", first_gate + 1);
    const std::size_t user_gate = impl.find("testnetGate()", second_gate + 1);
    const std::size_t third_gate = impl.find("testnetGate()", user_gate + 1);
    LOGOS_ASSERT_TRUE(first_gate < zone);
    LOGOS_ASSERT_TRUE(second_gate < impl.find("transaction_state_.beginExecution(request_id, true)"));
    LOGOS_ASSERT_TRUE(second_gate > impl.find("field::reviewedFeeSafetyError("));
    // Public Send: after the barrier, right before its single submission.
    LOGOS_ASSERT_TRUE(user_gate > impl.find("transaction_state_.beginExecution(request_id, true)"));
    LOGOS_ASSERT_TRUE(user_gate > impl.find("field::userMaximumReviewError("));
    LOGOS_ASSERT_TRUE(third_gate > impl.find("field::publicFeeSafetyError("));
    LOGOS_ASSERT_TRUE(third_gate < impl.find("pinned_fee_params,\n        false, error);"));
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


LOGOS_TEST(public_send_review_never_signs_before_approval)
{
    const std::string review = functionBody(
        "std::string FieldWalletModule::wallet_review_transfer_unsigned(");
    LOGOS_ASSERT_FALSE(review.empty());
    // No transfer call, no simulation, no dry run, nothing that can sign.
    for (const char* banned : {"lez_core.transfer", "simulateLezTransfer(", "runEligibleTransfer(",
                               "send_generic", "beginExecution(", "dry_run", "fee_params",
                               "classifyPreviewOutcome("}) {
        LOGOS_ASSERT_EQ(countOf(review, banned), std::size_t(0));
    }
    // Only unsigned reads, after the usual guards, then the stored maximum.
    LOGOS_ASSERT_EQ(countOf(review, "walletRuntime().lez_core.get_fee_state("), std::size_t(1));
    LOGOS_ASSERT_EQ(countOf(review, "walletRuntime().lez_core.get_balance(request->account_id, true,"),
                    std::size_t(1));
    LOGOS_ASSERT_EQ(countOf(review, "walletRuntime().lez_core."), std::size_t(2));
    LOGOS_ASSERT_TRUE(review.find("field::isTrustedApprovalCaller(") <
                      review.find("walletRuntime().lez_core."));
    LOGOS_ASSERT_TRUE(review.find("equivalentUnresolvedTransfer(") <
                      review.find("walletRuntime().lez_core."));
    LOGOS_ASSERT_TRUE(review.find("field::userMaximumReviewError(") <
                      review.find("attachUserMaximumReview("));
    LOGOS_ASSERT_TRUE(review.find("\"estimateUnavailable\"") != std::string::npos);

    // The signing preview is refused for Public Send before any LEZ call.
    const std::string signing = functionBody(
        "std::string FieldWalletModule::wallet_review_transfer_with_buffer(\n");
    LOGOS_ASSERT_FALSE(signing.empty());
    const std::size_t refusal = signing.find(
        "    if (request->kind == field::TransactionRequestKind::PublicNativeTransfer) {\n"
        "        out[\"ok\"] = false;\n"
        "        out[\"code\"] = \"public_review_requires_user_maximum\";\n"
        "        return diagnosticDump(\"review_transfer\", out);\n"
        "    }\n");
    LOGOS_ASSERT_TRUE(refusal != std::string::npos);
    LOGOS_ASSERT_TRUE(refusal < signing.find("lezDependencyReady("));
    LOGOS_ASSERT_TRUE(refusal < signing.find("simulateLezTransfer("));
}

LOGOS_TEST(public_send_executes_once_at_the_approved_maximum)
{
    const std::string impl = functionBody(
        "std::string FieldWalletModule::approval_execute_transaction_impl(");
    LOGOS_ASSERT_FALSE(impl.empty());
    // Approval binds the exact maximum the user approved.
    const std::size_t binding = impl.find(
        "if (const char* binding = field::approvedMaximumBindingError(*request, approved_max_fee)) {");
    LOGOS_ASSERT_TRUE(binding != std::string::npos);
    LOGOS_ASSERT_TRUE(binding < impl.find("transaction_state_.beginExecution(request_id, true)"));
    // Submission parameters: only the approved maximum and a zero tip.
    LOGOS_ASSERT_EQ(countOf(impl,
        "field::userMaximumFeeParamsJson(*request->user_maximum_review)"), std::size_t(1));
    LOGOS_ASSERT_TRUE(impl.find("? field::userMaximumFeeParamsJson(*request->user_maximum_review)\n"
                                "        : field::pinnedFeeParamsJson(reviewed, route);")
                      != std::string::npos);
    // The only dry run is in the reviewed-route branch, never for Public Send.
    LOGOS_ASSERT_EQ(countOf(impl, "runEligibleTransfer("), std::size_t(2));
    const std::size_t user_branch = impl.find("    if (user_maximum) {\n        // No dry run");
    const std::size_t reviewed_branch = impl.find("    } else {\n        if(public_foreign) {");
    const std::size_t dry_run = impl.find("runEligibleTransfer(walletRuntime(), *eligible, pinned_fee_params, true,");
    LOGOS_ASSERT_TRUE(user_branch != std::string::npos && reviewed_branch != std::string::npos);
    LOGOS_ASSERT_TRUE(user_branch < reviewed_branch);
    LOGOS_ASSERT_TRUE(reviewed_branch < dry_run);
    LOGOS_ASSERT_EQ(countOf(impl.substr(user_branch, reviewed_branch - user_branch),
                            "runEligibleTransfer("), std::size_t(0));
    // Immediately before submitting, an unsigned balance read re-checks the
    // approved terms; a refusal returns the request to Pending, unsent.
    const std::string user_part = impl.substr(user_branch, reviewed_branch - user_branch);
    const std::size_t recheck = user_part.find(
        ": field::userMaximumReviewError(\n                  *request, *request->user_maximum_review, sender_balance);");
    LOGOS_ASSERT_TRUE(recheck != std::string::npos);
    LOGOS_ASSERT_TRUE(user_part.find("walletRuntime().lez_core.get_balance(request->account_id, true,") < recheck);
    LOGOS_ASSERT_TRUE(recheck < user_part.find("transaction_state_.abortUnsentExecution(request_id);"));
    LOGOS_ASSERT_EQ(countOf(user_part, "lez_core."), std::size_t(2));
    LOGOS_ASSERT_TRUE(user_part.find("admittedPublicSendFee(*request, fee_state)") != std::string::npos);
    LOGOS_ASSERT_TRUE(user_part.find("fresh->nonce != approval.quote_nonce") != std::string::npos);
    LOGOS_ASSERT_TRUE(user_part.find("approval.quote_nonce.empty()") != std::string::npos);
    // Barrier first, single submission after it, submitted fee checked.
    LOGOS_ASSERT_TRUE(impl.find("transaction_state_.beginExecution(request_id, true)") < user_branch);
    LOGOS_ASSERT_TRUE(impl.find("field::checkUserMaximumSubmittedFee(") != std::string::npos);
}

LOGOS_TEST(no_field_fee_ceiling_or_review_age_remains)
{
    // Field sets no fee ceiling and no review age on any route. A reviewed
    // fee is the user's approval; nothing may reintroduce a wallet limit.
    for (const char* banned : {"productionFeeSafetyPolicy", "kApprovedAbsoluteMaxFee",
                               "kApprovedMaxReviewAgeBlocks", "absolute_max_fee",
                               "max_review_age_blocks", "isReviewStale",
                               "fee_exceeds_ceiling", "fee_review_stale"}) {
        LOGOS_ASSERT_EQ(countOf(kModuleSource, banned), std::size_t(0));
    }
    LOGOS_ASSERT_EQ(countOf(kModuleSource, "field::executionFeeSafetyPolicy(request->kind)"),
                    std::size_t(2));
}

LOGOS_TEST(wallet_request_reports_carry_the_route_kind)
{
    // The UI verifies the route of every prepared, listed and resumed
    // request; the core reports it from the journal, never from the caller.
    const std::string pending = functionBody(
        "std::string FieldWalletModule::wallet_list_pending_transactions(");
    const std::string status = functionBody(
        "std::string FieldWalletModule::wallet_get_transaction_status(");
    LOGOS_ASSERT_FALSE(pending.empty());
    LOGOS_ASSERT_FALSE(status.empty());
    LOGOS_ASSERT_TRUE(pending.find(
        "{\"kind\", field::transactionKindName(request.kind)}") != std::string::npos);
    LOGOS_ASSERT_TRUE(status.find(
        "out[\"kind\"] = field::transactionKindName(request->kind);") != std::string::npos);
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
    const auto save = body.find("walletRuntime().lez_core.save(");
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

LOGOS_TEST(official_adapter_acquires_both_claims_before_open_and_releases_after_destroy)
{
    const std::string source =
#include "fw_session_source.inc"
        ;
    const auto start=source.find("FfiOperationError open(");
    const auto end=source.find("FfiOperationError claimLocked(",start);
    const auto body=source.substr(start,end-start);
    const auto preflight=body.find("safeFiles(config, storage)");
    const auto claim=body.find("claimLocked(storage)");
    const auto recheck=body.find("safeFiles(config,storage)");
    const auto open=body.find("field_session_open(");
    LOGOS_ASSERT_TRUE(preflight<claim && claim<recheck && recheck<open && open!=std::string::npos);
    const auto claimBody=source.substr(end,source.find("void releaseLocked()",end)-end);
    LOGOS_ASSERT_TRUE(claimBody.find("process_owner_.compare_exchange_strong(")!=std::string::npos);
    LOGOS_ASSERT_TRUE(claimBody.find("wallet_lock_.acquire(")==std::string::npos);
    const auto release=source.substr(source.find("void releaseLocked()",end));
    LOGOS_ASSERT_TRUE(release.find("field_session_destroy(handle_)")<
                      release.find("process_owner_.store(false)"));
    LOGOS_ASSERT_TRUE(source.find("wallet_ffi_open(")==std::string::npos);
    LOGOS_ASSERT_TRUE(source.find("wallet_ffi_create_new(")==std::string::npos);
    const std::string rust =
#include "fw_rust_session_source.inc"
        ;
    const auto openRust=rust.find("pub(crate) fn open(");
    const auto rustBody=rust.substr(openRust,rust.find("pub(crate) fn create(",openRust)-openRust);
    LOGOS_ASSERT_TRUE(rustBody.find("check_paths(&config,&storage,false)")<
                      rustBody.find("VaultLease::acquire(&dir)"));
    LOGOS_ASSERT_TRUE(rustBody.find("VaultLease::acquire(&dir)")<
                      rustBody.find("WalletCore::<SequencerClient>::new_update_chain"));
    LOGOS_ASSERT_TRUE(rust.find("file.try_lock()")!=std::string::npos);
    LOGOS_ASSERT_TRUE(rust.find("struct FieldSession")!=std::string::npos);

}

LOGOS_TEST(generic_approval_is_separate_from_provider_proposal_and_readback)
{
    auto body = [](const std::string& method) {
        const auto start = kModuleSource.find("std::string FieldWalletModule::" + method + "(");
        LOGOS_ASSERT_TRUE(start != std::string::npos);
        // Use the end of the function, not the next method (which may contain
        // unrelated helpers between exported definitions).
        const auto end = kModuleSource.find("\n}\n", start);
        LOGOS_ASSERT_TRUE(end != std::string::npos);
        return kModuleSource.substr(start, end - start);
    };
    for (const std::string name : {"approval_verify_program_source", "approval_review_program_call",
                                       "approval_clear_program_fee", "approval_execute_program_call"}) {
        const auto b = body(name);
        const auto caller = b.find("isTrustedApprovalCaller(");
        LOGOS_ASSERT_TRUE(caller != std::string::npos);
        for (const std::string effect : {"genericProgramQuote(", "transaction_state_.beginProgramExecution(",
                                           ".submitGeneric(", "++generic_review_generation_"}) {
            const auto at=b.find(effect);
            LOGOS_ASSERT_TRUE(at==std::string::npos || caller<at);
        }
    }
    for (const std::string name : {"provider_propose_program_call", "provider_attach_program_idl",
                                       "provider_get_transaction_status", "provider_get_my_pending_program_call"}) {
        const auto b = body(name);
        for (const std::string forbidden : {"genericProgramQuote(", "beginProgramExecution(",
                                              ".submitGeneric(", "approval_execute_program_call(",
                                              "approval_review_program_call("})
            LOGOS_ASSERT_TRUE(b.find(forbidden)==std::string::npos);
    }
}

LOGOS_TEST(open_and_switch_require_owned_adapter_paths_before_opening)
{
    for(const std::string name : {"wallet_open", "wallet_switch"}) {
        const auto start=kModuleSource.find("std::string FieldWalletModule::"+name+"(");
        LOGOS_ASSERT_TRUE(start!=std::string::npos);
        const auto b=kModuleSource.substr(start,kModuleSource.find("\n}\n",start)-start);
        const auto scope=b.find(".ownedPaths(config_path, storage_path)");
        const auto opens=b.find(".open(");
        LOGOS_ASSERT_TRUE(scope!=std::string::npos&&opens!=std::string::npos&&scope<opens);
        LOGOS_ASSERT_TRUE(b.find("wallet_relocation_required")!=std::string::npos);
    }
}

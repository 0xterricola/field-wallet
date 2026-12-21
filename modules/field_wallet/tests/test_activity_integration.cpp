#include <logos_test.h>

#include "activity_sync_policy.h"

#include <string>
#include <vector>

// Network activity in the Field module: read only, and inert on official
// LEZ Core 0.8.1, whose module exposes no chain discovery calls.

namespace {

const std::string kModuleSource =
#include "fw_module_source.inc"
    ;

struct Error {
    bool failed = false;
    bool ok() const { return !failed; }
};

// The read calls official lez_core 0.8.1 offers (no head, header or block).
struct OfficialCore {
    std::string get_sequencer_addr(Error*) { return "http://127.0.0.1:3040"; }
    std::string get_fee_state(Error*) { return "{}"; }
};

// A discovery-capable core, as the candidate's unpinned builds had.
struct DiscoveryCore {
    int reads = 0;
    std::string get_chain_head(Error*) { ++reads; return "{\"head\":1}"; }
    std::string get_block_header(const std::string&, Error*) { ++reads; return "{}"; }
    std::string get_block(const std::string&, Error*) { ++reads; return "{}"; }
};

std::string functionBody(const std::string& signature)
{
    const auto start = kModuleSource.find(signature);
    if (start == std::string::npos)
        return {};
    const auto end = kModuleSource.find("\n}\n", start);
    return kModuleSource.substr(start, end - start);
}

std::size_t countOf(const std::string& text, const std::string& needle)
{
    std::size_t n = 0;
    for (auto at = text.find(needle); at != std::string::npos; at = text.find(needle, at + 1))
        ++n;
    return n;
}

} // namespace

LOGOS_TEST(activity_discovery_is_unavailable_on_official_core)
{
    Error error;
    OfficialCore official;
    LOGOS_ASSERT_FALSE(field::activityDiscoveryAvailable(official, error));
    LOGOS_ASSERT_FALSE(field::activityRemoteRead(
        official, error, field::ActivityRemoteMethod::Head).has_value());

    DiscoveryCore capable;
    LOGOS_ASSERT_TRUE(field::activityDiscoveryAvailable(capable, error));
    const auto head = field::activityRemoteRead(capable, error, field::ActivityRemoteMethod::Head);
    LOGOS_ASSERT_TRUE(head.has_value());
    LOGOS_ASSERT_EQ(capable.reads, 1);

    // A transport error is never an answer.
    Error failed;
    failed.failed = true;
    LOGOS_ASSERT_FALSE(field::activityRemoteRead(
        capable, failed, field::ActivityRemoteMethod::Block, "1").has_value());
}

LOGOS_TEST(activity_endpoints_are_read_only_and_trusted_ui_only)
{
    const std::vector<std::string> bodies = {
        functionBody("std::string FieldWalletModule::syncActivityImpl("),
        functionBody("std::string FieldWalletModule::wallet_list_activity("),
        functionBody("std::string FieldWalletModule::wallet_sync_activity("),
        functionBody("std::string FieldWalletModule::wallet_sync_activity_batch("),
        functionBody("std::string FieldWalletModule::wallet_rescan_activity_batch("),
    };
    for (const auto& body : bodies) {
        LOGOS_ASSERT_FALSE(body.empty());
        // Never a submission, retry or approval path, and never a change to
        // a local request (its outcome, review or fee).
        for (const char* forbidden : {
                 "lez_core.transfer_", "lez_core.send_", "wallet_execute",
                 "approval_", "beginExecution", "markSucceeded", "markIndeterminate",
                 "markExecutionFailed", "abortUnsentExecution", "completeUnsentPreview",
                 "transaction_state_.create", "transaction_state_.cancel", "quarantine(",
                 "fee_review", "provider_state_.", "permission"}) {
            if (std::string(forbidden) == "permission") {
                // Only the refusal code may mention it.
                LOGOS_ASSERT_EQ(countOf(body, "permission"), countOf(body, "\"permission_denied\""));
                continue;
            }
            LOGOS_ASSERT_EQ(countOf(body, forbidden), std::size_t(0));
        }
    }
    // The two entry points that read or write evidence check the trusted
    // wallet UI caller and hold the exclusive slot.
    for (const auto& body : {bodies[0], bodies[1]}) {
        LOGOS_ASSERT_TRUE(body.find("field::isTrustedApprovalCaller(logos::currentCaller())") != std::string::npos);
        LOGOS_ASSERT_TRUE(body.find("field::ExclusiveOperation exclusive(transaction_state_);") != std::string::npos);
    }
    // Sync refuses before any read when discovery is unavailable.
    const auto& sync = bodies[0];
    const auto discovery = sync.find("return fail(\"activity_discovery_unavailable\");");
    const auto firstRead = sync.find("field::activityRemoteRead(");
    LOGOS_ASSERT_TRUE(discovery != std::string::npos && firstRead != std::string::npos);
    LOGOS_ASSERT_TRUE(discovery < firstRead);
    // Listing never creates storage.
    LOGOS_ASSERT_TRUE(bodies[1].find("field::activityRuntimeDirectory(scope, false, &absent)") != std::string::npos);
}

#include <logos_test.h>

#include "execution_availability.h"
#include "submission_gate.h"
#include "testnet_activation.h"

#include <cstring>
#include <filesystem>
#include <fstream>
#include <string>

#include <sys/stat.h>
#include <unistd.h>

#include <nlohmann/json.hpp>

// Ordinary builds stay closed; the testnet gate fails closed outside its
// intended environment. (The testnet build itself is exercised by
// field_wallet_testnet_build_tests, compiled with the build definition.)

namespace {

namespace fs = std::filesystem;

struct DisposableRoot {
    fs::path root;
    explicit DisposableRoot(const std::string& name, bool marker = true)
    {
        root = fs::temp_directory_path() / name;
        std::error_code ec;
        fs::remove_all(root, ec);
        fs::create_directories(root / "wallets" / "w1");
        if (marker)
            std::ofstream(root / field::kDisposableRootMarkerFile)
                << field::kDisposableRootMarkerContent << "\n";
    }
    ~DisposableRoot()
    {
        std::error_code ec;
        fs::remove_all(root, ec);
    }
};

std::string testnetZone()
{
    return std::string(field::testnetZonePin()->zone_id);
}

const char* kSession = "0123456789abcdef0123456789abcdef";
const long long kNow = 1800000000;

std::string authorization(const std::string& session = kSession,
                          const std::string& state = "authorized",
                          long long heartbeat = kNow, long long monitor = 4242)
{
    return nlohmann::json{{"version", 1}, {"session", session}, {"state", state},
                          {"heartbeat", heartbeat}, {"monitorPid", monitor},
                          {"basecampPid", 4243}, {"checks", 3}}.dump();
}

field::TestnetSubmissionEnvironment intended(const DisposableRoot& d, const std::string& opt_in)
{
    field::TestnetSubmissionEnvironment env;
    env.opt_in = opt_in.c_str();
    env.disposable_root = field::resolveDisposableValidationRoot(d.root.string().c_str());
    env.wallet_open = true;
    env.config_path = (d.root / "wallets" / "w1" / "config.json").string();
    env.storage_path = (d.root / "wallets" / "w1" / "storage.json").string();
    env.verified_zone_id = testnetZone();
    env.session_nonce = kSession;
    env.authorization = authorization();
    env.now_epoch_seconds = kNow;
    env.process_alive = [](long long pid) { return pid == 4242; };
    return env;
}

std::string refusal(bool build, const field::TestnetSubmissionEnvironment& env)
{
    const char* code = field::testnetSubmissionRefusal(build, env);
    return code ? code : "";
}

} // namespace

LOGOS_TEST(ordinary_build_keeps_submission_closed_even_in_the_intended_environment)
{
    LOGOS_ASSERT_FALSE(field::kTransactionSubmissionEnabled);
    DisposableRoot d("fw_testnet_ordinary");
    const std::string opt_in = testnetZone();
    const auto env = intended(d, opt_in);
    LOGOS_ASSERT_EQ(refusal(field::kTransactionSubmissionEnabled, env),
                    std::string("submission_disabled"));
    const auto a = field::productionExecutionAvailability(env);
    LOGOS_ASSERT_FALSE(a.submission_enabled);
    LOGOS_ASSERT_TRUE(a.blocker != nullptr &&
                      std::strcmp(a.blocker, "submission_disabled") == 0);
}

LOGOS_TEST(testnet_gate_passes_only_in_the_intended_environment)
{
    DisposableRoot d("fw_testnet_intended");
    const std::string opt_in = testnetZone();
    LOGOS_ASSERT_TRUE(field::testnetZonePin().has_value());
    LOGOS_ASSERT_EQ(std::string(field::testnetZonePin()->network), std::string("lez-testnet"));
    LOGOS_ASSERT_EQ(refusal(true, intended(d, opt_in)), std::string(""));
}

LOGOS_TEST(testnet_gate_requires_an_explicit_opt_in_for_the_reviewed_zone)
{
    DisposableRoot d("fw_testnet_optin");
    auto env = intended(d, testnetZone());
    env.opt_in = nullptr;
    LOGOS_ASSERT_EQ(refusal(true, env), std::string("testnet_submission_not_requested"));
    for (const char* value : {"", "1", "true", "ON"}) {
        env.opt_in = value;
        LOGOS_ASSERT_EQ(refusal(true, env), std::string("testnet_submission_not_requested"));
    }
    std::string upper = testnetZone();
    for (char& c : upper)
        c = static_cast<char>(std::toupper(static_cast<unsigned char>(c)));
    env.opt_in = upper.c_str();
    LOGOS_ASSERT_EQ(refusal(true, env), std::string("testnet_submission_not_requested"));
    const std::string other(64, 'a');
    env.opt_in = other.c_str();
    LOGOS_ASSERT_EQ(refusal(true, env), std::string("testnet_submission_not_requested"));
}

LOGOS_TEST(testnet_gate_requires_a_valid_disposable_environment)
{
    DisposableRoot unmarked("fw_testnet_unmarked", false);
    const std::string opt_in = testnetZone();
    auto env = intended(unmarked, opt_in);
    // No marker: the root does not resolve.
    LOGOS_ASSERT_FALSE(env.disposable_root.has_value());
    LOGOS_ASSERT_EQ(refusal(true, env), std::string("testnet_disposable_root_required"));
    env.disposable_root = field::resolveDisposableValidationRoot("relative/root");
    LOGOS_ASSERT_EQ(refusal(true, env), std::string("testnet_disposable_root_required"));
    env.disposable_root = field::resolveDisposableValidationRoot(nullptr);
    LOGOS_ASSERT_EQ(refusal(true, env), std::string("testnet_disposable_root_required"));
}

LOGOS_TEST(testnet_gate_refuses_wallets_outside_the_disposable_environment)
{
    DisposableRoot d("fw_testnet_outside");
    DisposableRoot other("fw_testnet_outside_other");
    const std::string opt_in = testnetZone();

    auto env = intended(d, opt_in);
    env.wallet_open = false;
    LOGOS_ASSERT_EQ(refusal(true, env), std::string("testnet_wallet_not_open"));

    env = intended(d, opt_in);
    env.storage_path = (other.root / "wallets" / "w1" / "storage.json").string();
    LOGOS_ASSERT_EQ(refusal(true, env), std::string("testnet_wallet_outside_disposable_root"));

    env = intended(d, opt_in);
    env.config_path = (d.root / ".." / "fw_testnet_outside_other" / "config.json").string();
    LOGOS_ASSERT_EQ(refusal(true, env), std::string("testnet_wallet_outside_disposable_root"));

    // A symlink inside the root that points out of it does not count.
    std::error_code ec;
    fs::create_directory_symlink(other.root / "wallets", d.root / "escape", ec);
    LOGOS_ASSERT_FALSE(static_cast<bool>(ec));
    env = intended(d, opt_in);
    env.storage_path = (d.root / "escape" / "w1" / "storage.json").string();
    LOGOS_ASSERT_EQ(refusal(true, env), std::string("testnet_wallet_outside_disposable_root"));

    // The root itself is not a wallet path inside it.
    env = intended(d, opt_in);
    env.config_path = d.root.string();
    LOGOS_ASSERT_EQ(refusal(true, env), std::string("testnet_wallet_outside_disposable_root"));
}

LOGOS_TEST(testnet_gate_requires_the_reviewed_testnet_zone)
{
    DisposableRoot d("fw_testnet_zone");
    const std::string opt_in = testnetZone();
    auto env = intended(d, opt_in);
    env.verified_zone_id.clear();
    LOGOS_ASSERT_EQ(refusal(true, env), std::string("testnet_zone_unverified"));
    env.verified_zone_id = std::string(64, 'a');
    LOGOS_ASSERT_EQ(refusal(true, env), std::string("testnet_zone_unverified"));
}

LOGOS_TEST(testnet_environment_refusal_closes_availability_before_the_fee_policy)
{
    const auto closed = field::executionAvailability(
        true, field::executionFeeSafetyPolicy(
            field::TransactionRequestKind::PublicNativeTransfer), "testnet_submission_not_requested");
    LOGOS_ASSERT_FALSE(closed.submission_enabled);
    LOGOS_ASSERT_TRUE(closed.fee_policy_approved);
    LOGOS_ASSERT_TRUE(closed.blocker != nullptr &&
                      std::strcmp(closed.blocker, "testnet_submission_not_requested") == 0);
    // A closed master switch always reports itself first.
    const auto master = field::executionAvailability(
        false, field::executionFeeSafetyPolicy(
            field::TransactionRequestKind::PublicNativeTransfer), "testnet_submission_not_requested");
    LOGOS_ASSERT_TRUE(std::strcmp(master.blocker, "submission_disabled") == 0);
}

LOGOS_TEST(live_isolation_checkpoint_of_this_session_authorizes)
{
    DisposableRoot d("fw_testnet_auth_ok");
    const std::string opt_in = testnetZone();
    auto env = intended(d, opt_in);
    LOGOS_ASSERT_EQ(refusal(true, env), std::string(""));
    // Freshness bounds are inclusive.
    env.authorization = authorization(kSession, "authorized",
                                      kNow - field::kTestnetAuthorizationMaxAgeSeconds);
    LOGOS_ASSERT_EQ(refusal(true, env), std::string(""));
    env.authorization = authorization(kSession, "authorized",
                                      kNow + field::kTestnetAuthorizationFutureSkewSeconds);
    LOGOS_ASSERT_EQ(refusal(true, env), std::string(""));
}

LOGOS_TEST(submission_is_unavailable_until_the_session_is_bound_and_checkpointed)
{
    DisposableRoot d("fw_testnet_auth_missing");
    const std::string opt_in = testnetZone();
    auto env = intended(d, opt_in);
    env.session_nonce.clear();
    LOGOS_ASSERT_EQ(refusal(true, env), std::string("testnet_session_unbound"));
    for (const char* bad : {"0123456789ABCDEF0123456789ABCDEF", "0123", "zz23456789abcdef0123456789abcdef"}) {
        env.session_nonce = bad;
        LOGOS_ASSERT_EQ(refusal(true, env), std::string("testnet_session_unbound"));
    }
    env = intended(d, opt_in);
    env.authorization.reset();   // the monitor has not passed its checkpoint yet
    LOGOS_ASSERT_EQ(refusal(true, env), std::string("testnet_isolation_unverified"));
    for (const std::string& bad : {std::string("{"), std::string("[]"),
             nlohmann::json{{"version", 2}, {"session", kSession}, {"state", "authorized"},
                            {"heartbeat", kNow}, {"monitorPid", 4242}}.dump(),
             nlohmann::json{{"version", "1"}, {"session", kSession}, {"state", "authorized"},
                            {"heartbeat", kNow}, {"monitorPid", 4242}}.dump(),
             nlohmann::json{{"version", 1}, {"session", kSession}, {"state", "authorized"},
                            {"heartbeat", "now"}, {"monitorPid", 4242}}.dump()}) {
        env.authorization = bad;
        LOGOS_ASSERT_EQ(refusal(true, env), std::string("testnet_isolation_unverified"));
    }
}

LOGOS_TEST(a_previous_sessions_checkpoint_is_never_reused)
{
    DisposableRoot d("fw_testnet_auth_reuse");
    const std::string opt_in = testnetZone();
    auto env = intended(d, opt_in);
    env.authorization = authorization("fedcba9876543210fedcba9876543210");
    LOGOS_ASSERT_EQ(refusal(true, env), std::string("testnet_isolation_unverified"));
    // Even a fresh, live one from another launch.
    env.session_nonce = "fedcba9876543210fedcba9876543210";
    env.authorization = authorization(kSession);
    LOGOS_ASSERT_EQ(refusal(true, env), std::string("testnet_isolation_unverified"));
}

LOGOS_TEST(revocation_stale_evidence_and_monitor_loss_close_submission)
{
    DisposableRoot d("fw_testnet_auth_revoked");
    const std::string opt_in = testnetZone();
    auto env = intended(d, opt_in);
    env.authorization = authorization(kSession, "revoked");
    LOGOS_ASSERT_EQ(refusal(true, env), std::string("testnet_isolation_revoked"));
    env.authorization = authorization(kSession, "pending");
    LOGOS_ASSERT_EQ(refusal(true, env), std::string("testnet_isolation_revoked"));

    env.authorization = authorization(kSession, "authorized",
                                      kNow - field::kTestnetAuthorizationMaxAgeSeconds - 1);
    LOGOS_ASSERT_EQ(refusal(true, env), std::string("testnet_isolation_stale"));
    env.authorization = authorization(kSession, "authorized",
                                      kNow + field::kTestnetAuthorizationFutureSkewSeconds + 1);
    LOGOS_ASSERT_EQ(refusal(true, env), std::string("testnet_isolation_stale"));

    env = intended(d, opt_in);
    env.process_alive = [](long long) { return false; };
    LOGOS_ASSERT_EQ(refusal(true, env), std::string("testnet_isolation_monitor_lost"));
    env.process_alive = nullptr;
    LOGOS_ASSERT_EQ(refusal(true, env), std::string("testnet_isolation_monitor_lost"));
    // An ordinary build never reaches the checkpoint at all.
    LOGOS_ASSERT_EQ(refusal(false, intended(d, opt_in)), std::string("submission_disabled"));
}

LOGOS_TEST(authorization_file_must_be_an_owner_only_regular_file)
{
    DisposableRoot d("fw_testnet_auth_file");
    const auto file = d.root / field::kTestnetAuthorizationFile;
    LOGOS_ASSERT_FALSE(field::readTestnetAuthorization(d.root).has_value());

    std::ofstream(file) << authorization();
    ::chmod(file.c_str(), 0600);
    const auto read = field::readTestnetAuthorization(d.root);
    LOGOS_ASSERT_TRUE(read.has_value() && *read == authorization());

    ::chmod(file.c_str(), 0620);
    LOGOS_ASSERT_FALSE(field::readTestnetAuthorization(d.root).has_value());
    ::chmod(file.c_str(), 0602);
    LOGOS_ASSERT_FALSE(field::readTestnetAuthorization(d.root).has_value());

    // A symlink to an otherwise valid file is refused.
    const auto real = d.root / "real-authorization";
    std::ofstream(real) << authorization();
    ::chmod(real.c_str(), 0600);
    fs::remove(file);
    fs::create_symlink(real, file);
    LOGOS_ASSERT_FALSE(field::readTestnetAuthorization(d.root).has_value());

    // Empty files are refused.
    fs::remove(file);
    std::ofstream(file).close();
    ::chmod(file.c_str(), 0600);
    LOGOS_ASSERT_FALSE(field::readTestnetAuthorization(d.root).has_value());
}

LOGOS_TEST(monitor_liveness_uses_the_process_table)
{
    LOGOS_ASSERT_TRUE(field::processAlive(static_cast<long long>(::getpid())));
    LOGOS_ASSERT_FALSE(field::processAlive(0));
    LOGOS_ASSERT_FALSE(field::processAlive(1));
    LOGOS_ASSERT_FALSE(field::processAlive(-5));
    LOGOS_ASSERT_FALSE(field::processAlive(2147480000LL));
}

#include <logos_test.h>

#include <string>

#include <nlohmann/json.hpp>

#include "diagnostic_log.h"

namespace {

nlohmann::json sensitiveResult()
{
    return {
        {"ok", true},
        {"state", "open"},
        {"walletId", "restoretest"},
        {"mnemonic", "zebra quartz lantern orbit maple violet"},
        {"configPath", "/private/wallet/config.json"},
        {"storagePath", "/private/wallet/storage.json"},
        {"accounts", nlohmann::json::array({
            {{"accountId", std::string(64, 'a')}, {"accountKind", "public"}}})},
        {"balance", "42"},
        {"password", "hunter2"},
    };
}

bool contains(const std::string& haystack, const std::string& needle)
{
    return haystack.find(needle) != std::string::npos;
}

} // namespace

LOGOS_TEST(diagnostics_are_off_unless_explicitly_enabled)
{
    using field::DiagnosticLevel;
    LOGOS_ASSERT_TRUE(field::diagnosticLevelFrom(nullptr) == DiagnosticLevel::Off);
    LOGOS_ASSERT_TRUE(field::diagnosticLevelFrom("") == DiagnosticLevel::Off);
    LOGOS_ASSERT_TRUE(field::diagnosticLevelFrom("0") == DiagnosticLevel::Off);
    LOGOS_ASSERT_TRUE(field::diagnosticLevelFrom("off") == DiagnosticLevel::Off);
    LOGOS_ASSERT_TRUE(field::diagnosticLevelFrom("yes") == DiagnosticLevel::Off);
    LOGOS_ASSERT_TRUE(field::diagnosticLevelFrom("METADATA") == DiagnosticLevel::Off);
    LOGOS_ASSERT_TRUE(field::diagnosticLevelFrom("1") == DiagnosticLevel::Basic);
    LOGOS_ASSERT_TRUE(field::diagnosticLevelFrom("basic") == DiagnosticLevel::Basic);
    LOGOS_ASSERT_TRUE(field::diagnosticLevelFrom("metadata") == DiagnosticLevel::Metadata);

    LOGOS_ASSERT_TRUE(field::formatDiagnostic(
        "open", sensitiveResult(), DiagnosticLevel::Off).empty());
}

LOGOS_TEST(basic_diagnostics_hold_outcome_codes_only)
{
    const std::string line = field::formatDiagnostic(
        "open", sensitiveResult(), field::DiagnosticLevel::Basic);

    LOGOS_ASSERT_EQ(line, std::string("field_wallet diag: op=open ok=true state=open"));
    LOGOS_ASSERT_FALSE(contains(line, "restoretest"));
    LOGOS_ASSERT_FALSE(contains(line, "balance"));
    LOGOS_ASSERT_FALSE(contains(line, "accounts"));
}

LOGOS_TEST(metadata_diagnostics_add_counts_but_never_secrets_or_paths)
{
    const std::string line = field::formatDiagnostic(
        "open", sensitiveResult(), field::DiagnosticLevel::Metadata);

    LOGOS_ASSERT_TRUE(contains(line, "walletId=restoretest"));
    LOGOS_ASSERT_TRUE(contains(line, "balance=42"));
    LOGOS_ASSERT_TRUE(contains(line, "accounts=1"));

    for (const char* secret : {"zebra", "mnemonic", "private", "config.json",
                               "storage.json", "hunter2", "password", "aaaaaaaa"}) {
        LOGOS_ASSERT_FALSE(contains(line, secret));
    }
}

LOGOS_TEST(diagnostic_values_stay_on_one_bounded_line)
{
    const nlohmann::json result = {
        {"ok", false},
        {"code", "line1\nline2 " + std::string(200, 'x')},
        {"ffiCode", -25},
        {"restartRequired", true},
        {"state", nlohmann::json::array({1, 2})},
    };

    const std::string line = field::formatDiagnostic(
        "switch", result, field::DiagnosticLevel::Basic);

    LOGOS_ASSERT_FALSE(contains(line, "\n"));
    LOGOS_ASSERT_TRUE(contains(line, "code=line1_line2_xxx"));
    LOGOS_ASSERT_TRUE(contains(line, "ffiCode=-25"));
    LOGOS_ASSERT_TRUE(contains(line, "restartRequired=true"));
    LOGOS_ASSERT_FALSE(contains(line, "state="));
    LOGOS_ASSERT_TRUE(line.size() < 160);
    LOGOS_ASSERT_TRUE(field::formatDiagnostic(
        "x", nlohmann::json::array(), field::DiagnosticLevel::Metadata).empty());
}

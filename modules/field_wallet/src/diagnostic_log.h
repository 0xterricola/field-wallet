#pragma once

// Opt-in diagnostic lines for wallet operation outcomes.
//
// FIELD_WALLET_DIAGNOSTICS selects the level:
//   unset, "0", "off", or any unrecognized value -> Off (nothing is logged)
//   "1", "basic"                                 -> outcome codes only
//   "metadata"                                   -> also wallet name,
//                                                   account count, balance
// Only allowlisted keys are written. Paths, account IDs, mnemonics,
// passwords, and transaction contents are never logged at any level.

#include <array>
#include <string>
#include <string_view>

#include <nlohmann/json.hpp>

namespace field {

inline constexpr const char* kDiagnosticsEnv = "FIELD_WALLET_DIAGNOSTICS";

enum class DiagnosticLevel {
    Off,
    Basic,
    Metadata,
};

inline DiagnosticLevel diagnosticLevelFrom(const char* value)
{
    if (value == nullptr)
        return DiagnosticLevel::Off;

    const std::string_view v(value);

    if (v == "1" || v == "basic")
        return DiagnosticLevel::Basic;

    if (v == "metadata")
        return DiagnosticLevel::Metadata;

    return DiagnosticLevel::Off;
}

namespace detail {

inline bool appendDiagnosticValue(
    std::string& line,
    std::string_view key,
    const nlohmann::json& value)
{
    std::string text;

    if (value.is_boolean()) {
        text = value.get<bool>() ? "true" : "false";
    } else if (value.is_number_integer()) {
        text = std::to_string(value.get<long long>());
    } else if (value.is_number_unsigned()) {
        text = std::to_string(value.get<unsigned long long>());
    } else if (value.is_string()) {
        // Keep one line per event and bound its size.
        for (const char c : value.get<std::string>()) {
            if (text.size() >= 64)
                break;
            const unsigned char u = static_cast<unsigned char>(c);
            text.push_back(u > 0x20 && u < 0x7f ? c : '_');
        }
    } else {
        return false;
    }

    line += ' ';
    line += key;
    line += '=';
    line += text;
    return true;
}

} // namespace detail

inline std::string formatDiagnostic(
    std::string_view operation,
    const nlohmann::json& result,
    DiagnosticLevel level)
{
    if (level == DiagnosticLevel::Off || !result.is_object())
        return {};

    static constexpr std::array<std::string_view, 8> kBasicKeys = {
        "ok", "code", "state", "lifecycleMode",
        "restartRequired", "syncComplete", "ffiCode", "walletOpen"};

    static constexpr std::array<std::string_view, 2> kMetadataKeys = {
        "walletId", "balance"};

    std::string line = "field_wallet diag: op=";
    line += operation;

    for (const std::string_view key : kBasicKeys) {
        const auto it = result.find(std::string(key));
        if (it != result.end() && !it->is_null())
            detail::appendDiagnosticValue(line, key, *it);
    }

    if (level == DiagnosticLevel::Metadata) {
        for (const std::string_view key : kMetadataKeys) {
            const auto it = result.find(std::string(key));
            if (it != result.end() && !it->is_null())
                detail::appendDiagnosticValue(line, key, *it);
        }

        const auto accounts = result.find("accounts");
        if (accounts != result.end() && accounts->is_array())
            line += " accounts=" + std::to_string(accounts->size());
    }

    return line;
}

} // namespace field

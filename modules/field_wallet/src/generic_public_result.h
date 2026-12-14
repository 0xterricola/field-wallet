#pragma once

// Results of LEZ Core send_generic_public_transaction (lez_core 691c504,
// lez_core_ffi_marshalling.cpp:630-645 genericTransactionResultToJson):
//   { success, tx_hash, secrets, is_dry_run, dry_run, fee, error }
// `secrets` holds 32-byte hex values the wallet derived for private accounts
// of the transaction; LEZ FFI 54e5ce95 core_ffi/src/wallet/generic_transaction.rs
// (FfiTransactionResult::secrets_size): "Public transactions have 0 secrets."
//
// Field's token routes are public transactions, so Field:
//   - redacts any non-empty `secrets` before the reply is journaled,
//     classified or logged (redactGenericResultSecrets), and
//   - accepts a reply only with `secrets` present as an empty array
//     (genericPublicResultError). A redacted reply never passes.
// The remaining fields share the transfer result's shape and are checked by
// the fee review and outcome classifiers (fee_review.h).

#include <string>

#include <nlohmann/json.hpp>

#include "fee_review.h"

namespace field {

inline constexpr const char* kRedactedSecrets = "redacted";

// Where a sanitized malformed reply keeps a hash recovered from its text.
// Unverified: never "tx_hash", so it is never polled or reported as the
// transaction's hash (pollableTxHash, classifyExecutionOutcome).
inline constexpr const char* kUnverifiedTxHashKey = "unverified_tx_hash";

// The fields of a generic result (lez_core 691c504
// genericTransactionResultToJson). Anything else is dropped before a reply
// is journaled, classified or logged.
inline bool isGenericResultField(const std::string& key)
{
    return key == "success" || key == "tx_hash" || key == "secrets" ||
           key == "is_dry_run" || key == "dry_run" || key == "fee" ||
           key == "error";
}

namespace detail {

// A 64-hex transaction hash, or empty.
inline std::string canonicalTxHash(const std::string& value)
{
    if (value.size() != 64)
        return {};
    for (const char c : value) {
        const bool hex = (c >= '0' && c <= '9') || (c >= 'a' && c <= 'f') ||
                         (c >= 'A' && c <= 'F');
        if (!hex)
            return {};
    }
    return value;
}

// The value of "tx_hash" in text that is not valid JSON, only when it is
// unambiguous: the text holds exactly one key named "tx_hash" at any depth
// (keys are recognized outside string values), that key is at the top level
// of the outer object, and its value is a complete string of exactly 64 hex
// digits. A nested, duplicated, truncated or non-string value yields
// nothing. The result is unverified: it is kept for manual recovery only and
// is never polled as proof of execution (kUnverifiedTxHashKey).
inline std::string txHashFromMalformed(const std::string& raw)
{
    // Reads a JSON string starting at raw[i] == '"'; returns its decoded-
    // enough text (escapes kept verbatim) and the index after the closing
    // quote, or npos when the string is unterminated.
    const auto readString = [&raw](std::size_t i, std::string& out) {
        out.clear();
        for (++i; i < raw.size(); ++i) {
            const char c = raw[i];
            if (c == '\\') {
                if (i + 1 >= raw.size())
                    return std::string::npos;
                out += c;
                out += raw[++i];
                continue;
            }
            if (c == '"')
                return i + 1;
            out += c;
        }
        return std::string::npos;
    };
    const auto skipSpace = [&raw](std::size_t i) {
        while (i < raw.size() && (raw[i] == ' ' || raw[i] == '\t' ||
                                  raw[i] == '\n' || raw[i] == '\r'))
            ++i;
        return i;
    };

    int depth = 0;
    int keys = 0;
    std::string found;
    bool top_level_found = false;
    std::string token;
    for (std::size_t i = 0; i < raw.size();) {
        const char c = raw[i];
        if (c == '{' || c == '[') { ++depth; ++i; continue; }
        if (c == '}' || c == ']') { --depth; ++i; continue; }
        if (c != '"') { ++i; continue; }

        const std::size_t end = readString(i, token);
        if (end == std::string::npos)
            break;   // truncated inside a string: nothing after it is read
        const std::size_t colon = skipSpace(end);
        const bool is_key = colon < raw.size() && raw[colon] == ':';
        if (is_key && token == "tx_hash") {
            ++keys;
            const std::size_t value = skipSpace(colon + 1);
            std::string text;
            if (depth == 1 && value < raw.size() && raw[value] == '"') {
                const std::size_t value_end = readString(value, text);
                if (value_end != std::string::npos) {
                    found = canonicalTxHash(text);
                    top_level_found = !found.empty();
                }
            }
        }
        i = end;
    }
    return keys == 1 && top_level_found ? found : std::string();
}

} // namespace detail

// Sanitizes a generic result before it is journaled, classified or logged:
//   - a JSON object keeps only the known fields, re-serialized (never the
//     raw text, so duplicate keys or trailing content cannot smuggle a
//     secret past the parser), with any `secrets` value other than an empty
//     array replaced by "redacted";
//   - anything else (not JSON, truncated, not an object) becomes
//     {"malformed_result": true}, plus "unverified_tx_hash" when the text
//     holds one unambiguous top-level hash. It never passes
//     genericPublicResultError and classifies as unverified, so a possibly
//     submitted transaction stays indeterminate; the recovered hash is kept
//     for manual recovery but is never polled as proof of execution.
inline std::string redactGenericResultSecrets(const std::string& raw)
{
    auto doc = nlohmann::json::parse(raw, nullptr, false);
    if (doc.is_discarded() || !doc.is_object()) {
        nlohmann::json out = {{"malformed_result", true}};
        const std::string hash = detail::txHashFromMalformed(raw);
        if (!hash.empty())
            out[kUnverifiedTxHashKey] = hash;
        return out.dump();
    }

    nlohmann::json out = nlohmann::json::object();
    for (auto it = doc.begin(); it != doc.end(); ++it) {
        if (isGenericResultField(it.key()))
            out[it.key()] = it.value();
    }
    const auto secrets = out.find("secrets");
    if (secrets != out.end() && !(secrets->is_array() && secrets->empty()))
        *secrets = kRedactedSecrets;
    return out.dump();
}

// nullptr when a generic public result carries the empty `secrets` array a
// public transaction must have; otherwise a refusal code.
inline const char* genericPublicResultError(const std::string& raw)
{
    const auto doc = nlohmann::json::parse(raw, nullptr, false);
    if (!doc.is_object())
        return "generic_result_invalid";
    const auto secrets = doc.find("secrets");
    if (secrets == doc.end())
        return "generic_result_secrets_missing";
    if (!secrets->is_array() || !secrets->empty())
        return "generic_result_secrets_unexpected";
    return nullptr;
}

// Classifies a generic public submission (dry_run = false) from its
// sanitized result. A result that is not a well-formed public result (any
// secrets, a redacted or malformed reply) is never an ordinary outcome: it
// cannot prove the transaction was not sent, nor that it was the expected
// public transaction, so it is indeterminate (journaled, quarantined from
// retries, never resent). A well-formed top-level hash is kept so the
// request stays pollable; nothing is ever read from nested fields.
inline ExecutionClassification classifyGenericSubmissionOutcome(
    bool transport_ok, const std::string& sanitized)
{
    ExecutionClassification outcome = classifyExecutionOutcome(transport_ok, sanitized);
    if (outcome.outcome == ExecutionOutcome::Indeterminate)
        return outcome;
    if (const char* error = genericPublicResultError(sanitized))
        return {ExecutionOutcome::Indeterminate, outcome.tx_hash, error};
    return outcome;
}

} // namespace field

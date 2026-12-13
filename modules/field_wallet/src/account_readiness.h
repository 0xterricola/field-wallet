#pragma once

// Public account readiness: whether a public account already exists in the
// LEZ public state, so ordinary transfers to it are admitted.
//
// Evidence available through the pinned LEZ Core 0.8.0 (bffb708):
//   get_account_public(id) calls wallet_ffi_get_account_public
//   (LEZ v0.4.1 lez/core_ffi/src/wallet/account.rs:367-406), which returns
//   Success with the account only when the sequencer's getAccount answers
//   Some, i.e. the id is in the public state
//   (lez/sequencer/actors/executor/src/actor.rs:535-549,
//   lee/state_machine/src/state/mod.rs:370-372), whatever its balance. It
//   returns AccountNotFound for None and NetworkError for a failed query, but
//   LEZ Core turns every non-Success code into an empty string
//   (src/lez_core_module.cpp:475-490). So:
//     - a well-formed account object proves the account exists: Ready;
//     - an empty answer is either absence or failure: Unable to verify.
//   No other LEZ Core 0.8.0 method reports authoritative absence:
//   get_balance answers 0 for an absent public account
//   (lez/wallet/src/lib.rs:1096-1098), and transfer dry runs attach the
//   evidence of the wallet's own keys, so they admit absent accounts.
//   "Awaiting first credit" therefore cannot be established and is never
//   reported. Zero balance, local key ownership and empty answers are never
//   read as absence.
//
// Existence is meaningful only for the verified zone: without one, the
// answer is Unable to verify and LEZ Core is not asked.

#include <cstddef>
#include <string>

#include <nlohmann/json.hpp>

namespace field {

enum class AccountReadiness {
    Ready,
    UnableToVerify,
};

inline const char* accountReadinessName(AccountReadiness readiness)
{
    switch (readiness) {
    case AccountReadiness::Ready:
        return "ready";
    case AccountReadiness::UnableToVerify:
        return "unable_to_verify";
    }
    return "unable_to_verify";
}

struct AccountReadinessResult {
    AccountReadiness readiness;
    std::string code;   // why it is unable to verify; empty when ready
};

namespace detail {

inline bool isLowerHexString(const std::string& value, std::size_t exact_size = 0)
{
    if (exact_size != 0 && value.size() != exact_size)
        return false;
    if (value.size() % 2 != 0)
        return false;
    for (const char c : value) {
        if (!((c >= '0' && c <= '9') || (c >= 'a' && c <= 'f')))
            return false;
    }
    return true;
}

inline bool isU128DecimalText(const std::string& value)
{
    static const std::string kMax = "340282366920938463463374607431768211455";
    if (value.empty() || value.size() > kMax.size())
        return false;
    for (const char c : value) {
        if (c < '0' || c > '9')
            return false;
    }
    if (value.size() > 1 && value[0] == '0')
        return false;
    return value.size() < kMax.size() || value <= kMax;
}

} // namespace detail

// LEZ Core's account object (lez_core_ffi_marshalling.cpp ffiAccountToJson):
// {"nonce": "<u128 decimal>", "actor_states": [{"program": <64 hex>,
// "data": <hex>}, ...]}.
inline bool isLezPublicAccountJson(const std::string& raw)
{
    const nlohmann::json doc = nlohmann::json::parse(raw, nullptr, false);
    if (!doc.is_object() || doc.size() != 2)
        return false;
    if (!doc.contains("nonce") || !doc["nonce"].is_string() ||
        !detail::isU128DecimalText(doc["nonce"].get<std::string>()))
        return false;
    if (!doc.contains("actor_states") || !doc["actor_states"].is_array())
        return false;
    for (const auto& entry : doc["actor_states"]) {
        if (!entry.is_object() || entry.size() != 2 ||
            !entry.contains("program") || !entry["program"].is_string() ||
            !detail::isLowerHexString(entry["program"].get<std::string>(), 64) ||
            !entry.contains("data") || !entry["data"].is_string() ||
            !detail::isLowerHexString(entry["data"].get<std::string>()))
            return false;
    }
    return true;
}

// Classifies one get_account_public answer. `zone_verified` must hold both
// before and after the query for the same wallet; `call_ok` is false when
// the call to LEZ Core itself failed.
inline AccountReadinessResult classifyPublicAccountQuery(
    bool zone_verified,
    bool call_ok,
    const std::string& raw)
{
    if (!zone_verified)
        return {AccountReadiness::UnableToVerify, "zone_unverified"};
    if (!call_ok)
        return {AccountReadiness::UnableToVerify, "lez_unreachable"};
    if (raw.empty())
        return {AccountReadiness::UnableToVerify, "existence_ambiguous"};
    if (!isLezPublicAccountJson(raw))
        return {AccountReadiness::UnableToVerify, "account_state_malformed"};
    return {AccountReadiness::Ready, ""};
}

} // namespace field

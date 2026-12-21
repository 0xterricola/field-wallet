#pragma once

// Receive details for one owned public account in the verified zone, from
// three read-only LEZ Core 0.8.1 calls: get_account_public, get_balance
// (public) and get_public_account_initial_key. Nothing is signed or sent.
//
// What the answers can prove (LEZ v0.4.1, LEZ Core 6f12c25):
//   - get_account_public: a well-formed account object proves the account
//     exists (account_readiness.h). An empty answer is either absence or a
//     failed query: LEZ Core turns AccountNotFound and NetworkError alike into
//     "" (src/lez_core_module.cpp get_account_public).
//   - get_balance: the sequencer answers 0 for an absent account
//     (lez/sequencer/actors/executor/src/actor.rs GetAccountBalance,
//     map_or(0, ...)), so 0 alone does not prove existence. A balance above 0
//     does: only an account in the public state holds one.
//   - So "known zero" needs existence proven separately, and confirmed
//     absence cannot be established at all. Field never reports absence:
//     a zero or empty answer without proof of existence is "unknown".
//   - get_public_account_initial_key: the 32-byte commitment from the local
//     key chain. It is shown only if it derives this account id
//     (public_initial_key.h), and only in a verified zone.
//
// Everything is meaningful only for the verified zone and wallet that held
// before and after the reads; otherwise nothing is reported.

#include "account_readiness.h"
#include "public_initial_key.h"

#include <optional>
#include <string>

#include <nlohmann/json.hpp>

namespace field {

enum class ReceiveAccountState {
    Funded,       // exists, balance above zero
    KnownZero,    // exists (account object), balance exactly zero
    Unknown,      // existence or balance could not be established
};

inline const char* receiveAccountStateName(ReceiveAccountState state)
{
    switch (state) {
    case ReceiveAccountState::Funded:
        return "funded";
    case ReceiveAccountState::KnownZero:
        return "known_zero";
    case ReceiveAccountState::Unknown:
        return "unknown";
    }
    return "unknown";
}

struct ReceiveReads {
    bool zone_verified = false;        // same verified zone and wallet before and after
    bool account_call_ok = false;
    std::string account_raw;
    bool balance_call_ok = false;
    std::string balance_raw;
    bool key_call_ok = false;
    std::string key_commitment;
};

struct ReceiveDetails {
    ReceiveAccountState state = ReceiveAccountState::Unknown;
    bool exists = false;                     // proven in the public state
    std::optional<std::string> balance;      // canonical u128 decimal, when read
    std::string code;                        // why the state is unknown
    std::optional<CanonicalInitialKey> initial_key;
    std::string key_code;                    // why no verified key
};

inline ReceiveDetails classifyReceiveDetails(
    const ReceiveReads& reads,
    const std::string& account_id_lower)
{
    ReceiveDetails out;
    if (!reads.zone_verified) {
        out.code = "zone_unverified";
        out.key_code = "zone_unverified";
        return out;
    }

    if (reads.balance_call_ok && detail::isU128DecimalText(reads.balance_raw))
        out.balance = reads.balance_raw;

    const AccountReadinessResult readiness = classifyPublicAccountQuery(
        true, reads.account_call_ok, reads.account_raw);
    const bool positive = out.balance.has_value() && *out.balance != "0";
    out.exists = readiness.readiness == AccountReadiness::Ready || positive;

    if (!out.balance.has_value()) {
        out.code = "balance_unavailable";
    } else if (positive) {
        out.state = ReceiveAccountState::Funded;
    } else if (readiness.readiness == AccountReadiness::Ready) {
        out.state = ReceiveAccountState::KnownZero;
    } else {
        // Zero without an account object: absent or unreadable. Unknown.
        out.code = readiness.code;
    }

    if (!reads.key_call_ok || reads.key_commitment.empty()) {
        out.key_code = "initial_key_unavailable";
    } else if (auto key = canonicalInitialKey(reads.key_commitment, account_id_lower)) {
        out.initial_key = std::move(*key);
    } else {
        out.key_code = "initial_key_unverified";
    }
    return out;
}

inline nlohmann::json receiveDetailsToJson(
    const ReceiveDetails& details,
    const std::string& account_id_lower,
    const std::string& zone_id)
{
    nlohmann::json out;
    out["ok"] = true;
    out["accountId"] = account_id_lower;
    out["zoneId"] = details.code == "zone_unverified" ? std::string() : zone_id;
    out["state"] = receiveAccountStateName(details.state);
    out["exists"] = details.exists;
    if (details.balance.has_value())
        out["balance"] = *details.balance;
    if (!details.code.empty())
        out["code"] = details.code;
    if (details.initial_key.has_value()) {
        out["initialKey"] = details.initial_key->text;
        out["keyType"] = details.initial_key->key_type;
    } else {
        out["keyCode"] = details.key_code;
    }
    return out;
}

} // namespace field

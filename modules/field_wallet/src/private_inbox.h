#pragma once

// Private-payment inbox (recipient side), prepared against the exact
// contract of LEZ Core PR #101 (logos-execution-zone-module, unmerged):
//
//   list_pending_messages() ->
//     {"success": bool, "messages": [{"position": "<uint64 decimal>",
//       "receiving_account": hex64, "from_account": hex64,
//       "from_program": hex64, "to_program": hex64, "message_hex": hex}],
//      "error": string, "ffi_error": int|null}
//   receive_pending_message(position, fee_params_json, dry_run) ->
//     the ordinary transfer result envelope.
//
// Official LEZ Core 0.8.1 has neither call, so on stock Core the adapter is
// unavailable: Field lists nothing, receives nothing and keeps the
// receive-keys export closed. Known facts this model keeps (no invented
// guarantees):
//  - a pending credit is not spendable and not part of the balance;
//  - a dry run may discover and persist an owned account locally, so it is
//    not treated as pure; it is never shown as receipt;
//  - submission is not confirmation; inclusion is shown only when observed;
//  - LEZ fee settlement may publish surplus reserve as another pending
//    credit to the fee payer, so an inbox is never expected to become empty;
//  - a second receive of the same position fails (MessageNotFound) and must
//    credit nothing; an unknown outcome is never retried automatically.
// Message bytes are sensitive: never logged, never given to apps.

#include <nlohmann/json.hpp>

#include <cstdint>
#include <optional>
#include <string>
#include <vector>

namespace field {

inline constexpr bool kPrivateInboxAvailable = false;   // official Core 0.8.1
inline constexpr const char* kPrivateInboxBlocker = "official_core_pending_receive_unavailable";

struct PendingMessage {
    std::uint64_t position = 0;
    std::string receiving_account;
    std::string from_account;
    std::string from_program;
    std::string to_program;
    std::size_t message_bytes = 0;   // the bytes themselves are not kept
};

namespace detail {
inline bool inboxHex(const nlohmann::json& v, std::size_t size)
{
    if (!v.is_string())
        return false;
    const auto& s = v.get_ref<const std::string&>();
    return (size == 0 ? s.size() % 2 == 0 : s.size() == size) &&
           s.find_first_not_of("0123456789abcdef") == std::string::npos;
}
inline std::optional<std::uint64_t> canonicalPosition(const nlohmann::json& v)
{
    if (!v.is_string())
        return std::nullopt;
    const auto& s = v.get_ref<const std::string&>();
    if (s.empty() || s.size() > 20 || (s.size() > 1 && s[0] == '0') ||
        s.find_first_not_of("0123456789") != std::string::npos)
        return std::nullopt;
    unsigned __int128 n = 0;
    for (char c : s)
        n = n * 10 + static_cast<unsigned>(c - '0');
    if (n > UINT64_MAX)
        return std::nullopt;
    return static_cast<std::uint64_t>(n);
}
} // namespace detail

// Strict parse of list_pending_messages for the wallet's own accounts. Any
// malformed entry, a duplicate position or a message addressed to an
// account the wallet does not own refuses the whole list.
inline std::optional<std::vector<PendingMessage>> parsePendingMessages(
    const std::string& raw, const std::vector<std::string>& owned_accounts)
{
    const auto doc = nlohmann::json::parse(raw, nullptr, false);
    if (!doc.is_object() || !doc.contains("success") || !doc["success"].is_boolean() ||
        !doc["success"].get<bool>() || !doc.contains("messages") || !doc["messages"].is_array())
        return std::nullopt;
    std::vector<PendingMessage> out;
    for (const auto& m : doc["messages"]) {
        if (!m.is_object())
            return std::nullopt;
        const auto position = detail::canonicalPosition(m.value("position", nlohmann::json()));
        if (!position || !detail::inboxHex(m.value("receiving_account", nlohmann::json()), 64) ||
            !detail::inboxHex(m.value("from_account", nlohmann::json()), 64) ||
            !detail::inboxHex(m.value("from_program", nlohmann::json()), 64) ||
            !detail::inboxHex(m.value("to_program", nlohmann::json()), 64) ||
            !detail::inboxHex(m.value("message_hex", nlohmann::json()), 0))
            return std::nullopt;
        for (const auto& seen : out)
            if (seen.position == *position)
                return std::nullopt;
        PendingMessage pm;
        pm.position = *position;
        pm.receiving_account = m["receiving_account"].get<std::string>();
        bool owned = false;
        for (const auto& a : owned_accounts)
            owned = owned || a == pm.receiving_account;
        if (!owned)
            return std::nullopt;
        pm.from_account = m["from_account"].get<std::string>();
        pm.from_program = m["from_program"].get<std::string>();
        pm.to_program = m["to_program"].get<std::string>();
        pm.message_bytes = m["message_hex"].get<std::string>().size() / 2;
        out.push_back(std::move(pm));
    }
    return out;
}

// The reviewed receipt of one pending message.
enum class ReceiptState {
    Pending,         // listed; not spendable, not in the balance
    Reviewed,        // the user reviewed the receive and its fee (dry run done)
    Submitting,      // durable barrier written; no second dispatch
    Submitted,       // a hash is known; NOT confirmation
    Included,        // observed on chain and the position is gone
    Gone,            // no longer listed / MessageNotFound: nothing to receive
    Indeterminate,   // unknown outcome: never retried automatically
};

enum class ReceiptEvent {
    ReviewOk, ReviewRefused, Approve, SubmitOk, SubmitUnknown, SubmitRefused,
    ObservedIncluded, PositionAbsent, MessageNotFound,
};

// Allowed transitions only; anything else keeps the state (refused).
inline std::optional<ReceiptState> nextReceiptState(ReceiptState s, ReceiptEvent e)
{
    using S = ReceiptState;
    using E = ReceiptEvent;
    switch (s) {
    case S::Pending:
        if (e == E::ReviewOk) return S::Reviewed;
        if (e == E::PositionAbsent || e == E::MessageNotFound) return S::Gone;
        return std::nullopt;
    case S::Reviewed:
        if (e == E::Approve) return S::Submitting;
        if (e == E::ReviewRefused) return S::Pending;
        if (e == E::PositionAbsent || e == E::MessageNotFound) return S::Gone;
        return std::nullopt;
    case S::Submitting:
        if (e == E::SubmitOk) return S::Submitted;
        if (e == E::SubmitUnknown) return S::Indeterminate;
        if (e == E::SubmitRefused) return S::Pending;   // provably not sent; review again
        return std::nullopt;
    case S::Submitted:
    case S::Indeterminate:
        // Only observation resolves these; never a resend.
        if (e == E::ObservedIncluded) return S::Included;
        return std::nullopt;
    case S::Included:
    case S::Gone:
        return std::nullopt;
    }
    return std::nullopt;
}

inline bool receiptStateConfirmsCredit(ReceiptState s)
{
    return s == ReceiptState::Included;
}

// What Field reports about the inbox on this build.
inline nlohmann::json privateInboxStatus()
{
    return {{"available", kPrivateInboxAvailable},
            {"receiveKeysExport", false},
            {"blocker", kPrivateInboxBlocker},
            {"contract", "logos-execution-zone-module PR #101 (unmerged)"}};
}

} // namespace field

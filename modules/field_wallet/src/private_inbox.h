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
// Official LEZ Core 0.8.1 does not wrap these calls, but the Field-owned
// session now uses the unmodified pinned LEZ FFI directly. Known facts
// this model keeps (no invented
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
#include <string_view>
#include <vector>
#include <array>
#include "fee_integer.h"
#include "native_fee_buffer.h"
#include "token_trust.h"

namespace field {

inline constexpr bool kPrivateInboxAvailable = true;    // Field-owned pinned LEZ 0.4.1 ABI
inline constexpr const char* kPrivateInboxBlocker = "";
// Exact token claims are available only through the new Field-owned single
// Rust runtime's authenticated PendingMessage and strict typed execution.
// The session reports readiness at runtime; the legacy position-only FFI
// must never be used for a typed token credit.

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

// Exact native Credit(amount: u128) Borsh wire representation at LEZ 3478211.
// Native program ID is zero; neither arbitrary messages nor program calls enter
// the receipt flow. Only the value and account identities leave this boundary.
// Pinned LEZ 3478211: system_accounts::fee_inbox_account_id() is the
// fee program PDA with seed /LEZ/v0.3/FeeSeed/Inbox/0000000/.
// The fee program refunds private reserves by native Transfer from this
// restricted system account. Classify by authenticated message source,
// never by amount or by a previous local transaction's fee.
inline constexpr std::string_view kPinnedFeeInboxAccount =
    "45003d797a2203edd96039bb27ca3247f34a4620d9b2534582c68a84bab6f239";
inline const char* nativeCreditKind(std::string_view sender)
{
    return sender == kPinnedFeeInboxAccount ? "fee_refund" : "payment";
}

struct NativePendingCredit {
    std::uint64_t position = 0;
    std::string recipient, sender, amount;
    // Exact owned PendingMessage evidence (not secrets). Published_to may be
    // a blinded address; recipient is the canonical owned account. The
    // owner-only nullifier hash is never returned to UI/SDK.
    std::string publication_commitment, published_to, receipt_nullifier_hash;
    // Empty for native credit. Exact canonical token Internal::IncreaseBalance otherwise.
    std::string program, definition, message_hash;
    bool token() const { return !program.empty(); }
    bool operator==(const NativePendingCredit&) const = default;
};

inline std::optional<std::string> nativeCreditAmount(
    const std::string& from_program, const std::string& to_program,
    const std::uint8_t* bytes, std::size_t length)
{
    const std::string native(64, '0');
    if (from_program != native || to_program != native ||
        !bytes || length != 17 || bytes[0] != 1)
        return std::nullopt;
    detail::u128 amount = 0;
    for (unsigned i=0;i<16;++i)
        amount |= detail::u128(bytes[i+1]) << (8*i);
    return amount ? std::optional(nativeFeeDecimal(amount)) : std::nullopt;
}

// The only additional typed inbox payload: authoritative same-program
// IncreaseBalance, never a generic caller-specified execution.
inline std::optional<NativePendingCredit> parsePrivateCredit(uint64_t position,
    const std::string& recipient,const std::string& sender,const std::string& from_program,
    const std::string& to_program,const uint8_t* bytes,size_t length,
    const std::string& publication_commitment={},const std::string& published_to={},
    const std::string& receipt_nullifier_hash={})
{
    if(!detail::inboxHex(recipient,64)||!detail::inboxHex(sender,64))return std::nullopt;
    const bool exact=detail::inboxHex(publication_commitment,64)&&detail::inboxHex(published_to,64)&&
        detail::inboxHex(receipt_nullifier_hash,64);
    // Legacy callers can still parse native-only payloads; malformed partial
    // exact metadata is not accepted for any credit.
    if(!exact&&(!publication_commitment.empty()||!published_to.empty()||!receipt_nullifier_hash.empty()))return std::nullopt;
    if(auto amount=nativeCreditAmount(from_program,to_program,bytes,length))
        return NativePendingCredit{position,recipient,sender,*amount,publication_commitment,published_to,receipt_nullifier_hash};
    if(!exact||from_program!=kTokenDeployment.program||to_program!=kTokenDeployment.program||
        !bytes||length!=49||bytes[0]!=0)return std::nullopt;
    const auto definition=loaderBytesHex(std::span<const uint8_t>(bytes+1,32));
    detail::u128 amount=0;
    for(unsigned i=0;i<16;++i)amount|=detail::u128(bytes[33+i])<<(8*i);
    if(!amount||definition==std::string(64,'0'))return std::nullopt;
    return NativePendingCredit{position,recipient,sender,nativeFeeDecimal(amount),
        publication_commitment,published_to,receipt_nullifier_hash,to_program,definition,programArtifactSha256(std::span<const uint8_t>(bytes,length))};
}

inline std::optional<std::string> tokenReceiptExpectedBalance(const NativePendingCredit& credit,
    const std::vector<uint8_t>& state)
{
    if(!credit.token()||credit.program!=kTokenDeployment.program||state.size()!=49||
        state[0]!=1||loaderBytesHex(std::span<const uint8_t>(state.data()+1,32))!=credit.definition)
        return std::nullopt;
    detail::u128 prior=0;
    for(unsigned i=0;i<16;++i)prior|=detail::u128(state[33+i])<<(8*i);
    const auto amount=detail::parseU128Decimal(credit.amount);
    if(!amount||!*amount||prior>~detail::u128(0)-*amount)return std::nullopt;
    return nativeFeeDecimal(prior+*amount);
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
inline nlohmann::json privateInboxStatus(bool runtime_ready = kPrivateInboxAvailable)
{
    return {{"available", kPrivateInboxAvailable && runtime_ready},
            {"receiveKeysExport", kPrivateInboxAvailable && runtime_ready},
            {"blocker", runtime_ready ? kPrivateInboxBlocker : "runtime_receipt_verifier_unavailable"},
            {"contract", "Field-owned pinned LEZ 0.4.1 native credit receipt"}};
}

} // namespace field

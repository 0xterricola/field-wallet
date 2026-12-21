#pragma once

#include "activity_reconciliation.h"
#include "owned_account.h"

#include <array>
#include <map>
#include <string_view>

namespace field {

// Strict Base58 decoding of exactly 32 bytes.
// Reject whitespace, overflow and noncanonical leading zeros.
inline std::optional<std::string> activityAccountHex(
    std::string_view text)
{
    constexpr std::string_view alphabet =
        "123456789ABCDEFGHJKLMNPQRSTUVWXYZabcdefghijkmnopqrstuvwxyz";

    if (text.empty() || text.size() > 44)
        return std::nullopt;

    std::array<unsigned char, 32> bytes{};

    for (const char c : text) {
        const auto digit = alphabet.find(c);

        if (digit == std::string_view::npos)
            return std::nullopt;

        unsigned carry = static_cast<unsigned>(digit);

        for (auto it = bytes.rbegin(); it != bytes.rend(); ++it) {
            carry += static_cast<unsigned>(*it) * 58;
            *it = static_cast<unsigned char>(carry & 255);
            carry >>= 8;
        }

        if (carry != 0)
            return std::nullopt;
    }

    std::size_t encoded_zeros = 0;
    std::size_t decoded_zeros = 0;

    while (encoded_zeros < text.size() &&
           text[encoded_zeros] == '1')
        ++encoded_zeros;

    while (decoded_zeros < bytes.size() &&
           bytes[decoded_zeros] == 0)
        ++decoded_zeros;

    if (encoded_zeros != decoded_zeros)
        return std::nullopt;

    constexpr char hex[] = "0123456789abcdef";
    std::string result;
    result.reserve(64);

    for (const auto byte : bytes) {
        result += hex[byte >> 4];
        result += hex[byte & 15];
    }

    return result;
}

inline std::optional<std::vector<std::string>>
activityPublicAccountIds(const std::vector<OwnedAccount>& accounts)
{
    std::map<std::string, AccountKind> inventory;

    for (const auto& account : accounts) {
        const auto id = activityCanonicalHash(account.account_id);

        if (!id ||
            (account.account_kind != AccountKind::Public &&
             account.account_kind != AccountKind::Private))
            return std::nullopt;

        const auto [it, inserted] =
            inventory.emplace(*id, account.account_kind);

        if (!inserted && it->second != account.account_kind)
            return std::nullopt;
    }

    std::vector<std::string> result;

    for (const auto& [id, kind] : inventory) {
        if (kind == AccountKind::Public)
            result.push_back(id);
    }

    return result;
}

enum class NativeTransferDisposition {
    Malformed,
    Unsupported,
    Unrelated,
    Incoming,
    Outgoing,
    SelfTransfer
};

// Decoded transfer intent, not proof of execution or delivery.
struct NativeTransferIntent {
    std::string tx_hash;
    std::string sender;
    std::string recipient;
    std::string amount_le16_hex;
};

struct NativeTransferDecode {
    NativeTransferDisposition disposition;
    std::optional<NativeTransferIntent> intent;
};

inline NativeTransferDecode decodeNativeTransfer(
    const nlohmann::json& tx,
    const std::vector<OwnedAccount>& owned_accounts)
{
    using D = NativeTransferDisposition;

    const NativeTransferDecode malformed{D::Malformed, std::nullopt};
    const NativeTransferDecode unsupported{D::Unsupported, std::nullopt};

    try {
        if (!tx.is_object())
            return malformed;

        if (tx.at("type").get<std::string>() != "Public" ||
            tx.at("role").get<std::string>() != "user")
            return unsupported;

        const auto program = activityAccountHex(
            tx.at("program_account_id").get<std::string>());

        if (!program)
            return malformed;

        if (*program != std::string(64, '0'))
            return unsupported;

        auto message = tx.at("message").get<std::string>();

        if (message.empty() || message.size() > 98 ||
            message.size() % 2 != 0)
            return malformed;

        for (char& c : message) {
            if (c >= 'A' && c <= 'F')
                c = static_cast<char>(c - 'A' + 'a');

            if (!((c >= '0' && c <= '9') ||
                  (c >= 'a' && c <= 'f')))
                return malformed;
        }

        // Canonical Borsh native_token::Message:
        // Transfer = 0 + AccountId[32] + Balance[16]
        // Credit   = 1 + Balance[16]
        // ReadState = 2
        const auto tag = message.substr(0, 2);

        if (tag == "01")
            return message.size() == 34 ? unsupported : malformed;

        if (tag == "02")
            return message.size() == 2 ? unsupported : malformed;

        if (tag != "00" || message.size() != 98)
            return malformed;

        const auto hash = activityCanonicalHash(
            tx.at("hash").get<std::string>());

        const auto sender = activityAccountHex(
            tx.at("root_account_id").get<std::string>());

        if (!hash || !sender)
            return malformed;

        const auto recipient = message.substr(2, 64);
        const auto amount = message.substr(66, 32);

        // Ownership comes exclusively from the local account inventory.
        // Neither declared actors nor the fee payer establishes direction.
        const auto inventory = activityPublicAccountIds(owned_accounts);

        if (!inventory)
            return malformed;

        const auto ownsPublic = [&](const std::string& id) {
            return std::binary_search(
                inventory->begin(), inventory->end(), id);
        };

        const bool from_owned = ownsPublic(*sender);
        const bool to_owned = ownsPublic(recipient);

        if (!from_owned && !to_owned)
            return {D::Unrelated, std::nullopt};

        const auto direction =
            from_owned && to_owned ? D::SelfTransfer :
            from_owned ? D::Outgoing : D::Incoming;

        return {
            direction,
            NativeTransferIntent{
                *hash, *sender, recipient, amount
            }
        };

    } catch (const nlohmann::json::exception&) {
        return malformed;
    }
}

} // namespace field

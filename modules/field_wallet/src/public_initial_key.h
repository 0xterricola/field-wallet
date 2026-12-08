#pragma once

// Initial public key of a public account (LEZ v0.4.1), as the upstream CLI
// prints it ("With initial key ...", lez/wallet/src/cli/account.rs) and
// parses it (auth-transfer send --to-initial-key).
//
// Upstream representation (lee/state_machine/core/src/signing_key.rs):
// SigningKeyState { key_type: KeyType, key_commitment: [u8; 32] } displays as
// the lowercase hex of its 33-byte borsh encoding: the KeyType discriminant
// byte (append-only enum; Schnorr = 0) followed by the 32-byte commitment.
//
// LEZ Core 0.8.0's get_public_account_initial_key returns only the 64-hex
// commitment and drops the key type. Field does not assume it: the type is
// recovered by derivation. An account's id is
//   Sha256(PUBLIC_ACCOUNT_ID_PREFIX || Sha256(PREFIX_<TYPE> || commitment))
// (AccountId::for_initial_key, lee/state_machine/core/src/account.rs), so
// only the key type the account was created with reproduces its id. A
// commitment that derives the id under no known type is refused: nothing is
// shown rather than a key that cannot fund this account.

#include "zone_binding.h"   // detail::Sha256, detail::hex32, detail::toHex

#include <array>
#include <cstdint>
#include <optional>
#include <string>
#include <string_view>

namespace field {

struct InitialKeyType {
    std::uint8_t discriminant;     // borsh KeyType tag
    std::string_view name;
    std::string_view id_prefix;    // 32-byte PREFIX_<TYPE>
};

// Every KeyType in LEZ v0.4.1. Append only, as upstream.
inline constexpr std::array<InitialKeyType, 1> kInitialKeyTypes{{
    {0, "schnorr", std::string_view("/LEE/v0.3/AccountId/Public/Schn/", 32)},
}};

inline constexpr std::string_view kPublicAccountIdPrefix(
    "/LEE/v0.3/AccountId/Public/\0\0\0\0\0", 32);

// Account id (64 lowercase hex) that an initial key of this type derives.
inline std::string accountIdForInitialKey(
    const InitialKeyType& type,
    const std::array<std::uint8_t, 32>& commitment)
{
    detail::Sha256 inner;
    inner.update(reinterpret_cast<const std::uint8_t*>(type.id_prefix.data()),
                 type.id_prefix.size());
    inner.update(commitment.data(), commitment.size());
    const auto key_hash = inner.finish();

    detail::Sha256 outer;
    outer.update(reinterpret_cast<const std::uint8_t*>(kPublicAccountIdPrefix.data()),
                 kPublicAccountIdPrefix.size());
    outer.update(key_hash.data(), key_hash.size());
    return detail::toHex(outer.finish());
}

struct CanonicalInitialKey {
    std::string text;        // 66 lowercase hex: type byte || commitment
    std::string key_type;    // e.g. "schnorr"
};

// The canonical initial key for this account from LEZ Core's commitment, or
// nullopt when either input is malformed or no known key type derives the
// account id. Account ids are compared case-insensitively.
inline std::optional<CanonicalInitialKey> canonicalInitialKey(
    std::string_view commitment_hex,
    std::string_view account_id_hex)
{
    if (account_id_hex.size() != 64)
        return std::nullopt;
    std::string account_id(account_id_hex);
    for (char& c : account_id) {
        if (c >= 'A' && c <= 'F')
            c = static_cast<char>(c - 'A' + 'a');
    }
    if (!detail::hex32(account_id))
        return std::nullopt;

    const auto commitment = detail::hex32(commitment_hex);
    if (!commitment)
        return std::nullopt;

    for (const auto& type : kInitialKeyTypes) {
        if (accountIdForInitialKey(type, *commitment) != account_id)
            continue;
        static const char* digits = "0123456789abcdef";
        std::string text;
        text.reserve(66);
        text.push_back(digits[type.discriminant >> 4]);
        text.push_back(digits[type.discriminant & 0xf]);
        text += detail::toHex(*commitment);
        return CanonicalInitialKey{std::move(text), std::string(type.name)};
    }
    return std::nullopt;
}

// The 64-hex commitment of `initial_key` when it is the canonical 66-hex
// text of a key that derives `destination_account_id` (type byte and case
// included), else nullopt. This is what LEZ Core's
// transfer_public_with_initial_key takes (it sets the Schnorr type itself).
inline std::optional<std::string> verifiedInitialKeyCommitment(
    std::string_view initial_key,
    std::string_view destination_account_id)
{
    if (initial_key.size() != 66)
        return std::nullopt;
    const auto key = canonicalInitialKey(initial_key.substr(2), destination_account_id);
    if (!key.has_value() || key->text != initial_key)
        return std::nullopt;
    return std::string(initial_key.substr(2));
}

// A request's optional first-credit initial key: absent, or verified for
// its destination.
inline bool destinationInitialKeyValid(
    std::string_view initial_key,
    std::string_view destination_account_id)
{
    return initial_key.empty() ||
           verifiedInitialKeyCommitment(initial_key, destination_account_id).has_value();
}

} // namespace field

#pragma once

// Gate 2: authoritative zone binding for LEZ v0.4.1.
//
// LEZ binds every signature to a zone and signs for WalletConfig.zone_id
// when set, otherwise for whatever its sequencer reports (getZoneId). The
// sequencer's answer is asserted by the endpoint, not verified. A zone is
// derived as SHA-256("/LEZ/v0.4/GenesisZone" || channel_id || genesis_hash)
// (lez/chain_state/src/apply.rs, genesis_zone).
//
// Field's rule (fail closed):
//   - The authority is a ZonePin compiled into Field, added only by a
//     reviewed change from published sources. Its zone_id must equal the
//     derivation from its channel_id and genesis_hash.
//   - The open wallet's config must pin exactly that zone_id, so LEZ cannot
//     sign for another zone.
//   - A sequencer-observed zone, when available, must match; it can only
//     refuse, never verify.
//   - No pin, an invalid pin, an unpinned or different wallet zone, or a
//     mismatching observation: no verified zone, so no execution.

#include <array>
#include <cstdint>
#include <optional>
#include <string>
#include <string_view>

#include <nlohmann/json.hpp>

namespace field {

namespace detail {

// Minimal SHA-256 (FIPS 180-4), used only for the zone derivation.
class Sha256 {
public:
    void update(const std::uint8_t* data, std::size_t size)
    {
        for (std::size_t i = 0; i < size; ++i) {
            block_[block_size_++] = data[i];
            if (block_size_ == 64) {
                compress();
                block_size_ = 0;
            }
        }
        total_bits_ += static_cast<std::uint64_t>(size) * 8;
    }

    std::array<std::uint8_t, 32> finish()
    {
        const std::uint64_t bits = total_bits_;
        const std::uint8_t pad = 0x80;
        update(&pad, 1);
        const std::uint8_t zero = 0;
        while (block_size_ != 56)
            update(&zero, 1);
        std::uint8_t length[8];
        for (int i = 0; i < 8; ++i)
            length[i] = static_cast<std::uint8_t>(bits >> (56 - 8 * i));
        update(length, 8);

        std::array<std::uint8_t, 32> out{};
        for (int i = 0; i < 8; ++i)
            for (int j = 0; j < 4; ++j)
                out[i * 4 + j] = static_cast<std::uint8_t>(state_[i] >> (24 - 8 * j));
        return out;
    }

private:
    static std::uint32_t rotr(std::uint32_t x, int n) { return (x >> n) | (x << (32 - n)); }

    void compress()
    {
        static constexpr std::uint32_t k[64] = {
            0x428a2f98, 0x71374491, 0xb5c0fbcf, 0xe9b5dba5, 0x3956c25b, 0x59f111f1, 0x923f82a4, 0xab1c5ed5,
            0xd807aa98, 0x12835b01, 0x243185be, 0x550c7dc3, 0x72be5d74, 0x80deb1fe, 0x9bdc06a7, 0xc19bf174,
            0xe49b69c1, 0xefbe4786, 0x0fc19dc6, 0x240ca1cc, 0x2de92c6f, 0x4a7484aa, 0x5cb0a9dc, 0x76f988da,
            0x983e5152, 0xa831c66d, 0xb00327c8, 0xbf597fc7, 0xc6e00bf3, 0xd5a79147, 0x06ca6351, 0x14292967,
            0x27b70a85, 0x2e1b2138, 0x4d2c6dfc, 0x53380d13, 0x650a7354, 0x766a0abb, 0x81c2c92e, 0x92722c85,
            0xa2bfe8a1, 0xa81a664b, 0xc24b8b70, 0xc76c51a3, 0xd192e819, 0xd6990624, 0xf40e3585, 0x106aa070,
            0x19a4c116, 0x1e376c08, 0x2748774c, 0x34b0bcb5, 0x391c0cb3, 0x4ed8aa4a, 0x5b9cca4f, 0x682e6ff3,
            0x748f82ee, 0x78a5636f, 0x84c87814, 0x8cc70208, 0x90befffa, 0xa4506ceb, 0xbef9a3f7, 0xc67178f2};

        std::uint32_t w[64];
        for (int i = 0; i < 16; ++i)
            w[i] = (std::uint32_t(block_[i * 4]) << 24) | (std::uint32_t(block_[i * 4 + 1]) << 16) |
                   (std::uint32_t(block_[i * 4 + 2]) << 8) | std::uint32_t(block_[i * 4 + 3]);
        for (int i = 16; i < 64; ++i) {
            const std::uint32_t s0 = rotr(w[i - 15], 7) ^ rotr(w[i - 15], 18) ^ (w[i - 15] >> 3);
            const std::uint32_t s1 = rotr(w[i - 2], 17) ^ rotr(w[i - 2], 19) ^ (w[i - 2] >> 10);
            w[i] = w[i - 16] + s0 + w[i - 7] + s1;
        }

        std::uint32_t a = state_[0], b = state_[1], c = state_[2], d = state_[3];
        std::uint32_t e = state_[4], f = state_[5], g = state_[6], h = state_[7];
        for (int i = 0; i < 64; ++i) {
            const std::uint32_t s1 = rotr(e, 6) ^ rotr(e, 11) ^ rotr(e, 25);
            const std::uint32_t ch = (e & f) ^ (~e & g);
            const std::uint32_t t1 = h + s1 + ch + k[i] + w[i];
            const std::uint32_t s0 = rotr(a, 2) ^ rotr(a, 13) ^ rotr(a, 22);
            const std::uint32_t maj = (a & b) ^ (a & c) ^ (b & c);
            const std::uint32_t t2 = s0 + maj;
            h = g; g = f; f = e; e = d + t1; d = c; c = b; b = a; a = t1 + t2;
        }
        state_[0] += a; state_[1] += b; state_[2] += c; state_[3] += d;
        state_[4] += e; state_[5] += f; state_[6] += g; state_[7] += h;
    }

    std::uint32_t state_[8] = {0x6a09e667, 0xbb67ae85, 0x3c6ef372, 0xa54ff53a,
                               0x510e527f, 0x9b05688c, 0x1f83d9ab, 0x5be0cd19};
    std::uint8_t block_[64] = {};
    std::size_t block_size_ = 0;
    std::uint64_t total_bits_ = 0;
};

inline std::optional<std::array<std::uint8_t, 32>> hex32(std::string_view hex)
{
    if (hex.size() != 64)
        return std::nullopt;
    std::array<std::uint8_t, 32> out{};
    for (std::size_t i = 0; i < 32; ++i) {
        int value = 0;
        for (int half = 0; half < 2; ++half) {
            const char c = hex[i * 2 + half];
            int nibble;
            if (c >= '0' && c <= '9') nibble = c - '0';
            else if (c >= 'a' && c <= 'f') nibble = c - 'a' + 10;
            else return std::nullopt;  // lowercase only, as LEZ serializes
            value = value * 16 + nibble;
        }
        out[i] = static_cast<std::uint8_t>(value);
    }
    return out;
}

inline std::string toHex(const std::array<std::uint8_t, 32>& bytes)
{
    static const char* digits = "0123456789abcdef";
    std::string out;
    out.reserve(64);
    for (const std::uint8_t b : bytes) {
        out.push_back(digits[b >> 4]);
        out.push_back(digits[b & 0xf]);
    }
    return out;
}

} // namespace detail

inline std::string sha256Hex(std::string_view data)
{
    detail::Sha256 h;
    h.update(reinterpret_cast<const std::uint8_t*>(data.data()), data.size());
    return detail::toHex(h.finish());
}

inline bool isZoneIdHex(std::string_view value)
{
    return detail::hex32(value).has_value();
}

// LEZ v0.4 genesis zone derivation; nullopt for malformed inputs.
inline std::optional<std::string> deriveGenesisZone(
    std::string_view channel_id_hex,
    std::string_view genesis_hash_hex)
{
    const auto channel = detail::hex32(channel_id_hex);
    const auto genesis = detail::hex32(genesis_hash_hex);
    if (!channel || !genesis)
        return std::nullopt;

    static constexpr std::string_view kDomain = "/LEZ/v0.4/GenesisZone";
    detail::Sha256 h;
    h.update(reinterpret_cast<const std::uint8_t*>(kDomain.data()), kDomain.size());
    h.update(channel->data(), channel->size());
    h.update(genesis->data(), genesis->size());
    return detail::toHex(h.finish());
}

struct ZonePin {
    std::string_view network;       // e.g. "lez-testnet"
    std::string_view sequencer;     // endpoint the pin applies to
    std::string_view channel_id;    // 64 lowercase hex
    std::string_view genesis_hash;  // 64 lowercase hex
    std::string_view zone_id;       // 64 lowercase hex
    std::string_view source;        // where the values were verified
};

// Reviewed pins. Each entry must be verified from a source independent of
// the sequencer and added in a reviewed commit citing `source`; see
// docs/TESTNET_V04_MIGRATION.md. A pin never opens submission by itself
// (submission_gate.h). If a network re-geneses, its zone changes and bound
// wallets fail closed until the pin is re-verified and updated.
inline constexpr ZonePin kZonePins[] = {
    {"lez-testnet",
     "https://testnet.lez.logos.co",
     "0404040404040404040404040404040404040404040404040404040404040404",
     "ecf7242b99f61c56286c0007d13189dca873f142f46487a3c45f7dfeff37096e",
     "52a0e23142834d7fd34215a14622015982d3c0b2e5c0252a74addf9bb6671bcb",
     "2026-12-02: LEZ genesis block 1 read from an operator-run Bedrock node's "
     "immutable L1 inscription at slot 4518176 on channel 0404..04; block hash "
     "recomputed from its bytes; bytes, hash and derived zone match the "
     "sequencer's getBlock(1) and getZoneId"},
};

inline bool isValidZonePin(const ZonePin& pin)
{
    if (pin.network.empty() || pin.sequencer.empty() || pin.source.empty() ||
        !isZoneIdHex(pin.zone_id))
        return false;
    const auto derived = deriveGenesisZone(pin.channel_id, pin.genesis_hash);
    return derived.has_value() && *derived == pin.zone_id;
}

inline std::optional<ZonePin> zonePinForSequencer(std::string_view sequencer)
{
    for (const ZonePin& pin : kZonePins) {
        if (pin.sequencer == sequencer && isValidZonePin(pin))
            return pin;
    }
    return std::nullopt;
}

enum class ZoneBinding {
    Verified,
    PinMissing,
    PinInvalid,
    WalletZoneUnpinned,
    WalletZoneMismatch,
    SequencerZoneMismatch,
};

inline const char* zoneBindingCode(ZoneBinding binding)
{
    switch (binding) {
    case ZoneBinding::Verified: return "";
    case ZoneBinding::PinMissing: return "zone_pin_missing";
    case ZoneBinding::PinInvalid: return "zone_pin_invalid";
    case ZoneBinding::WalletZoneUnpinned: return "wallet_zone_unpinned";
    case ZoneBinding::WalletZoneMismatch: return "wallet_zone_mismatch";
    case ZoneBinding::SequencerZoneMismatch: return "sequencer_zone_mismatch";
    }
    return "zone_pin_missing";
}

struct ZoneBindingResult {
    ZoneBinding binding = ZoneBinding::PinMissing;
    std::string verified_zone_id;  // set only when Verified
};

// `wallet_config` is the open wallet's config.json; `observed_zone` is an
// optional sequencer getZoneId answer (consistency check only).
inline ZoneBindingResult evaluateZoneBinding(
    const std::optional<ZonePin>& pin,
    const nlohmann::json& wallet_config,
    const std::optional<std::string>& observed_zone)
{
    if (!pin.has_value())
        return {ZoneBinding::PinMissing, {}};
    if (!isValidZonePin(*pin))
        return {ZoneBinding::PinInvalid, {}};

    const auto zone = wallet_config.is_object() ? wallet_config.find("zone_id") : wallet_config.end();
    if (!wallet_config.is_object() || zone == wallet_config.end() || zone->is_null())
        return {ZoneBinding::WalletZoneUnpinned, {}};
    if (!zone->is_string() || zone->get<std::string>() != pin->zone_id)
        return {ZoneBinding::WalletZoneMismatch, {}};

    if (observed_zone.has_value() && *observed_zone != pin->zone_id)
        return {ZoneBinding::SequencerZoneMismatch, {}};

    return {ZoneBinding::Verified, std::string(pin->zone_id)};
}

// Pin a wallet config to the reviewed zone. Never replaces a different
// existing zone_id: that wallet was bound elsewhere and needs review.
inline std::optional<nlohmann::json> walletConfigWithZonePin(
    const nlohmann::json& config,
    const ZonePin& pin)
{
    if (!config.is_object() || !isValidZonePin(pin))
        return std::nullopt;
    const auto existing = config.find("zone_id");
    if (existing != config.end() && !existing->is_null() &&
        (!existing->is_string() || existing->get<std::string>() != pin.zone_id))
        return std::nullopt;
    nlohmann::json pinned = config;
    pinned["zone_id"] = std::string(pin.zone_id);
    return pinned;
}

} // namespace field

#pragma once

// Local devnet mode (FIELD_WALLET_LOCAL_DEVNET_BUILD): a loopback-only demo
// build. Never released or catalogued; ordinary packages never carry it.
//
// In this mode Field submits only to an explicit http://127.0.0.1:PORT
// sequencer whose chain identity it observes itself, only from a fresh
// owner-only disposable root, and only Public Send (submission_gate.h,
// execution_eligibility.h); the acceptance variant
// FIELD_WALLET_LOCAL_DEVNET_ALL_ROUTES enables every wallet-owned native route
// under the same loopback rules, including the shielding preparation and the
// unproven dry-run fee review those routes need (wallet create, restore,
// switch and zone binding stay refused; it is never packaged: check-lgx
// refuses every devnet plugin). Every rule below fails closed:
//   - The expected chain (sequencer origin, channel id, genesis hash) comes
//     from the operator's environment. That is an expectation, never
//     evidence: Field reads getChannelId, getBlock(1) and getZoneId from the
//     exact loopback origin (no DNS, no proxy, no redirect), recomputes block
//     1's hash from its bytes, derives the zone from the observed channel and
//     genesis, and requires all of it to equal the expectation and the
//     wallet's pinned zone. It repeats this at open and before every
//     submission decision.
//   - The disposable root must be owned by this user, mode 0700, not a
//     symlink, with a 0600 regular marker holding exactly the marker text.
//     Wallet config and storage must be 0600 regular files of this user,
//     single-linked, inside the root, reached without symlinks. This is
//     stricter than the ordinary resolver (wallet_lifecycle_gate.h), which is
//     unchanged.
//   - LEZ Core's loaded endpoint (get_sequencer_addr) must be the same origin
//     (LEZ may append a root slash).

#include "submission_gate.h"
#include "wallet_lifecycle_gate.h"
#include "zone_binding.h"

#include <array>
#include <cerrno>
#include <chrono>
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <functional>
#include <iterator>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include <arpa/inet.h>
#include <netinet/in.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <sys/time.h>
#include <unistd.h>

#include <nlohmann/json.hpp>

namespace field {

inline constexpr const char* kDevnetSequencerEnv = "FIELD_WALLET_DEVNET_SEQUENCER";
inline constexpr const char* kDevnetChannelEnv = "FIELD_WALLET_DEVNET_CHANNEL_ID";
inline constexpr const char* kDevnetGenesisEnv = "FIELD_WALLET_DEVNET_GENESIS_HASH";
inline constexpr std::string_view kDevnetNetwork = "lez-local-devnet";

// Compiled only into the devnet Core (preprocessor, so no other build can
// carry the text). Release checks (check-lgx.sh, verify-signed-lgx.sh)
// refuse any plugin that contains it.
#if defined(FIELD_WALLET_LOCAL_DEVNET_BUILD)
inline constexpr const char* kDevnetBuildMarker =
    "FIELD_WALLET_LOCAL_DEVNET_BUILD_NOT_FOR_RELEASE";
#endif

// The port of an exact "http://127.0.0.1:PORT" origin (1024..65535, no
// leading zero, nothing else), or nullopt.
inline std::optional<int> loopbackPort(std::string_view origin)
{
    static constexpr std::string_view kPrefix = "http://127.0.0.1:";
    if (origin.substr(0, kPrefix.size()) != kPrefix)
        return std::nullopt;
    const std::string_view digits = origin.substr(kPrefix.size());
    if (digits.empty() || digits.size() > 5 || digits[0] == '0')
        return std::nullopt;
    int port = 0;
    for (const char c : digits) {
        if (c < '0' || c > '9')
            return std::nullopt;
        port = port * 10 + (c - '0');
    }
    if (port < 1024 || port > 65535)
        return std::nullopt;
    return port;
}

struct DevnetPin {
    std::string sequencer;     // exact loopback origin
    std::string channel_id;    // 64 lowercase hex
    std::string genesis_hash;  // 64 lowercase hex
    std::string zone_id;       // derived

    // Views into this object: valid only while it lives.
    ZonePin view() const
    {
        return {kDevnetNetwork, sequencer, channel_id, genesis_hash, zone_id,
                "local devnet: expectation from the operator, confirmed by "
                "Field's own loopback observation"};
    }
};

// The operator's expected chain, or nullopt if any value is missing or not
// canonical.
inline std::optional<DevnetPin> devnetPinFrom(
    const char* sequencer, const char* channel_id, const char* genesis_hash)
{
    if (!sequencer || !channel_id || !genesis_hash || !loopbackPort(sequencer))
        return std::nullopt;
    const auto zone = deriveGenesisZone(channel_id, genesis_hash);
    if (!zone)
        return std::nullopt;
    return DevnetPin{sequencer, channel_id, genesis_hash, *zone};
}

namespace detail {

inline bool ownedWithMode(const struct stat& st, mode_t type, mode_t mode)
{
    return (st.st_mode & S_IFMT) == type && st.st_uid == ::geteuid() &&
           (st.st_mode & 07777) == mode;
}

} // namespace detail

// The canonical devnet root, or nullopt unless the configured path itself
// (not followed) is a 0700 directory of this user, it is not "/" or the home
// folder, and it holds a 0600 regular marker of this user with exactly the
// marker text.
inline std::optional<std::filesystem::path> strictDevnetRoot(const char* configured)
{
    namespace fs = std::filesystem;
    if (configured == nullptr || *configured != '/')
        return std::nullopt;
    struct stat st{};
    if (::lstat(configured, &st) != 0 || !detail::ownedWithMode(st, S_IFDIR, 0700))
        return std::nullopt;
    std::error_code ec;
    const fs::path root = fs::canonical(configured, ec);
    if (ec || !root.has_relative_path())
        return std::nullopt;
    if (const char* home = std::getenv("HOME")) {
        const fs::path h = fs::weakly_canonical(home, ec);
        if (!ec && h == root)
            return std::nullopt;
    }
    const fs::path marker = root / kDisposableRootMarkerFile;
    if (::lstat(marker.c_str(), &st) != 0 || !detail::ownedWithMode(st, S_IFREG, 0600))
        return std::nullopt;
    std::ifstream in(marker, std::ios::binary);
    const std::string text((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
    if (text != kDisposableRootMarkerContent)
        return std::nullopt;
    return root;
}

// A wallet file directly or deeper inside `root`, reached without symlinks,
// a single-linked 0600 regular file of this user.
inline bool strictDevnetFile(const std::filesystem::path& root, const std::string& file)
{
    namespace fs = std::filesystem;
    const fs::path path(file);
    if (!path.is_absolute())
        return false;
    const fs::path relative = path.lexically_normal().lexically_relative(root);
    if (relative.empty() || relative.is_absolute())
        return false;
    fs::path walk = root;
    for (const auto& part : relative) {
        if (part == ".." || part == ".")
            return false;
        walk /= part;
        struct stat st{};
        if (::lstat(walk.c_str(), &st) != 0 || S_ISLNK(st.st_mode))
            return false;
    }
    struct stat st{};
    return ::lstat(path.c_str(), &st) == 0 &&
           detail::ownedWithMode(st, S_IFREG, 0600) && st.st_nlink == 1;
}

// ---- observation ---------------------------------------------------------

struct ChainObservation {
    std::string channel_id;
    std::string genesis_hash;  // recomputed from block 1's bytes
    std::string zone_id;       // as getZoneId answered
};

// One JSON-RPC call: the "result" member, or nullopt on any failure.
using DevnetRpc = std::function<std::optional<nlohmann::json>(
    const std::string& method, const nlohmann::json& params)>;

namespace detail {

inline std::optional<std::vector<std::uint8_t>> base64Decode(std::string_view in)
{
    auto value = [](char c) -> int {
        if (c >= 'A' && c <= 'Z') return c - 'A';
        if (c >= 'a' && c <= 'z') return c - 'a' + 26;
        if (c >= '0' && c <= '9') return c - '0' + 52;
        if (c == '+') return 62;
        if (c == '/') return 63;
        return -1;
    };
    if (in.empty() || in.size() % 4 != 0)
        return std::nullopt;
    std::vector<std::uint8_t> out;
    out.reserve(in.size() / 4 * 3);
    for (std::size_t i = 0; i < in.size(); i += 4) {
        int v[4];
        int pad = 0;
        for (int j = 0; j < 4; ++j) {
            const char c = in[i + j];
            if (c == '=') {
                if (i + 4 != in.size() || j < 2)
                    return std::nullopt;
                v[j] = 0;
                ++pad;
            } else {
                if (pad)
                    return std::nullopt;
                v[j] = value(c);
                if (v[j] < 0)
                    return std::nullopt;
            }
        }
        const std::uint32_t n = (v[0] << 18) | (v[1] << 12) | (v[2] << 6) | v[3];
        out.push_back(static_cast<std::uint8_t>(n >> 16));
        if (pad < 2) out.push_back(static_cast<std::uint8_t>(n >> 8));
        if (pad < 1) out.push_back(static_cast<std::uint8_t>(n));
    }
    return out;
}

inline std::string bytesHex(const std::uint8_t* data, std::size_t size)
{
    static const char* digits = "0123456789abcdef";
    std::string out;
    for (std::size_t i = 0; i < size; ++i) {
        out.push_back(digits[data[i] >> 4]);
        out.push_back(digits[data[i] & 0xf]);
    }
    return out;
}

} // namespace detail

// Block 1's hash recomputed from its borsh bytes, as LEZ v0.4.1 does
// (lez/common/src/block.rs HashableBlockData::compute_hash): SHA-256 of the
// 32-byte prefix and the block without its stored hash and Bedrock status.
// Block borsh: block_id u64 | prev 32 | hash 32 | timestamp u64 | body | status u8.
inline std::optional<std::string> genesisHashFromBlock(const std::vector<std::uint8_t>& block)
{
    if (block.size() < 8 + 32 + 32 + 8 + 4 + 4 + 1)
        return std::nullopt;
    std::uint64_t id = 0;
    for (int i = 7; i >= 0; --i)
        id = (id << 8) | block[i];
    if (id != 1 || block.back() > 2)
        return std::nullopt;
    static constexpr std::uint8_t kPrefix[32] = {
        '/', 'L', 'E', 'E', '/', 'v', '0', '.', '3', '/', 'M', 'e', 's', 's', 'a', 'g',
        'e', '/', 'B', 'l', 'o', 'c', 'k', '/', 0, 0, 0, 0, 0, 0, 0, 0};
    detail::Sha256 h;
    h.update(kPrefix, sizeof kPrefix);
    h.update(block.data(), 40);                              // block_id, prev
    h.update(block.data() + 72, block.size() - 72 - 1);      // timestamp, body
    const auto computed = h.finish();
    if (!std::equal(computed.begin(), computed.end(), block.begin() + 40))
        return std::nullopt;
    return detail::toHex(computed);
}

// The chain identity as observed through `rpc`, or nullopt with `code` set.
inline std::optional<ChainObservation> observeChain(const DevnetRpc& rpc, const char*& code)
{
    code = "devnet_chain_unobserved";
    const auto channel = rpc("getChannelId", nlohmann::json::array());
    const auto block = rpc("getBlock", nlohmann::json::array({1}));
    const auto zone = rpc("getZoneId", nlohmann::json::array());
    if (!channel || !block || !zone || !channel->is_string() || !block->is_string() ||
        !zone->is_string())
        return std::nullopt;
    ChainObservation out{channel->get<std::string>(), {}, zone->get<std::string>()};
    if (!isZoneIdHex(out.channel_id) || !isZoneIdHex(out.zone_id)) {
        code = "devnet_chain_malformed";
        return std::nullopt;
    }
    const auto bytes = detail::base64Decode(block->get<std::string>());
    const auto genesis = bytes ? genesisHashFromBlock(*bytes) : std::nullopt;
    if (!genesis) {
        code = "devnet_genesis_unverified";
        return std::nullopt;
    }
    out.genesis_hash = *genesis;
    code = nullptr;
    return out;
}

// Refusal code, or nullptr when the open wallet, LEZ Core and the observed
// chain all agree with the expected devnet chain.
inline const char* devnetIdentityRefusal(
    const DevnetPin& pin,
    const std::optional<ChainObservation>& observed,
    const nlohmann::json& config,
    const std::optional<std::string>& loaded_sequencer)
{
    if (!config.is_object() || !config.contains("sequencer") ||
        !config["sequencer"].is_object() ||
        config["sequencer"].value("sequencer_addr", std::string()) != pin.sequencer)
        return "devnet_config_endpoint_mismatch";
    if (!config.contains("zone_id") || !config["zone_id"].is_string() ||
        config["zone_id"].get<std::string>() != pin.zone_id)
        return "devnet_config_zone_mismatch";
    if (loaded_sequencer.has_value() && *loaded_sequencer != pin.sequencer &&
        *loaded_sequencer != pin.sequencer + "/")
        return "devnet_loaded_endpoint_mismatch";
    if (!observed.has_value())
        return "devnet_chain_unobserved";
    if (observed->channel_id != pin.channel_id || observed->genesis_hash != pin.genesis_hash)
        return "devnet_chain_mismatch";
    const auto derived = deriveGenesisZone(observed->channel_id, observed->genesis_hash);
    if (!derived || *derived != pin.zone_id || observed->zone_id != pin.zone_id)
        return "devnet_zone_mismatch";
    return nullptr;
}

// ---- loopback JSON-RPC -----------------------------------------------------

namespace detail {

// The JSON body of one complete HTTP/1.1 200 response (Content-Length or
// chunked), or nullopt. Any other status, a redirect included, is refused.
inline std::optional<std::string> httpOkBody(const std::string& response)
{
    const auto end = response.find("\r\n\r\n");
    if (end == std::string::npos || response.compare(0, 13, "HTTP/1.1 200 ") != 0)
        return std::nullopt;
    std::string head = response.substr(0, end);
    for (char& c : head)
        if (c >= 'A' && c <= 'Z') c = static_cast<char>(c - 'A' + 'a');
    const std::string body = response.substr(end + 4);
    if (head.find("\r\ntransfer-encoding: chunked") != std::string::npos) {
        std::string out;
        std::size_t at = 0;
        while (true) {
            const auto line = body.find("\r\n", at);
            if (line == std::string::npos)
                return std::nullopt;
            std::size_t size = 0;
            try {
                size = std::stoul(body.substr(at, line - at), nullptr, 16);
            } catch (...) {
                return std::nullopt;
            }
            at = line + 2;
            if (size == 0)
                return out;
            if (at + size + 2 > body.size())
                return std::nullopt;
            out.append(body, at, size);
            at += size + 2;
        }
    }
    const auto cl = head.find("\r\ncontent-length: ");
    if (cl == std::string::npos)
        return std::nullopt;
    std::size_t length = 0;
    try {
        length = std::stoul(head.substr(cl + 18));
    } catch (...) {
        return std::nullopt;
    }
    if (body.size() != length)
        return std::nullopt;
    return body;
}

} // namespace detail

// JSON-RPC over a direct TCP connection to 127.0.0.1:port: no name lookup,
// no proxy, no redirect, bounded size and time.
inline DevnetRpc loopbackRpc(int port, int timeout_ms = 3000)
{
    return [port, timeout_ms](const std::string& method,
                              const nlohmann::json& params) -> std::optional<nlohmann::json> {
        static int next_id = 1;
        const int id = next_id++;
        const std::string payload = nlohmann::json{
            {"jsonrpc", "2.0"}, {"id", id}, {"method", method}, {"params", params}}.dump();
        const std::string request =
            "POST / HTTP/1.1\r\nHost: 127.0.0.1:" + std::to_string(port) +
            "\r\nContent-Type: application/json\r\nAccept: application/json\r\n"
            "Connection: close\r\nContent-Length: " + std::to_string(payload.size()) +
            "\r\n\r\n" + payload;

        const int fd = ::socket(AF_INET, SOCK_STREAM, 0);
        if (fd < 0)
            return std::nullopt;
        struct timeval tv{timeout_ms / 1000, (timeout_ms % 1000) * 1000};
        ::setsockopt(fd, SOL_SOCKET, SO_RCVTIMEO, &tv, sizeof tv);
        ::setsockopt(fd, SOL_SOCKET, SO_SNDTIMEO, &tv, sizeof tv);
        sockaddr_in addr{};
        addr.sin_family = AF_INET;
        addr.sin_port = htons(static_cast<std::uint16_t>(port));
        addr.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
        std::string response;
        bool ok = ::connect(fd, reinterpret_cast<sockaddr*>(&addr), sizeof addr) == 0;
        for (std::size_t sent = 0; ok && sent < request.size();) {
            const ssize_t n = ::send(fd, request.data() + sent, request.size() - sent, 0);
            ok = n > 0;
            if (ok) sent += static_cast<std::size_t>(n);
        }
        char buffer[8192];
        while (ok) {
            const ssize_t n = ::recv(fd, buffer, sizeof buffer, 0);
            if (n == 0) break;
            if (n < 0 || response.size() + n > (1u << 20)) { ok = false; break; }
            response.append(buffer, static_cast<std::size_t>(n));
        }
        ::close(fd);
        if (!ok)
            return std::nullopt;
        const auto body = detail::httpOkBody(response);
        if (!body)
            return std::nullopt;
        const auto doc = nlohmann::json::parse(*body, nullptr, false);
        if (!doc.is_object() || doc.value("jsonrpc", std::string()) != "2.0" ||
            !doc.contains("id") || doc["id"] != id || doc.contains("error") ||
            !doc.contains("result"))
            return std::nullopt;
        return doc["result"];
    };
}

} // namespace field

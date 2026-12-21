#include <logos_test.h>

// Local devnet helpers (local_devnet.h), exercised with synthetic fixtures
// only: temporary owner-only folders, a synthetic block 1 and a loopback
// HTTP server inside this process. No wallet, no sequencer, no network.

#include "local_devnet.h"

#include <atomic>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <string>
#include <thread>
#include <vector>

#include <sys/stat.h>

namespace {

namespace fs = std::filesystem;

std::string base64(const std::vector<std::uint8_t>& in)
{
    static const char* t = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
    std::string out;
    std::size_t i = 0;
    for (; i + 2 < in.size(); i += 3) {
        const std::uint32_t n = (in[i] << 16) | (in[i + 1] << 8) | in[i + 2];
        out += t[n >> 18]; out += t[(n >> 12) & 63]; out += t[(n >> 6) & 63]; out += t[n & 63];
    }
    if (i + 1 == in.size()) {
        const std::uint32_t n = in[i] << 16;
        out += t[n >> 18]; out += t[(n >> 12) & 63]; out += "==";
    } else if (i + 2 == in.size()) {
        const std::uint32_t n = (in[i] << 16) | (in[i + 1] << 8);
        out += t[n >> 18]; out += t[(n >> 12) & 63]; out += t[(n >> 6) & 63]; out += '=';
    }
    return out;
}

// A block 1 in LEZ v0.4.1 borsh with its hash computed as LEZ does.
std::vector<std::uint8_t> syntheticBlock(std::uint64_t id = 1, std::uint8_t timestamp_byte = 7)
{
    std::vector<std::uint8_t> b;
    for (int i = 0; i < 8; ++i) b.push_back(static_cast<std::uint8_t>(id >> (8 * i)));
    b.insert(b.end(), 32, 0);              // prev hash
    b.insert(b.end(), 32, 0);              // hash, filled below
    b.push_back(timestamp_byte); b.insert(b.end(), 7, 0);
    b.insert(b.end(), 4, 0);               // transactions: empty vec
    b.insert(b.end(), 4, 0);               // receipts: empty vec
    b.push_back(2);                        // Finalized
    static const std::uint8_t prefix[32] = {
        '/', 'L', 'E', 'E', '/', 'v', '0', '.', '3', '/', 'M', 'e', 's', 's', 'a', 'g',
        'e', '/', 'B', 'l', 'o', 'c', 'k', '/', 0, 0, 0, 0, 0, 0, 0, 0};
    field::detail::Sha256 h;
    h.update(prefix, 32);
    h.update(b.data(), 40);
    h.update(b.data() + 72, b.size() - 73);
    const auto hash = h.finish();
    std::copy(hash.begin(), hash.end(), b.begin() + 40);
    return b;
}

const std::string kChannel(64, '4');

struct Chain {
    std::string channel = kChannel;
    std::string block = base64(syntheticBlock());
    std::string genesis = *field::genesisHashFromBlock(syntheticBlock());
    std::string zone = *field::deriveGenesisZone(kChannel, genesis);
};

field::DevnetRpc fakeRpc(const Chain& c, int* calls = nullptr)
{
    return [c, calls](const std::string& method, const nlohmann::json&) -> std::optional<nlohmann::json> {
        if (calls) ++*calls;
        if (method == "getChannelId") return c.channel;
        if (method == "getBlock") return c.block;
        if (method == "getZoneId") return c.zone;
        return std::nullopt;
    };
}

field::DevnetPin pinFor(const Chain& c, const std::string& origin = "http://127.0.0.1:8545")
{
    return *field::devnetPinFrom(origin.c_str(), c.channel.c_str(), c.genesis.c_str());
}

nlohmann::json configFor(const field::DevnetPin& pin)
{
    return {{"zone_id", pin.zone_id}, {"sequencer", {{"sequencer_addr", pin.sequencer}}}};
}

struct Root {
    fs::path path;
    Root()
    {
        const char* tmp = std::getenv("TMPDIR");
        path = fs::path(tmp ? tmp : "/tmp") /
               ("fw-devnet-" + std::to_string(::getpid()) + "-" + std::to_string(counter()++));
        fs::create_directory(path);
        ::chmod(path.c_str(), 0700);
        write(".field-wallet-v04-disposable", "field-wallet-v04-disposable");
        write("config.json", "{}");
        write("storage.json", "{}");
    }
    ~Root() { std::error_code ec; fs::remove_all(path, ec); }
    static int& counter() { static int n = 0; return n; }
    void write(const std::string& name, const std::string& text, mode_t mode = 0600)
    {
        std::ofstream(path / name, std::ios::binary) << text;
        ::chmod((path / name).c_str(), mode);
    }
    std::optional<fs::path> resolve() const { return field::strictDevnetRoot(path.c_str()); }
};

} // namespace

LOGOS_TEST(devnet_endpoint_is_an_exact_ipv4_loopback_origin)
{
    LOGOS_ASSERT_TRUE(field::loopbackPort("http://127.0.0.1:8545") == std::optional<int>(8545));
    LOGOS_ASSERT_TRUE(field::loopbackPort("http://127.0.0.1:1024") == std::optional<int>(1024));
    LOGOS_ASSERT_TRUE(field::loopbackPort("http://127.0.0.1:65535") == std::optional<int>(65535));
    for (const char* bad : {"https://127.0.0.1:8545", "http://localhost:8545", "http://127.0.0.2:8545",
                            "http://[::1]:8545", "http://127.0.0.1", "http://127.0.0.1:80",
                            "http://127.0.0.1:1023", "http://127.0.0.1:65536", "http://127.0.0.1:08545",
                            "http://127.0.0.1:8545/", "http://127.0.0.1:8545/rpc", "http://127.0.0.1:8545?x",
                            "http://127.0.0.1:8545#x", "http://user@127.0.0.1:8545",
                            "http://127.0.0.1.evil:8545", "https://testnet.lez.logos.co", ""})
        LOGOS_ASSERT_FALSE(field::loopbackPort(bad).has_value());
}

LOGOS_TEST(devnet_pin_needs_canonical_values_and_derives_its_zone)
{
    const Chain c;
    const auto pin = pinFor(c);
    LOGOS_ASSERT_EQ(pin.zone_id, c.zone);
    LOGOS_ASSERT_EQ(std::string(pin.view().network), std::string("lez-local-devnet"));
    std::string upper = c.channel; upper[0] = 'A';
    LOGOS_ASSERT_FALSE(field::devnetPinFrom("http://127.0.0.1:8545", upper.c_str(), c.genesis.c_str()));
    LOGOS_ASSERT_FALSE(field::devnetPinFrom("https://testnet.lez.logos.co", c.channel.c_str(), c.genesis.c_str()));
    LOGOS_ASSERT_FALSE(field::devnetPinFrom(nullptr, c.channel.c_str(), c.genesis.c_str()));
    LOGOS_ASSERT_FALSE(field::devnetPinFrom("http://127.0.0.1:8545", c.channel.c_str(), nullptr));
}

LOGOS_TEST(devnet_root_must_be_owner_only_with_an_exact_marker)
{
    {
        Root r;
        LOGOS_ASSERT_TRUE(r.resolve().has_value());
    }
    {
        Root r; ::chmod(r.path.c_str(), 0755);
        LOGOS_ASSERT_FALSE(r.resolve().has_value());
    }
    {
        Root r; r.write(".field-wallet-v04-disposable", "field-wallet-v04-disposable", 0644);
        LOGOS_ASSERT_FALSE(r.resolve().has_value());
    }
    {
        Root r; r.write(".field-wallet-v04-disposable", "field-wallet-v04-disposable\nextra");
        LOGOS_ASSERT_FALSE(r.resolve().has_value());
    }
    {
        Root r; fs::remove(r.path / ".field-wallet-v04-disposable");
        LOGOS_ASSERT_FALSE(r.resolve().has_value());
    }
    {
        Root r; fs::remove(r.path / ".field-wallet-v04-disposable");
        r.write("real-marker", "field-wallet-v04-disposable");
        fs::create_symlink(r.path / "real-marker", r.path / ".field-wallet-v04-disposable");
        LOGOS_ASSERT_FALSE(r.resolve().has_value());
    }
    {
        Root r; const fs::path link = r.path.string() + "-link";
        fs::create_directory_symlink(r.path, link);
        LOGOS_ASSERT_FALSE(field::strictDevnetRoot(link.c_str()).has_value());
        fs::remove(link);
    }
    LOGOS_ASSERT_FALSE(field::strictDevnetRoot("relative/root").has_value());
    LOGOS_ASSERT_FALSE(field::strictDevnetRoot("/").has_value());
    LOGOS_ASSERT_FALSE(field::strictDevnetRoot(nullptr).has_value());
}

LOGOS_TEST(devnet_wallet_files_must_be_owner_only_inside_the_root)
{
    Root r;
    const fs::path root = *r.resolve();
    LOGOS_ASSERT_TRUE(field::strictDevnetFile(root, (root / "config.json").string()));
    r.write("open.json", "{}", 0644);
    LOGOS_ASSERT_FALSE(field::strictDevnetFile(root, (root / "open.json").string()));
    fs::create_symlink(root / "config.json", root / "alias.json");
    LOGOS_ASSERT_FALSE(field::strictDevnetFile(root, (root / "alias.json").string()));
    fs::create_hard_link(root / "storage.json", root / "second-link.json");
    LOGOS_ASSERT_FALSE(field::strictDevnetFile(root, (root / "storage.json").string()));
    LOGOS_ASSERT_FALSE(field::strictDevnetFile(root, (root / ".." / "elsewhere.json").string()));
    LOGOS_ASSERT_FALSE(field::strictDevnetFile(root, "config.json"));
    fs::create_directory(root / "real");
    ::chmod((root / "real").c_str(), 0700);
    r.write("real/config.json", "{}");
    fs::create_directory_symlink(root / "real", root / "via");
    LOGOS_ASSERT_TRUE(field::strictDevnetFile(root, (root / "real" / "config.json").string()));
    LOGOS_ASSERT_FALSE(field::strictDevnetFile(root, (root / "via" / "config.json").string()));
    LOGOS_ASSERT_FALSE(field::strictDevnetFile(root, (root / "missing.json").string()));
}

LOGOS_TEST(devnet_genesis_is_recomputed_from_block_one)
{
    const auto block = syntheticBlock();
    LOGOS_ASSERT_TRUE(field::genesisHashFromBlock(block).has_value());
    auto tampered = block; tampered[72] ^= 1;      // timestamp changed, stored hash kept
    LOGOS_ASSERT_FALSE(field::genesisHashFromBlock(tampered).has_value());
    auto rehashed = block; rehashed[40] ^= 1;      // stored hash changed
    LOGOS_ASSERT_FALSE(field::genesisHashFromBlock(rehashed).has_value());
    LOGOS_ASSERT_FALSE(field::genesisHashFromBlock(syntheticBlock(2)).has_value());
    auto status = block; status.back() = 9;
    LOGOS_ASSERT_FALSE(field::genesisHashFromBlock(status).has_value());
    LOGOS_ASSERT_FALSE(field::genesisHashFromBlock({1, 0, 0}).has_value());
}

LOGOS_TEST(devnet_observation_reads_all_three_and_verifies_them)
{
    const Chain c;
    const char* code = "x";
    int calls = 0;
    const auto seen = field::observeChain(fakeRpc(c, &calls), code);
    LOGOS_ASSERT_TRUE(seen.has_value());
    LOGOS_ASSERT_TRUE(code == nullptr);
    LOGOS_ASSERT_EQ(calls, 3);
    LOGOS_ASSERT_EQ(seen->genesis_hash, c.genesis);
    LOGOS_ASSERT_EQ(seen->zone_id, c.zone);

    Chain bad = c; bad.block = "not base64!";
    LOGOS_ASSERT_FALSE(field::observeChain(fakeRpc(bad), code).has_value());
    LOGOS_ASSERT_EQ(std::string(code), std::string("devnet_genesis_unverified"));
    bad = c; bad.channel = "0x" + std::string(62, '4');
    LOGOS_ASSERT_FALSE(field::observeChain(fakeRpc(bad), code).has_value());
    LOGOS_ASSERT_EQ(std::string(code), std::string("devnet_chain_malformed"));
    const field::DevnetRpc dead = [](const std::string&, const nlohmann::json&) {
        return std::optional<nlohmann::json>(); };
    LOGOS_ASSERT_FALSE(field::observeChain(dead, code).has_value());
    LOGOS_ASSERT_EQ(std::string(code), std::string("devnet_chain_unobserved"));
}

LOGOS_TEST(devnet_identity_requires_config_core_and_chain_to_agree)
{
    const Chain c;
    const auto pin = pinFor(c);
    const char* code = nullptr;
    const auto seen = field::observeChain(fakeRpc(c), code);
    const auto config = configFor(pin);
    auto refusal = [&](const nlohmann::json& cfg, std::optional<std::string> loaded,
                       std::optional<field::ChainObservation> obs) {
        const char* r = field::devnetIdentityRefusal(pin, obs, cfg, loaded);
        return std::string(r ? r : "");
    };
    LOGOS_ASSERT_EQ(refusal(config, std::nullopt, seen), std::string());
    LOGOS_ASSERT_EQ(refusal(config, std::string("http://127.0.0.1:8545"), seen), std::string());
    LOGOS_ASSERT_EQ(refusal(config, std::string("http://127.0.0.1:8545/"), seen), std::string());

    // Foreign or aliased endpoints, in the config or loaded in LEZ Core.
    for (const char* other : {"https://testnet.lez.logos.co", "http://localhost:8545",
                              "http://127.0.0.1:8546", "http://127.0.0.1:8545/rpc"}) {
        auto cfg = config; cfg["sequencer"]["sequencer_addr"] = other;
        LOGOS_ASSERT_EQ(refusal(cfg, std::nullopt, seen), std::string("devnet_config_endpoint_mismatch"));
        LOGOS_ASSERT_EQ(refusal(config, std::string(other), seen), std::string("devnet_loaded_endpoint_mismatch"));
    }
    LOGOS_ASSERT_EQ(refusal(config, std::string(""), seen), std::string("devnet_loaded_endpoint_mismatch"));

    // Stale or different wallet zone.
    auto cfg = config; cfg["zone_id"] = std::string(64, 'e');
    LOGOS_ASSERT_EQ(refusal(cfg, std::nullopt, seen), std::string("devnet_config_zone_mismatch"));
    cfg.erase("zone_id");
    LOGOS_ASSERT_EQ(refusal(cfg, std::nullopt, seen), std::string("devnet_config_zone_mismatch"));

    // The chain behind the loopback port is not the expected one.
    LOGOS_ASSERT_EQ(refusal(config, std::nullopt, std::nullopt), std::string("devnet_chain_unobserved"));
    Chain regenesis = c; regenesis.block = base64(syntheticBlock(1, 8));
    LOGOS_ASSERT_EQ(refusal(config, std::nullopt, field::observeChain(fakeRpc(regenesis), code)),
                    std::string("devnet_chain_mismatch"));
    Chain other_channel = c; other_channel.channel = std::string(64, '5');
    LOGOS_ASSERT_EQ(refusal(config, std::nullopt, field::observeChain(fakeRpc(other_channel), code)),
                    std::string("devnet_chain_mismatch"));
    Chain lying_zone = c; lying_zone.zone = std::string(64, '9');
    LOGOS_ASSERT_EQ(refusal(config, std::nullopt, field::observeChain(fakeRpc(lying_zone), code)),
                    std::string("devnet_zone_mismatch"));
}

namespace {

// One-shot loopback HTTP server: answers each connection with the next
// canned response.
struct LoopbackServer {
    int fd = -1;
    int port = 0;
    std::thread thread;
    std::atomic<int> served{0};
    explicit LoopbackServer(std::vector<std::string> responses)
    {
        fd = ::socket(AF_INET, SOCK_STREAM, 0);
        sockaddr_in addr{};
        addr.sin_family = AF_INET;
        addr.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
        ::bind(fd, reinterpret_cast<sockaddr*>(&addr), sizeof addr);
        socklen_t len = sizeof addr;
        ::getsockname(fd, reinterpret_cast<sockaddr*>(&addr), &len);
        port = ntohs(addr.sin_port);
        ::listen(fd, 8);
        thread = std::thread([this, responses] {
            for (const auto& response : responses) {
                const int c = ::accept(fd, nullptr, nullptr);
                if (c < 0) return;
                char buf[4096];
                std::string req;
                while (req.find("\r\n\r\n") == std::string::npos) {
                    const ssize_t n = ::recv(c, buf, sizeof buf, 0);
                    if (n <= 0) break;
                    req.append(buf, n);
                }
                const auto cl = req.find("Content-Length: ");
                const auto body = req.find("\r\n\r\n");
                if (cl != std::string::npos && body != std::string::npos) {
                    const std::size_t want = std::stoul(req.substr(cl + 16));
                    while (req.size() - body - 4 < want) {
                        const ssize_t n = ::recv(c, buf, sizeof buf, 0);
                        if (n <= 0) break;
                        req.append(buf, n);
                    }
                }
                ::send(c, response.data(), response.size(), 0);
                ::close(c);
                ++served;
            }
        });
    }
    ~LoopbackServer() { ::shutdown(fd, SHUT_RDWR); ::close(fd); if (thread.joinable()) thread.join(); }
};

std::string ok(const std::string& body)
{
    return "HTTP/1.1 200 OK\r\nContent-Type: application/json\r\nContent-Length: " +
           std::to_string(body.size()) + "\r\n\r\n" + body;
}

} // namespace

LOGOS_TEST(devnet_rpc_speaks_json_rpc_to_loopback_only_without_redirects)
{
    int closed_port = 0;
    {
        LoopbackServer server({
            ok(R"({"jsonrpc":"2.0","id":1,"result":"aa"})"),
            "HTTP/1.1 200 OK\r\nTransfer-Encoding: chunked\r\n\r\n"
            "1a\r\n{\"jsonrpc\":\"2.0\",\"id\":2,\"r\r\n" "d\r\nesult\":[1,2]}\r\n0\r\n\r\n",
            "HTTP/1.1 302 Found\r\nLocation: https://testnet.lez.logos.co/\r\nContent-Length: 0\r\n\r\n",
            ok(R"({"jsonrpc":"2.0","id":99,"result":"aa"})"),
            ok(R"({"jsonrpc":"2.0","id":5,"error":{"code":-1}})"),
            "HTTP/1.1 200 OK\r\nContent-Length: 50\r\n\r\n{\"short\":1}",
        });
        closed_port = server.port;
        // Each call gets its own id; the client checks the answer carries it.
        const auto rpc = field::loopbackRpc(server.port, 2000);
        int id = 0;
        const field::DevnetRpc numbered = [&](const std::string& m, const nlohmann::json& p) {
            ++id;
            return rpc(m, p);
        };
        const auto first = numbered("getChannelId", nlohmann::json::array());
        LOGOS_ASSERT_TRUE(first.has_value() && *first == "aa");
        const auto chunked = numbered("getZoneId", nlohmann::json::array());
        LOGOS_ASSERT_TRUE(chunked.has_value() && *chunked == nlohmann::json::array({1, 2}));
        LOGOS_ASSERT_FALSE(numbered("getBlock", nlohmann::json::array({1})).has_value());  // redirect
        LOGOS_ASSERT_FALSE(numbered("getZoneId", nlohmann::json::array()).has_value());    // wrong id
        LOGOS_ASSERT_FALSE(numbered("getZoneId", nlohmann::json::array()).has_value());    // error
        LOGOS_ASSERT_FALSE(numbered("getZoneId", nlohmann::json::array()).has_value());    // truncated
        LOGOS_ASSERT_EQ(server.served.load(), 6);
    }
    // Nothing listening any more: refused, no fallback.
    LOGOS_ASSERT_FALSE(field::loopbackRpc(closed_port, 500)("getZoneId", nlohmann::json::array()).has_value());
}

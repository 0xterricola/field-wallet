#include <logos_test.h>

#include <atomic>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <string>

#include <sys/stat.h>
#include <unistd.h>

#include <nlohmann/json.hpp>

#include "durable_file.h"
#include "zone_binding_store.h"

namespace {

namespace fs = std::filesystem;
using nlohmann::json;

const char* kSeq = "https://seq.example";
const char* kZone = "481fcc9776b4b09b310aaa22911b37d6aea094c4aa8ffa083ef22aa2c1250acd";
const char* kOtherZone = "0000000000000000000000000000000000000000000000000000000000000001";

constexpr field::ZonePin kPin{
    "lez-test", "https://seq.example",
    "0404040404040404040404040404040404040404040404040404040404040404",
    "1111111111111111111111111111111111111111111111111111111111111111",
    "481fcc9776b4b09b310aaa22911b37d6aea094c4aa8ffa083ef22aa2c1250acd",
    "test vector"};

field::ZonePinLookup testPins()
{
    return [](std::string_view sequencer) -> std::optional<field::ZonePin> {
        if (sequencer == kPin.sequencer)
            return kPin;
        return std::nullopt;
    };
}

// Makes a directory read-only for the scope (a real write failure: no file
// can be created in it), restoring access afterwards.
struct ReadOnly {
    fs::path dir;
    explicit ReadOnly(fs::path d) : dir(std::move(d)) { ::chmod(dir.c_str(), 0500); }
    ~ReadOnly() { ::chmod(dir.c_str(), 0700); }
};

struct TempDir {
    fs::path path;
    TempDir()
    {
        static std::atomic<int> counter{0};
        path = fs::temp_directory_path() /
               ("field-zone-bind-" + std::to_string(::getpid()) + "-" + std::to_string(counter++));
        fs::remove_all(path);
        fs::create_directories(path);
        path = fs::canonical(path);
    }
    ~TempDir()
    {
        std::error_code ignored;
        fs::remove_all(path, ignored);
    }
};

std::string readAll(const fs::path& path)
{
    std::ifstream input(path, std::ios::binary);
    return {std::istreambuf_iterator<char>(input), std::istreambuf_iterator<char>()};
}

void writeAll(const fs::path& path, const std::string& content)
{
    std::ofstream output(path, std::ios::binary | std::ios::trunc);
    output << content;
}

json v04Config(const std::string& sequencer)
{
    return json{{"sequencer", {{"sequencer_addr", sequencer}, {"seq_poll_timeout_millis", 12000}}},
                {"initial_accounts", json::array()}};
}

// A wallet folder as lez_core leaves it: config plus encrypted storage.
struct WalletFolder {
    TempDir dir;
    fs::path config = dir.path / "config.json";
    fs::path storage = dir.path / "storage.json";
    std::string storage_bytes = "{\"ciphertext\":\"not-really-encrypted-test-bytes\"}";

    explicit WalletFolder(const json& cfg)
    {
        writeAll(config, cfg.dump(2) + "\n");
        writeAll(storage, storage_bytes);
    }
};

} // namespace

LOGOS_TEST(durable_write_replaces_atomically_and_leaves_no_temporary)
{
    TempDir dir;
    const fs::path target = dir.path / "nested" / "file.json";
    LOGOS_ASSERT_TRUE(field::writeFileDurably(target, "first"));
    LOGOS_ASSERT_TRUE(field::writeFileDurably(target, "second"));
    LOGOS_ASSERT_EQ(readAll(target), std::string("second"));
    LOGOS_ASSERT_FALSE(fs::exists(fs::path(target.string() + ".tmp")));
    LOGOS_ASSERT_TRUE(field::syncPathToDisk(target.parent_path(), true));
}

LOGOS_TEST(durable_write_failure_keeps_previous_contents)
{
    TempDir dir;
    const fs::path target = dir.path / "file.json";
    writeAll(target, "previous");
    {
        ReadOnly blocked(dir.path);
        LOGOS_ASSERT_FALSE(field::writeFileDurably(target, "next"));
    }
    LOGOS_ASSERT_EQ(readAll(target), std::string("previous"));
    // The old predictable temporary name is irrelevant: a symlink planted
    // there is never followed.
    const fs::path sentinel = dir.path / "outside-sentinel";
    writeAll(sentinel, "keep");
    fs::create_symlink(sentinel, fs::path(target.string() + ".tmp"));
    LOGOS_ASSERT_TRUE(field::writeFileDurably(target, "next"));
    LOGOS_ASSERT_EQ(readAll(target), std::string("next"));
    LOGOS_ASSERT_EQ(readAll(sentinel), std::string("keep"));
}

LOGOS_TEST(binding_writes_pinned_zone_and_survives_restart)
{
    WalletFolder wallet(v04Config(kSeq));

    const auto preview = field::planZoneBinding(*field::readWalletConfig(wallet.config), testPins());
    LOGOS_ASSERT_EQ(preview.code, std::string("zone_bindable"));
    LOGOS_ASSERT_EQ(field::zoneBindingPreviewJson(preview)["zoneId"].get<std::string>(), std::string(kZone));

    LOGOS_ASSERT_EQ(field::bindWalletConfigZone(wallet.dir.path, wallet.config, kZone, testPins()), std::string("zone_bound"));

    // A fresh read stands in for a restart: the binding is on disk.
    const auto reloaded = field::readWalletConfig(wallet.config);
    LOGOS_ASSERT_TRUE(reloaded.has_value());
    LOGOS_ASSERT_EQ((*reloaded)["zone_id"].get<std::string>(), std::string(kZone));
    LOGOS_ASSERT_EQ((*reloaded)["sequencer"]["seq_poll_timeout_millis"].get<int>(), 12000);
    LOGOS_ASSERT_TRUE(field::evaluateZoneBinding(kPin, *reloaded, std::nullopt).binding ==
                      field::ZoneBinding::Verified);
    // Encrypted storage is never touched.
    LOGOS_ASSERT_EQ(readAll(wallet.storage), wallet.storage_bytes);
    LOGOS_ASSERT_FALSE(fs::exists(fs::path(wallet.config.string() + ".tmp")));

    // Binding again is idempotent and writes nothing new.
    const std::string bound = readAll(wallet.config);
    LOGOS_ASSERT_EQ(field::bindWalletConfigZone(wallet.dir.path, wallet.config, kZone, testPins()),
                    std::string("zone_already_bound"));
    LOGOS_ASSERT_EQ(readAll(wallet.config), bound);
}

LOGOS_TEST(binding_refuses_unknown_endpoints)
{
    for (const char* endpoint : {"https://other.example", "https://seq.example/", "http://seq.example", ""}) {
        WalletFolder wallet(v04Config(endpoint));
        const std::string before = readAll(wallet.config);
        const std::string code = field::bindWalletConfigZone(wallet.dir.path, wallet.config, kZone, testPins());
        LOGOS_ASSERT_TRUE(code == "zone_pin_missing" || code == "wallet_config_unreadable");
        LOGOS_ASSERT_EQ(readAll(wallet.config), before);
    }
}

LOGOS_TEST(binding_requires_the_exact_confirmed_zone)
{
    WalletFolder wallet(v04Config(kSeq));
    const std::string before = readAll(wallet.config);
    for (const std::string confirmed : {std::string(kOtherZone), std::string(""),
                                        std::string("481FCC9776B4B09B310AAA22911B37D6AEA094C4AA8FFA083EF22AA2C1250ACD"),
                                        std::string(kZone) + " "}) {
        LOGOS_ASSERT_EQ(field::bindWalletConfigZone(wallet.dir.path, wallet.config, confirmed, testPins()),
                        std::string("zone_confirmation_mismatch"));
        LOGOS_ASSERT_EQ(readAll(wallet.config), before);
    }
}

LOGOS_TEST(binding_never_overwrites_an_existing_zone)
{
    json conflicting = v04Config(kSeq);
    conflicting["zone_id"] = kOtherZone;
    WalletFolder wallet(conflicting);
    const std::string before = readAll(wallet.config);
    LOGOS_ASSERT_EQ(field::bindWalletConfigZone(wallet.dir.path, wallet.config, kZone, testPins()),
                    std::string("wallet_zone_conflict"));
    LOGOS_ASSERT_EQ(readAll(wallet.config), before);

    for (const json odd : {json(42), json::array(), json("not-hex"), json(std::string(kZone).substr(1))}) {
        json cfg = v04Config(kSeq);
        cfg["zone_id"] = odd;
        WalletFolder w(cfg);
        const std::string b = readAll(w.config);
        LOGOS_ASSERT_EQ(field::bindWalletConfigZone(w.dir.path, w.config, kZone, testPins()),
                        std::string("wallet_zone_conflict"));
        LOGOS_ASSERT_EQ(readAll(w.config), b);
    }
}

LOGOS_TEST(binding_refuses_legacy_and_unreadable_configs)
{
    WalletFolder legacy(json{{"sequencers", json::array({{{"sequencer_addr", kSeq}}})}});
    const std::string legacy_before = readAll(legacy.config);
    LOGOS_ASSERT_EQ(field::bindWalletConfigZone(legacy.dir.path, legacy.config, kZone, testPins()),
                    std::string("legacy_wallet_unsupported"));
    LOGOS_ASSERT_EQ(readAll(legacy.config), legacy_before);

    TempDir dir;
    const fs::path torn = dir.path / "config.json";
    writeAll(torn, "{\"sequencer\": {\"sequencer_addr\": \"https://seq.exa");  // interrupted write
    LOGOS_ASSERT_EQ(field::bindWalletConfigZone(dir.path, torn, kZone, testPins()),
                    std::string("wallet_config_unreadable"));
    LOGOS_ASSERT_EQ(readAll(torn), std::string("{\"sequencer\": {\"sequencer_addr\": \"https://seq.exa"));
    LOGOS_ASSERT_EQ(field::bindWalletConfigZone(dir.path, dir.path / "missing.json", kZone, testPins()),
                    std::string("wallet_config_unreadable"));
}

LOGOS_TEST(binding_write_failure_leaves_config_unbound)
{
    WalletFolder wallet(v04Config(kSeq));
    const std::string before = readAll(wallet.config);
    {
        ReadOnly blocked(wallet.dir.path);
        LOGOS_ASSERT_EQ(field::bindWalletConfigZone(wallet.dir.path, wallet.config, kZone, testPins()),
                        std::string("config_write_failed"));
    }
    LOGOS_ASSERT_EQ(readAll(wallet.config), before);
    LOGOS_ASSERT_EQ(readAll(wallet.storage), wallet.storage_bytes);
}

LOGOS_TEST(interrupted_binding_recovers_on_retry)
{
    // Crash before the rename: a stale temporary is left beside the intact
    // config. The retry ignores and replaces it.
    WalletFolder before_rename(v04Config(kSeq));
    const fs::path stale = before_rename.dir.path / ".config.json.tmp-0123456789abcdef";
    writeAll(stale, "{\"zone_id\": \"garbage");
    LOGOS_ASSERT_EQ(field::bindWalletConfigZone(before_rename.dir.path, before_rename.config, kZone, testPins()),
                    std::string("zone_bound"));
    // The stale temporary is never read; the config holds the binding.
    LOGOS_ASSERT_EQ((*field::readWalletConfig(before_rename.config))["zone_id"].get<std::string>(),
                    std::string(kZone));

    // Crash after the rename but before the caller recorded success: the
    // retry sees the binding and reports it without writing again.
    json bound = v04Config(kSeq);
    bound["zone_id"] = kZone;
    WalletFolder after_rename(bound);
    LOGOS_ASSERT_EQ(field::bindWalletConfigZone(after_rename.dir.path, after_rename.config, kZone, testPins()),
                    std::string("zone_already_bound"));
}

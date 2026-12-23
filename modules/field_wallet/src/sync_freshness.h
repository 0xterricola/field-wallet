#pragma once

// Private balance freshness: when the open wallet's private state was last
// SUCCESSFULLY synchronized, per wallet and zone, persisted in Field's own
// data folder (never in wallet files).
//
// - Only a verified sync (sync to tip proven, storage saved and synced)
//   records a success. A balance query, a refresh click or a partial sync
//   records nothing.
// - A failure records its time and code next to, and never over, the last
//   good time.
// - The UI state is derived: never synced, synced, stale (older than
//   kSyncStaleAfterMs) or failed (the latest attempt failed). "Syncing" is
//   the UI's own in-flight state. None of these grants spending: private
//   routes still require privateSyncCurrent at preparation and approval.

#include <algorithm>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <optional>
#include <string>
#include <vector>

#include <nlohmann/json.hpp>

#include "durable_file.h"

namespace field {

inline constexpr const char* kSyncFreshnessFile = "private_sync_freshness.json";
inline constexpr int64_t kSyncStaleAfterMs = 15LL * 60 * 1000;
inline constexpr std::size_t kSyncFreshnessMaxEntries = 64;

struct SyncFreshness {
    std::string wallet;     // wallet storage path (Field's own wallet scope)
    std::string zone;       // verified zone ID, or "" when unverified
    int64_t last_synced_ms = 0;      // 0: never
    int64_t last_synced_block = -1;
    int64_t last_failure_ms = 0;     // 0: none since the last success
    std::string last_failure_code;
};

inline std::string syncFreshnessState(const SyncFreshness& f, int64_t now_ms)
{
    if (f.last_failure_ms > 0 && f.last_failure_ms >= f.last_synced_ms)
        return "failed";
    if (f.last_synced_ms <= 0)
        return "never";
    if (now_ms - f.last_synced_ms > kSyncStaleAfterMs)
        return "stale";
    return "synced";
}

inline nlohmann::json syncFreshnessJson(const SyncFreshness& f, int64_t now_ms)
{
    nlohmann::json out{{"state", syncFreshnessState(f, now_ms)},
                       {"staleAfterMs", kSyncStaleAfterMs}};
    if (f.last_synced_ms > 0) {
        out["lastSyncedMs"] = f.last_synced_ms;
        out["lastSyncedBlock"] = f.last_synced_block;
    }
    if (f.last_failure_ms > 0) {
        out["lastFailureMs"] = f.last_failure_ms;
        out["lastFailureCode"] = f.last_failure_code;
    }
    return out;
}

class SyncFreshnessStore {
public:
    void initialize(const std::string& folder) { folder_ = folder; }
    bool ready() const { return !folder_.empty(); }

    SyncFreshness read(const std::string& wallet, const std::string& zone) const
    {
        for (const auto& e : load())
            if (e.wallet == wallet && e.zone == zone)
                return e;
        SyncFreshness none;
        none.wallet = wallet;
        none.zone = zone;
        return none;
    }

    bool recordSuccess(const std::string& wallet, const std::string& zone,
                       int64_t now_ms, int64_t block)
    {
        if (wallet.empty() || now_ms <= 0 || block < 0)
            return false;
        return update(wallet, zone, [&](SyncFreshness& e) {
            e.last_synced_ms = now_ms;
            e.last_synced_block = block;
            e.last_failure_ms = 0;
            e.last_failure_code.clear();
        });
    }

    // Keeps the last good time and block.
    bool recordFailure(const std::string& wallet, const std::string& zone,
                       int64_t now_ms, const std::string& code)
    {
        if (wallet.empty() || now_ms <= 0)
            return false;
        return update(wallet, zone, [&](SyncFreshness& e) {
            e.last_failure_ms = now_ms;
            e.last_failure_code = code.substr(0, 64);
        });
    }

private:
    std::filesystem::path file() const { return std::filesystem::path(folder_) / kSyncFreshnessFile; }

    std::vector<SyncFreshness> load() const
    {
        std::vector<SyncFreshness> out;
        if (!ready())
            return out;
        std::ifstream in(file());
        if (!in)
            return out;
        const auto doc = nlohmann::json::parse(in, nullptr, false);
        if (doc.is_discarded() || !doc.is_object() || doc.value("version", 0) != 1 ||
            !doc.contains("entries") || !doc["entries"].is_array())
            return out;   // unreadable: treated as never synced, never as fresh
        for (const auto& j : doc["entries"]) {
            if (!j.is_object() || !j.contains("wallet") || !j["wallet"].is_string() ||
                !j.contains("zone") || !j["zone"].is_string())
                continue;
            SyncFreshness e;
            e.wallet = j["wallet"].get<std::string>();
            e.zone = j["zone"].get<std::string>();
            const auto num = [&](const char* k, int64_t d) {
                return j.contains(k) && j[k].is_number_integer() ? j[k].get<int64_t>() : d;
            };
            e.last_synced_ms = std::max<int64_t>(0, num("lastSyncedMs", 0));
            e.last_synced_block = num("lastSyncedBlock", -1);
            e.last_failure_ms = std::max<int64_t>(0, num("lastFailureMs", 0));
            if (j.contains("lastFailureCode") && j["lastFailureCode"].is_string())
                e.last_failure_code = j["lastFailureCode"].get<std::string>().substr(0, 64);
            out.push_back(std::move(e));
        }
        return out;
    }

    template<typename F>
    bool update(const std::string& wallet, const std::string& zone, F apply)
    {
        if (!ready())
            return false;
        auto entries = load();
        auto it = std::find_if(entries.begin(), entries.end(), [&](const SyncFreshness& e) {
            return e.wallet == wallet && e.zone == zone;
        });
        if (it == entries.end()) {
            SyncFreshness e;
            e.wallet = wallet;
            e.zone = zone;
            entries.push_back(e);
            it = std::prev(entries.end());
        }
        apply(*it);
        SyncFreshness touched = *it;
        entries.erase(it);
        entries.push_back(touched);   // most recent last
        while (entries.size() > kSyncFreshnessMaxEntries)
            entries.erase(entries.begin());
        nlohmann::json doc{{"version", 1}, {"entries", nlohmann::json::array()}};
        for (const auto& e : entries) {
            nlohmann::json j{{"wallet", e.wallet}, {"zone", e.zone},
                             {"lastSyncedMs", e.last_synced_ms},
                             {"lastSyncedBlock", e.last_synced_block},
                             {"lastFailureMs", e.last_failure_ms},
                             {"lastFailureCode", e.last_failure_code}};
            doc["entries"].push_back(j);
        }
        return writeFileDurablyUnder(folder_, file(), doc.dump() + "\n", false);
    }

    std::string folder_;
};

} // namespace field

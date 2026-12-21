#pragma once

#include <chrono>

#include "activity_persistence.h"
#include "zone_binding.h"

namespace field {

// Local processing limits, not protocol restrictions.
inline constexpr std::uint64_t kActivityMaxScanBatchBlocks = 32;
inline constexpr auto kActivityScanSoftBudget =
    std::chrono::seconds(10);

inline std::optional<std::uint64_t> activityScanBatchLimit(
    const std::string& value)
{
    const auto limit = activityParseU64(value);

    if (!limit || *limit == 0 ||
        *limit > kActivityMaxScanBatchBlocks)
        return std::nullopt;

    return limit;
}

inline bool activityScanBatchContinue(
    std::uint64_t scanned,
    std::uint64_t limit,
    std::chrono::milliseconds elapsed,
    std::uint64_t through,
    std::uint64_t observed_head)
{
    return limit > 0 &&
        limit <= kActivityMaxScanBatchBlocks &&
        scanned < limit &&
        elapsed < kActivityScanSoftBudget &&
        through < observed_head;
}

enum class ActivityRemoteMethod {
    Head,
    Header,
    Block
};

// Compile against both the existing pinned SDK and the
// discovery-capable SDK without silently inventing results.
template<class Core, class Error>
bool activityDiscoveryAvailable(Core&& core, Error& error)
{
    return requires {
        core.get_chain_head(&error);
        core.get_block_header(std::string{}, &error);
        core.get_block(std::string{}, &error);
    };
}

template<class Core, class Error>
std::optional<std::string> activityRemoteRead(
    Core&& core, Error& error,
    ActivityRemoteMethod method,
    const std::string& block_id = {})
{
    if constexpr (requires {
        core.get_chain_head(&error);
        core.get_block_header(std::string{}, &error);
        core.get_block(std::string{}, &error);
    }) {
        std::string raw;

        switch (method) {
        case ActivityRemoteMethod::Head:
            raw = core.get_chain_head(&error);
            break;
        case ActivityRemoteMethod::Header:
            raw = core.get_block_header(block_id, &error);
            break;
        case ActivityRemoteMethod::Block:
            raw = core.get_block(block_id, &error);
            break;
        }

        if (error.ok())
            return raw;
    }

    return std::nullopt;
}

inline std::optional<nlohmann::json> parseActivityRemoteJson(
    const std::optional<std::string>& raw)
{
    if (!raw || raw->empty() || raw->size() > 16 * 1024 * 1024)
        return std::nullopt;

    try {
        auto doc = nlohmann::json::parse(
            *raw,
            [](int depth, nlohmann::json::parse_event_t,
               nlohmann::json&) {
                if (depth > 32)
                    throw std::invalid_argument("activity JSON depth");
                return true;
            },
            false);

        if (!doc.is_object())
            return std::nullopt;

        return doc;
    } catch (const std::exception&) {
        return std::nullopt;
    }
}

// This is a reviewed endpoint selection, not chain authentication.
inline std::optional<ZonePin> activityRuntimePin(
    const std::string& zone,
    const std::string& sequencer)
{
    for (const auto& pin : kZonePins) {
        const std::string address(pin.sequencer);

        if (pin.zone_id == zone &&
            isValidZonePin(pin) &&
            (sequencer == address ||
             sequencer == address + "/"))
            return pin;
    }

    return std::nullopt;
}

struct ActivityRemoteHeader {
    std::uint64_t block_id;
    std::string hash;
    std::string endpoint_id;
};

inline std::optional<ActivityRemoteHeader> activityRemoteHeader(
    const ActivityScope& scope,
    const nlohmann::json& response,
    bool head,
    const std::optional<std::string>& expected_endpoint =
        std::nullopt)
{
    try {
        if (response.at("status") !=
                (head ? "present" : "found") ||
            response.at("reported_by") != "sequencer" ||
            response.at("finality") != "unproven" ||
            response.at("finality_source") != "sequencer_reported" ||
            !response.at("error").is_null())
            return std::nullopt;

        const auto& p = response.at("provenance");
        const auto endpoint =
            p.at("endpoint_id").get<std::string>();

        if (!activityCanonicalId(endpoint) ||
            p.at("endpoint_kind") != "http" ||
            p.at("endpoint_zone_id") != scope.zone ||
            p.at("block_zone_binding") != "unbound" ||
            (p.at("endpoint_zone_verification") != "configured" &&
             p.at("endpoint_zone_verification") != "wallet_resolved") ||
            (expected_endpoint && endpoint != *expected_endpoint))
            return std::nullopt;

        const auto& h = response.at(head ? "head" : "header");

        const auto id = activityParseU64(
            h.at("block_id").get<std::string>());

        const auto hash = h.at("hash").get<std::string>();

        if (!id || *id == 0 || !activityCanonicalId(hash))
            return std::nullopt;

        if (!head &&
            response.at("block_id") != std::to_string(*id))
            return std::nullopt;

        return ActivityRemoteHeader{*id, hash, endpoint};

    } catch (const nlohmann::json::exception&) {
        return std::nullopt;
    }
}

// Separate private directory for each canonical wallet path and zone.
// Caller must hold the wallet lock and exclusive operation slot.
inline std::optional<std::filesystem::path> activityRuntimeDirectory(
    const ActivityScope& scope,
    bool create = true,
    bool* absent = nullptr)
{
    if (absent)
        *absent = false;

    using namespace durable_detail;
    namespace fs = std::filesystem;

    if (!activityValidScope(scope) ||
        !activityCanonicalId(scope.zone))
        return std::nullopt;

    const fs::path wallet(scope.wallet);

    if (!wallet.is_absolute())
        return std::nullopt;

    const auto parent = wallet.parent_path();

    std::error_code ec;
    const auto canonical = fs::canonical(parent, ec);

    if (ec || canonical != parent)
        return std::nullopt;

    const std::string name =
        ".field-activity-" +
        sha256Hex(scope.wallet + "\n" + scope.zone);

    const auto root = openAnchor(parent);

    if (!root.ok())
        return std::nullopt;

    if (create) {
        if (::mkdirat(root.get(), name.c_str(), 0700) == 0) {
            if (!flushFd(root.get()))
                return std::nullopt;
        } else if (errno != EEXIST) {
            return std::nullopt;
        }
    }

    const Fd dir(::openat(
        root.get(), name.c_str(),
        O_RDONLY | O_DIRECTORY | O_NOFOLLOW | O_CLOEXEC));

    if (!dir.ok()) {
        if (!create && absent && errno == ENOENT)
            *absent = true;

        return std::nullopt;
    }

    struct stat st {};

    if (
        ::fstat(dir.get(), &st) != 0 ||
        !S_ISDIR(st.st_mode) ||
        st.st_uid != ::geteuid() ||
        (st.st_mode & 0077) != 0)
        return std::nullopt;

    return parent / name;
}

} // namespace field

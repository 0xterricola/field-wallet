#pragma once

// TEST-ONLY. Decides whether field_b1_probe may act in this process. It acts
// only when every condition holds; otherwise it does nothing at all.
//
//   - FIELD_B1_PROBE is exactly "1";
//   - the module's own instance persistence folder lies inside a disposable
//     validation sandbox: an ancestor folder holds the marker file
//     ".field-basecamp-sandbox" (first line "field-basecamp-sandbox", written
//     by scripts/basecamp/sandbox.sh) and that folder's "profile" folder
//     contains the instance folder;
//   - FIELD_B1_PROBE_FIXTURE names a real folder (no symlink on the way) inside
//     the same sandbox, holding the marker ".field-b1-disposable" and regular
//     config.json and storage.json files;
//   - FIELD_B1_PROBE_PASSWORD is set.
//
// The worker opens only GateResult::fixture (the canonical path checked here)
// and calls revalidateFixture() on it immediately before opening. A window
// remains between that check and LEZ Core opening the files by path in its own
// process: a process able to write inside the sandbox could swap them in
// between. See README.md.
//
// Pure std::filesystem: unit-tested without the Logos SDK.

#include <filesystem>
#include <fstream>
#include <optional>
#include <string>

namespace field_b1_probe {

inline constexpr const char* kSandboxMarker = ".field-basecamp-sandbox";
inline constexpr const char* kSandboxMarkerText = "field-basecamp-sandbox";
inline constexpr const char* kFixtureMarker = ".field-b1-disposable";

struct GateInput {
    const char* enable = nullptr;        // FIELD_B1_PROBE
    const char* fixture = nullptr;       // FIELD_B1_PROBE_FIXTURE
    const char* password = nullptr;      // FIELD_B1_PROBE_PASSWORD
    std::string instance_path;           // instancePersistencePath()
};

struct GateResult {
    bool active = false;
    std::string reason;                  // why not, or "enabled"
    std::filesystem::path sandbox;
    std::filesystem::path fixture;
};

namespace detail {

inline bool isWithin(const std::filesystem::path& child, const std::filesystem::path& parent)
{
    auto c = child.begin();
    for (auto p = parent.begin(); p != parent.end(); ++p, ++c) {
        if (p->empty())
            continue;
        if (c == child.end() || *c != *p)
            return false;
    }
    return true;
}

inline bool noSymlinkOnPath(const std::filesystem::path& absolute)
{
    std::filesystem::path walk;
    for (const auto& part : absolute) {
        walk /= part;
        std::error_code ec;
        if (std::filesystem::is_symlink(std::filesystem::symlink_status(walk, ec)))
            return false;
    }
    return true;
}

inline bool regularFile(const std::filesystem::path& p)
{
    std::error_code ec;
    return std::filesystem::symlink_status(p, ec).type() == std::filesystem::file_type::regular;
}

inline bool sandboxMarker(const std::filesystem::path& dir)
{
    const auto marker = dir / kSandboxMarker;
    if (!regularFile(marker))
        return false;
    std::ifstream in(marker);
    std::string first;
    std::getline(in, first);
    return first == kSandboxMarkerText;
}

} // namespace detail

// Checks a fixture folder against the sandbox. On success returns "" and sets
// `canonical`; otherwise returns the refusal reason.
inline std::string checkFixture(const std::filesystem::path& sandbox,
                                const std::filesystem::path& given,
                                std::filesystem::path& canonical)
{
    namespace fs = std::filesystem;
    if (!given.is_absolute() || !detail::noSymlinkOnPath(given))
        return "fixture_path_not_plain";
    std::error_code ec;
    const fs::path fixture = fs::canonical(given, ec);
    if (ec || !fs::is_directory(fixture))
        return "fixture_missing";
    if (!detail::isWithin(fixture, sandbox) || detail::isWithin(fixture, sandbox / "profile"))
        return "fixture_outside_sandbox";
    if (!detail::regularFile(fixture / kFixtureMarker) ||
        !detail::regularFile(fixture / "config.json") ||
        !detail::regularFile(fixture / "storage.json"))
        return "fixture_not_disposable_copy";
    canonical = fixture;
    return {};
}

// Re-checks an accepted gate's fixture just before use: same sandbox marker,
// same canonical path, still a plain marked copy. "" when still valid.
inline std::string revalidateFixture(const GateResult& gate)
{
    if (!gate.active || gate.sandbox.empty() || gate.fixture.empty())
        return "gate_not_active";
    if (!detail::sandboxMarker(gate.sandbox))
        return "sandbox_marker_gone";
    std::filesystem::path again;
    const std::string reason = checkFixture(gate.sandbox, gate.fixture, again);
    if (!reason.empty())
        return reason;
    if (again != gate.fixture)
        return "fixture_path_changed";
    return {};
}

inline GateResult evaluateGate(const GateInput& in)
{
    namespace fs = std::filesystem;
    GateResult r;
    if (in.enable == nullptr || std::string(in.enable) != "1") {
        r.reason = "not_enabled";
        return r;
    }
    if (in.instance_path.empty()) {
        r.reason = "no_instance_path";
        return r;
    }
    std::error_code ec;
    const fs::path instance = fs::weakly_canonical(fs::path(in.instance_path), ec);
    if (ec || !instance.is_absolute()) {
        r.reason = "instance_path_unresolved";
        return r;
    }
    for (fs::path dir = instance.parent_path(); ; dir = dir.parent_path()) {
        if (detail::sandboxMarker(dir)) {
            r.sandbox = dir;
            break;
        }
        if (dir == dir.root_path() || dir.empty())
            break;
    }
    if (r.sandbox.empty()) {
        r.reason = "not_in_validation_sandbox";
        return r;
    }
    if (!detail::isWithin(instance, r.sandbox / "profile") || instance == r.sandbox / "profile") {
        r.reason = "instance_outside_sandbox_profile";
        return r;
    }
    if (in.fixture == nullptr || std::string(in.fixture).empty()) {
        r.reason = "no_fixture";
        return r;
    }
    fs::path fixture;
    r.reason = checkFixture(r.sandbox, fs::path(in.fixture), fixture);
    if (!r.reason.empty())
        return r;
    if (in.password == nullptr || std::string(in.password).empty()) {
        r.reason = "no_password";
        return r;
    }
    r.fixture = fixture;
    r.active = true;
    r.reason = "enabled";
    return r;
}

} // namespace field_b1_probe

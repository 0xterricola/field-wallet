#include <logos_test.h>

#include <cstdio>
#include <string>
#include <vector>

namespace {

// The module's own source, embedded at configure time (see CMakeLists.txt).
const std::string kModuleSource =
#include "fw_module_source.inc"
    ;

struct EntryPoint {
    std::string name;
    std::string body_start;
};

std::vector<EntryPoint> publicEntryPoints()
{
    std::vector<EntryPoint> found;
    const std::string marker = "\nstd::string FieldWalletModule::";
    std::size_t at = 0;
    while ((at = kModuleSource.find(marker, at)) != std::string::npos) {
        const std::size_t name_start = at + marker.size();
        const std::size_t name_end = kModuleSource.find('(', name_start);
        const std::string name = kModuleSource.substr(name_start, name_end - name_start);
        const std::size_t body = kModuleSource.find("\n{\n", name_end);
        at = name_end;
        if (name.rfind("wallet_", 0) != 0 && name.rfind("provider_", 0) != 0 &&
            name.rfind("approval_", 0) != 0)
            continue;
        found.push_back({name, kModuleSource.substr(body + 3, 200)});
    }
    return found;
}

} // namespace

LOGOS_TEST(every_entry_point_refuses_when_the_process_may_not_operate)
{
    const auto entries = publicEntryPoints();
    // Guard against the scan silently matching nothing.
    LOGOS_ASSERT_TRUE(entries.size() >= 39);
    for (const auto& entry : entries) {
        const std::string expected =
            "if (auto refused = refuseIfNotOperational(\"" + entry.name + "\"))";
        if (entry.body_start.find(expected) != 0 &&
            entry.body_start.find("    " + expected) != 0) {
            std::fprintf(stderr, "entry point without the operational guard: %s\n",
                         entry.name.c_str());
            LOGOS_ASSERT_TRUE(false);
        }
    }
}

LOGOS_TEST(operational_guard_requires_the_lock_and_completed_initialization)
{
    const std::size_t at = kModuleSource.find(
        "std::optional<std::string> FieldWalletModule::refuseIfNotOperational(");
    LOGOS_ASSERT_TRUE(at != std::string::npos);
    const std::string body = kModuleSource.substr(at, 600);
    LOGOS_ASSERT_TRUE(body.find("instance_lock_.held() && !instance_locked_out_") != std::string::npos);
    // The lock is taken before any state is initialized, and a failure
    // returns before initialization.
    const std::size_t ready = kModuleSource.find("void FieldWalletModule::onContextReady()");
    const std::size_t lock = kModuleSource.find("instance_lock_.acquire(", ready);
    const std::size_t provider = kModuleSource.find("provider_state_.initialize(", ready);
    LOGOS_ASSERT_TRUE(lock != std::string::npos && provider != std::string::npos && lock < provider);
}

namespace {

std::size_t occurrences(const std::string& haystack, const std::string& needle)
{
    std::size_t count = 0;
    for (std::size_t at = haystack.find(needle); at != std::string::npos;
         at = haystack.find(needle, at + needle.size()))
        ++count;
    return count;
}

} // namespace

LOGOS_TEST(module_never_removes_or_creates_wallet_paths_by_name)
{
    // Every removal goes through the anchored helpers (durable_file.h).
    LOGOS_ASSERT_EQ(occurrences(kModuleSource, "std::filesystem::remove("), std::size_t(0));
    LOGOS_ASSERT_EQ(occurrences(kModuleSource, "std::filesystem::remove_all("), std::size_t(0));
    LOGOS_ASSERT_EQ(occurrences(kModuleSource, "std::filesystem::rename("), std::size_t(0));
    LOGOS_ASSERT_EQ(occurrences(kModuleSource, "std::ofstream"), std::size_t(0));
    // Only two path-based directory creations remain, both for anchors:
    // the default wallet base folder and the module's own persistence folder.
    LOGOS_ASSERT_EQ(occurrences(kModuleSource, "create_directories("), std::size_t(2));
    LOGOS_ASSERT_TRUE(kModuleSource.find("fs::create_directories(base, ec);") != std::string::npos);
    LOGOS_ASSERT_TRUE(kModuleSource.find(
        "std::filesystem::create_directories(instancePersistencePath(), lock_dir_error);") != std::string::npos);
}

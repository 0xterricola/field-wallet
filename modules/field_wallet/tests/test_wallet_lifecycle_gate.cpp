#include <logos_test.h>

#include <atomic>
#include <filesystem>
#include <fstream>
#include <string>

#include <unistd.h>

#include "wallet_lifecycle_gate.h"

namespace {

namespace fs = std::filesystem;

struct TempDir {
    fs::path path;

    TempDir()
    {
        static std::atomic<int> counter{0};
        path = fs::temp_directory_path() /
               ("field-lifecycle-gate-" +
                std::to_string(::getpid()) + "-" +
                std::to_string(counter++));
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

void writeFile(const fs::path& path, const std::string& content)
{
    fs::create_directories(path.parent_path());
    std::ofstream output(path, std::ios::trunc);
    output << content;
}

fs::path markedRoot(const TempDir& dir)
{
    const fs::path root = dir.path / "disposable";
    writeFile(root / field::kDisposableRootMarkerFile,
              std::string(field::kDisposableRootMarkerContent) + "\n");
    return root;
}

} // namespace

LOGOS_TEST(lifecycle_root_rejects_missing_or_relative_values)
{
    LOGOS_ASSERT_FALSE(field::resolveDisposableValidationRoot(nullptr).has_value());
    LOGOS_ASSERT_FALSE(field::resolveDisposableValidationRoot("").has_value());
    LOGOS_ASSERT_FALSE(field::resolveDisposableValidationRoot("relative/dir").has_value());
    LOGOS_ASSERT_FALSE(field::resolveDisposableValidationRoot("/").has_value());

    TempDir dir;
    const std::string missing = (dir.path / "missing").string();
    LOGOS_ASSERT_FALSE(field::resolveDisposableValidationRoot(missing.c_str()).has_value());
}

LOGOS_TEST(lifecycle_root_requires_exact_marker)
{
    TempDir dir;
    const fs::path root = dir.path / "unmarked";
    fs::create_directories(root);
    LOGOS_ASSERT_FALSE(field::resolveDisposableValidationRoot(root.c_str()).has_value());

    writeFile(root / field::kDisposableRootMarkerFile, "yes\n");
    LOGOS_ASSERT_FALSE(field::resolveDisposableValidationRoot(root.c_str()).has_value());

    writeFile(root / field::kDisposableRootMarkerFile, "");
    LOGOS_ASSERT_FALSE(field::resolveDisposableValidationRoot(root.c_str()).has_value());

    fs::remove(root / field::kDisposableRootMarkerFile);
    fs::create_directories(root / field::kDisposableRootMarkerFile);
    LOGOS_ASSERT_FALSE(field::resolveDisposableValidationRoot(root.c_str()).has_value());

    const fs::path marked = markedRoot(dir);
    const auto resolved = field::resolveDisposableValidationRoot(marked.c_str());
    LOGOS_ASSERT_TRUE(resolved.has_value());
    LOGOS_ASSERT_EQ(*resolved, fs::canonical(marked));

    writeFile(marked / field::kDisposableRootMarkerFile,
              std::string(field::kDisposableRootMarkerContent) + "\r\n");
    LOGOS_ASSERT_TRUE(field::resolveDisposableValidationRoot(marked.c_str()).has_value());
}

LOGOS_TEST(lifecycle_root_rejects_symlinked_root_or_marker)
{
    TempDir dir;
    const fs::path marked = markedRoot(dir);

    const fs::path link = dir.path / "link-to-root";
    fs::create_directory_symlink(marked, link);
    LOGOS_ASSERT_FALSE(field::resolveDisposableValidationRoot(link.c_str()).has_value());

    const fs::path other = dir.path / "other";
    fs::create_directories(other);
    fs::create_symlink(marked / field::kDisposableRootMarkerFile,
                       other / field::kDisposableRootMarkerFile);
    LOGOS_ASSERT_FALSE(field::resolveDisposableValidationRoot(other.c_str()).has_value());
}

LOGOS_TEST(lifecycle_paths_must_resolve_strictly_inside_root)
{
    TempDir dir;
    const fs::path root = fs::canonical(markedRoot(dir));

    LOGOS_ASSERT_TRUE(field::isWithinDisposableRoot(root, root / "config.json"));
    LOGOS_ASSERT_TRUE(field::isWithinDisposableRoot(
        root, root / "wallets" / "fresh" / "storage.json"));

    LOGOS_ASSERT_FALSE(field::isWithinDisposableRoot(root, root));
    LOGOS_ASSERT_FALSE(field::isWithinDisposableRoot(root, root / ""));
    LOGOS_ASSERT_FALSE(field::isWithinDisposableRoot(root, fs::path()));
    LOGOS_ASSERT_FALSE(field::isWithinDisposableRoot(root, "storage.json"));
    LOGOS_ASSERT_FALSE(field::isWithinDisposableRoot(
        root, fs::path(root.string() + "-sibling") / "storage.json"));
    LOGOS_ASSERT_FALSE(field::isWithinDisposableRoot(
        root, root / ".." / "real" / "storage.json"));
    LOGOS_ASSERT_FALSE(field::isWithinDisposableRoot(
        fs::path(), root / "storage.json"));
}

LOGOS_TEST(lifecycle_paths_reject_symlinks_escaping_root)
{
    TempDir dir;
    const fs::path root = fs::canonical(markedRoot(dir));
    const fs::path real_wallet = dir.path / "real-wallet";
    writeFile(real_wallet / "storage.json", "{}");

    fs::create_symlink(real_wallet / "storage.json", root / "storage.json");
    LOGOS_ASSERT_FALSE(field::isWithinDisposableRoot(root, root / "storage.json"));

    fs::create_directory_symlink(real_wallet, root / "wallets");
    LOGOS_ASSERT_FALSE(field::isWithinDisposableRoot(
        root, root / "wallets" / "new" / "storage.json"));
}

LOGOS_TEST(lifecycle_decision_stays_closed_without_disposable_root)
{
    const auto decision = field::evaluateWalletLifecyclePaths(
        false, std::nullopt, {"/tmp/a/config.json", "/tmp/a/storage.json"});

    LOGOS_ASSERT_FALSE(decision.allowed);
    LOGOS_ASSERT_EQ(decision.code, std::string("wallet_migration_review_required"));
    LOGOS_ASSERT_EQ(std::string(field::walletLifecycleModeName(
                        field::walletLifecycleMode(false, std::nullopt))),
                    std::string("closed"));
}

LOGOS_TEST(lifecycle_decision_requires_every_path_inside_root)
{
    TempDir dir;
    const fs::path root = fs::canonical(markedRoot(dir));
    const std::optional<fs::path> configured = root;

    const auto inside = field::evaluateWalletLifecyclePaths(
        false, configured,
        {(root / "config.json").string(), (root / "storage.json").string()});
    LOGOS_ASSERT_TRUE(inside.allowed);

    const auto mixed = field::evaluateWalletLifecyclePaths(
        false, configured,
        {(root / "config.json").string(),
         (dir.path / "real" / "storage.json").string()});
    LOGOS_ASSERT_FALSE(mixed.allowed);
    LOGOS_ASSERT_EQ(mixed.code, std::string("wallet_outside_disposable_root"));

    const auto empty_path = field::evaluateWalletLifecyclePaths(
        false, configured, {(root / "config.json").string(), ""});
    LOGOS_ASSERT_FALSE(empty_path.allowed);

    const auto no_paths = field::evaluateWalletLifecyclePaths(false, configured, {});
    LOGOS_ASSERT_FALSE(no_paths.allowed);

    LOGOS_ASSERT_EQ(std::string(field::walletLifecycleModeName(
                        field::walletLifecycleMode(false, configured))),
                    std::string("disposable_validation"));
}

LOGOS_TEST(lifecycle_decision_verified_mode_is_unrestricted)
{
    const auto decision = field::evaluateWalletLifecyclePaths(
        true, std::nullopt, {"/anywhere/storage.json"});
    LOGOS_ASSERT_TRUE(decision.allowed);
    LOGOS_ASSERT_EQ(std::string(field::walletLifecycleModeName(
                        field::walletLifecycleMode(true, std::nullopt))),
                    std::string("verified"));
}

LOGOS_TEST(fresh_v04_lifecycle_is_verified_outside_disposable_root)
{
    // Reviewed switch (Gate 3). Changing it is part of a reviewed change.
    LOGOS_ASSERT_TRUE(field::kWalletLifecycleVerified);
    LOGOS_ASSERT_TRUE(field::evaluateWalletLifecyclePaths(
        field::kWalletLifecycleVerified, std::nullopt,
        {"/Users/someone/Library/Application Support/Logos/wallet/config.json"}).allowed);
}

LOGOS_TEST(configured_root_confines_even_a_verified_lifecycle)
{
    TempDir dir;
    const fs::path root = markedRoot(dir);
    const auto resolved = field::resolveDisposableValidationRoot(root.c_str());
    LOGOS_ASSERT_TRUE(resolved.has_value());

    // The tester launcher's folder still confines a verified lifecycle.
    LOGOS_ASSERT_FALSE(field::evaluateWalletLifecyclePaths(
        true, true, resolved, {"/elsewhere/storage.json"}).allowed);
    LOGOS_ASSERT_EQ(field::evaluateWalletLifecyclePaths(
        true, true, resolved, {"/elsewhere/storage.json"}).code,
        std::string("wallet_outside_disposable_root"));
    LOGOS_ASSERT_TRUE(field::evaluateWalletLifecyclePaths(
        true, true, resolved, {(*resolved / "wallet" / "storage.json").string()}).allowed);
    LOGOS_ASSERT_TRUE(field::walletLifecycleMode(true, true, resolved) ==
                      field::WalletLifecycleMode::DisposableValidation);
}

LOGOS_TEST(invalid_configured_root_closes_instead_of_dropping_confinement)
{
    // Configured, but the marker is missing or wrong: never fall back to
    // the unconfined verified mode.
    const auto decision = field::evaluateWalletLifecyclePaths(
        true, true, std::nullopt, {"/anywhere/storage.json"});
    LOGOS_ASSERT_FALSE(decision.allowed);
    LOGOS_ASSERT_EQ(decision.code, std::string("disposable_root_invalid"));
    LOGOS_ASSERT_TRUE(field::walletLifecycleMode(true, true, std::nullopt) ==
                      field::WalletLifecycleMode::Closed);

    // Not configured at all: the verified lifecycle applies.
    LOGOS_ASSERT_TRUE(field::evaluateWalletLifecyclePaths(
        true, false, std::nullopt, {"/anywhere/storage.json"}).allowed);
    LOGOS_ASSERT_TRUE(field::walletLifecycleMode(true, false, std::nullopt) ==
                      field::WalletLifecycleMode::Verified);
}

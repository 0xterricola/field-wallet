#include <logos_test.h>

#include <atomic>
#include <filesystem>
#include <fstream>
#include <string>

#include <unistd.h>

#include "process_lock.h"

namespace {

std::filesystem::path lockDir()
{
    static std::atomic<int> counter{0};
    const auto dir = std::filesystem::temp_directory_path() /
        ("field-lock-" + std::to_string(::getpid()) + "-" + std::to_string(counter++));
    std::filesystem::remove_all(dir);
    std::filesystem::create_directories(dir);
    return dir;
}

} // namespace

LOGOS_TEST(second_holder_of_a_data_folder_is_refused_until_release)
{
    const auto dir = lockDir();
    const auto path = dir / field::kInstanceLockFile;
    field::ExclusiveLock first;
    field::ExclusiveLock second;
    LOGOS_ASSERT_TRUE(first.acquire(path));
    // Another opener (another Field Wallet instance) cannot take it.
    LOGOS_ASSERT_FALSE(second.acquire(path));
    first.release();
    LOGOS_ASSERT_TRUE(second.acquire(path));
    std::filesystem::remove_all(dir);
}

LOGOS_TEST(lock_is_released_when_its_holder_goes_away)
{
    const auto dir = lockDir();
    const auto path = dir / field::kWalletLockFile;
    {
        field::ExclusiveLock scoped;
        LOGOS_ASSERT_TRUE(scoped.acquire(path));
    }
    field::ExclusiveLock next;
    LOGOS_ASSERT_TRUE(next.acquire(path));
    std::filesystem::remove_all(dir);
}

LOGOS_TEST(lock_file_is_never_opened_through_a_symlink)
{
    const auto dir = lockDir();
    std::ofstream(dir / "sentinel") << "keep";
    std::filesystem::create_symlink(dir / "sentinel", dir / field::kInstanceLockFile);
    field::ExclusiveLock lock;
    LOGOS_ASSERT_FALSE(lock.acquire(dir / field::kInstanceLockFile));
    std::filesystem::remove_all(dir);
}

LOGOS_TEST(linked_or_public_lock_files_are_refused)
{
    const auto dir=lockDir();
    const auto path=dir/field::kWalletLockFile;
    std::ofstream(path)<<"lock";
    std::filesystem::permissions(path,std::filesystem::perms::owner_read|std::filesystem::perms::owner_write,
                                 std::filesystem::perm_options::replace);
    std::filesystem::create_hard_link(path,dir/"linked");
    field::ExclusiveLock lock;
    LOGOS_ASSERT_FALSE(lock.acquire(path));
    std::filesystem::remove(dir/"linked");
    std::filesystem::permissions(path,std::filesystem::perms::group_read,std::filesystem::perm_options::add);
    LOGOS_ASSERT_FALSE(lock.acquire(path));
    std::filesystem::remove_all(dir);
}

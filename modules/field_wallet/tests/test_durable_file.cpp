#include <logos_test.h>

#include <atomic>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <string>

#include <unistd.h>

#include "durable_file.h"

namespace {

namespace fs = std::filesystem;

struct Sandbox {
    fs::path base;      // canonical
    fs::path anchor;    // the confined folder
    fs::path outside;   // a folder the writes must never touch
    Sandbox()
    {
        static std::atomic<int> counter{0};
        const fs::path raw = fs::temp_directory_path() /
            ("field-durable-" + std::to_string(::getpid()) + "-" + std::to_string(counter++));
        fs::remove_all(raw);
        fs::create_directories(raw / "anchor");
        fs::create_directories(raw / "outside");
        base = fs::canonical(raw);
        anchor = base / "anchor";
        outside = base / "outside";
        std::ofstream(outside / "sentinel") << "untouched";
    }
    ~Sandbox()
    {
        std::error_code ignored;
        fs::remove_all(base, ignored);
    }
    std::string sentinel() const
    {
        std::ifstream in(outside / "sentinel");
        return {std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>()};
    }
    std::size_t outsideEntries() const
    {
        return static_cast<std::size_t>(std::distance(fs::directory_iterator(outside),
                                                      fs::directory_iterator()));
    }
};

std::string readAll(const fs::path& path)
{
    std::ifstream in(path, std::ios::binary);
    return {std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>()};
}

} // namespace

LOGOS_TEST(anchored_write_creates_directories_and_leaves_no_temporary)
{
    Sandbox box;
    const fs::path target = box.anchor / "wallets" / "named" / "config.json";
    LOGOS_ASSERT_TRUE(field::writeFileDurablyUnder(box.anchor, target, "one"));
    LOGOS_ASSERT_TRUE(field::writeFileDurablyUnder(box.anchor, target, "two"));
    LOGOS_ASSERT_EQ(readAll(target), std::string("two"));
    std::size_t entries = 0;
    for (const auto& entry : fs::directory_iterator(target.parent_path())) {
        (void)entry;
        ++entries;
    }
    LOGOS_ASSERT_EQ(entries, std::size_t(1));
    LOGOS_ASSERT_TRUE((fs::status(target).permissions() & fs::perms::others_read) == fs::perms::none);
}

LOGOS_TEST(symlinked_directory_below_anchor_is_never_followed)
{
    Sandbox box;
    // A wallet subdirectory swapped for a symlink to a folder outside.
    fs::create_symlink(box.outside, box.anchor / "wallets");
    LOGOS_ASSERT_FALSE(field::writeFileDurablyUnder(
        box.anchor, box.anchor / "wallets" / "config.json", "evil"));
    LOGOS_ASSERT_EQ(box.outsideEntries(), std::size_t(1));
    LOGOS_ASSERT_EQ(box.sentinel(), std::string("untouched"));
}

LOGOS_TEST(symlink_at_target_name_is_replaced_not_followed)
{
    Sandbox box;
    const fs::path target = box.anchor / "config.json";
    fs::create_symlink(box.outside / "sentinel", target);
    LOGOS_ASSERT_TRUE(field::writeFileDurablyUnder(box.anchor, target, "mine"));
    LOGOS_ASSERT_TRUE(fs::is_regular_file(fs::symlink_status(target)));
    LOGOS_ASSERT_EQ(readAll(target), std::string("mine"));
    LOGOS_ASSERT_EQ(box.sentinel(), std::string("untouched"));
}

LOGOS_TEST(targets_outside_the_anchor_and_symlinked_anchors_are_refused)
{
    Sandbox box;
    LOGOS_ASSERT_FALSE(field::writeFileDurablyUnder(
        box.anchor, box.anchor / ".." / "outside" / "sentinel", "evil"));
    LOGOS_ASSERT_FALSE(field::writeFileDurablyUnder(box.anchor, box.outside / "sentinel", "evil"));
    LOGOS_ASSERT_FALSE(field::writeFileDurablyUnder(box.anchor, box.anchor, "evil"));
    LOGOS_ASSERT_FALSE(field::writeFileDurablyUnder(box.anchor, fs::path("relative.json"), "evil"));

    const fs::path linked_anchor = box.base / "linked-anchor";
    fs::create_symlink(box.outside, linked_anchor);
    LOGOS_ASSERT_FALSE(field::writeFileDurablyUnder(
        linked_anchor, linked_anchor / "config.json", "evil"));
    LOGOS_ASSERT_EQ(box.outsideEntries(), std::size_t(1));
    LOGOS_ASSERT_EQ(box.sentinel(), std::string("untouched"));
}

LOGOS_TEST(anchored_removal_only_removes_regular_files_inside)
{
    Sandbox box;
    bool removed = true;
    fs::create_symlink(box.outside / "sentinel", box.anchor / "marker");
    LOGOS_ASSERT_FALSE(field::removeRegularFileUnder(box.anchor, box.anchor / "marker", removed));
    LOGOS_ASSERT_FALSE(removed);
    LOGOS_ASSERT_EQ(box.sentinel(), std::string("untouched"));

    fs::create_symlink(box.outside, box.anchor / "dir");
    LOGOS_ASSERT_FALSE(field::removeRegularFileUnder(box.anchor, box.anchor / "dir" / "sentinel", removed));
    LOGOS_ASSERT_TRUE(fs::exists(box.outside / "sentinel"));

    std::ofstream(box.anchor / "real") << "x";
    LOGOS_ASSERT_TRUE(field::removeRegularFileUnder(box.anchor, box.anchor / "real", removed));
    LOGOS_ASSERT_TRUE(removed);
    LOGOS_ASSERT_TRUE(field::removeRegularFileUnder(box.anchor, box.anchor / "absent", removed));
    LOGOS_ASSERT_FALSE(removed);
}

LOGOS_TEST(anchored_directory_cleanup_never_follows_symlinks)
{
    Sandbox box;
    bool removed = true;
    // A wallet folder swapped for a symlink to an outside folder: cleanup
    // must neither remove the link target nor anything inside it.
    fs::create_directories(box.outside / "victim");
    fs::create_symlink(box.outside, box.anchor / "wallets");
    LOGOS_ASSERT_FALSE(field::removeEmptyDirectoryUnder(
        box.anchor, box.anchor / "wallets" / "victim", removed));
    LOGOS_ASSERT_TRUE(fs::exists(box.outside / "victim"));
    LOGOS_ASSERT_FALSE(field::removeRegularFileUnder(
        box.anchor, box.anchor / "wallets" / "sentinel", removed));
    LOGOS_ASSERT_EQ(box.sentinel(), std::string("untouched"));
    // The symlink itself is not a directory to remove.
    LOGOS_ASSERT_FALSE(field::removeEmptyDirectoryUnder(box.anchor, box.anchor / "wallets", removed));
    LOGOS_ASSERT_TRUE(fs::is_symlink(fs::symlink_status(box.anchor / "wallets")));

    // A real empty folder inside is removed; a non-empty one is not.
    fs::create_directories(box.anchor / "empty");
    LOGOS_ASSERT_TRUE(field::removeEmptyDirectoryUnder(box.anchor, box.anchor / "empty", removed));
    LOGOS_ASSERT_TRUE(removed);
    fs::create_directories(box.anchor / "full");
    std::ofstream(box.anchor / "full" / "f") << "x";
    LOGOS_ASSERT_FALSE(field::removeEmptyDirectoryUnder(box.anchor, box.anchor / "full", removed));
    LOGOS_ASSERT_TRUE(fs::exists(box.anchor / "full" / "f"));
}

LOGOS_TEST(account_storage_sync_requires_a_regular_file_inside_the_anchor)
{
    Sandbox box;
    const fs::path target = box.anchor / "wallets" / "named" / "storage.json";
    fs::create_directories(target.parent_path());

    LOGOS_ASSERT_FALSE(field::syncFileAndParentUnder(box.anchor, target));
    std::ofstream(target) << "encrypted";
    LOGOS_ASSERT_TRUE(field::syncFileAndParentUnder(box.anchor, target));

    std::ofstream(target, std::ios::trunc);
    LOGOS_ASSERT_FALSE(field::syncFileAndParentUnder(box.anchor, target));

    fs::remove(target);
    fs::create_symlink(box.outside / "sentinel", target);
    LOGOS_ASSERT_FALSE(field::syncFileAndParentUnder(box.anchor, target));
    LOGOS_ASSERT_EQ(box.sentinel(), std::string("untouched"));

    fs::remove(target);
    fs::create_directory(target);
    LOGOS_ASSERT_FALSE(field::syncFileAndParentUnder(box.anchor, target));
    LOGOS_ASSERT_FALSE(field::syncFileAndParentUnder(
        box.anchor, box.outside / "sentinel"));
}

LOGOS_TEST(account_storage_sync_refuses_a_symlinked_wallet_directory)
{
    Sandbox box;
    fs::create_symlink(box.outside, box.anchor / "wallets");
    LOGOS_ASSERT_FALSE(field::syncFileAndParentUnder(
        box.anchor, box.anchor / "wallets" / "sentinel"));
    LOGOS_ASSERT_EQ(box.sentinel(), std::string("untouched"));
}



LOGOS_TEST(exclusive_directory_reservation_refuses_reuse)
{
    Sandbox s;
    const auto folder = s.anchor / "wallets" / "new";

    LOGOS_ASSERT_TRUE(
        field::createDirectoryExclusivelyUnder(s.anchor, folder));

    LOGOS_ASSERT_TRUE(std::filesystem::is_directory(folder));

    LOGOS_ASSERT_FALSE(
        field::createDirectoryExclusivelyUnder(s.anchor, folder));

    LOGOS_ASSERT_TRUE(std::filesystem::is_directory(folder));
}

LOGOS_TEST(exclusive_directory_reservation_preserves_existing_file)
{
    Sandbox s;
    const auto target = s.anchor / "existing";
    std::ofstream(target) << "preserve";

    LOGOS_ASSERT_FALSE(
        field::createDirectoryExclusivelyUnder(s.anchor, target));

    LOGOS_ASSERT_EQ(readAll(target), std::string("preserve"));
}

LOGOS_TEST(exclusive_directory_reservation_refuses_dangling_symlink)
{
    Sandbox s;
    const auto target = s.anchor / "existing";
    const auto missing = s.anchor / "missing";

    std::filesystem::create_symlink(missing, target);

    LOGOS_ASSERT_FALSE(
        field::createDirectoryExclusivelyUnder(s.anchor, target));

    LOGOS_ASSERT_TRUE(std::filesystem::is_symlink(target));
    LOGOS_ASSERT_FALSE(std::filesystem::exists(missing));
}

LOGOS_TEST(exclusive_directory_reservation_refuses_symlinked_parent)
{
    Sandbox s;
    const auto real = s.anchor / "real";
    const auto alias = s.anchor / "alias";

    std::filesystem::create_directory(real);
    std::filesystem::create_directory_symlink(real, alias);

    LOGOS_ASSERT_FALSE(
        field::createDirectoryExclusivelyUnder(
            s.anchor, alias / "new"));

    LOGOS_ASSERT_FALSE(std::filesystem::exists(real / "new"));
}

LOGOS_TEST(exclusive_creation_preserves_existing_file)
{
    Sandbox box;
    const auto target = box.anchor / "config.json";

    LOGOS_ASSERT_TRUE(field::createFileDurablyUnder(
        box.anchor, target, "original"));
    LOGOS_ASSERT_FALSE(field::createFileDurablyUnder(
        box.anchor, target, "replacement"));
    LOGOS_ASSERT_EQ(readAll(target), std::string("original"));
    LOGOS_ASSERT_EQ(
        static_cast<std::size_t>(std::distance(
            fs::directory_iterator(box.anchor),
            fs::directory_iterator())),
        std::size_t(1));
}

LOGOS_TEST(exclusive_creation_preserves_dangling_symlink)
{
    Sandbox box;
    const auto target = box.anchor / "config.json";

    fs::create_symlink(box.outside / "missing", target);

    LOGOS_ASSERT_FALSE(field::createFileDurablyUnder(
        box.anchor, target, "replacement"));
    LOGOS_ASSERT_TRUE(fs::is_symlink(fs::symlink_status(target)));
    LOGOS_ASSERT_FALSE(fs::exists(box.outside / "missing"));
}

LOGOS_TEST(exclusive_creation_preserves_existing_directory)
{
    Sandbox box;
    const auto target = box.anchor / "config.json";

    fs::create_directory(target);

    LOGOS_ASSERT_FALSE(field::createFileDurablyUnder(
        box.anchor, target, "replacement"));
    LOGOS_ASSERT_TRUE(fs::is_directory(target));
}

LOGOS_TEST(exclusive_creation_refuses_symlinked_parent)
{
    Sandbox box;

    fs::create_symlink(box.outside, box.anchor / "linked");

    LOGOS_ASSERT_FALSE(field::createFileDurablyUnder(
        box.anchor, box.anchor / "linked" / "sentinel",
        "replacement"));
    LOGOS_ASSERT_EQ(box.sentinel(), std::string("untouched"));
}

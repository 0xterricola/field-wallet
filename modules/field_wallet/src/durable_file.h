#pragma once

// Crash-safe, confinement-aware file replacement for wallet metadata
// (journal, quarantine, wallet config, recovery marker).
//
// Writes are anchored to a verified directory descriptor:
//   1. The anchor (a canonical directory, for example the testnet data
//      folder or the wallet directory) is opened with O_NOFOLLOW.
//   2. Each component below the anchor is opened with openat(...,
//      O_NOFOLLOW | O_DIRECTORY), and created with mkdirat when allowed.
//      A symlink anywhere below the anchor makes the write fail. A directory
//      swapped for a symlink between the path check and the write is
//      therefore refused rather than followed.
//   3. The new contents go to a temporary file with an unpredictable name,
//      created with O_CREAT | O_EXCL | O_NOFOLLOW, mode 0600, and are flushed
//      to stable storage (F_FULLFSYNC on macOS, otherwise fsync).
//   4. renameat() replaces the target inside the same directory descriptor.
//      A symlink at the target name is replaced, never followed. Then the
//      directory is flushed so the rename survives power loss.
// Readers see either the complete old or the complete new contents. Any
// failure (including filesystems that cannot flush directories) fails the
// write, and the caller keeps its previous state.

#include <cerrno>
#include <filesystem>
#include <string>
#include <system_error>

#include <fcntl.h>
#include <sys/stat.h>
#include <unistd.h>

namespace field {

namespace durable_detail {

#ifndef O_CLOEXEC
#define O_CLOEXEC 0
#endif

class Fd {
public:
    explicit Fd(int fd = -1) : fd_(fd) {}
    ~Fd() { if (fd_ >= 0) ::close(fd_); }
    Fd(const Fd&) = delete;
    Fd& operator=(const Fd&) = delete;
    Fd(Fd&& other) noexcept : fd_(other.fd_) { other.fd_ = -1; }
    Fd& operator=(Fd&& other) noexcept
    {
        if (this != &other) { if (fd_ >= 0) ::close(fd_); fd_ = other.fd_; other.fd_ = -1; }
        return *this;
    }
    int get() const { return fd_; }
    bool ok() const { return fd_ >= 0; }
    int release() { const int fd = fd_; fd_ = -1; return fd; }
private:
    int fd_;
};

inline bool flushFd(int fd)
{
#ifdef F_FULLFSYNC
    if (::fcntl(fd, F_FULLFSYNC) == 0)
        return true;
#endif
    return ::fsync(fd) == 0;
}

inline bool randomHex(std::string& out, std::size_t bytes = 16)
{
    Fd urandom(::open("/dev/urandom", O_RDONLY | O_CLOEXEC));
    if (!urandom.ok())
        return false;
    unsigned char buffer[32];
    if (bytes > sizeof buffer)
        return false;
    std::size_t got = 0;
    while (got < bytes) {
        const ssize_t n = ::read(urandom.get(), buffer + got, bytes - got);
        if (n < 0 && errno == EINTR)
            continue;
        if (n <= 0)
            return false;
        got += static_cast<std::size_t>(n);
    }
    static const char* digits = "0123456789abcdef";
    out.clear();
    for (std::size_t i = 0; i < bytes; ++i) {
        out += digits[buffer[i] >> 4];
        out += digits[buffer[i] & 0xf];
    }
    return true;
}

inline bool writeAll(int fd, const std::string& contents)
{
    const char* data = contents.data();
    std::size_t left = contents.size();
    while (left > 0) {
        const ssize_t written = ::write(fd, data, left);
        if (written < 0) {
            if (errno == EINTR)
                continue;
            return false;
        }
        data += written;
        left -= static_cast<std::size_t>(written);
    }
    return true;
}

inline bool safeComponent(const std::filesystem::path& component)
{
    const std::string name = component.string();
    return !name.empty() && name != "." && name != ".." && name.find('/') == std::string::npos;
}

// Opens the anchor itself. It must be an absolute, canonical directory and
// not a symlink.
inline Fd openAnchor(const std::filesystem::path& anchor)
{
    if (!anchor.is_absolute())
        return Fd();
    return Fd(::open(anchor.c_str(), O_RDONLY | O_DIRECTORY | O_NOFOLLOW | O_CLOEXEC));
}

// Walks `relative` below the anchor without following symlinks, optionally
// creating missing directories (mode 0700).
inline Fd walkNoFollow(const Fd& anchor, const std::filesystem::path& relative, bool create)
{
    Fd current(::dup(anchor.get()));
    if (!current.ok())
        return Fd();
    for (const auto& component : relative) {
        if (component.empty() || component == ".")
            continue;
        if (!safeComponent(component))
            return Fd();
        int next = ::openat(current.get(), component.c_str(),
                            O_RDONLY | O_DIRECTORY | O_NOFOLLOW | O_CLOEXEC);
        if (next < 0 && errno == ENOENT && create) {
            if (::mkdirat(current.get(), component.c_str(), 0700) != 0 && errno != EEXIST)
                return Fd();
            next = ::openat(current.get(), component.c_str(),
                            O_RDONLY | O_DIRECTORY | O_NOFOLLOW | O_CLOEXEC);
        }
        if (next < 0)
            return Fd();
        current = Fd(next);
    }
    return current;
}

// The target's directory and file name relative to the anchor, or false if
// the target is not strictly inside it.
inline bool splitUnder(const std::filesystem::path& anchor,
                       const std::filesystem::path& target,
                       std::filesystem::path& directory,
                       std::filesystem::path& name)
{
    if (!target.is_absolute())
        return false;
    const std::filesystem::path relative = target.lexically_normal().lexically_relative(anchor);
    if (relative.empty() || relative.is_absolute())
        return false;
    for (const auto& component : relative)
        if (component == "..")
            return false;
    name = relative.filename();
    directory = relative.parent_path();
    return safeComponent(name);
}

} // namespace durable_detail

// Reserve a new directory without reusing any existing destination.
// A failed flush leaves the directory intact and refuses creation.
inline bool createDirectoryExclusivelyUnder(
    const std::filesystem::path& anchor,
    const std::filesystem::path& target)
{
    using namespace durable_detail;

    std::filesystem::path directory;
    std::filesystem::path name;

    if (!splitUnder(anchor, target, directory, name))
        return false;

    const auto root = openAnchor(anchor);
    if (!root.ok())
        return false;

    const auto parent = walkNoFollow(root, directory, true);
    if (!parent.ok())
        return false;

    // EEXIST is deliberately not accepted.
    if (::mkdirat(parent.get(), name.c_str(), 0700) != 0)
        return false;

    return flushFd(parent.get());
}

// Flushes a file's (or directory's) contents to stable storage. On macOS,
// fsync only reaches the drive cache, so F_FULLFSYNC is tried first.
inline bool syncPathToDisk(const std::filesystem::path& path, bool directory)
{
    int flags = (directory ? O_RDONLY : O_RDWR) | O_NOFOLLOW | O_CLOEXEC;
#ifdef O_DIRECTORY
    if (directory)
        flags |= O_DIRECTORY;
#endif
    durable_detail::Fd fd(::open(path.c_str(), flags));
    return fd.ok() && durable_detail::flushFd(fd.get());
}

// LEZ saves encrypted wallet storage through a synced temporary file and a
// rename, but does not flush the containing directory. Complete that save
// before an account ID is shown for receiving. Resolve every component below
// the anchor by descriptor and refuse a symlink or a non-regular target.
inline bool syncFileAndParentUnder(const std::filesystem::path& anchor,
                                   const std::filesystem::path& target)
{
    using namespace durable_detail;
    std::filesystem::path directory, name;
    if (!splitUnder(anchor, target, directory, name))
        return false;

    const Fd anchor_fd = openAnchor(anchor);
    if (!anchor_fd.ok())
        return false;
    const Fd dir = walkNoFollow(anchor_fd, directory, false);
    if (!dir.ok())
        return false;
    const Fd file(::openat(dir.get(), name.c_str(), O_RDONLY | O_NOFOLLOW | O_CLOEXEC));
    if (!file.ok())
        return false;

    struct stat opened {};
    if (::fstat(file.get(), &opened) != 0 || !S_ISREG(opened.st_mode) ||
        opened.st_size <= 0 || !flushFd(file.get()) || !flushFd(dir.get()))
        return false;

    // A replacement concurrent with the sync cannot be acknowledged as the
    // file we flushed. The process lock excludes another Field instance;
    // this identity check also catches an uncooperative local writer.
    struct stat named {};
    return ::fstatat(dir.get(), name.c_str(), &named, AT_SYMLINK_NOFOLLOW) == 0 &&
        S_ISREG(named.st_mode) && named.st_dev == opened.st_dev &&
        named.st_ino == opened.st_ino;
}

// Replaces `target`, which must lie strictly inside the canonical directory
// `anchor`, without following any symlink below the anchor.
inline bool writeFileDurablyUnder(const std::filesystem::path& anchor,
                                  const std::filesystem::path& target,
                                  const std::string& contents,
                                  bool create_directories = true,
                                  bool exclusive_create = false)
{
    using namespace durable_detail;
    std::filesystem::path directory, name;
    if (!splitUnder(anchor, target, directory, name))
        return false;

    const Fd anchor_fd = openAnchor(anchor);
    if (!anchor_fd.ok())
        return false;
    const Fd dir = walkNoFollow(anchor_fd, directory, create_directories);
    if (!dir.ok())
        return false;

    std::string suffix;
    if (!randomHex(suffix))
        return false;
    const std::string temporary = "." + name.string() + ".tmp-" + suffix;

    Fd file(::openat(dir.get(), temporary.c_str(),
                     O_WRONLY | O_CREAT | O_EXCL | O_NOFOLLOW | O_CLOEXEC, 0600));
    if (!file.ok())
        return false;

    bool ok = writeAll(file.get(), contents) && flushFd(file.get());
    if (::close(file.release()) != 0)
        ok = false;
    if (!ok) {
        ::unlinkat(dir.get(), temporary.c_str(), 0);
        return false;
    }

    if (exclusive_create) {
        // Publish without replacing an existing directory entry.
        if (::linkat(dir.get(), temporary.c_str(),
                     dir.get(), name.c_str(), 0) != 0) {
            ::unlinkat(dir.get(), temporary.c_str(), 0);
            return false;
        }
        // Never remove the published destination on failure.
        const bool cleaned =
            ::unlinkat(dir.get(), temporary.c_str(), 0) == 0;
        const bool synced = flushFd(dir.get());
        return cleaned && synced;
    }

    if (::renameat(dir.get(), temporary.c_str(), dir.get(), name.c_str()) != 0) {
        ::unlinkat(dir.get(), temporary.c_str(), 0);
        return false;
    }
    return flushFd(dir.get());
}

// Creates a file without replacing an existing entry.
// Failure may leave the newly published file present.
inline bool createFileDurablyUnder(
    const std::filesystem::path& anchor,
    const std::filesystem::path& target,
    const std::string& contents,
    bool create_directories = true)
{
    return writeFileDurablyUnder(
        anchor, target, contents, create_directories, true);
}

// Removes a regular file strictly inside `anchor` (absent is fine), never
// following symlinks and never removing anything but a regular file.
inline bool removeRegularFileUnder(const std::filesystem::path& anchor,
                                   const std::filesystem::path& target,
                                   bool& removed)
{
    using namespace durable_detail;
    removed = false;
    std::filesystem::path directory, name;
    if (!splitUnder(anchor, target, directory, name))
        return false;
    const Fd anchor_fd = openAnchor(anchor);
    if (!anchor_fd.ok())
        return false;
    const Fd dir = walkNoFollow(anchor_fd, directory, false);
    if (!dir.ok())
        return false;
    struct stat st {};
    if (::fstatat(dir.get(), name.c_str(), &st, AT_SYMLINK_NOFOLLOW) != 0)
        return errno == ENOENT && flushFd(dir.get());
    if (!S_ISREG(st.st_mode))
        return false;
    if (::unlinkat(dir.get(), name.c_str(), 0) != 0)
        return false;
    removed = true;
    return flushFd(dir.get());
}

// Removes an empty directory strictly inside `anchor` (absent is fine),
// never through a symlink.
inline bool removeEmptyDirectoryUnder(const std::filesystem::path& anchor,
                                      const std::filesystem::path& target,
                                      bool& removed)
{
    using namespace durable_detail;
    removed = false;
    std::filesystem::path directory, name;
    if (!splitUnder(anchor, target, directory, name))
        return false;
    const Fd anchor_fd = openAnchor(anchor);
    if (!anchor_fd.ok())
        return false;
    const Fd dir = walkNoFollow(anchor_fd, directory, false);
    if (!dir.ok())
        return false;
    struct stat st {};
    if (::fstatat(dir.get(), name.c_str(), &st, AT_SYMLINK_NOFOLLOW) != 0)
        return errno == ENOENT;
    if (!S_ISDIR(st.st_mode))
        return false;
    if (::unlinkat(dir.get(), name.c_str(), AT_REMOVEDIR) != 0)
        return false;
    removed = true;
    return flushFd(dir.get());
}

// Module-private files (journal, quarantine, permissions) whose directory
// is owned by the module: the canonical parent directory is the anchor.
inline bool writeFileDurably(const std::filesystem::path& path, const std::string& contents)
{
    std::error_code ec;
    const std::filesystem::path parent =
        path.parent_path().empty() ? std::filesystem::path(".") : path.parent_path();
    std::filesystem::create_directories(parent, ec);
    if (ec)
        return false;
    const std::filesystem::path anchor = std::filesystem::canonical(parent, ec);
    if (ec)
        return false;
    return writeFileDurablyUnder(anchor, anchor / path.filename(), contents, false);
}

} // namespace field

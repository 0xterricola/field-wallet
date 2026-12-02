#pragma once

// Crash-safe file replacement for wallet metadata (journal, wallet config).
//
// writeFileDurably() writes a sibling temporary file, flushes it to stable
// storage, renames it over the target and then flushes the parent directory
// so the rename itself survives power loss. Readers therefore see either the
// complete old contents or the complete new contents, never a torn file.
//
// A failed directory flush is a failed write: the caller keeps its previous
// in-memory state, which every caller treats conservatively (an Executing
// journal record that might not be durable is never followed by a submit).
// Directory flushes that the filesystem does not support (EINVAL/ENOTSUP)
// are accepted, since no stronger guarantee is available there.

#include <cerrno>
#include <filesystem>
#include <string>
#include <system_error>

#include <fcntl.h>
#include <sys/stat.h>
#include <unistd.h>

namespace field {

// Flushes a file's (or directory's) contents to stable storage. On macOS,
// fsync only reaches the drive cache, so F_FULLFSYNC is tried first.
inline bool syncPathToDisk(const std::filesystem::path& path, bool directory)
{
    int flags = directory ? O_RDONLY : O_RDWR;
#ifdef O_DIRECTORY
    if (directory)
        flags |= O_DIRECTORY;
#endif
    const int fd = ::open(path.c_str(), flags);
    if (fd < 0)
        return false;
    bool synced = false;
#ifdef F_FULLFSYNC
    synced = ::fcntl(fd, F_FULLFSYNC) == 0;
#endif
    if (!synced) {
        synced = ::fsync(fd) == 0;
        if (!synced && directory && (errno == EINVAL || errno == ENOTSUP))
            synced = true;
    }
    ::close(fd);
    return synced;
}

inline bool writeAllToFd(int fd, const std::string& contents)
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

inline bool writeFileDurably(const std::filesystem::path& path, const std::string& contents)
{
    std::error_code ec;
    const std::filesystem::path parent =
        path.parent_path().empty() ? std::filesystem::path(".") : path.parent_path();

    std::filesystem::create_directories(parent, ec);
    if (ec)
        return false;

    std::filesystem::path temporary = path;
    temporary += ".tmp";

    const int fd = ::open(temporary.c_str(), O_WRONLY | O_CREAT | O_TRUNC, 0600);
    if (fd < 0)
        return false;

    bool ok = writeAllToFd(fd, contents);
#ifdef F_FULLFSYNC
    if (ok && ::fcntl(fd, F_FULLFSYNC) != 0)
        ok = ::fsync(fd) == 0;
#else
    if (ok)
        ok = ::fsync(fd) == 0;
#endif
    if (::close(fd) != 0)
        ok = false;

    if (!ok) {
        std::filesystem::remove(temporary, ec);
        return false;
    }

    std::filesystem::rename(temporary, path, ec);
    if (ec) {
        std::filesystem::remove(temporary, ec);
        return false;
    }

    return syncPathToDisk(parent, true);
}

} // namespace field

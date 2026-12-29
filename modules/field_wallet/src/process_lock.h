#pragma once

// Exclusive advisory lock held for as long as the object lives.
//
// Field Wallet keeps its journal, quarantine sidecar and permissions in
// memory and saves them whole. Two processes sharing those files would
// overwrite each other's saves (an Executing record could be lost, which is
// what prevents duplicate execution). The module therefore takes an
// exclusive lock on its persistence directory, and on the open wallet's
// directory, and refuses to work when another process holds it.
//
// flock() locks belong to the open file description, so a second lock on
// the same file conflicts even within one process. They are released
// automatically if the process dies. Only cooperating processes honour
// them: a different program using lez_core directly is not stopped.

#include <filesystem>
#include <string>

#include <fcntl.h>
#include <sys/file.h>
#include <sys/stat.h>
#include <unistd.h>

namespace field {

class ExclusiveLock {
public:
    ExclusiveLock() = default;
    ~ExclusiveLock() { release(); }
    ExclusiveLock(const ExclusiveLock&) = delete;
    ExclusiveLock& operator=(const ExclusiveLock&) = delete;

    // Locks `path` (created 0600 if missing, never through a symlink).
    // Returns false if another holder has it or it cannot be opened.
    bool acquire(const std::filesystem::path& path)
    {
        release();
        const int fd = ::open(path.c_str(), O_RDWR | O_CREAT | O_NOFOLLOW | O_CLOEXEC, 0600);
        if (fd < 0)
            return false;
        struct stat st{};
        if (::fstat(fd,&st)||!S_ISREG(st.st_mode)||st.st_uid!=::geteuid()||
            (st.st_mode&0077)||st.st_nlink!=1) {
            ::close(fd);
            return false;
        }
        if (::flock(fd, LOCK_EX | LOCK_NB) != 0) {
            ::close(fd);
            return false;
        }
        fd_ = fd;
        path_ = path;
        return true;
    }

    void release()
    {
        if (fd_ >= 0) {
            ::flock(fd_, LOCK_UN);
            ::close(fd_);
        }
        fd_ = -1;
        path_.clear();
    }

    bool held() const { return fd_ >= 0; }
    const std::filesystem::path& path() const { return path_; }

private:
    int fd_ = -1;
    std::filesystem::path path_;
};

inline constexpr const char* kInstanceLockFile = ".field-wallet-instance.lock";
inline constexpr const char* kWalletLockFile = ".field-wallet-in-use.lock";

} // namespace field

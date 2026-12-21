// One JSON document on stdout; every diagnostic on stderr.
//
// The pinned module container relays each module process's stdout to this
// process's stdout ("[...] [out] [module] line"; logos-container-subprocess),
// and any library or child that writes to file descriptor 1 lands there too.
// Before any module starts, the CLI keeps a private duplicate of the real
// stdout for its result and points descriptor 1 at stderr. Nothing is
// filtered: other output keeps flowing, only to stderr.
#pragma once

#include <cerrno>
#include <cstdio>
#include <iostream>
#include <string>

#include <fcntl.h>
#include <unistd.h>

namespace field_cli {

class JsonStdout {
public:
    // Reserves the real stdout for the result. False if that fails; then
    // descriptors are unchanged.
    bool reserve()
    {
        if (m_fd >= 0)
            return true;
        std::cout.flush();
        std::fflush(stdout);
        const int fd = ::fcntl(STDOUT_FILENO, F_DUPFD_CLOEXEC, STDERR_FILENO + 1);
        if (fd < 0)
            return false;
        if (::dup2(STDERR_FILENO, STDOUT_FILENO) < 0) {
            ::close(fd);
            return false;
        }
        m_fd = fd;
        return true;
    }

    // Writes one document and a newline, in full, to the reserved stdout
    // (to stdout itself before reserve()).
    bool write(const std::string& document)
    {
        std::cout.flush();
        std::fflush(stdout);
        const std::string line = document + '\n';
        const int fd = m_fd >= 0 ? m_fd : STDOUT_FILENO;
        const char* p = line.data();
        std::size_t left = line.size();
        while (left > 0) {
            const ssize_t n = ::write(fd, p, left);
            if (n < 0) {
                if (errno == EINTR)
                    continue;
                return false;
            }
            p += n;
            left -= static_cast<std::size_t>(n);
        }
        return true;
    }

    int fd() const { return m_fd; }

private:
    int m_fd = -1;
};

} // namespace field_cli

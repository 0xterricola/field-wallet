#ifndef FIELD_TRANSACTION_REQUEST_REPOSITORY_H
#define FIELD_TRANSACTION_REQUEST_REPOSITORY_H

#include "transaction_request_persistence.h"

#include <filesystem>
#include <fstream>

#include <fcntl.h>
#include <unistd.h>
#include <iterator>
#include <string>
#include <system_error>
#include <utility>

namespace field {

// Flushes a file's (or directory's) contents to stable storage. On macOS,
// fsync only reaches the drive cache, so F_FULLFSYNC is tried first.
inline bool syncPathToDisk(const std::filesystem::path& path, bool directory)
{
    const int fd = ::open(path.c_str(), directory ? O_RDONLY : O_RDWR);
    if (fd < 0)
        return false;
    bool synced = false;
#ifdef F_FULLFSYNC
    synced = ::fcntl(fd, F_FULLFSYNC) == 0;
#endif
    if (!synced)
        synced = ::fsync(fd) == 0;
    ::close(fd);
    return synced;
}

enum class TransactionLoadStatus {
    Loaded,
    NotFound,
    Invalid,
    IoError,
};

struct TransactionLoadResult {
    TransactionLoadStatus status =
        TransactionLoadStatus::IoError;
    TransactionRequestStore store;
};

class TransactionRequestRepository {
public:
    explicit TransactionRequestRepository(
        std::filesystem::path path)
        : path_(std::move(path))
    {
    }

    TransactionLoadResult load() const
    {
        std::error_code ec;

        if (!std::filesystem::exists(path_, ec)) {
            return {
                ec ? TransactionLoadStatus::IoError
                   : TransactionLoadStatus::NotFound,
                {}
            };
        }

        std::ifstream input(
            path_,
            std::ios::binary);

        if (!input)
            return {
                TransactionLoadStatus::IoError,
                {}
            };

        const std::string raw{
            std::istreambuf_iterator<char>{input},
            std::istreambuf_iterator<char>{}
        };

        if (input.bad())
            return {
                TransactionLoadStatus::IoError,
                {}
            };

        const auto store =
            transactionStoreFromJsonString(raw);

        if (!store.has_value())
            return {
                TransactionLoadStatus::Invalid,
                {}
            };

        return {
            TransactionLoadStatus::Loaded,
            *store
        };
    }

    bool save(
        const TransactionRequestStore& store) const
    {
        std::error_code ec;

        const auto parent =
            path_.parent_path();

        if (!parent.empty()) {
            std::filesystem::create_directories(
                parent,
                ec);

            if (ec)
                return false;
        }

        std::filesystem::path temporary =
            path_;
        temporary += ".tmp";

        {
            std::ofstream output(
                temporary,
                std::ios::binary |
                    std::ios::trunc);

            if (!output)
                return false;

            output <<
                transactionStoreToJsonString(
                    store);

            output.flush();

            if (!output) {
                std::filesystem::remove(
                    temporary,
                    ec);
                return false;
            }
        }

        // The journal records Executing before a submit; it must be on disk,
        // not only in the page cache, before anything is broadcast.
        if (!syncPathToDisk(temporary, false)) {
            std::filesystem::remove(
                temporary,
                ec);
            return false;
        }

        std::filesystem::rename(
            temporary,
            path_,
            ec);

        if (ec) {
            std::filesystem::remove(
                temporary,
                ec);
            return false;
        }

        // Best effort: persist the rename itself. The new contents are
        // already durable, and failing here would leave memory and disk
        // disagreeing about a save that did happen.
        (void)syncPathToDisk(
            parent.empty() ? std::filesystem::path(".") : parent,
            true);

        return true;
    }

private:
    std::filesystem::path path_;
};

} // namespace field

#endif

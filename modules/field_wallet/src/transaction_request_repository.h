#ifndef FIELD_TRANSACTION_REQUEST_REPOSITORY_H
#define FIELD_TRANSACTION_REQUEST_REPOSITORY_H

#include "transaction_request_persistence.h"

#include "durable_file.h"

#include <filesystem>
#include <fstream>
#include <iterator>
#include <string>
#include <system_error>
#include <utility>

namespace field {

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
        return writeFileDurably(
            path_,
            transactionStoreToJsonString(store));
    }

private:
    std::filesystem::path path_;
};

} // namespace field

#endif

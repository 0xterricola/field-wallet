#ifndef FIELD_PERMISSION_REPOSITORY_H
#define FIELD_PERMISSION_REPOSITORY_H

#include "durable_file.h"
#include "provider_persistence.h"

#include <filesystem>
#include <fstream>
#include <iterator>
#include <string>
#include <system_error>
#include <utility>

namespace field {

enum class PermissionLoadStatus {
    Loaded,
    NotFound,
    Invalid,
    IoError,
};

struct PermissionLoadResult {
    PermissionLoadStatus status = PermissionLoadStatus::IoError;
    PermissionStore store;
};

class PermissionRepository {
public:
    explicit PermissionRepository(std::filesystem::path path)
        : path_(std::move(path))
    {
    }

    const std::filesystem::path& path() const
    {
        return path_;
    }

    PermissionLoadResult load() const
    {
        std::error_code ec;

        if (!std::filesystem::exists(path_, ec)) {
            return {
                ec ? PermissionLoadStatus::IoError
                   : PermissionLoadStatus::NotFound,
                {}
            };
        }

        std::ifstream input(path_, std::ios::binary);

        if (!input)
            return {PermissionLoadStatus::IoError, {}};

        const std::string raw{
            std::istreambuf_iterator<char>{input},
            std::istreambuf_iterator<char>{}
        };

        if (input.bad())
            return {PermissionLoadStatus::IoError, {}};

        const auto store = permissionStoreFromJsonString(raw);

        if (!store.has_value())
            return {PermissionLoadStatus::Invalid, {}};

        return {PermissionLoadStatus::Loaded, *store};
    }

    // Durable and atomic: unpredictable no-follow temporary file, flush,
    // rename, directory flush (durable_file.h). A save that returns true has
    // reached stable storage, so a revocation cannot reappear after a crash.
    bool save(const PermissionStore& store) const
    {
        return writeFileDurably(path_, permissionStoreToJsonString(store));
    }

private:
    std::filesystem::path path_;
};

} // namespace field

#endif

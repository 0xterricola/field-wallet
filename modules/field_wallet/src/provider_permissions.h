#ifndef FIELD_PROVIDER_PERMISSIONS_H
#define FIELD_PROVIDER_PERMISSIONS_H

#include <set>
#include <string>

namespace field {

enum class AccountKind {
    Public,
    Private,
};

enum class Capability {
    AccountIdentityRead,
    AccountBalanceRead,
    TransactionPropose,
    PublicProgramPropose,
};

inline bool validPermissionZone(const std::string& zone)
{
    if (zone.size() != 64)
        return false;

    for (const char c : zone)
        if (!((c >= '0' && c <= '9') ||
              (c >= 'a' && c <= 'f')))
            return false;

    return true;
}

struct PermissionGrant {
    std::string caller_key;
    std::string account_id;
    // Empty only for legacy grants created before wallet scoping.
    std::string wallet_storage_path;
    AccountKind account_kind = AccountKind::Public;
    std::set<Capability> capabilities;
    bool revoked = false;

    // Empty only for legacy grants. Never infer a zone.
    std::string zone_id;

    bool allows(Capability capability) const
    {
        return !revoked && capabilities.contains(capability);
    }
};

} // namespace field

#endif

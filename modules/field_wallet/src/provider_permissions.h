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

// The scopes an app may request in one connection: least privilege, chosen
// by the app and approved by the user for one public account. Identity is
// always included (the other scopes name that account); balance reads,
// native transfer proposals and public program proposals are each optional
// and independent. A transfer proposal never executes by itself: the wallet
// user adopts it into a reviewed Send (app_transfer_authority.h). Program
// calls stay review-only on official Core 0.8.1.
inline bool connectionCapabilitiesAllowed(const std::set<Capability>& capabilities)
{
    if (!capabilities.contains(Capability::AccountIdentityRead))
        return false;
    for (const auto capability : capabilities) {
        switch (capability) {
        case Capability::AccountIdentityRead:
        case Capability::AccountBalanceRead:
        case Capability::TransactionPropose:
        case Capability::PublicProgramPropose:
            break;
        default:
            return false;
        }
    }
    return true;
}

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

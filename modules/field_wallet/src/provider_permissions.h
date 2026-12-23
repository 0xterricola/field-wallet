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
    // Separate, explicit user approval for one of the wallet's PRIVATE
    // accounts (its address and balance, and with TransactionPropose, native
    // transfer proposals from or to it). Never part of a public connection.
    PrivateAccountAccess,
};

// The scopes an app may request in one connection request: least privilege,
// chosen by the app and approved by the user.
// - A public connection: identity, plus balance reads, native transfer
//   proposals and/or public program proposals, each optional; the user
//   approves it for one public account.
// - A private-access request: identity and PrivateAccountAccess, plus balance
//   reads and/or native transfer proposals; never program proposals. The user
//   approves it separately for one private account, and only for an app that
//   already holds a public connection in the same wallet and zone.
// A transfer proposal never executes by itself: the wallet user adopts it into
// a reviewed Send (app_transfer_authority.h). Program calls stay review-only
// on official Core 0.8.1.
inline bool privateAccessRequest(const std::set<Capability>& capabilities)
{
    return capabilities.contains(Capability::PrivateAccountAccess);
}

inline bool connectionCapabilitiesAllowed(const std::set<Capability>& capabilities)
{
    if (!capabilities.contains(Capability::AccountIdentityRead))
        return false;
    const bool private_access = privateAccessRequest(capabilities);
    for (const auto capability : capabilities) {
        switch (capability) {
        case Capability::AccountIdentityRead:
        case Capability::AccountBalanceRead:
        case Capability::TransactionPropose:
            break;
        case Capability::PublicProgramPropose:
            if (private_access)
                return false;
            break;
        case Capability::PrivateAccountAccess:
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

    // A private account's grant authorizes nothing without the separate
    // private-access approval (connectionCapabilitiesAllowed).
    bool allows(Capability capability) const
    {
        if (revoked || !capabilities.contains(capability))
            return false;
        return account_kind != AccountKind::Private ||
               capabilities.contains(Capability::PrivateAccountAccess);
    }
};

} // namespace field

#endif

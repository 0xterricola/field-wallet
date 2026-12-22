#ifndef FIELD_PROVIDER_ACCESS_H
#define FIELD_PROVIDER_ACCESS_H

#include "permission_store.h"
#include <vector>
#include "provider_authorization.h"
#include "provider_identity.h"

#include <logos_caller.h>

#include <optional>
#include <string>

namespace field {

inline std::optional<PermissionGrant> authorizedGrant(
    const logos::LogosCaller& caller,
    const PermissionStore& store,
    const std::string& account_id,
    Capability capability,
    const std::string& wallet_storage_path = {},
    const std::string& zone_id = {})
{
    // Every provider grant is bound to the wallet's verified zone. A grant
    // with no zone (legacy state) never authorizes anything, and a caller
    // that names no verified zone gets nothing.
    if (wallet_storage_path.empty() || !validPermissionZone(zone_id) ||
        !isDappCallerEligible(caller))
        return std::nullopt;

    const auto key = callerKey(caller);

    if (!key.has_value())
        return std::nullopt;

    const auto grant = store.find(*key, account_id,
                                  wallet_storage_path, zone_id);

    if (!grant.has_value() || grant->zone_id != zone_id)
        return std::nullopt;

    if (!grant->allows(capability))
        return std::nullopt;

    return grant;
}

inline std::vector<PermissionGrant> authorizedGrants(
    const logos::LogosCaller& caller,
    const PermissionStore& store,
    Capability capability,
    const std::string& wallet_storage_path = {},
    const std::string& zone_id = {})
{
    std::vector<PermissionGrant> result;

    if (wallet_storage_path.empty() || !validPermissionZone(zone_id) ||
        !isDappCallerEligible(caller))
        return result;

    const auto caller_key = callerKey(caller);

    if (!caller_key.has_value())
        return result;

    for (const PermissionGrant& grant : store.all()) {
        if (grant.caller_key == *caller_key &&
            grant.wallet_storage_path == wallet_storage_path &&
            grant.zone_id == zone_id &&
            grant.allows(capability)) {
            result.push_back(grant);
        }
    }

    return result;
}

inline bool callerHasPermission(
    const logos::LogosCaller& caller,
    const PermissionStore& store,
    const std::string& account_id,
    Capability capability,
    const std::string& wallet_storage_path = {},
    const std::string& zone_id = {})
{
    return authorizedGrant(
        caller,
        store,
        account_id,
        capability,
        wallet_storage_path, zone_id).has_value();
}

} // namespace field

#endif

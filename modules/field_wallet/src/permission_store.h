#ifndef FIELD_PERMISSION_STORE_H
#define FIELD_PERMISSION_STORE_H

#include "provider_permissions.h"

#include <map>
#include <optional>
#include <string>
#include <tuple>
#include <utility>
#include <vector>

namespace field {

class PermissionStore {
public:
    bool put(PermissionGrant grant)
    {
        if (grant.caller_key.empty() || grant.account_id.empty())
            return false;

        if (!grant.zone_id.empty() &&
            (!validPermissionZone(grant.zone_id) ||
             grant.wallet_storage_path.empty()))
            return false;

        const Key key{grant.caller_key, grant.account_id,
                      grant.wallet_storage_path, grant.zone_id};
        grants_[key] = std::move(grant);
        return true;
    }

    bool grantCapability(
        const std::string& caller_key,
        const std::string& account_id,
        AccountKind account_kind,
        Capability capability,
        const std::string& wallet_storage_path = {})
    {
        if (caller_key.empty() || account_id.empty())
            return false;

        const Key key{caller_key, account_id, wallet_storage_path, {}};
        const auto it = grants_.find(key);

        if (it == grants_.end()) {
            PermissionGrant grant;
            grant.caller_key = caller_key;
            grant.account_id = account_id;
            grant.wallet_storage_path = wallet_storage_path;
            grant.account_kind = account_kind;
            grant.capabilities.insert(capability);
            grant.revoked = false;

            grants_.emplace(key, std::move(grant));
            return true;
        }

        PermissionGrant& grant = it->second;

        // The same account ID must never silently change between
        // public and private semantics.
        if (grant.account_kind != account_kind)
            return false;

        // Revocation invalidates every previous capability.
        // Reapproval must never silently restore old authority.
        if (grant.revoked)
            grant.capabilities.clear();

        grant.capabilities.insert(capability);
        grant.revoked = false;

        return true;
    }

    // Replace the selected account's permission set with the
    // exact capabilities explicitly approved by the user.
    bool replaceCapabilities(
        const std::string& caller_key,
        const std::string& account_id,
        AccountKind account_kind,
        const std::set<Capability>& capabilities,
        const std::string& wallet_storage_path,
        const std::string& zone_id = {})
    {
        if (caller_key.empty() ||
            account_id.empty() ||
            wallet_storage_path.empty() ||
            !validPermissionZone(zone_id) ||
            capabilities.empty())
            return false;

        switch (account_kind) {
        case AccountKind::Public:
        case AccountKind::Private:
            break;
        default:
            return false;
        }

        for (const auto capability : capabilities) {
            switch (capability) {
            case Capability::AccountIdentityRead:
            case Capability::AccountBalanceRead:
            case Capability::TransactionPropose:
            case Capability::PublicProgramPropose:
            case Capability::PrivateAccountAccess:
                break;
            default:
                return false;
            }
        }

        const auto existing = find(
            caller_key, account_id, wallet_storage_path, zone_id);

        if (existing && existing->account_kind != account_kind)
            return false;

        PermissionGrant grant;
        grant.caller_key = caller_key;
        grant.account_id = account_id;
        grant.account_kind = account_kind;
        grant.wallet_storage_path = wallet_storage_path;
        grant.capabilities = capabilities;
        grant.zone_id = zone_id;
        grant.revoked = false;

        return put(std::move(grant));
    }

    std::optional<PermissionGrant> find(
        const std::string& caller_key,
        const std::string& account_id,
        const std::string& wallet_storage_path = {},
        const std::string& zone_id = {}) const
    {
        const auto it = grants_.find(
            {caller_key, account_id, wallet_storage_path, zone_id});

        if (it == grants_.end())
            return std::nullopt;

        return it->second;
    }

    bool allows(
        const std::string& caller_key,
        const std::string& account_id,
        Capability capability,
        const std::string& wallet_storage_path = {},
        const std::string& zone_id = {}) const
    {
        const auto grant = find(caller_key, account_id,
                                wallet_storage_path, zone_id);

        return grant.has_value() && grant->allows(capability);
    }

    // Legacy zone-less grants: revoked and emptied, never restored. Returns
    // how many were changed.
    std::size_t quarantineZonelessGrants()
    {
        std::size_t changed = 0;
        for (auto& [key, grant] : grants_) {
            if (!grant.zone_id.empty() ||
                (grant.revoked && grant.capabilities.empty()))
                continue;
            grant.revoked = true;
            grant.capabilities.clear();
            ++changed;
        }
        return changed;
    }

    bool revoke(
        const std::string& caller_key,
        const std::string& account_id,
        const std::string& wallet_storage_path = {},
        const std::string& zone_id = {})
    {
        const auto it = grants_.find(
            {caller_key, account_id, wallet_storage_path, zone_id});

        if (it == grants_.end())
            return false;

        it->second.revoked = true;
        return true;
    }

    std::size_t size() const
    {
        return grants_.size();
    }

    std::vector<PermissionGrant> all() const
    {
        std::vector<PermissionGrant> result;
        result.reserve(grants_.size());

        for (const auto& [key, grant] : grants_)
            result.push_back(grant);

        return result;
    }

private:
    using Key = std::tuple<std::string, std::string, std::string, std::string>;

    std::map<Key, PermissionGrant> grants_;
};

} // namespace field

#endif

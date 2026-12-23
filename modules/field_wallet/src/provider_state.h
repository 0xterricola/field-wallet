#ifndef FIELD_PROVIDER_STATE_H
#define FIELD_PROVIDER_STATE_H

#include "permission_repository.h"

#include <filesystem>
#include <optional>
#include <set>
#include <string>

namespace field {

enum class ProviderStateStatus {
    Uninitialized,
    Ready,
    InvalidStore,
    IoError,
};

class ProviderState {
public:
    void initialize(const std::filesystem::path& persistence_dir)
    {
        store_ = PermissionStore{};
        repository_.reset();
        quarantined_ = 0;
        status_ = ProviderStateStatus::Uninitialized;

        if (persistence_dir.empty())
            return;

        repository_.emplace(
            persistence_dir / "permissions.json");

        const PermissionLoadResult result =
            repository_->load();

        switch (result.status) {
        case PermissionLoadStatus::NotFound:
            status_ = ProviderStateStatus::Ready;
            break;

        case PermissionLoadStatus::Loaded: {
            // Zone-less grants from older state are revoked durably before
            // the provider opens. If that cannot be saved, the provider stays
            // closed: an unsaved quarantine must not look like a clean store.
            PermissionStore candidate = result.store;
            quarantined_ = candidate.quarantineZonelessGrants();
            if (quarantined_ > 0 && !repository_->save(candidate)) {
                status_ = ProviderStateStatus::IoError;
                break;
            }
            store_ = std::move(candidate);
            status_ = ProviderStateStatus::Ready;
            break;
        }

        case PermissionLoadStatus::Invalid:
            status_ = ProviderStateStatus::InvalidStore;
            break;

        case PermissionLoadStatus::IoError:
            status_ = ProviderStateStatus::IoError;
            break;
        }
    }

    bool ready() const
    {
        return status_ == ProviderStateStatus::Ready;
    }

    ProviderStateStatus status() const
    {
        return status_;
    }

    // Legacy zone-less grants revoked when this store was opened.
    std::size_t quarantinedLegacyGrants() const
    {
        return quarantined_;
    }

    const PermissionStore& permissions() const
    {
        return store_;
    }

    bool putPermission(const PermissionGrant& grant)
    {
        if (!ready() || !repository_.has_value())
            return false;

        PermissionStore candidate = store_;

        if (!candidate.put(grant))
            return false;

        if (!repository_->save(candidate))
            return false;

        store_ = std::move(candidate);
        return true;
    }

    bool replaceCapabilities(
        const std::string& caller_key,
        const std::string& account_id,
        AccountKind account_kind,
        const std::set<Capability>& capabilities,
        const std::string& wallet_storage_path,
        const std::string& zone_id = {})
    {
        if (!ready() || !repository_.has_value())
            return false;

        PermissionStore candidate = store_;

        if (!candidate.replaceCapabilities(
                caller_key,
                account_id,
                account_kind,
                capabilities,
                wallet_storage_path,
                zone_id))
            return false;

        // A failed replacement may also represent failed
        // permission narrowing. Close provider access.
        if (!repository_->save(candidate)) {
            status_ = ProviderStateStatus::IoError;
            return false;
        }

        store_ = std::move(candidate);
        return true;
    }

    // One app connection grants exactly one public account in this wallet.
    // Persist narrowing and the new grant as one permission-store write.
    // Approves one connection: this app's grants in this wallet are replaced
    // by exactly the approved scopes for one public account in one zone.
    bool replaceConnection(const std::string& caller_key,
        const std::string& account_id, const std::set<Capability>& capabilities,
        const std::string& wallet_scope, const std::string& zone_id)
    {
        if (!ready() || !repository_ || !validPermissionZone(zone_id) ||
            !connectionCapabilitiesAllowed(capabilities) ||
            privateAccessRequest(capabilities))
            return false;
        PermissionStore candidate = store_;
        for (const auto& grant : candidate.all())
            if (grant.caller_key == caller_key &&
                grant.wallet_storage_path == wallet_scope)
                candidate.revoke(caller_key, grant.account_id,
                                 wallet_scope, grant.zone_id);
        if (!candidate.replaceCapabilities(caller_key, account_id,
                AccountKind::Public, capabilities, wallet_scope, zone_id))
            return false;
        if (!repository_->save(candidate)) {
            status_ = ProviderStateStatus::IoError;
            return false;
        }
        store_ = std::move(candidate);
        return true;
    }

    // Separate private-account approval: grants one PRIVATE account to an app
    // that already holds a live public connection in this wallet and zone.
    // It adds (or narrows/replaces) only that account's grant; the app's
    // public connection and other private grants are untouched. Disconnect
    // revokes them all together.
    bool addPrivateAccess(const std::string& caller_key,
        const std::string& account_id, const std::set<Capability>& capabilities,
        const std::string& wallet_scope, const std::string& zone_id)
    {
        if (!ready() || !repository_ || !validPermissionZone(zone_id) ||
            !privateAccessRequest(capabilities) ||
            !connectionCapabilitiesAllowed(capabilities))
            return false;
        bool connected = false;
        for (const auto& grant : store_.all())
            if (grant.caller_key == caller_key && grant.wallet_storage_path == wallet_scope &&
                grant.zone_id == zone_id && !grant.revoked &&
                grant.account_kind == AccountKind::Public &&
                grant.capabilities.contains(Capability::AccountIdentityRead))
                connected = true;
        if (!connected)
            return false;
        PermissionStore candidate = store_;
        if (!candidate.replaceCapabilities(caller_key, account_id,
                AccountKind::Private, capabilities, wallet_scope, zone_id))
            return false;
        if (!repository_->save(candidate)) {
            status_ = ProviderStateStatus::IoError;
            return false;
        }
        store_ = std::move(candidate);
        return true;
    }

    bool revokePermission(
        const std::string& caller_key,
        const std::string& account_id,
        const std::string& wallet_storage_path = {},
        const std::string& zone_id = {})
    {
        if (!ready() || !repository_.has_value())
            return false;

        PermissionStore candidate = store_;

        if (!candidate.revoke(
                caller_key,
                account_id,
                wallet_storage_path,
                zone_id))
            return false;

        // A revocation that cannot be saved must not leave the grant usable:
        // fail closed for the rest of the process (every provider call then
        // reports provider_not_ready). The caller tells the user to revoke
        // again after restarting.
        if (!repository_->save(candidate)) {
            status_ = ProviderStateStatus::IoError;
            return false;
        }

        store_ = std::move(candidate);
        return true;
    }

    // Disconnect one app from one wallet and zone: every live grant it holds
    // there is revoked in one durable write. Its grants in other wallets or
    // zones, and every other app's grants, are untouched. Returns how many
    // grants were revoked (0 when it held none there), or nullopt when nothing
    // was saved; a failed write closes the provider for this process, as in
    // revokePermission.
    std::optional<std::size_t> revokeCallerPermissions(
        const std::string& caller_key,
        const std::string& wallet_storage_path,
        const std::string& zone_id)
    {
        if (!ready() || !repository_.has_value() || caller_key.empty() ||
            wallet_storage_path.empty() || !validPermissionZone(zone_id))
            return std::nullopt;

        PermissionStore candidate = store_;
        std::size_t revoked = 0;
        for (const auto& grant : candidate.all()) {
            if (grant.revoked || grant.caller_key != caller_key ||
                grant.wallet_storage_path != wallet_storage_path ||
                grant.zone_id != zone_id)
                continue;
            if (!candidate.revoke(grant.caller_key, grant.account_id,
                                  grant.wallet_storage_path, grant.zone_id))
                return std::nullopt;
            ++revoked;
        }
        if (revoked == 0)
            return std::size_t{0};

        if (!repository_->save(candidate)) {
            status_ = ProviderStateStatus::IoError;
            return std::nullopt;
        }

        store_ = std::move(candidate);
        return revoked;
    }

private:
    ProviderStateStatus status_ =
        ProviderStateStatus::Uninitialized;

    PermissionStore store_;
    std::optional<PermissionRepository> repository_;
    std::size_t quarantined_ = 0;
};

} // namespace field

#endif

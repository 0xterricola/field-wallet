#pragma once

// Connected Apps: the trusted wallet UI's view of the apps that hold grants
// in the active wallet and verified zone, and what each grant allows.
// Read-only helpers; the module decides who may call them and performs the
// disconnect through ProviderState::revokeCallerPermissions().

#include "approval_authorization.h"
#include "connection_request_store.h"
#include "permission_store.h"
#include "provider_identity.h"
#include "provider_permissions.h"
#include "provider_persistence.h"

#include <nlohmann/json.hpp>

#include <charconv>
#include <map>
#include <optional>
#include <string>
#include <string_view>
#include <system_error>
#include <utility>
#include <vector>

namespace field {

struct ConnectedAppIdentity {
    std::string module_name;
    std::string module_instance;
};

// Stored caller keys are length-prefixed ("module|<n>:<name>|<n>:<instance>").
// Splitting on a delimiter would confuse names or instances that contain '|'
// or ':', so the key is decoded exactly and must round-trip through callerKey.
inline std::optional<ConnectedAppIdentity> decodeModuleCallerKey(std::string_view key)
{
    const std::string encoded(key);
    constexpr std::string_view prefix = "module|";
    if (!key.starts_with(prefix))
        return std::nullopt;
    key.remove_prefix(prefix.size());

    auto part = [](std::string_view& remaining) -> std::optional<std::string> {
        const auto colon = remaining.find(':');
        if (colon == std::string_view::npos || colon == 0 ||
            (colon > 1 && remaining.front() == '0'))
            return std::nullopt;

        std::size_t length = 0;
        const auto digits = remaining.substr(0, colon);
        const auto parsed = std::from_chars(digits.data(), digits.data() + digits.size(), length);
        if (parsed.ec != std::errc{} || parsed.ptr != digits.data() + digits.size())
            return std::nullopt;

        remaining.remove_prefix(colon + 1);
        if (length > remaining.size())
            return std::nullopt;

        std::string value(remaining.substr(0, length));
        remaining.remove_prefix(length);
        return value;
    };

    const auto name = part(key);
    if (!name || name->empty() || key.empty() || key.front() != '|')
        return std::nullopt;
    key.remove_prefix(1);
    const auto instance = part(key);
    if (!instance || !key.empty())
        return std::nullopt;

    logos::LogosCaller caller;
    caller.kind = logos::CallerKind::Module;
    caller.name = *name;
    caller.instance = *instance;
    if (callerKey(caller) != std::optional<std::string>{encoded})
        return std::nullopt;

    return ConnectedAppIdentity{*name, *instance};
}

struct ConnectedApp {
    std::string caller_key;
    ConnectedAppIdentity identity;
    std::vector<PermissionGrant> grants;
};

// Apps with at least one live grant in exactly this wallet and zone, grouped
// by app. Revoked grants, grants of other wallets or zones, legacy grants
// without a zone, undecodable keys and the trusted wallet UI itself are
// never listed.
inline std::vector<ConnectedApp> connectedApps(const PermissionStore& store,
                                               const ConnectionContext& context)
{
    if (!context.valid() || !validPermissionZone(context.zone_id))
        return {};

    std::map<std::string, ConnectedApp> grouped;
    for (const auto& grant : store.all()) {
        if (grant.revoked || grant.capabilities.empty() ||
            grant.wallet_storage_path != context.wallet_scope ||
            grant.zone_id != context.zone_id)
            continue;

        const auto identity = decodeModuleCallerKey(grant.caller_key);
        if (!identity)
            continue;

        logos::LogosCaller caller;
        caller.kind = logos::CallerKind::Module;
        caller.name = identity->module_name;
        caller.instance = identity->module_instance;
        if (isTrustedApprovalCaller(caller))
            continue;

        auto& app = grouped[grant.caller_key];
        app.caller_key = grant.caller_key;
        app.identity = *identity;
        app.grants.push_back(grant);
    }

    std::vector<ConnectedApp> result;
    result.reserve(grouped.size());
    for (auto& [key, app] : grouped)
        result.push_back(std::move(app));
    return result;
}

inline nlohmann::json connectedAppsJson(const std::vector<ConnectedApp>& apps)
{
    auto out = nlohmann::json::array();
    for (const auto& app : apps) {
        auto grants = nlohmann::json::array();
        for (const auto& grant : app.grants) {
            auto capabilities = nlohmann::json::array();
            for (const auto capability : grant.capabilities)
                capabilities.push_back(capabilityName(capability));
            grants.push_back({
                {"accountId", grant.account_id},
                {"accountKind", accountKindName(grant.account_kind)},
                {"capabilities", std::move(capabilities)}
            });
        }
        out.push_back({
            {"moduleName", app.identity.module_name},
            {"moduleInstance", app.identity.module_instance},
            {"grants", std::move(grants)}
        });
    }
    return out;
}

} // namespace field

#include <logos_test.h>

// Provider access is zone-bound end to end. Older state can hold grants with
// no zone (created by the retired approval_grant_request); these tests check
// that such grants never authorize identity, balance or transfer proposals,
// that they are revoked durably when the store opens, and that every module
// entry point asks for a grant in the wallet's verified zone. Synthetic
// fixtures only; no wallet, network or Core.

#include "connected_apps.h"
#include "provider_access.h"
#include "provider_identity.h"
#include "provider_state.h"

#include <cstdlib>
#include <filesystem>
#include <stdexcept>
#include <string>
#include <vector>

using namespace field;

namespace {

const std::string kModuleSource =
#include "fw_module_source.inc"
    ;

std::string functionBody(const std::string& signature)
{
    const auto start = kModuleSource.find(signature);
    if (start == std::string::npos)
        return {};
    const auto end = kModuleSource.find("\n}\n", start);
    return kModuleSource.substr(start, end - start);
}

const std::string kWallet = "/wallets/one/storage.json";
const std::string kZone(64, 'a');
const std::string kNewZone(64, 'b');
const std::string kAccount(64, '1');
const std::string kOtherAccount(64, '2');
const std::set<Capability> kAll{Capability::AccountIdentityRead,
    Capability::AccountBalanceRead, Capability::TransactionPropose};

struct Fixture {
    std::filesystem::path path;
    Fixture()
    {
        auto pattern = (std::filesystem::temp_directory_path() / "field-zonebound-XXXXXX").string();
        if (!::mkdtemp(pattern.data()))
            throw std::runtime_error("temporary directory failed");
        path = pattern;
    }
    ~Fixture()
    {
        std::error_code ec;
        std::filesystem::remove_all(path, ec);
    }
};

logos::LogosCaller app()
{
    logos::LogosCaller caller;
    caller.kind = logos::CallerKind::Module;
    caller.name = "app_a";
    return caller;
}

std::string appKey()
{
    return *callerKey(app());
}

// What each provider entry point asks for, with the zone the module passes.
bool mayRead(const ProviderState& s, Capability c, const std::string& account,
             const std::string& zone)
{
    return authorizedGrant(app(), s.permissions(), account, c, kWallet, zone).has_value();
}

void writeLegacy(const std::filesystem::path& dir)
{
    ProviderState seed;
    seed.initialize(dir);
    PermissionGrant legacy;
    legacy.caller_key = appKey();
    legacy.account_id = kAccount;
    legacy.wallet_storage_path = kWallet;
    legacy.capabilities = kAll;
    LOGOS_ASSERT_TRUE(seed.putPermission(legacy));
}

} // namespace

LOGOS_TEST(zoneless_grant_never_authorizes_identity_balance_or_proposal)
{
    Fixture fixture;
    writeLegacy(fixture.path);
    // Before the store is reopened (the in-memory legacy grant is live), the
    // access check alone already refuses it: with the verified zone, with no
    // zone, and while the zone binding awaits reopen (no zone passed).
    ProviderState seeded;
    {
        PermissionStore raw;
        PermissionGrant legacy;
        legacy.caller_key = appKey();
        legacy.account_id = kAccount;
        legacy.wallet_storage_path = kWallet;
        legacy.capabilities = kAll;
        LOGOS_ASSERT_TRUE(raw.put(legacy));
        for (const auto c : kAll) {
            LOGOS_ASSERT_FALSE(authorizedGrant(app(), raw, kAccount, c, kWallet, kZone).has_value());
            LOGOS_ASSERT_FALSE(authorizedGrant(app(), raw, kAccount, c, kWallet, "").has_value());
            LOGOS_ASSERT_TRUE(authorizedGrants(app(), raw, c, kWallet, kZone).empty());
            LOGOS_ASSERT_TRUE(authorizedGrants(app(), raw, c, kWallet, "").empty());
        }
    }
    // Connected Apps never lists it, so nothing hidden stays active.
    ProviderState opened;
    opened.initialize(fixture.path);
    LOGOS_ASSERT_TRUE(connectedApps(opened.permissions(),
        ConnectionContext{kWallet, kZone, 1}).empty());
}

LOGOS_TEST(zoneless_grant_quarantine_survives_restart_and_disconnect)
{
    Fixture fixture;
    writeLegacy(fixture.path);
    {
        ProviderState state;
        state.initialize(fixture.path);
        LOGOS_ASSERT_TRUE(state.ready());
        LOGOS_ASSERT_EQ(state.quarantinedLegacyGrants(), std::size_t(1));
        // Disconnect in the verified zone has nothing to revoke there, and
        // the quarantined legacy record stays revoked.
        LOGOS_ASSERT_EQ(*state.revokeCallerPermissions(appKey(), kWallet, kZone), std::size_t(0));
    }
    ProviderState restarted;
    restarted.initialize(fixture.path);
    LOGOS_ASSERT_TRUE(restarted.ready());
    LOGOS_ASSERT_EQ(restarted.quarantinedLegacyGrants(), std::size_t(0));
    const auto legacy = restarted.permissions().find(appKey(), kAccount, kWallet);
    LOGOS_ASSERT_TRUE(legacy && legacy->revoked && legacy->capabilities.empty());
    for (const auto c : kAll)
        LOGOS_ASSERT_FALSE(mayRead(restarted, c, kAccount, kZone));
}

LOGOS_TEST(reapproval_account_and_zone_replacement_bind_exactly)
{
    Fixture fixture;
    writeLegacy(fixture.path);
    ProviderState state;
    state.initialize(fixture.path);

    // Reapproval through the connection flow: zone-bound, exact scopes.
    LOGOS_ASSERT_TRUE(state.replaceConnection(appKey(), kAccount,
        {Capability::AccountIdentityRead, Capability::AccountBalanceRead}, kWallet, kZone));
    LOGOS_ASSERT_TRUE(mayRead(state, Capability::AccountIdentityRead, kAccount, kZone));
    LOGOS_ASSERT_TRUE(mayRead(state, Capability::AccountBalanceRead, kAccount, kZone));
    // The legacy proposal capability did not come back with it.
    LOGOS_ASSERT_FALSE(mayRead(state, Capability::TransactionPropose, kAccount, kZone));
    // Pending reopen: the module passes no zone, so nothing is readable.
    LOGOS_ASSERT_FALSE(mayRead(state, Capability::AccountIdentityRead, kAccount, ""));

    // Account replacement: the new connection names another account and
    // revokes the old one in this wallet.
    LOGOS_ASSERT_TRUE(state.replaceConnection(appKey(), kOtherAccount,
        {Capability::AccountIdentityRead}, kWallet, kZone));
    LOGOS_ASSERT_FALSE(mayRead(state, Capability::AccountIdentityRead, kAccount, kZone));
    LOGOS_ASSERT_TRUE(mayRead(state, Capability::AccountIdentityRead, kOtherAccount, kZone));

    // Zone replacement: a grant for the old zone authorizes nothing in the
    // new verified zone until the app is approved there.
    LOGOS_ASSERT_FALSE(mayRead(state, Capability::AccountIdentityRead, kOtherAccount, kNewZone));
    LOGOS_ASSERT_TRUE(state.replaceConnection(appKey(), kOtherAccount,
        {Capability::AccountIdentityRead}, kWallet, kNewZone));
    LOGOS_ASSERT_TRUE(mayRead(state, Capability::AccountIdentityRead, kOtherAccount, kNewZone));
    LOGOS_ASSERT_FALSE(mayRead(state, Capability::AccountIdentityRead, kOtherAccount, kZone));

    // Restart keeps exactly this.
    ProviderState restarted;
    restarted.initialize(fixture.path);
    LOGOS_ASSERT_TRUE(mayRead(restarted, Capability::AccountIdentityRead, kOtherAccount, kNewZone));
    LOGOS_ASSERT_FALSE(mayRead(restarted, Capability::AccountIdentityRead, kOtherAccount, kZone));
    LOGOS_ASSERT_FALSE(mayRead(restarted, Capability::AccountIdentityRead, kAccount, kZone));
}

LOGOS_TEST(every_provider_grant_check_in_the_module_is_zone_bound)
{
    // The helper: no zone while the binding awaits reopen or is invalid.
    const auto zone = functionBody("std::string FieldWalletModule::providerGrantZone() const");
    LOGOS_ASSERT_TRUE(zone.find("zone_bound_pending_reopen_ || !field::validPermissionZone(verified_zone_id_)") != std::string::npos);
    LOGOS_ASSERT_TRUE(zone.find("return {};") != std::string::npos);

    for (const char* signature : {
             "std::string FieldWalletModule::provider_get_accounts(",
             "std::string FieldWalletModule::provider_get_balance(",
             "std::string FieldWalletModule::provider_propose_public_transfer(",
             // CK4: every other native route goes through one implementation.
             "std::string FieldWalletModule::proposeAppTransfer(",
             "std::string FieldWalletModule::provider_propose_foreign_private_transfer("}) {
        const auto body = functionBody(signature);
        LOGOS_ASSERT_FALSE(body.empty());
        if (body.find("providerGrantZone())") == std::string::npos ||
            body.find("activeWalletScope());") != std::string::npos) {
            std::fprintf(stderr, "grant check not zone-bound: %s\n", signature);
            LOGOS_ASSERT_TRUE(false);
        }
    }
    for (const char* signature : {
             "std::string FieldWalletModule::provider_propose_private_to_public_transfer(",
             "std::string FieldWalletModule::provider_propose_public_to_private_transfer(",
             "std::string FieldWalletModule::provider_propose_private_to_private_transfer("})
        LOGOS_ASSERT_TRUE(functionBody(signature).find("return proposeAppTransfer(") != std::string::npos);
    // No zone-less grant lookup anywhere in the module: every authorizedGrant
    // call names a zone after the wallet scope.
    std::size_t at = 0, calls = 0;
    while ((at = kModuleSource.find("field::authorizedGrant", at)) != std::string::npos) {
        const auto end = kModuleSource.find(';', at);
        const auto call = kModuleSource.substr(at, end - at);
        ++calls;
        if (call.find("activeWalletScope())") != std::string::npos) {
            std::fprintf(stderr, "zone-less grant lookup: %s\n", call.c_str());
            LOGOS_ASSERT_TRUE(false);
        }
        at = end;
    }
    LOGOS_ASSERT_TRUE(calls >= 8);
}

LOGOS_TEST(legacy_capability_endpoints_are_retired)
{
    const auto request = functionBody("std::string FieldWalletModule::provider_request_capability(");
    const auto grant = functionBody("std::string FieldWalletModule::approval_grant_request(");
    LOGOS_ASSERT_FALSE(request.empty() || grant.empty());
    LOGOS_ASSERT_TRUE(request.find("connectionRefusal(\"connection_required\")") != std::string::npos);
    LOGOS_ASSERT_TRUE(grant.find("connectionRefusal(\"legacy_grant_retired\")") != std::string::npos);
    for (const auto& body : {request, grant}) {
        LOGOS_ASSERT_TRUE(body.find("access_requests_") == std::string::npos);
        LOGOS_ASSERT_TRUE(body.find("provider_state_.") == std::string::npos);
        LOGOS_ASSERT_TRUE(body.find("grantCapability") == std::string::npos);
    }
    // Nothing in the module can create a zone-less grant any more.
    LOGOS_ASSERT_TRUE(kModuleSource.find("grantCapability(") == std::string::npos);
    LOGOS_ASSERT_TRUE(kModuleSource.find("requestCapability(") == std::string::npos);
}

#include <logos_test.h>

// App-proposed native transfers on every supported route (CK4): least
// privilege scopes (a separate private-account approval), zone-bound
// proposals, adoption of the exact proposal into a wallet Send, authority
// re-checked before execution, equivalent-unresolved protection, and the
// journal. Synthetic fixtures only; no wallet, network or Core (mock
// evidence).

#include "app_transfer_authority.h"
#include "execution_eligibility.h"
#include "foreign_transfer.h"
#include "provider_state.h"
#include "transaction_request_persistence.h"
#include "transaction_state.h"

#include <cstdlib>
#include <filesystem>
#include <stdexcept>
#include <string>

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
const std::string kOtherZone(64, 'b');
const std::string kPublic(64, '1');
const std::string kPublic2(64, '5');
const std::string kPrivate(64, '2');
const std::string kPrivate2(64, '6');
const std::string kForeignPublic(64, '3');
const std::string kAmount = "e8030000000000000000000000000000";

std::string validVpk(char rho = 'a')
{
    std::string hex;
    for (int i = 0; i < 384; ++i)
        hex += "011000";
    return hex + std::string(64, rho);
}
const std::string kNpk(64, '4');

struct Dir {
    std::filesystem::path path;
    Dir()
    {
        auto pattern = (std::filesystem::temp_directory_path() / "field-approutes-XXXXXX").string();
        if (!::mkdtemp(pattern.data()))
            throw std::runtime_error("temporary directory failed");
        path = pattern;
    }
    ~Dir()
    {
        std::error_code ec;
        std::filesystem::remove_all(path, ec);
    }
};

logos::LogosCaller app(const std::string& name = "shop")
{
    logos::LogosCaller caller;
    caller.kind = logos::CallerKind::Module;
    caller.name = name;
    return caller;
}
std::string appKey(const std::string& name = "shop") { return *callerKey(app(name)); }

const std::set<Capability> kPublicPropose{Capability::AccountIdentityRead,
                                          Capability::TransactionPropose};
const std::set<Capability> kPrivatePropose{Capability::AccountIdentityRead,
    Capability::PrivateAccountAccess, Capability::AccountBalanceRead,
    Capability::TransactionPropose};

TransactionRequest proposal(TransactionRequestKind kind, const std::string& from,
                            const std::string& to, bool keys = false)
{
    TransactionRequest r;
    r.origin = TransactionOrigin::Provider;
    r.kind = kind;
    r.caller_key = appKey();
    r.module_name = "shop";
    r.account_id = from;
    r.account_kind = appSourceKind(kind);
    r.signing_source = SigningSource::Software;
    r.destination_account_id = keys ? kNpk : to;
    r.destination_viewing_key_hex = keys ? validVpk() : std::string();
    r.amount_le16_hex = kAmount;
    r.wallet_storage_path = kWallet;
    r.app_zone_id = kZone;
    return r;
}

struct Fixture {
    Dir tdir, pdir;
    TransactionState state;
    ProviderState provider;
    Fixture()
    {
        state.initialize(tdir.path);
        provider.initialize(pdir.path);
        LOGOS_ASSERT_TRUE(provider.replaceConnection(appKey(), kPublic, kPublicPropose,
                                                     kWallet, kZone));
    }
    void grantPrivate(const std::string& account, const std::set<Capability>& caps = kPrivatePropose)
    {
        LOGOS_ASSERT_TRUE(provider.addPrivateAccess(appKey(), account, caps, kWallet, kZone));
    }
    const char* authority(TransactionRequestKind kind, const std::string& from,
                          const std::string& to)
    {
        return appRouteAuthorityError(app(), provider.permissions(), kind, from, to,
                                      kWallet, kZone);
    }
};

} // namespace

// Scopes: a public connection and a separate private-access request; a
// private account's grant authorizes nothing without that approval.
LOGOS_TEST(private_account_access_is_a_separate_explicit_scope)
{
    LOGOS_ASSERT_TRUE(connectionCapabilitiesAllowed(kPublicPropose));
    LOGOS_ASSERT_TRUE(connectionCapabilitiesAllowed(kPrivatePropose));
    LOGOS_ASSERT_TRUE(connectionCapabilitiesAllowed(
        {Capability::AccountIdentityRead, Capability::PrivateAccountAccess}));
    // Never program proposals with private access; identity always.
    LOGOS_ASSERT_FALSE(connectionCapabilitiesAllowed({Capability::AccountIdentityRead,
        Capability::PrivateAccountAccess, Capability::PublicProgramPropose}));
    LOGOS_ASSERT_FALSE(connectionCapabilitiesAllowed({Capability::PrivateAccountAccess}));

    PermissionGrant grant;
    grant.account_kind = AccountKind::Private;
    grant.capabilities = {Capability::AccountIdentityRead, Capability::AccountBalanceRead,
                          Capability::TransactionPropose};
    LOGOS_ASSERT_FALSE(grant.allows(Capability::AccountBalanceRead));
    LOGOS_ASSERT_FALSE(grant.allows(Capability::TransactionPropose));
    grant.capabilities.insert(Capability::PrivateAccountAccess);
    LOGOS_ASSERT_TRUE(grant.allows(Capability::TransactionPropose));
    grant.account_kind = AccountKind::Public;
    grant.capabilities = {Capability::AccountIdentityRead};
    LOGOS_ASSERT_TRUE(grant.allows(Capability::AccountIdentityRead));
}

LOGOS_TEST(private_access_needs_a_public_connection_and_never_replaces_it)
{
    Dir pdir;
    ProviderState provider;
    provider.initialize(pdir.path);
    // No public connection yet: refused.
    LOGOS_ASSERT_FALSE(provider.addPrivateAccess(appKey(), kPrivate, kPrivatePropose,
                                                 kWallet, kZone));
    LOGOS_ASSERT_TRUE(provider.replaceConnection(appKey(), kPublic, kPublicPropose,
                                                 kWallet, kZone));
    // A public connection never carries private access.
    LOGOS_ASSERT_FALSE(provider.replaceConnection(appKey(), kPrivate, kPrivatePropose,
                                                  kWallet, kZone));
    // Another zone: no connection there.
    LOGOS_ASSERT_FALSE(provider.addPrivateAccess(appKey(), kPrivate, kPrivatePropose,
                                                 kWallet, kOtherZone));
    LOGOS_ASSERT_TRUE(provider.addPrivateAccess(appKey(), kPrivate, kPrivatePropose,
                                                kWallet, kZone));
    LOGOS_ASSERT_TRUE(provider.addPrivateAccess(appKey(), kPrivate2,
        {Capability::AccountIdentityRead, Capability::PrivateAccountAccess}, kWallet, kZone));
    // The public connection is untouched; both private grants live.
    LOGOS_ASSERT_TRUE(authorizedGrant(app(), provider.permissions(), kPublic,
        Capability::TransactionPropose, kWallet, kZone).has_value());
    LOGOS_ASSERT_TRUE(authorizedGrant(app(), provider.permissions(), kPrivate,
        Capability::TransactionPropose, kWallet, kZone).has_value());
    LOGOS_ASSERT_FALSE(authorizedGrant(app(), provider.permissions(), kPrivate2,
        Capability::TransactionPropose, kWallet, kZone).has_value());
    // A new public connection replaces everything, private grants included.
    LOGOS_ASSERT_TRUE(provider.replaceConnection(appKey(), kPublic2, kPublicPropose,
                                                 kWallet, kZone));
    LOGOS_ASSERT_FALSE(authorizedGrant(app(), provider.permissions(), kPrivate,
        Capability::AccountIdentityRead, kWallet, kZone).has_value());
}

// Every supported route has a zone-bound proposal shape; malformed ones are
// refused.
LOGOS_TEST(every_supported_route_has_a_zone_bound_proposal)
{
    using K = TransactionRequestKind;
    for (const auto& r : {proposal(K::PublicNativeTransfer, kPublic, kForeignPublic),
                          proposal(K::PublicToOwnedPrivateNativeTransfer, kPublic, kPrivate),
                          proposal(K::PrivateToOwnedPrivateNativeTransfer, kPrivate, kPrivate2),
                          proposal(K::PrivateToPublicNativeTransfer, kPrivate, kForeignPublic),
                          proposal(K::PublicToForeignPrivateNativeTransfer, kPublic, "", true),
                          proposal(K::PrivateToForeignPrivateNativeTransfer, kPrivate, "", true)})
        LOGOS_ASSERT_TRUE(isValidAppTransferProposal(r));

    auto bad = proposal(K::PublicToForeignPrivateNativeTransfer, kPublic, "", true);
    bad.destination_viewing_key_hex = validVpk().substr(2);   // truncated
    LOGOS_ASSERT_FALSE(isValidAppTransferProposal(bad));
    bad = proposal(K::PublicToForeignPrivateNativeTransfer, kPublic, "", true);
    bad.destination_viewing_key_hex = "010d00" + validVpk().substr(6);   // coefficient 3329
    LOGOS_ASSERT_FALSE(isValidAppTransferProposal(bad));
    bad = proposal(K::PrivateToPublicNativeTransfer, kPrivate, kForeignPublic);
    bad.app_zone_id.clear();   // never zone-less
    LOGOS_ASSERT_FALSE(isValidAppTransferProposal(bad));
    bad = proposal(K::PrivateToPublicNativeTransfer, kPrivate, kForeignPublic);
    bad.account_kind = AccountKind::Public;   // source kind is the route's
    LOGOS_ASSERT_FALSE(isValidAppTransferProposal(bad));
    bad = proposal(K::PrivateToOwnedPrivateNativeTransfer, kPrivate, kPrivate);
    LOGOS_ASSERT_FALSE(isValidAppTransferProposal(bad));
    bad = proposal(K::PublicToOwnedPrivateNativeTransfer, kPublic, kPrivate);
    bad.signing_source = SigningSource::Keycard;   // Keycard signs Public Send only
    LOGOS_ASSERT_FALSE(isValidAppTransferProposal(bad));
    bad = proposal(K::PrivateToForeignPublicNativeTransfer, kPrivate, kForeignPublic);
    LOGOS_ASSERT_FALSE(isValidAppTransferProposal(bad));   // a wallet kind only
}

// Least privilege per route: the sender's transaction-proposal grant; a
// private sender only with its private-account approval; an owned private
// recipient only when that exact account is approved for this app.
LOGOS_TEST(route_authority_is_least_privilege)
{
    using K = TransactionRequestKind;
    Fixture f;
    LOGOS_ASSERT_TRUE(f.authority(K::PublicNativeTransfer, kPublic, kForeignPublic) == nullptr);
    LOGOS_ASSERT_TRUE(f.authority(K::PublicToForeignPrivateNativeTransfer, kPublic, kNpk) == nullptr);
    // Private routes need the separate approval.
    LOGOS_ASSERT_TRUE(f.authority(K::PublicToOwnedPrivateNativeTransfer, kPublic, kPrivate) != nullptr);
    LOGOS_ASSERT_TRUE(f.authority(K::PrivateToPublicNativeTransfer, kPrivate, kForeignPublic) != nullptr);
    f.grantPrivate(kPrivate);
    LOGOS_ASSERT_TRUE(f.authority(K::PublicToOwnedPrivateNativeTransfer, kPublic, kPrivate) == nullptr);
    LOGOS_ASSERT_TRUE(f.authority(K::PrivateToPublicNativeTransfer, kPrivate, kForeignPublic) == nullptr);
    LOGOS_ASSERT_TRUE(f.authority(K::PrivateToForeignPrivateNativeTransfer, kPrivate, kNpk) == nullptr);
    // An owned private recipient the app was not approved for: refused.
    LOGOS_ASSERT_TRUE(f.authority(K::PrivateToOwnedPrivateNativeTransfer, kPrivate, kPrivate2) != nullptr);
    LOGOS_ASSERT_TRUE(f.authority(K::PublicToOwnedPrivateNativeTransfer, kPublic, kPrivate2) != nullptr);
    // Approval of the recipient for identity only is enough to name it, not
    // to send from it.
    f.grantPrivate(kPrivate2, {Capability::AccountIdentityRead, Capability::PrivateAccountAccess});
    LOGOS_ASSERT_TRUE(f.authority(K::PrivateToOwnedPrivateNativeTransfer, kPrivate, kPrivate2) == nullptr);
    LOGOS_ASSERT_TRUE(f.authority(K::PrivateToPublicNativeTransfer, kPrivate2, kForeignPublic) != nullptr);
    // The sender kind must match the route.
    LOGOS_ASSERT_TRUE(f.authority(K::PrivateToPublicNativeTransfer, kPublic, kForeignPublic) != nullptr);
    // A different app holds nothing.
    LOGOS_ASSERT_TRUE(appRouteAuthorityError(app("other"), f.provider.permissions(),
        K::PublicNativeTransfer, kPublic, kForeignPublic, kWallet, kZone) != nullptr);
    // Revocation (disconnect) closes every route.
    LOGOS_ASSERT_TRUE(f.provider.revokePermission(appKey(), kPrivate, kWallet, kZone));
    LOGOS_ASSERT_TRUE(f.authority(K::PrivateToForeignPrivateNativeTransfer, kPrivate, kNpk) != nullptr);
}

// Adoption: the exact proposal becomes a wallet Send of the route the
// wallet's inventory decides; links are mutual; re-adoption returns the same.
LOGOS_TEST(every_route_is_adopted_into_an_exact_wallet_send)
{
    using K = TransactionRequestKind;
    struct Case { TransactionRequest p; K wallet; };
    const Case cases[] = {
        {proposal(K::PublicNativeTransfer, kPublic, kForeignPublic), K::PublicNativeTransfer},
        {proposal(K::PublicToOwnedPrivateNativeTransfer, kPublic, kPrivate),
         K::PublicToOwnedPrivateNativeTransfer},
        {proposal(K::PrivateToOwnedPrivateNativeTransfer, kPrivate, kPrivate2),
         K::PrivateToOwnedPrivateNativeTransfer},
        {proposal(K::PrivateToPublicNativeTransfer, kPrivate, kPublic), K::PrivateToPublicNativeTransfer},
        {proposal(K::PrivateToPublicNativeTransfer, kPrivate, kForeignPublic),
         K::PrivateToForeignPublicNativeTransfer},
        {proposal(K::PublicToForeignPrivateNativeTransfer, kPublic, "", true),
         K::PublicToForeignPrivateNativeTransfer},
        {proposal(K::PrivateToForeignPrivateNativeTransfer, kPrivate, "", true),
         K::PrivateToForeignPrivateNativeTransfer},
    };
    for (const auto& c : cases) {
        Dir dir;
        TransactionState state;
        state.initialize(dir.path);
        const auto id = state.createAppTransfer(c.p);
        LOGOS_ASSERT_TRUE(id.has_value());
        // Identical pending proposal: reused.
        LOGOS_ASSERT_EQ(*state.createAppTransfer(c.p), *id);
        // A route the proposal is not: refused.
        LOGOS_ASSERT_FALSE(state.adoptProviderTransfer(*id, kWallet,
            c.wallet == K::PublicNativeTransfer ? K::PrivateToPublicNativeTransfer
                                                : K::PublicNativeTransfer).id.has_value());
        const auto adopted = state.adoptProviderTransfer(*id, kWallet, c.wallet);
        LOGOS_ASSERT_TRUE(adopted.id.has_value());
        const auto wallet = *state.find(*adopted.id);
        const auto source = *state.find(*id);
        LOGOS_ASSERT_TRUE(wallet.origin == TransactionOrigin::Wallet);
        LOGOS_ASSERT_TRUE(wallet.kind == c.wallet);
        LOGOS_ASSERT_EQ(wallet.source_request_id, *id);
        LOGOS_ASSERT_EQ(source.adopted_request_id, *adopted.id);
        LOGOS_ASSERT_TRUE(TransactionRequestStore::sameAdoptedTerms(source, wallet));
        LOGOS_ASSERT_TRUE(wallet.caller_key.empty() && wallet.module_name.empty());
        LOGOS_ASSERT_EQ(state.adoptProviderTransfer(*id, kWallet, c.wallet).id.value_or(0),
                        *adopted.id);
        // Another wallet never adopts it.
        LOGOS_ASSERT_FALSE(TransactionRequestStore::adoptionCandidate(source,
            "/wallets/two/storage.json", c.wallet).has_value());
        // The adopted Send is an ordinary wallet request for eligibility.
        LOGOS_ASSERT_TRUE(supportedExecutionRoute(wallet.kind));
        // The app itself can never execute (provider origin).
        LOGOS_ASSERT_FALSE(executionEligibilityError(source, TransactionOrigin::Provider, false) == nullptr);
        LOGOS_ASSERT_FALSE(executionEligibilityError(source, TransactionOrigin::Wallet, false) == nullptr);

        // Journal round trip keeps the links and the keys.
        TransactionState reopened;
        reopened.initialize(dir.path);
        const auto back = reopened.find(*adopted.id);
        LOGOS_ASSERT_TRUE(back.has_value());
        LOGOS_ASSERT_EQ(back->source_request_id, *id);
        LOGOS_ASSERT_EQ(back->destination_viewing_key_hex, c.p.destination_viewing_key_hex);
        LOGOS_ASSERT_EQ(reopened.find(*id)->adopted_request_id, *adopted.id);
    }
}

// The adopted Send's authority is checked again before execution, for every
// route, including the owned private recipient's approval.
LOGOS_TEST(adopted_authority_is_rechecked_before_execution_for_every_route)
{
    using K = TransactionRequestKind;
    Fixture f;
    f.grantPrivate(kPrivate);
    f.grantPrivate(kPrivate2, {Capability::AccountIdentityRead, Capability::PrivateAccountAccess});
    const auto shield = *f.state.createAppTransfer(
        proposal(K::PublicToOwnedPrivateNativeTransfer, kPublic, kPrivate2));
    const auto foreign = *f.state.createAppTransfer(
        proposal(K::PrivateToForeignPrivateNativeTransfer, kPrivate, "", true));
    const auto a = *f.state.adoptProviderTransfer(shield, kWallet,
        K::PublicToOwnedPrivateNativeTransfer).id;
    const auto b = *f.state.adoptProviderTransfer(foreign, kWallet,
        K::PrivateToForeignPrivateNativeTransfer).id;
    auto check = [&](std::uint64_t id, const std::string& zone = kZone) {
        const auto adopted = *f.state.find(id);
        return adoptedTransferAuthorityError(adopted, f.state.find(adopted.source_request_id),
            f.provider.permissions(), kWallet, zone);
    };
    LOGOS_ASSERT_TRUE(check(a) == nullptr);
    LOGOS_ASSERT_TRUE(check(b) == nullptr);
    LOGOS_ASSERT_EQ(std::string(check(a, kOtherZone)), std::string("app_context_changed"));
    // Revoke the recipient's private approval: the shielding Send is refused.
    LOGOS_ASSERT_TRUE(f.provider.revokePermission(appKey(), kPrivate2, kWallet, kZone));
    LOGOS_ASSERT_EQ(std::string(check(a)), std::string("app_authority_revoked"));
    LOGOS_ASSERT_TRUE(check(b) == nullptr);
    // Revoke the private sender: the foreign send is refused.
    LOGOS_ASSERT_TRUE(f.provider.revokePermission(appKey(), kPrivate, kWallet, kZone));
    LOGOS_ASSERT_EQ(std::string(check(b)), std::string("app_authority_revoked"));
}

// An equivalent unresolved wallet transfer blocks adoption; an unknown
// outcome is never resent; a rejected (canceled) one does not block.
LOGOS_TEST(adoption_respects_equivalent_unresolved_and_unknown_outcomes)
{
    using K = TransactionRequestKind;
    Dir dir;
    TransactionState state;
    state.initialize(dir.path);
    const auto first = *state.createAppTransfer(
        proposal(K::PublicToForeignPrivateNativeTransfer, kPublic, "", true));
    const auto sent = *state.adoptProviderTransfer(first, kWallet,
        K::PublicToForeignPrivateNativeTransfer).id;
    LOGOS_ASSERT_TRUE(state.beginExecution(sent));
    LOGOS_ASSERT_TRUE(state.markIndeterminate(sent, "no_response"));
    LOGOS_ASSERT_FALSE(state.beginExecution(sent));
    // The same terms from the app again: a new proposal, never adopted while
    // the first is unknown.
    auto again = proposal(K::PublicToForeignPrivateNativeTransfer, kPublic, "", true);
    const auto second = *state.createAppTransfer(again);
    LOGOS_ASSERT_TRUE(second != first);
    const auto blocked = state.adoptProviderTransfer(second, kWallet,
        K::PublicToForeignPrivateNativeTransfer);
    LOGOS_ASSERT_FALSE(blocked.id.has_value());
    LOGOS_ASSERT_EQ(std::string(blocked.code), std::string("equivalent_transfer_unresolved"));

    // Canceled (Rejected): resolved, an identical proposal is adoptable.
    Dir dir2;
    TransactionState other;
    other.initialize(dir2.path);
    const auto p1 = *other.createAppTransfer(proposal(K::PrivateToPublicNativeTransfer, kPrivate,
                                                      kForeignPublic));
    const auto w1 = *other.adoptProviderTransfer(p1, kWallet,
        K::PrivateToForeignPublicNativeTransfer).id;
    LOGOS_ASSERT_TRUE(other.reject(w1));
    LOGOS_ASSERT_TRUE(other.find(p1)->status == TransactionRequestStatus::Rejected);
    const auto p2 = *other.createAppTransfer(proposal(K::PrivateToPublicNativeTransfer, kPrivate,
                                                      kForeignPublic));
    LOGOS_ASSERT_TRUE(other.adoptProviderTransfer(p2, kWallet,
        K::PrivateToForeignPublicNativeTransfer).id.has_value());
}

// The wallet's own Send never reuses (and so never inherits the app checks
// of) a pending request adopted from an app with the same terms.
LOGOS_TEST(wallet_sends_never_reuse_an_app_adopted_request)
{
    using K = TransactionRequestKind;
    Dir dir;
    TransactionState state;
    state.initialize(dir.path);
    const auto p = *state.createAppTransfer(
        proposal(K::PublicToOwnedPrivateNativeTransfer, kPublic, kPrivate));
    const auto adopted = *state.adoptProviderTransfer(p, kWallet,
        K::PublicToOwnedPrivateNativeTransfer).id;
    const auto own = state.createWalletShieldingTransfer(kPublic, kPrivate, kAmount, kWallet);
    LOGOS_ASSERT_TRUE(own.has_value());
    LOGOS_ASSERT_TRUE(*own != adopted);
    LOGOS_ASSERT_EQ(state.find(*own)->source_request_id, std::uint64_t(0));
    // And the same for a foreign private send.
    const auto f = *state.createAppTransfer(
        proposal(K::PublicToForeignPrivateNativeTransfer, kPublic, "", true));
    const auto fa = *state.adoptProviderTransfer(f, kWallet,
        K::PublicToForeignPrivateNativeTransfer).id;
    const auto fown = state.createWalletForeignTransfer(K::PublicToForeignPrivateNativeTransfer,
        kPublic, "", makePrivateRecipientKeys(kNpk, validVpk()), kAmount, kWallet);
    LOGOS_ASSERT_TRUE(fown.has_value() && *fown != fa);
}

// Journals from before CK4: zone-less private proposals restore but can
// never be adopted; app proposals of the foreign kinds restore with keys.
LOGOS_TEST(legacy_zone_less_private_proposals_restore_but_are_never_adopted)
{
    Dir dir;
    {
        TransactionState state;
        state.initialize(dir.path);
        LOGOS_ASSERT_TRUE(state.createPrivateToPublicTransfer(appKey(), "shop", "", kPrivate,
            kForeignPublic, kAmount, SigningSource::Software, kWallet).has_value());
        LOGOS_ASSERT_TRUE(state.createAppTransfer(proposal(
            TransactionRequestKind::PrivateToForeignPrivateNativeTransfer, kPrivate, "", true))
            .has_value());
    }
    TransactionState reopened;
    reopened.initialize(dir.path);
    LOGOS_ASSERT_TRUE(reopened.ready());
    std::uint64_t legacy = 0, foreign = 0;
    for (const auto& r : reopened.all()) {
        if (r.kind == TransactionRequestKind::PrivateToPublicNativeTransfer) legacy = r.id;
        if (r.kind == TransactionRequestKind::PrivateToForeignPrivateNativeTransfer) foreign = r.id;
    }
    LOGOS_ASSERT_TRUE(legacy != 0 && foreign != 0);
    LOGOS_ASSERT_EQ(reopened.find(foreign)->destination_viewing_key_hex, validVpk());
    LOGOS_ASSERT_FALSE(reopened.adoptProviderTransfer(legacy, kWallet,
        TransactionRequestKind::PrivateToForeignPublicNativeTransfer).id.has_value());
}

// Module wiring (source-bound): one implementation for the app routes, keys
// parsed first, generic adoption with the wallet's own route decision, and
// the execution guard accepts every wallet shielding route (fixes CK2's
// public -> foreign private refusal at execution).
LOGOS_TEST(module_routes_every_app_proposal_through_review)
{
    const auto foreign = functionBody("std::string FieldWalletModule::provider_propose_foreign_private_transfer(");
    LOGOS_ASSERT_TRUE(foreign.find("parsePrivateRecipientKeys(") < foreign.find("proposeAppTransfer("));
    const auto propose = functionBody("std::string FieldWalletModule::proposeAppTransfer(");
    for (const std::string step : {"transfer_zone_mismatch", "appRouteAuthorityError(",
                                   "createAppTransfer(", "SigningSource::Software"})
        LOGOS_ASSERT_TRUE(propose.find(step) != std::string::npos);
    LOGOS_ASSERT_TRUE(propose.find("transfer_") == propose.find("transfer_zone_mismatch"));
    for (const std::string name : {"provider_propose_private_to_public_transfer",
                                   "provider_propose_public_to_private_transfer",
                                   "provider_propose_private_to_private_transfer"})
        LOGOS_ASSERT_TRUE(functionBody("std::string FieldWalletModule::" + name + "(")
                              .find("proposeAppTransfer(") != std::string::npos);
    const auto adopt = functionBody("std::string FieldWalletModule::approval_adopt_provider_transfer(");
    for (const std::string step : {"isTrustedApprovalCaller(", "request_terms_mismatch",
                                   "appRouteAuthorityError(", "loadOwnedAccounts(",
                                   "PrivateToForeignPublicNativeTransfer", "supportedExecutionRoute(",
                                   "privateStateSynced()", "deshieldingRecipientAdmitted(",
                                   "adoptProviderTransfer(request_id, scope, wallet_kind)"})
        LOGOS_ASSERT_TRUE(adopt.find(step) != std::string::npos);
    LOGOS_ASSERT_TRUE(kModuleSource.find("!field::isWalletShieldingRoute(*request) &&") !=
                      std::string::npos);
    // Private balances only from synchronized private state.
    const auto balance = functionBody("std::string FieldWalletModule::provider_get_balance(");
    LOGOS_ASSERT_TRUE(balance.find("private_sync_stale") < balance.find("lez_core.get_balance("));
    // Private access is approved for a private account, never by replacing
    // the public connection.
    const auto approve = functionBody("std::string FieldWalletModule::approval_approve_connection(");
    LOGOS_ASSERT_TRUE(approve.find("addPrivateAccess(") != std::string::npos);
    LOGOS_ASSERT_TRUE(approve.find("account_not_private_owned") != std::string::npos);
}

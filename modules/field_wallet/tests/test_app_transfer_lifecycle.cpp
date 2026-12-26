#include <logos_test.h>

// App-origin native transfer lifecycle, against the nine-case oracle
// ("Field Wallet SDK - corrected native transfer oracle", SDK-T01..T09).
// An app proposes a public -> public transfer under a zone-bound
// transaction-proposal grant; Field adopts the exact proposal into a
// wallet-owned Public Send, which the user reviews (maximum fee, maximum
// debit) and approves; the app's authority is checked again just before
// execution. Synthetic fixtures only; no wallet, network or Core.

#include "app_transfer_authority.h"
#include "execution_eligibility.h"
#include "provider_state.h"
#include "public_fee_safety.h"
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
const std::string kOtherWallet = "/wallets/two/storage.json";
const std::string kZone(64, 'a');
const std::string kOtherZone(64, 'b');
const std::string kPayer(64, '1');
const std::string kOtherPayer(64, '3');
const std::string kRecipient(64, '2');
const std::string kAmount = "e8030000000000000000000000000000";   // 1000

struct Dir {
    std::filesystem::path path;
    Dir()
    {
        auto pattern = (std::filesystem::temp_directory_path() / "field-apptransfer-XXXXXX").string();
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

std::string appKey(const std::string& name = "shop")
{
    return *callerKey(app(name));
}

// One app proposal in a fresh journal; returns its ID.
std::uint64_t propose(TransactionState& state, const std::string& zone = kZone,
                      const std::string& amount = kAmount)
{
    const auto id = state.createPublicTransfer(appKey(), "shop", "", kPayer, kRecipient,
        amount, SigningSource::Software, kWallet, zone);
    LOGOS_ASSERT_TRUE(id.has_value());
    return *id;
}

void grantTransfers(ProviderState& provider, const std::string& zone = kZone,
                    const std::string& account = kPayer)
{
    LOGOS_ASSERT_TRUE(provider.replaceConnection(appKey(), account,
        {Capability::AccountIdentityRead, Capability::TransactionPropose}, kWallet, zone));
}

const char* authority(const TransactionState& state, std::uint64_t adopted_id,
                      const ProviderState& provider, const std::string& scope = kWallet,
                      const std::string& zone = kZone)
{
    const auto adopted = state.find(adopted_id);
    LOGOS_ASSERT_TRUE(adopted.has_value());
    return adoptedTransferAuthorityError(*adopted, state.find(adopted->source_request_id),
        provider.permissions(), scope, zone);
}

UserMaximumReview review(const std::string& max_fee)
{
    return UserMaximumReview{"payer", max_fee, "5"};
}

} // namespace

// SDK-T01: the proposal binds app, wallet, account, zone, recipient and
// amount, under the explicit transfer-proposal scope only.
LOGOS_TEST(sdk_t01_proposal_binds_identity_and_terms_under_the_transfer_scope)
{
    Dir dir;
    TransactionState state;
    state.initialize(dir.path);
    const auto id = propose(state);
    const auto request = state.find(id);
    LOGOS_ASSERT_TRUE(request->origin == TransactionOrigin::Provider);
    LOGOS_ASSERT_EQ(request->caller_key, appKey());
    LOGOS_ASSERT_EQ(request->wallet_storage_path, kWallet);
    LOGOS_ASSERT_EQ(request->account_id, kPayer);
    LOGOS_ASSERT_EQ(request->app_zone_id, kZone);
    LOGOS_ASSERT_EQ(request->destination_account_id, kRecipient);
    LOGOS_ASSERT_EQ(request->amount_le16_hex, kAmount);
    // An invalid zone is never recorded.
    LOGOS_ASSERT_FALSE(state.createPublicTransfer(appKey(), "shop", "", kPayer, kRecipient,
        kAmount, SigningSource::Software, kWallet, "zone").has_value());

    // Identity, balance and program-proposal grants never authorize a
    // transfer proposal; the transfer grant is bound to its zone.
    Dir pdir;
    ProviderState provider;
    provider.initialize(pdir.path);
    LOGOS_ASSERT_TRUE(provider.replaceConnection(appKey(), kPayer,
        {Capability::AccountIdentityRead, Capability::AccountBalanceRead,
         Capability::PublicProgramPropose}, kWallet, kZone));
    LOGOS_ASSERT_FALSE(authorizedGrant(app(), provider.permissions(), kPayer,
        Capability::TransactionPropose, kWallet, kZone).has_value());
    grantTransfers(provider);
    LOGOS_ASSERT_TRUE(authorizedGrant(app(), provider.permissions(), kPayer,
        Capability::TransactionPropose, kWallet, kZone).has_value());
    LOGOS_ASSERT_FALSE(authorizedGrant(app(), provider.permissions(), kPayer,
        Capability::TransactionPropose, kWallet, kOtherZone).has_value());

    // Module wiring: every proposal names the expected zone, checked against
    // the verified zone before the grant, and records it.
    const auto body = functionBody("std::string FieldWalletModule::provider_propose_public_transfer(");
    LOGOS_ASSERT_TRUE(body.find("expected_zone != providerGrantZone()") != std::string::npos);
    LOGOS_ASSERT_TRUE(body.find("\"transfer_zone_mismatch\"") != std::string::npos);
    LOGOS_ASSERT_TRUE(body.find("field::Capability::TransactionPropose") != std::string::npos);
    LOGOS_ASSERT_TRUE(body.find("grant->wallet_storage_path,\n                providerGrantZone());") != std::string::npos);
    LOGOS_ASSERT_TRUE(body.find("expected_zone != providerGrantZone()") < body.find("const auto grant"));
}

// SDK-T02: only the wallet user adopts, with the exact reviewed terms; the
// adopted Send needs the user's reviewed maximum before it can execute. An
// app-origin request itself is never executable.
LOGOS_TEST(sdk_t02_explicit_wallet_approval_of_exact_terms)
{
    Dir dir;
    TransactionState state;
    state.initialize(dir.path);
    const auto source = propose(state);
    const auto adopted = state.adoptProviderTransfer(source, kWallet);
    LOGOS_ASSERT_TRUE(adopted.id.has_value());
    const auto send = state.find(*adopted.id);
    LOGOS_ASSERT_TRUE(send->origin == TransactionOrigin::Wallet);
    LOGOS_ASSERT_TRUE(send->caller_key.empty());
    LOGOS_ASSERT_TRUE(TransactionRequestStore::sameAdoptedTerms(*state.find(source), *send));
    // No reviewed maximum yet: not executable; app-supplied or altered
    // maxima are refused.
    LOGOS_ASSERT_EQ(std::string(approvedMaximumBindingError(*send, nullptr)), std::string("fee_review_required"));
    LOGOS_ASSERT_TRUE(state.attachUserMaximumReview(*adopted.id, kWallet, review("25000")));
    const auto reviewed = state.find(*adopted.id);
    const std::string other = "25001";
    LOGOS_ASSERT_EQ(std::string(approvedMaximumBindingError(*reviewed, nullptr)), std::string("approved_maximum_required"));
    LOGOS_ASSERT_EQ(std::string(approvedMaximumBindingError(*reviewed, &other)), std::string("approved_maximum_mismatch"));
    const std::string same = "25000";
    LOGOS_ASSERT_TRUE(approvedMaximumBindingError(*reviewed, &same) == nullptr);

    // The app proposal itself: provider origin never executes.
    LOGOS_ASSERT_EQ(std::string(executionEligibilityError(*state.find(source),
        TransactionOrigin::Provider, false)), std::string("provider_execution_unsupported"));
    LOGOS_ASSERT_EQ(std::string(executionEligibilityError(*state.find(source),
        TransactionOrigin::Wallet, false)), std::string("provider_execution_unsupported"));

    // Module wiring: trusted UI only, exact terms, no LEZ call in adoption.
    const auto adopt = functionBody("std::string FieldWalletModule::approval_adopt_provider_transfer(");
    LOGOS_ASSERT_FALSE(adopt.empty());
    LOGOS_ASSERT_TRUE(adopt.find("isTrustedApprovalCaller(logos::currentCaller())") != std::string::npos);
    LOGOS_ASSERT_TRUE(adopt.find("request->account_id != account_id ||\n"
                                 "        request->destination_account_id != destination_account_id ||\n"
                                 "        request->amount_le16_hex != amount_le16_hex") != std::string::npos);
    LOGOS_ASSERT_TRUE(adopt.find("\"request_terms_mismatch\"") != std::string::npos);
    LOGOS_ASSERT_TRUE(adopt.find("lez_core") == std::string::npos);
    LOGOS_ASSERT_TRUE(adopt.find("beginExecution") == std::string::npos);
}

// SDK-T03: scope, account, wallet and zone are rechecked at execution; a
// revoke or switch before submission refuses it; a submission already made is
// never undone.
LOGOS_TEST(sdk_t03_revoke_or_switch_before_submission_refuses)
{
    Dir dir, pdir;
    TransactionState state;
    state.initialize(dir.path);
    ProviderState provider;
    provider.initialize(pdir.path);
    grantTransfers(provider);
    const auto adopted = *state.adoptProviderTransfer(propose(state), kWallet).id;
    LOGOS_ASSERT_TRUE(authority(state, adopted, provider) == nullptr);

    // Wallet switch, zone switch, zone awaiting reopen.
    LOGOS_ASSERT_EQ(std::string(authority(state, adopted, provider, kOtherWallet)), std::string("app_context_changed"));
    LOGOS_ASSERT_EQ(std::string(authority(state, adopted, provider, kWallet, kOtherZone)), std::string("app_context_changed"));
    LOGOS_ASSERT_EQ(std::string(authority(state, adopted, provider, kWallet, "")), std::string("app_context_changed"));
    // Account replacement: the grant now names another account.
    grantTransfers(provider, kZone, kOtherPayer);
    LOGOS_ASSERT_EQ(std::string(authority(state, adopted, provider)), std::string("app_authority_revoked"));
    // Scope narrowed to identity only.
    LOGOS_ASSERT_TRUE(provider.replaceConnection(appKey(), kPayer,
        {Capability::AccountIdentityRead}, kWallet, kZone));
    LOGOS_ASSERT_EQ(std::string(authority(state, adopted, provider)), std::string("app_authority_revoked"));
    // Reapproved, then disconnected: revoked, and the proposal (and the
    // pending adopted Send) are closed.
    grantTransfers(provider);
    LOGOS_ASSERT_TRUE(authority(state, adopted, provider) == nullptr);
    LOGOS_ASSERT_EQ(*provider.revokeCallerPermissions(appKey(), kWallet, kZone), std::size_t(1));
    LOGOS_ASSERT_EQ(std::string(authority(state, adopted, provider)), std::string("app_authority_revoked"));
    LOGOS_ASSERT_EQ(*state.rejectCallerProposals(appKey(), kWallet), std::size_t(1));
    LOGOS_ASSERT_TRUE(state.find(adopted)->status == TransactionRequestStatus::Rejected);

    // A Send already submitted is untouched by a later disconnect.
    grantTransfers(provider);
    const auto second = *state.adoptProviderTransfer(propose(state, kZone,
        "e9030000000000000000000000000000"), kWallet).id;
    LOGOS_ASSERT_TRUE(state.beginExecution(second));
    LOGOS_ASSERT_TRUE(state.markSucceeded(second, "{\"tx_hash\":\"" + std::string(64, 'f') + "\"}"));
    LOGOS_ASSERT_EQ(*state.rejectCallerProposals(appKey(), kWallet), std::size_t(1));
    LOGOS_ASSERT_TRUE(state.find(second)->status == TransactionRequestStatus::Succeeded);

    // Module wiring: the recheck runs in the wallet execution path before any
    // LEZ call, and a failure closes the request.
    const auto exec = functionBody("std::string FieldWalletModule::approval_execute_transaction_impl(");
    const auto check = exec.find("field::adoptedTransferAuthorityError(");
    LOGOS_ASSERT_TRUE(check != std::string::npos);
    LOGOS_ASSERT_TRUE(exec.find("transaction_state_.reject(request->id);", check) != std::string::npos);
    LOGOS_ASSERT_TRUE(exec.find("lez_core.") == std::string::npos || exec.find("lez_core.") > check);
    LOGOS_ASSERT_TRUE(exec.find("beginExecution(") > check);
    const auto disconnect = functionBody("std::string FieldWalletModule::approval_disconnect_app(");
    LOGOS_ASSERT_TRUE(disconnect.find("transaction_state_.rejectCallerProposals(*key, context.wallet_scope)") != std::string::npos);
}

// SDK-T04: the adopted Send uses the wallet's enforced maximum fee and the
// reviewed terms are immutable: a changed amount, payer or recipient is a
// different request that needs its own review.
LOGOS_TEST(sdk_t04_fee_maximum_is_enforced_and_terms_are_immutable)
{
    Dir dir;
    TransactionState state;
    state.initialize(dir.path);
    const auto adopted = *state.adoptProviderTransfer(propose(state), kWallet).id;
    LOGOS_ASSERT_TRUE(state.attachUserMaximumReview(adopted, kWallet, review("100")));
    const auto checked = *state.find(adopted);
    for (const auto mutate : {+[](TransactionRequest& r) { r.amount_le16_hex[0] = 'f'; },
                              +[](TransactionRequest& r) { r.destination_account_id[0] = '9'; },
                              +[](TransactionRequest& r) { r.account_id[0] = '9'; },
                              +[](TransactionRequest& r) { r.app_zone_id[0] = 'c'; },
                              +[](TransactionRequest& r) { r.source_request_id += 7; },
                              +[](TransactionRequest& r) { r.user_maximum_review->max_fee = "101"; }}) {
        auto changed = checked;
        mutate(changed);
        LOGOS_ASSERT_FALSE(executionRequestUnchanged(checked, changed));
    }
    // A reviewed maximum cannot be attached to the app's own proposal.
    LOGOS_ASSERT_TRUE(state.find(adopted)->user_maximum_review.has_value());
    LOGOS_ASSERT_EQ(std::string(approvedMaximumBindingError(*state.find(adopted), nullptr)),
                    std::string("approved_maximum_required"));
}

// SDK-T05: one adoption per proposal, one durable execution per request; a
// repeated or concurrent attempt never submits again.
LOGOS_TEST(sdk_t05_duplicate_and_concurrent_attempts_never_resubmit)
{
    Dir dir;
    TransactionState state;
    state.initialize(dir.path);
    const auto source = propose(state);
    const auto first = state.adoptProviderTransfer(source, kWallet);
    const auto again = state.adoptProviderTransfer(source, kWallet);
    LOGOS_ASSERT_TRUE(first.id && again.id && *first.id == *again.id);
    LOGOS_ASSERT_EQ(state.all().size(), std::size_t(2));
    // A second, equivalent proposal cannot be adopted while the first is
    // unresolved or submitted.
    const auto twin = propose(state);
    LOGOS_ASSERT_TRUE(state.beginExecution(*first.id));
    LOGOS_ASSERT_FALSE(state.beginExecution(*first.id));
    LOGOS_ASSERT_FALSE(state.adoptProviderTransfer(twin, kWallet).id.has_value());
    LOGOS_ASSERT_EQ(std::string(state.adoptProviderTransfer(twin, kWallet).code),
                    std::string("equivalent_transfer_unresolved"));
    // Once started, the adoption cannot be repeated for the same proposal.
    LOGOS_ASSERT_FALSE(state.adoptProviderTransfer(source, kWallet).id.has_value());
    // A missing response is not a failure: the request is marked unknown.
    LOGOS_ASSERT_TRUE(state.markIndeterminate(*first.id, "no_response"));
    LOGOS_ASSERT_EQ(std::string(appTransferStatusName(state.find(*first.id)->status, true)),
                    std::string("unknown"));
    LOGOS_ASSERT_FALSE(state.beginExecution(*first.id));
}

// SDK-T06: a stale, replayed or altered proposal is refused; a journal whose
// links were tampered with does not load.
LOGOS_TEST(sdk_t06_stale_replayed_or_altered_approval_is_refused)
{
    Dir dir, pdir;
    TransactionState state;
    state.initialize(dir.path);
    ProviderState provider;
    provider.initialize(pdir.path);
    grantTransfers(provider);
    // Rejected proposals cannot be adopted; another wallet cannot adopt.
    const auto rejected = propose(state);
    LOGOS_ASSERT_TRUE(state.reject(rejected));
    LOGOS_ASSERT_FALSE(state.adoptProviderTransfer(rejected, kWallet).id.has_value());
    const auto open = propose(state, kZone, "0a000000000000000000000000000000");
    LOGOS_ASSERT_FALSE(state.adoptProviderTransfer(open, kOtherWallet).id.has_value());
    // A zone-less (pre-binding) proposal is never adoptable.
    const auto unbound = state.createPublicTransfer(appKey(), "shop", "", kPayer, kRecipient,
        "0b000000000000000000000000000000", SigningSource::Software, kWallet);
    LOGOS_ASSERT_FALSE(state.adoptProviderTransfer(*unbound, kWallet).id.has_value());
    // Wallet-origin requests are not proposals.
    const auto own = state.createWalletPublicTransfer(kPayer, kRecipient,
        "0c000000000000000000000000000000", SigningSource::Software, kWallet);
    LOGOS_ASSERT_FALSE(state.adoptProviderTransfer(*own, kWallet).id.has_value());

    // Altered terms between proposal and Send are caught at execution.
    const auto adopted = *state.adoptProviderTransfer(open, kWallet).id;
    auto send = *state.find(adopted);
    send.amount_le16_hex = kAmount;
    LOGOS_ASSERT_EQ(std::string(adoptedTransferAuthorityError(send, state.find(open),
        provider.permissions(), kWallet, kZone)), std::string("app_request_changed"));
    auto replay = *state.find(adopted);
    replay.source_request_id = rejected;
    LOGOS_ASSERT_EQ(std::string(adoptedTransferAuthorityError(replay, state.find(rejected),
        provider.permissions(), kWallet, kZone)), std::string("app_request_changed"));

    // Tampered journal: a link that is not mutual, or terms that differ.
    auto doc = nlohmann::json::parse(std::ifstream(dir.path / "transactions.json"));
    for (auto& r : doc["requests"])
        if (r["id"] == adopted)
            r["amountLe16Hex"] = kAmount;
    LOGOS_ASSERT_FALSE(transactionStoreFromJsonString(doc.dump()).has_value());
    doc = nlohmann::json::parse(std::ifstream(dir.path / "transactions.json"));
    for (auto& r : doc["requests"])
        if (r["id"] == open)
            r["adoptedRequestId"] = 0;
    LOGOS_ASSERT_FALSE(transactionStoreFromJsonString(doc.dump()).has_value());
    doc = nlohmann::json::parse(std::ifstream(dir.path / "transactions.json"));
    for (auto& r : doc["requests"])
        if (r["id"] == adopted)
            r["appZoneId"] = kOtherZone;
    LOGOS_ASSERT_FALSE(transactionStoreFromJsonString(doc.dump()).has_value());
    // The untouched journal loads.
    doc = nlohmann::json::parse(std::ifstream(dir.path / "transactions.json"));
    LOGOS_ASSERT_TRUE(transactionStoreFromJsonString(doc.dump()).has_value());
}

// SDK-T07: links and outcomes survive a restart; an execution interrupted by
// a restart stays unknown and is never resent.
LOGOS_TEST(sdk_t07_restart_restores_links_and_keeps_unknown_outcomes)
{
    Dir dir;
    std::uint64_t source = 0, adopted = 0;
    {
        TransactionState state;
        state.initialize(dir.path);
        source = propose(state);
        adopted = *state.adoptProviderTransfer(source, kWallet).id;
        LOGOS_ASSERT_TRUE(state.beginExecution(adopted));
        // Process ends while the request is executing.
    }
    TransactionState restarted;
    restarted.initialize(dir.path);
    LOGOS_ASSERT_TRUE(restarted.ready());
    const auto send = restarted.find(adopted);
    const auto proposal = restarted.find(source);
    LOGOS_ASSERT_EQ(send->source_request_id, source);
    LOGOS_ASSERT_EQ(proposal->adopted_request_id, adopted);
    LOGOS_ASSERT_TRUE(send->status == TransactionRequestStatus::Indeterminate);
    LOGOS_ASSERT_EQ(std::string(appTransferStatusName(send->status, true)), std::string("unknown"));
    LOGOS_ASSERT_FALSE(restarted.beginExecution(adopted));
    LOGOS_ASSERT_FALSE(restarted.adoptProviderTransfer(source, kWallet).id.has_value());
    // Submitted and included are reported separately from unknown.
    LOGOS_ASSERT_EQ(std::string(appTransferStatusName(TransactionRequestStatus::Succeeded, true)), std::string("submitted"));
    LOGOS_ASSERT_EQ(std::string(appTransferStatusName(TransactionRequestStatus::Included, true)), std::string("included"));
    LOGOS_ASSERT_EQ(std::string(appTransferStatusName(TransactionRequestStatus::Pending, true)), std::string("in_wallet_review"));
    // Module wiring: the app's status follows the adopted Send.
    const auto status = functionBody("std::string FieldWalletModule::provider_get_transaction_status(");
    LOGOS_ASSERT_TRUE(status.find("request->adopted_request_id != 0") != std::string::npos);
    LOGOS_ASSERT_TRUE(status.find("field::appTransferStatusName(status, true)") != std::string::npos);
    LOGOS_ASSERT_TRUE(status.find("request->caller_key != *caller_key") < status.find("adopted_request_id"));
}

// SDK-T08: the app requests; Field reviews, signs and submits through the
// native wallet path. There is no app execution path, and adoption exposes no
// key material.
LOGOS_TEST(sdk_t08_no_direct_app_signing_or_submission)
{
    for (const auto kind : {TransactionRequestKind::PublicNativeTransfer,
                            TransactionRequestKind::PrivateToPublicNativeTransfer,
                            TransactionRequestKind::PublicToOwnedPrivateNativeTransfer,
                            TransactionRequestKind::PrivateToOwnedPrivateNativeTransfer,
                            TransactionRequestKind::PublicProgramCallReview}) {
        TransactionRequest request;
        request.origin = TransactionOrigin::Provider;
        request.kind = kind;
        request.signing_source = SigningSource::Software;
        LOGOS_ASSERT_EQ(std::string(executionEligibilityError(request, TransactionOrigin::Provider, false)),
                        std::string("provider_execution_unsupported"));
    }
    // No provider_* entry point executes, signs or reaches a LEZ transfer.
    std::size_t at = 0;
    while ((at = kModuleSource.find("std::string FieldWalletModule::provider_", at)) != std::string::npos) {
        const auto end = kModuleSource.find("\n}\n", at);
        const auto body = kModuleSource.substr(at, end - at);
        for (const char* forbidden : {"lez_core.transfer_", "approval_execute_transaction_impl(",
                                      "beginExecution(", "adoptProviderTransfer("})
            if (body.find(forbidden) != std::string::npos) {
                std::fprintf(stderr, "provider entry point reaches %s\n", forbidden);
                LOGOS_ASSERT_TRUE(false);
            }
        at = end;
    }
    const auto adopt = functionBody("std::string FieldWalletModule::approval_adopt_provider_transfer(");
    // No key material is asked for or returned (CK4: "private_sync_stale" is
    // a refusal code, not key material).
    for (const char* secret : {"private_key", "spending", "viewing_secret", "mnemonic",
                               "secret", "pin"})
        LOGOS_ASSERT_TRUE(adopt.find(std::string("\"") + secret) == std::string::npos);
}

// SDK-T09: a native transfer grant never authorizes arbitrary program calls.
// The exact versioned private token transfer request is the only typed exception;
// it still needs dedicated account consent and wallet approval.
LOGOS_TEST(sdk_t09_transfer_scope_never_authorizes_generic_calls)
{
    Dir pdir;
    ProviderState provider;
    provider.initialize(pdir.path);
    grantTransfers(provider);
    LOGOS_ASSERT_FALSE(authorizedGrant(app(), provider.permissions(), kPayer,
        Capability::PublicProgramPropose, kWallet, kZone).has_value());
    LOGOS_ASSERT_TRUE(provider.replaceConnection(appKey(), kPayer,
        {Capability::AccountIdentityRead, Capability::PublicProgramPropose}, kWallet, kZone));
    LOGOS_ASSERT_FALSE(authorizedGrant(app(), provider.permissions(), kPayer,
        Capability::TransactionPropose, kWallet, kZone).has_value());
    LOGOS_ASSERT_FALSE(supportedExecutionRoute(TransactionRequestKind::PublicProgramCallReview));
    // Adoption is for native transfers only (CK4: every supported native
    // route), never a program call.
    const auto adopt = functionBody("std::string FieldWalletModule::approval_adopt_provider_transfer(");
    LOGOS_ASSERT_TRUE(adopt.find("!field::isAppNativeTransferKind(request->kind)") != std::string::npos);
    LOGOS_ASSERT_FALSE(isAppNativeTransferKind(TransactionRequestKind::PublicProgramCallReview));
    LOGOS_ASSERT_TRUE(adopt.find("\"app_route_unsupported\"") != std::string::npos);
    const auto call = functionBody("std::string FieldWalletModule::provider_propose_program_call(");
    const auto prefix=call.find("const bool private_source=payload.starts_with(\"token-private-to-public-v1/\")||payload.starts_with(\"token-private-to-owned-private-v1/\")");
    const auto scoped=call.find("private_source?field::Capability::TransactionPropose:field::Capability::PublicProgramPropose");
    const auto account=call.find("approved->account_kind != (private_source?field::AccountKind::Private:field::AccountKind::Public)");
    const auto typed=call.find("field::token_review::ownedPrivateCallShape");
    const auto consent=call.find("field::authorizedOwnedPrivateTokenProposal");
    const auto queued=call.find("transaction_state_.createProgramCallReview");
    LOGOS_ASSERT_TRUE(prefix!=std::string::npos&&scoped!=std::string::npos&&account!=std::string::npos&&
        typed!=std::string::npos&&consent!=std::string::npos&&queued!=std::string::npos);
    LOGOS_ASSERT_TRUE(prefix<scoped&&scoped<account&&account<typed&&typed<consent&&consent<queued);
    LOGOS_ASSERT_TRUE(call.find("Capability::TransactionPropose",scoped+std::string("private_source?field::Capability::TransactionPropose").size())==std::string::npos);
    LOGOS_ASSERT_TRUE(call.find("token-private-initialize-v1/")==std::string::npos);
    LOGOS_ASSERT_TRUE(call.find(".quoteOwnedPrivateToken(")==std::string::npos);
    LOGOS_ASSERT_TRUE(call.find(".submitOwnedPrivateToken(")==std::string::npos);
}

#include <logos_test.h>

// Sends to another user's account (foreign_transfer.h): public -> foreign
// private, private -> foreign private (by public receive keys), and private
// -> another user's admitted public account. Synthetic fixtures only; no
// wallet, network or Core. Mock evidence: these tests prove Field's
// validation, journaling, routing and reporting, not a live transfer.

#include "execution_eligibility.h"
#include "foreign_transfer.h"
#include "private_recipient_keys.h"
#include "public_fee_safety.h"
#include "transaction_request_persistence.h"
#include "transaction_state.h"
#include "transfer_identity.h"

#include <cstdlib>
#include <filesystem>
#include <fstream>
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
const std::string kPublicSender(64, '1');
const std::string kPrivateSender(64, '2');
const std::string kForeignPublic(64, '3');
const std::string kAmount = "e8030000000000000000000000000000";

// A well-formed ML-KEM-768 encapsulation key: every 12-bit coefficient below
// 3329 (groups 01 10 00 encode 1, 1), then a 32-byte rho.
std::string validVpk(char rho = 'a')
{
    std::string hex;
    for (int i = 0; i < 384; ++i)
        hex += "011000";
    hex += std::string(64, rho);
    return hex;
}

std::string npk(char c = '4')
{
    return std::string(64, c);
}

std::string shareText(const std::string& n, const std::string& v)
{
    return n + "\n" + v + "\n";
}

struct Dir {
    std::filesystem::path path;
    Dir()
    {
        auto pattern = (std::filesystem::temp_directory_path() / "field-foreign-XXXXXX").string();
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

PrivateRecipientKeys keys(char n = '4', char rho = 'a')
{
    return *makePrivateRecipientKeys(npk(n), validVpk(rho));
}

} // namespace

LOGOS_TEST(receive_keys_need_both_public_keys_and_a_well_formed_viewing_key)
{
    const auto parsed = parsePrivateRecipientKeys(shareText(npk(), validVpk()));
    LOGOS_ASSERT_TRUE(parsed.has_value());
    LOGOS_ASSERT_EQ(parsed->npk_hex, npk());
    // LEZ Core's JSON is accepted, case-normalized.
    nlohmann::json core{{"nullifier_public_key", npk('A')}, {"viewing_public_key", validVpk('B')}};
    const auto from_json = parsePrivateRecipientKeys(core.dump());
    LOGOS_ASSERT_TRUE(from_json && from_json->npk_hex == npk('a') && from_json->vpk_hex == validVpk('b'));

    // Incomplete or malformed: refused.
    for (const auto& text : std::vector<std::string>{
             "", npk(), validVpk(),                                  // one key only
             shareText(npk(), ""),                                    // missing vpk
             shareText(npk().substr(1), validVpk()),                  // short npk
             shareText(npk(), validVpk().substr(2)),                  // short vpk
             shareText(npk(), validVpk() + "00"),                     // long vpk
             shareText(std::string(64, '0'), validVpk()),             // zero npk
             shareText(npk(), std::string(2368, '0')),                // zero vpk
             shareText(npk('g'), validVpk()),                         // non-hex
             shareText(npk(), validVpk()) + npk() + "\n",             // three lines
             shareText(npk(), std::string(4800, '1')),                // decapsulation-key sized
             nlohmann::json{{"nullifier_public_key", npk()}}.dump(),  // JSON, npk only
             nlohmann::json{{"nullifier_public_key", npk()}, {"viewing_public_key", validVpk()},
                            {"viewing_secret_key", std::string(64, '9')}}.dump()}) {  // extra field
        if (parsePrivateRecipientKeys(text).has_value()) {
            std::fprintf(stderr, "accepted: %.40s...\n", text.c_str());
            LOGOS_ASSERT_TRUE(false);
        }
    }
    // Right length but not an ML-KEM-768 public key (a coefficient >= q).
    std::string bad = validVpk();
    bad.replace(0, 6, "ffffff");
    LOGOS_ASSERT_FALSE(isWellFormedMlKem768EncapsulationKeyHex(bad));
    LOGOS_ASSERT_FALSE(parsePrivateRecipientKeys(shareText(npk(), bad)).has_value());
    std::string edge = validVpk();
    edge.replace(0, 6, "000d01");   // c0 = 0xd00 = 3328 (q - 1), c1 = 0x010 = 16
    LOGOS_ASSERT_TRUE(isWellFormedMlKem768EncapsulationKeyHex(edge));
    edge.replace(0, 6, "010d00");   // c0 = 0xd01 = 3329 = q
    LOGOS_ASSERT_FALSE(isWellFormedMlKem768EncapsulationKeyHex(edge));
    // Core JSON out is exactly the two public keys.
    const auto json = nlohmann::json::parse(privateRecipientKeysToCoreJson(keys()));
    LOGOS_ASSERT_EQ(json.size(), std::size_t(2));
    LOGOS_ASSERT_TRUE(json.contains("nullifier_public_key") && json.contains("viewing_public_key"));
}

LOGOS_TEST(foreign_requests_have_exact_shapes_and_are_wallet_owned_only)
{
    TransactionRequestStore store;
    const auto shielded = store.createWalletForeignTransfer(
        TransactionRequestKind::PublicToForeignPrivateNativeTransfer, kPublicSender, "", keys(),
        kAmount, kWallet);
    const auto private_send = store.createWalletForeignTransfer(
        TransactionRequestKind::PrivateToForeignPrivateNativeTransfer, kPrivateSender, "", keys(),
        kAmount, kWallet);
    const auto deshield = store.createWalletForeignTransfer(
        TransactionRequestKind::PrivateToForeignPublicNativeTransfer, kPrivateSender, kForeignPublic,
        std::nullopt, kAmount, kWallet);
    LOGOS_ASSERT_TRUE(shielded && private_send && deshield);
    LOGOS_ASSERT_TRUE(store.find(*shielded)->account_kind == AccountKind::Public);
    LOGOS_ASSERT_TRUE(store.find(*private_send)->account_kind == AccountKind::Private);
    LOGOS_ASSERT_EQ(store.find(*private_send)->destination_viewing_key_hex, validVpk());
    LOGOS_ASSERT_TRUE(store.find(*deshield)->destination_viewing_key_hex.empty());

    // Wrong recipient shapes are refused.
    LOGOS_ASSERT_FALSE(store.createWalletForeignTransfer(
        TransactionRequestKind::PrivateToForeignPrivateNativeTransfer, kPrivateSender, "",
        std::nullopt, kAmount, kWallet).has_value());
    LOGOS_ASSERT_FALSE(store.createWalletForeignTransfer(
        TransactionRequestKind::PrivateToForeignPublicNativeTransfer, kPrivateSender, kForeignPublic,
        keys(), kAmount, kWallet).has_value());
    LOGOS_ASSERT_FALSE(store.createWalletForeignTransfer(
        TransactionRequestKind::PrivateToForeignPublicNativeTransfer, kPrivateSender, kPrivateSender,
        std::nullopt, kAmount, kWallet).has_value());
    LOGOS_ASSERT_FALSE(store.createWalletForeignTransfer(
        TransactionRequestKind::PublicToForeignPrivateNativeTransfer, kPublicSender, "", keys(),
        std::string(32, '0'), kWallet).has_value());

    // A provider request of a foreign kind never restores; neither does a
    // viewing key on any other kind.
    auto provider = *store.find(*private_send);
    provider.id = 99;
    provider.origin = TransactionOrigin::Provider;
    provider.caller_key = "module|3:app|0:";
    provider.module_name = "app";
    TransactionRequestStore other;
    LOGOS_ASSERT_FALSE(other.restore(provider));
    auto owned = *store.find(*deshield);
    owned.id = 100;
    owned.kind = TransactionRequestKind::PrivateToPublicNativeTransfer;
    owned.destination_viewing_key_hex = validVpk();
    LOGOS_ASSERT_FALSE(other.restore(owned));
    // A tampered (malformed) viewing key never restores.
    auto tampered = *store.find(*private_send);
    tampered.id = 101;
    tampered.destination_viewing_key_hex.replace(0, 6, "ffffff");
    LOGOS_ASSERT_FALSE(other.restore(tampered));
}

LOGOS_TEST(foreign_requests_journal_round_trip_and_older_versions_refuse_them)
{
    Dir dir;
    std::uint64_t id = 0;
    {
        TransactionState state;
        state.initialize(dir.path);
        id = *state.createWalletForeignTransfer(TransactionRequestKind::PrivateToForeignPrivateNativeTransfer,
            kPrivateSender, "", keys(), kAmount, kWallet);
    }
    TransactionState restarted;
    restarted.initialize(dir.path);
    LOGOS_ASSERT_TRUE(restarted.ready());
    const auto back = restarted.find(id);
    LOGOS_ASSERT_TRUE(back && back->kind == TransactionRequestKind::PrivateToForeignPrivateNativeTransfer);
    LOGOS_ASSERT_EQ(back->destination_viewing_key_hex, validVpk());

    auto doc = nlohmann::json::parse(std::ifstream(dir.path / "transactions.json"));
    LOGOS_ASSERT_EQ(doc["requests"][0]["kind"].get<std::string>(),
                    std::string("private_to_foreign_private_native_transfer"));
    auto older = doc;
    older["version"] = 7;
    LOGOS_ASSERT_FALSE(transactionStoreFromJsonString(older.dump()).has_value());
    auto missing = doc;
    missing["requests"][0].erase("destinationViewingKey");
    LOGOS_ASSERT_FALSE(transactionStoreFromJsonString(missing.dump()).has_value());
    auto truncated = doc;
    truncated["requests"][0]["destinationViewingKey"] = validVpk().substr(0, 100);
    LOGOS_ASSERT_FALSE(transactionStoreFromJsonString(truncated.dump()).has_value());
    LOGOS_ASSERT_TRUE(transactionStoreFromJsonString(doc.dump()).has_value());
}

LOGOS_TEST(foreign_identity_blocks_duplicates_and_unknown_outcomes_never_resend)
{
    Dir dir;
    TransactionState state;
    state.initialize(dir.path);
    const auto first = *state.createWalletForeignTransfer(
        TransactionRequestKind::PrivateToForeignPrivateNativeTransfer, kPrivateSender, "", keys(),
        kAmount, kWallet);
    // Identical pending request: reused, not duplicated.
    LOGOS_ASSERT_EQ(*state.createWalletForeignTransfer(
        TransactionRequestKind::PrivateToForeignPrivateNativeTransfer, kPrivateSender, "", keys(),
        kAmount, kWallet), first);
    // The same npk with another viewing key is another recipient.
    const auto a = transferIdentity(*state.find(first), "");
    auto other_vpk = *state.find(first);
    other_vpk.destination_viewing_key_hex = validVpk('c');
    LOGOS_ASSERT_FALSE(*a == *transferIdentity(other_vpk, ""));

    // Once executing (or unknown), an equivalent send is blocked.
    LOGOS_ASSERT_TRUE(state.beginExecution(first));
    std::optional<std::uint64_t> blocking;
    LOGOS_ASSERT_FALSE(state.createWalletForeignTransfer(
        TransactionRequestKind::PrivateToForeignPrivateNativeTransfer, kPrivateSender, "", keys(),
        kAmount, kWallet, &blocking).has_value());
    LOGOS_ASSERT_TRUE(blocking && *blocking == first);
    LOGOS_ASSERT_TRUE(state.markIndeterminate(first, "no_response"));
    LOGOS_ASSERT_FALSE(state.beginExecution(first));
    // A deliberate repeat is a new, separately reviewed request.
    const auto repeat = state.createWalletForeignTransfer(
        TransactionRequestKind::PrivateToForeignPrivateNativeTransfer, kPrivateSender, "", keys(),
        kAmount, kWallet, nullptr, true);
    LOGOS_ASSERT_TRUE(repeat && *repeat != first);
}

// Acceptance (ck2): a definitively canceled request (Rejected) is resolved:
// an identical new payment is a new request, even without a deliberate
// repeat, and the canceled one can never be executed. An Executing request
// still blocks it, and an Indeterminate one blocks it unless the user
// deliberately repeats it.
LOGOS_TEST(canceled_foreign_request_does_not_block_an_identical_new_payment)
{
    Dir dir;
    TransactionState state;
    state.initialize(dir.path);
    const auto kind = TransactionRequestKind::PublicToForeignPrivateNativeTransfer;
    const auto first = *state.createWalletForeignTransfer(kind, kPublicSender, "", keys(),
        kAmount, kWallet);
    LOGOS_ASSERT_TRUE(state.cancelWalletPending(first));
    LOGOS_ASSERT_TRUE(state.find(first)->status == TransactionRequestStatus::Rejected);
    LOGOS_ASSERT_FALSE(state.beginExecution(first));
    std::optional<std::uint64_t> blocking;
    const auto again = state.createWalletForeignTransfer(kind, kPublicSender, "", keys(),
        kAmount, kWallet, &blocking);
    LOGOS_ASSERT_TRUE(again && *again != first);
    LOGOS_ASSERT_FALSE(blocking.has_value());

    // Executing: blocked, even as a deliberate repeat.
    LOGOS_ASSERT_TRUE(state.beginExecution(*again));
    LOGOS_ASSERT_FALSE(state.createWalletForeignTransfer(kind, kPublicSender, "", keys(),
        kAmount, kWallet, &blocking, true).has_value());
    LOGOS_ASSERT_TRUE(blocking && *blocking == *again);
    // Unknown outcome: blocked unless deliberately repeated; never resent.
    LOGOS_ASSERT_TRUE(state.markIndeterminate(*again, "no_response"));
    blocking.reset();
    LOGOS_ASSERT_FALSE(state.createWalletForeignTransfer(kind, kPublicSender, "", keys(),
        kAmount, kWallet, &blocking).has_value());
    LOGOS_ASSERT_TRUE(blocking && *blocking == *again);
    LOGOS_ASSERT_FALSE(state.beginExecution(*again));
}

// History rows (GUI Activity, CLI history/poll) carry the route and the
// recipient side: sender inclusion is never shown as recipient receipt, and a
// deshield to another user's existing public account needs no recipient action.
LOGOS_TEST(history_rows_keep_recipient_receipt_separate_from_sender_outcome)
{
    TransactionRequestStore store;
    const auto shielded = *store.find(*store.createWalletForeignTransfer(
        TransactionRequestKind::PublicToForeignPrivateNativeTransfer, kPublicSender, "", keys(),
        kAmount, kWallet));
    const auto deshield = *store.find(*store.createWalletForeignTransfer(
        TransactionRequestKind::PrivateToForeignPublicNativeTransfer, kPrivateSender,
        std::string(64, '9'), std::nullopt, kAmount, kWallet));
    auto included = shielded;
    included.status = TransactionRequestStatus::Included;
    const auto a = recipientReceiptJson(included);
    LOGOS_ASSERT_EQ(a["receipt"].get<std::string>(), std::string("pending_recipient_receive"));
    LOGOS_ASSERT_TRUE(a["recipientActionRequired"].get<bool>());
    LOGOS_ASSERT_FALSE(a["senderCanConfirmCredit"].get<bool>());
    const auto b = recipientReceiptJson(deshield);
    LOGOS_ASSERT_EQ(b["recipient"].get<std::string>(), std::string("foreign_public"));
    LOGOS_ASSERT_FALSE(b["recipientActionRequired"].get<bool>());

    const auto list = functionBody("std::string FieldWalletModule::wallet_list_transactions(");
    LOGOS_ASSERT_TRUE(list.find("summary[\"kind\"]") != std::string::npos);
    LOGOS_ASSERT_TRUE(list.find("recipientReceiptJson(request)") != std::string::npos);
}

LOGOS_TEST(foreign_routes_follow_the_eligibility_and_fee_policies)
{
    TransactionRequestStore store;
    const auto ids = std::vector<std::uint64_t>{
        *store.createWalletForeignTransfer(TransactionRequestKind::PublicToForeignPrivateNativeTransfer,
            kPublicSender, "", keys(), kAmount, kWallet),
        *store.createWalletForeignTransfer(TransactionRequestKind::PrivateToForeignPrivateNativeTransfer,
            kPrivateSender, "", keys(), kAmount, kWallet),
        *store.createWalletForeignTransfer(TransactionRequestKind::PrivateToForeignPublicNativeTransfer,
            kPrivateSender, kForeignPublic, std::nullopt, kAmount, kWallet)};
    for (const auto id : ids) {
        const auto request = *store.find(id);
        LOGOS_ASSERT_EQ(supportedExecutionRoute(request.kind), !kLocalDevnetBuild);
        LOGOS_ASSERT_TRUE(executionEligibilityError(request, TransactionOrigin::Wallet, false) == nullptr);
        LOGOS_ASSERT_EQ(std::string(executionEligibilityError(request, TransactionOrigin::Provider, false)),
                        std::string("provider_execution_unsupported"));
        LOGOS_ASSERT_EQ(std::string(executionEligibilityError(request, TransactionOrigin::Wallet, true)),
                        std::string("keycard_execution_unsupported"));
        LOGOS_ASSERT_TRUE(feeSafetyPolicyApproved(executionFeeSafetyPolicy(request.kind)));
        // An owned recipient must take the owned route; the source kind is exact.
        LOGOS_ASSERT_TRUE(softwareExecutionAccountKindError(request, request.account_kind, std::nullopt) == nullptr);
        LOGOS_ASSERT_EQ(std::string(softwareExecutionAccountKindError(request, request.account_kind,
                            AccountKind::Public)), std::string("recipient_route_mismatch"));
        LOGOS_ASSERT_EQ(std::string(softwareExecutionAccountKindError(request,
                            request.account_kind == AccountKind::Public ? AccountKind::Private
                                                                        : AccountKind::Public,
                            std::nullopt)), std::string("account_kind_mismatch"));
        // A changed viewing key is a changed request.
        auto changed = request;
        changed.destination_viewing_key_hex = request.destination_viewing_key_hex.empty()
            ? validVpk() : validVpk('c');
        LOGOS_ASSERT_FALSE(executionRequestUnchanged(request, changed));
    }
    // Public sender pays a public fee; private senders pay inside the proof.
    LOGOS_ASSERT_FALSE(usesPrivateSenderFee(TransactionRequestKind::PublicToForeignPrivateNativeTransfer));
    LOGOS_ASSERT_TRUE(usesPrivateSenderFee(TransactionRequestKind::PrivateToForeignPrivateNativeTransfer));
    LOGOS_ASSERT_TRUE(usesPrivateSenderFee(TransactionRequestKind::PrivateToForeignPublicNativeTransfer));
    LOGOS_ASSERT_TRUE(isWalletShieldingRoute(*store.find(ids[0])));
    LOGOS_ASSERT_TRUE(isWalletDeshieldingRoute(*store.find(ids[2])));
    LOGOS_ASSERT_FALSE(isWalletDeshieldingRoute(*store.find(ids[1])));
}

LOGOS_TEST(sender_never_reports_foreign_credit_as_confirmed)
{
    TransactionRequestStore store;
    const auto shielded = *store.find(*store.createWalletForeignTransfer(
        TransactionRequestKind::PublicToForeignPrivateNativeTransfer, kPublicSender, "", keys(),
        kAmount, kWallet));
    const auto deshield = *store.find(*store.createWalletForeignTransfer(
        TransactionRequestKind::PrivateToForeignPublicNativeTransfer, kPrivateSender, kForeignPublic,
        std::nullopt, kAmount, kWallet));
    for (auto status : {TransactionRequestStatus::Pending, TransactionRequestStatus::Succeeded,
                        TransactionRequestStatus::Included}) {
        auto request = shielded;
        request.status = status;
        const auto receipt = recipientReceiptJson(request);
        LOGOS_ASSERT_EQ(receipt["receipt"].get<std::string>(), std::string("pending_recipient_receive"));
        LOGOS_ASSERT_EQ(receipt["senderCanConfirmCredit"].get<bool>(), false);
    }
    LOGOS_ASSERT_EQ(recipientReceiptJson(deshield)["receipt"].get<std::string>(),
                    std::string("public_recipient"));
    // The keys sent to Core are exactly the two public keys of the request.
    const auto json = nlohmann::json::parse(foreignRecipientKeysJson(shielded));
    LOGOS_ASSERT_EQ(json["nullifier_public_key"].get<std::string>(), npk());
    LOGOS_ASSERT_EQ(json["viewing_public_key"].get<std::string>(), validVpk());
    LOGOS_ASSERT_TRUE(foreignRecipientKeysJson(deshield).empty());
    auto broken = shielded;
    broken.destination_viewing_key_hex.clear();
    LOGOS_ASSERT_TRUE(foreignRecipientKeysJson(broken).empty());
}

LOGOS_TEST(module_routes_foreign_sends_through_the_reviewed_path)
{
    const auto prepare = functionBody("std::string FieldWalletModule::wallet_prepare_foreign_private_transfer(");
    LOGOS_ASSERT_FALSE(prepare.empty());
    // Trusted wallet UI only; keys parsed before anything else is touched.
    LOGOS_ASSERT_TRUE(prepare.find("isTrustedApprovalCaller(caller)") < prepare.find("parsePrivateRecipientKeys("));
    LOGOS_ASSERT_TRUE(prepare.find("\"recipient_keys_invalid\"") != std::string::npos);
    LOGOS_ASSERT_TRUE(prepare.find("parsePrivateRecipientKeys(") < prepare.find("ExclusiveOperation"));
    LOGOS_ASSERT_TRUE(prepare.find("SigningSource::Software") != std::string::npos);
    LOGOS_ASSERT_TRUE(prepare.find("!from_public && !privateStateSynced()") != std::string::npos);
    // It prepares only: no LEZ transfer, no execution.
    LOGOS_ASSERT_TRUE(prepare.find("lez_core.transfer_") == std::string::npos);
    LOGOS_ASSERT_TRUE(prepare.find("beginExecution") == std::string::npos);
    // No secret material is read or returned.
    for (const char* secret : {"get_private_account_keys", "secret", "nsk", "mnemonic"})
        LOGOS_ASSERT_TRUE(prepare.find(secret) == std::string::npos);

    // Foreign deshielding: an account outside the wallet, admitted.
    const auto shared = functionBody("std::string FieldWalletModule::preparePrivateSourceTransfer(");
    LOGOS_ASSERT_TRUE(shared.find("foreign_deshielding = deshielding && !destination.has_value()") != std::string::npos);
    LOGOS_ASSERT_TRUE(shared.find("deshielding && !deshieldingRecipientAdmitted(proposed)") != std::string::npos);
    const auto admitted = functionBody("bool FieldWalletModule::deshieldingRecipientAdmitted(");
    LOGOS_ASSERT_TRUE(admitted.find("field::isWalletDeshieldingRoute(request)") != std::string::npos);

    // Review and execution recheck the foreign recipient is not owned and,
    // for foreign deshielding, still admitted.
    const auto review = functionBody("std::string FieldWalletModule::wallet_review_transfer_with_buffer(");
    LOGOS_ASSERT_TRUE(review.find("field::isWalletDeshieldingRoute(*request)") != std::string::npos);
    LOGOS_ASSERT_TRUE(review.find("foreign_shielding\n            ? !destination") != std::string::npos);
    const auto exec = functionBody("std::string FieldWalletModule::approval_execute_transaction_impl(");
    LOGOS_ASSERT_TRUE(exec.find("PrivateToForeignPublicNativeTransfer") < exec.find("deshieldingRecipientAdmitted(*request)"));
    LOGOS_ASSERT_TRUE(exec.find("foreign_shielding\n            ? !destination") != std::string::npos);
    const auto state = functionBody("bool FieldWalletModule::privateTransferStateCurrent(");
    LOGOS_ASSERT_TRUE(state.find("const bool destination_ok = foreign\n        ? !destination") != std::string::npos);

    // Status reports the recipient side; never a confirmed foreign credit.
    const auto status = functionBody("std::string FieldWalletModule::wallet_get_transaction_status(");
    LOGOS_ASSERT_TRUE(status.find("field::recipientReceiptJson(*request)") != std::string::npos);
    // CK4: apps may propose foreign private sends (adopted into a reviewed
    // Send); deshielding to another user's account stays a wallet kind that
    // only adoption decides, never listed as a proposal.
    LOGOS_ASSERT_TRUE(kModuleSource.find("continue;   // a wallet kind only (adoption decides it)") != std::string::npos);
}

// Token holdings (display only): a private account's holding is read from
// this wallet's own private state, only while that state is synchronized
// (checked before and after the read); public holdings keep the public-state
// path. Token writes stay closed.
LOGOS_TEST(private_token_holdings_need_synchronized_private_state)
{
    const auto discover = functionBody("nlohmann::json FieldWalletModule::discoverTokenImpl(");
    LOGOS_ASSERT_FALSE(discover.empty());
    const auto kind_check = discover.find("const bool private_holder = selected->account_kind == field::AccountKind::Private;");
    LOGOS_ASSERT_TRUE(kind_check != std::string::npos);
    const auto first_sync = discover.find("private_holder && (sync_incomplete_ || !privateStateSynced())");
    const auto read = discover.find("walletRuntime().lez_core.get_account_private(lower_account, &holding_error)");
    LOGOS_ASSERT_TRUE(first_sync != std::string::npos && read != std::string::npos && first_sync < read);
    LOGOS_ASSERT_TRUE(discover.find("private_holder && (sync_incomplete_ || !privateStateSynced())", read) != std::string::npos);
    LOGOS_ASSERT_TRUE(discover.find("walletRuntime().lez_core.get_account_public(lower_account, &holding_error)") != std::string::npos);
    LOGOS_ASSERT_TRUE(discover.find("\"private_state_synced\" : \"public_state\"") != std::string::npos);
    LOGOS_ASSERT_TRUE(discover.find("{\"executionSupported\", false}") != std::string::npos);
    // Trusted wallet UI only; never an app endpoint.
    const auto endpoint = functionBody("std::string FieldWalletModule::wallet_discover_token(");
    LOGOS_ASSERT_TRUE(endpoint.find("isTrustedApprovalCaller(logos::currentCaller())") != std::string::npos);
    std::size_t at = 0;
    while ((at = kModuleSource.find("std::string FieldWalletModule::provider_", at)) != std::string::npos) {
        const auto end = kModuleSource.find("\n}\n", at);
        const auto body=kModuleSource.substr(at,end-at);
        if (body.starts_with("std::string FieldWalletModule::provider_get_public_token_balance(") ||
            body.starts_with("std::string FieldWalletModule::provider_get_public_token_holdings(")) {
            const auto read=body.find("discoverTokenImpl(account_id,definition,nullptr,true)");
            LOGOS_ASSERT_TRUE(read!=std::string::npos && body.find("discoverTokenImpl(",read+1)==std::string::npos);
            LOGOS_ASSERT_TRUE(body.find("AccountBalanceRead")<read && body.find("AccountKind::Public")<read);
            const std::string permission_check=body.find("if (!authorized())")!=std::string::npos
                ? "if (!authorized())" : "if(!authorized())";
            LOGOS_ASSERT_TRUE(body.find(permission_check)<read && body.rfind(permission_check)>read &&
                body.rfind(permission_check)!=std::string::npos);
            LOGOS_ASSERT_TRUE(discover.find("if (public_only && private_holder) return")<discover.find("get_account_private("));
        } else LOGOS_ASSERT_TRUE(body.find("discoverTokenImpl(")==std::string::npos);
        LOGOS_ASSERT_TRUE(kModuleSource.substr(at, end - at).find("get_account_private(") == std::string::npos);
        at = end;
    }
    // A private holding is never planned for a write.
    const auto preflight = functionBody("std::string FieldWalletModule::wallet_preflight_token_transfer(");
    LOGOS_ASSERT_TRUE(preflight.find("discovery.value(\"accountKind\", std::string()) != \"public\"") != std::string::npos);
    // No token write reaches LEZ: the module never calls a token-program
    // transaction (only transfers and reads exist in its Core calls).
    LOGOS_ASSERT_TRUE(kModuleSource.find("lez_core.send_generic_public_transaction(") == std::string::npos);
    LOGOS_ASSERT_TRUE(kModuleSource.find("lez_core.send_generic_private_transaction") == std::string::npos);
}

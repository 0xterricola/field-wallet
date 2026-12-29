#include <logos_test.h>

#include <string>

#include "account_readiness.h"

namespace {

using field::AccountReadiness;
using field::classifyPublicAccountQuery;

const std::string kProgram(64, 'c');

// As LEZ Core's ffiAccountToJson writes an existing account.
std::string funded()
{
    return R"({"nonce":"3","actor_states":[{"program":")" + kProgram +
           R"(","data":"e803000000000000"}]})";
}

} // namespace

LOGOS_TEST(existing_funded_account_is_ready)
{
    const auto result = classifyPublicAccountQuery(true, true, funded());
    LOGOS_ASSERT_TRUE(result.readiness == AccountReadiness::Ready);
    LOGOS_ASSERT_EQ(result.code, std::string());
    LOGOS_ASSERT_EQ(std::string(field::accountReadinessName(result.readiness)), std::string("ready"));
}

LOGOS_TEST(existing_zero_balance_account_is_ready)
{
    // Existence, not balance, decides: an account in the public state with
    // no native balance (empty actor states, or an empty actor state) exists.
    for (const std::string& raw : {
             std::string(R"({"nonce":"0","actor_states":[]})"),
             R"({"nonce":"0","actor_states":[{"program":")" + kProgram + R"(","data":""}]})",
             std::string(R"({"nonce":"340282366920938463463374607431768211455","actor_states":[]})")}) {
        LOGOS_ASSERT_TRUE(classifyPublicAccountQuery(true, true, raw).readiness ==
                          AccountReadiness::Ready);
    }
}

LOGOS_TEST(empty_answer_is_ambiguous_never_absent)
{
    // LEZ Core 0.8.0 returns "" for AccountNotFound and for network errors alike.
    const auto result = classifyPublicAccountQuery(true, true, "");
    LOGOS_ASSERT_TRUE(result.readiness == AccountReadiness::UnableToVerify);
    LOGOS_ASSERT_EQ(result.code, std::string("existence_ambiguous"));
    LOGOS_ASSERT_EQ(std::string(field::accountReadinessName(result.readiness)),
                    std::string("unable_to_verify"));
}

LOGOS_TEST(failed_call_or_unverified_zone_is_unable_to_verify)
{
    LOGOS_ASSERT_EQ(classifyPublicAccountQuery(true, false, funded()).code,
                    std::string("lez_unreachable"));
    LOGOS_ASSERT_TRUE(classifyPublicAccountQuery(true, false, funded()).readiness ==
                      AccountReadiness::UnableToVerify);
    // Even a well-formed account is not trusted without the verified zone.
    LOGOS_ASSERT_EQ(classifyPublicAccountQuery(false, true, funded()).code,
                    std::string("zone_unverified"));
    LOGOS_ASSERT_TRUE(classifyPublicAccountQuery(false, true, funded()).readiness ==
                      AccountReadiness::UnableToVerify);
}

LOGOS_TEST(malformed_account_answers_are_unable_to_verify)
{
    for (const std::string& raw : {
             std::string("not json"),
             std::string("null"),
             std::string("[]"),
             std::string("{}"),
             std::string(R"({"nonce":3,"actor_states":[]})"),
             std::string(R"({"nonce":"-1","actor_states":[]})"),
             std::string(R"({"nonce":"01","actor_states":[]})"),
             std::string(R"({"nonce":"340282366920938463463374607431768211456","actor_states":[]})"),
             std::string(R"({"nonce":"0"})"),
             std::string(R"({"nonce":"0","actor_states":{}})"),
             std::string(R"({"nonce":"0","actor_states":[],"balance":"0"})"),
             std::string(R"({"nonce":"0","actor_states":[{"program":"cc","data":""}]})"),
             R"({"nonce":"0","actor_states":[{"program":")" + std::string(64, 'C') + R"(","data":""}]})",
             R"({"nonce":"0","actor_states":[{"program":")" + kProgram + R"(","data":"abc"}]})",
             R"({"nonce":"0","actor_states":[{"program":")" + kProgram + R"("}]})"}) {
        const auto result = classifyPublicAccountQuery(true, true, raw);
        LOGOS_ASSERT_TRUE(result.readiness == AccountReadiness::UnableToVerify);
        LOGOS_ASSERT_EQ(result.code, std::string("account_state_malformed"));
    }
}

namespace {
const std::string kReadinessModuleSource =
#include "fw_module_source.inc"
    ;

std::string moduleBody(const std::string& signature)
{
    const std::size_t start = kReadinessModuleSource.find(signature);
    if (start == std::string::npos)
        return {};
    const std::size_t end = kReadinessModuleSource.find("\nstd::string FieldWalletModule::", start + 1);
    return kReadinessModuleSource.substr(start, end - start);
}
} // namespace

LOGOS_TEST(readiness_entry_point_queries_only_for_the_verified_zone)
{
    const std::string body = moduleBody(
        "std::string FieldWalletModule::wallet_get_public_account_readiness(");
    LOGOS_ASSERT_TRUE(!body.empty());
    const std::size_t guard = body.find("if (!zone_before.empty()) {");
    const std::size_t query = body.find("lez_core.get_account_public(");
    LOGOS_ASSERT_TRUE(guard != std::string::npos && query != std::string::npos && guard < query);
    // The zone and wallet are re-checked after the query.
    LOGOS_ASSERT_TRUE(body.find("verified_zone_id_ == zone_before && activeWalletScope() == scope_before") >
                      query);
    LOGOS_ASSERT_TRUE(body.find("account_not_public") != std::string::npos);
    // External Send recipients are answered too, marked as not owned.
    LOGOS_ASSERT_TRUE(body.find("account_not_owned") == std::string::npos);
    LOGOS_ASSERT_TRUE(body.find("out[\"owned\"] = account.has_value();") != std::string::npos);
    // Absence is never reported, and balance is never consulted.
    LOGOS_ASSERT_TRUE(body.find("awaiting") == std::string::npos);
    LOGOS_ASSERT_TRUE(body.find("get_balance") == std::string::npos);
}

LOGOS_TEST(initial_key_entry_point_is_read_only_for_owned_public_accounts)
{
    const std::string body = moduleBody(
        "std::string FieldWalletModule::wallet_get_public_account_initial_key(");
    LOGOS_ASSERT_TRUE(!body.empty());
    const std::size_t authorized = body.find("isTrustedApprovalCaller");
    const std::size_t owned = body.find("account_not_owned");
    const std::size_t publicOnly = body.find("account_not_public");
    const std::size_t query = body.find("lez_core.get_public_account_initial_key(");
    LOGOS_ASSERT_TRUE(authorized != std::string::npos && owned != std::string::npos
                      && publicOnly != std::string::npos && query != std::string::npos);
    LOGOS_ASSERT_TRUE(authorized < owned && owned < query && publicOnly < query);
    // The key is accepted only when it matches the account it is for.
    LOGOS_ASSERT_TRUE(body.find("canonicalInitialKey(commitment, lower_id)") > query);
    // Read only: nothing is sent, signed or stored.
    for (const char* forbidden : {"transfer_", "send_", "sign", "store(", "write("})
        LOGOS_ASSERT_TRUE(body.find(forbidden) == std::string::npos);
}

LOGOS_TEST(private_receive_key_export_is_owned_scoped_and_public_only)
{
    const std::string body=moduleBody(
        "std::string FieldWalletModule::wallet_get_private_account_receive_keys(");
    const std::size_t query=body.find("lez_core.get_private_account_receive_keys(");
    LOGOS_ASSERT_TRUE(query!=std::string::npos);
    for (const char* required : {"isTrustedApprovalCaller", "kPrivateInboxAvailable",
        "account_not_owned", "account_not_private", "providerGrantZone()"})
        LOGOS_ASSERT_TRUE(body.find(required)<query);
    LOGOS_ASSERT_TRUE(body.find("privateRecipientKeysFromCoreJson(raw)")>query);
    LOGOS_ASSERT_TRUE(body.find("activeWalletScope()!=scope || providerGrantZone()!=zone")>query);
    LOGOS_ASSERT_TRUE(body.find("privateRecipientKeysToShareText(*keys)")>query);
    for (const char* forbidden : {"wallet_ffi_", "transfer_", "send_", "sign", "store(", "write("})
        LOGOS_ASSERT_TRUE(body.find(forbidden)==std::string::npos);
}

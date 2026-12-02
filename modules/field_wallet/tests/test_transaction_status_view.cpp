#include <logos_test.h>

#include <string>

#include <nlohmann/json.hpp>

#include "transaction_status_view.h"

namespace {

using nlohmann::json;
const std::string kWallet = "/disposable/wallet/storage.json";
const std::string kHash(64, 'c');

std::uint64_t request(field::TransactionRequestStore& store)
{
    return *store.createWalletPublicTransfer(std::string(64, 'a'), std::string(64, 'b'),
        "01000000000000000000000000000000", field::SigningSource::Software, kWallet);
}

std::string result(const json& hash, bool success, const char* error)
{
    return json{{"success", success}, {"tx_hash", hash}, {"error", error},
                {"is_dry_run", false}, {"dry_run", nullptr},
                {"fee", {{"kind", "public"}, {"max_fee", "1200"}}}}.dump();
}

} // namespace

LOGOS_TEST(wallet_outcomes_never_call_inclusion_success)
{
    field::TransactionRequestStore store;

    const auto pending = request(store);
    auto summary = field::walletRequestSummary(*store.find(pending));
    LOGOS_ASSERT_EQ(summary["outcome"].get<std::string>(), std::string("pending"));
    LOGOS_ASSERT_FALSE(summary["pollable"].get<bool>());
    LOGOS_ASSERT_FALSE(summary["feeReviewed"].get<bool>());

    const auto submitted = request(store);
    store.beginExecution(submitted);
    store.markSucceeded(submitted, result(kHash, true, ""));
    summary = field::walletRequestSummary(*store.find(submitted));
    LOGOS_ASSERT_EQ(summary["outcome"].get<std::string>(), std::string("submitted"));
    LOGOS_ASSERT_TRUE(summary["pollable"].get<bool>());
    LOGOS_ASSERT_EQ(summary["txHash"].get<std::string>(), kHash);

    store.markIncluded(submitted);
    summary = field::walletRequestSummary(*store.find(submitted));
    LOGOS_ASSERT_EQ(summary["outcome"].get<std::string>(), std::string("included"));
    LOGOS_ASSERT_FALSE(summary["pollable"].get<bool>());
    LOGOS_ASSERT_EQ(summary["txHash"].get<std::string>(), kHash);

    const auto failed = request(store);
    store.beginExecution(failed);
    store.markExecutionFailed(failed, result("", false, "transfer_public: wallet FFI error 12"));
    LOGOS_ASSERT_EQ(field::walletRequestSummary(*store.find(failed))["outcome"].get<std::string>(),
                    std::string("failed"));

    const auto unknown = request(store);
    store.beginExecution(unknown);
    store.markIndeterminate(unknown, "");
    summary = field::walletRequestSummary(*store.find(unknown));
    LOGOS_ASSERT_EQ(summary["outcome"].get<std::string>(), std::string("indeterminate"));
    LOGOS_ASSERT_FALSE(summary["pollable"].get<bool>());
    LOGOS_ASSERT_EQ(summary["txHash"].get<std::string>(), std::string());

    for (const auto& [key, value] : summary.items()) {
        (void)value;
        LOGOS_ASSERT_TRUE(key != "result" && key != "lezResult" && key != "fee");
    }
    for (const auto status : {field::TransactionRequestStatus::Succeeded,
                              field::TransactionRequestStatus::Included}) {
        const std::string label = field::walletOutcomeLabel(status);
        LOGOS_ASSERT_TRUE(label != "succeeded" && label != "success" && label != "confirmed");
    }
}

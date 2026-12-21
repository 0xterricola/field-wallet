#pragma once

#include "activity_native_transfer.h"

#include <charconv>
#include <set>
#include <system_error>

namespace field {

struct ActivityDiscoveredTransfer {
    ActivityObservation observation;
    NativeTransferDisposition direction;
};

struct ActivityBlockBatch {
    std::uint64_t block_id;
    std::string block_hash;
    std::string previous_hash;
    std::vector<ActivityDiscoveredTransfer> transfers;
    std::size_t unsupported_user_transactions = 0;
    ActivityScope scope;
    std::string endpoint_id;
    std::vector<std::string> public_accounts;
};

inline std::optional<std::uint64_t> activityParseU64(
    const std::string& value)
{
    if (value.empty() || value.size() > 20 ||
        (value.size() > 1 && value.front() == '0'))
        return std::nullopt;

    std::uint64_t result = 0;
    const auto parsed = std::from_chars(
        value.data(), value.data() + value.size(), result);

    if (parsed.ec != std::errc{} ||
        parsed.ptr != value.data() + value.size())
        return std::nullopt;

    return result;
}

inline std::optional<std::string> activityAddU128(
    const std::string& a, const std::string& b)
{
    if (!activityValidU128(a) || !activityValidU128(b))
        return std::nullopt;

    std::string result;
    std::size_t i = a.size(), j = b.size();
    unsigned carry = 0;

    while (i || j || carry) {
        unsigned sum = carry;
        if (i) sum += a[--i] - '0';
        if (j) sum += b[--j] - '0';

        result += static_cast<char>('0' + sum % 10);
        carry = sum / 10;
    }

    std::reverse(result.begin(), result.end());

    if (!activityValidU128(result))
        return std::nullopt;

    return result;
}

inline std::optional<ActivityReceipt> decodeActivityReceipt(
    const nlohmann::json& receipt,
    const std::string& hash)
{
    try {
        const bool applied = receipt.at("success").get<bool>();

        const auto charged =
            receipt.at("charged").get<std::string>();

        const auto expected = activityAddU128(
            receipt.at("fee_base").get<std::string>(),
            receipt.at("tip").get<std::string>());

        if (!expected || charged != *expected ||
            !activityValidU128(
                receipt.at("refund").get<std::string>()) ||
            !activityParseU64(
                receipt.at("gas_exec").get<std::string>()) ||
            !activityParseU64(
                receipt.at("gas_stor").get<std::string>()))
            return std::nullopt;

        return ActivityReceipt{
            hash,
            applied ? ActivityReceiptOutcome::Applied
                    : ActivityReceiptOutcome::Reverted,
            charged
        };
    } catch (const nlohmann::json::exception&) {
        return std::nullopt;
    }
}

// Processing bound, not a protocol transaction limit.
// Exceeding it refuses the batch without advancing any cursor.
inline constexpr std::size_t kActivityMaxBlockTransactions = 4096;

// Trusted caller supplies scope and expected endpoint identity.
// Core has already structurally validated the block. Field additionally
// verifies its response contract and account relevance.
//
// A successful batch remains sequencer-reported, zone-unbound evidence.
// No credit delivery or authenticated finality is asserted.
// No state changes occur here.
inline std::optional<ActivityBlockBatch> decodeActivityBlock(
    const ActivityScope& scope,
    const std::string& expected_endpoint,
    std::uint64_t requested_block,
    const std::vector<OwnedAccount>& accounts,
    const nlohmann::json& response)
{
    try {
        const auto zone = activityCanonicalHash(scope.zone);
        const auto endpoint =
            activityCanonicalHash(expected_endpoint);

        if (scope.wallet.empty() || !zone || !endpoint ||
            *zone != scope.zone)
            return std::nullopt;

        if (response.at("status") != "found" ||
            response.at("reported_by") != "sequencer" ||
            response.at("finality") != "unproven" ||
            response.at("finality_source") != "sequencer_reported" ||
            !response.at("error").is_null())
            return std::nullopt;

        const auto& provenance = response.at("provenance");

        if (provenance.at("endpoint_id") != *endpoint ||
            provenance.at("endpoint_zone_id") != *zone ||
            provenance.at("block_zone_binding") != "unbound" ||
            (provenance.at("endpoint_kind") != "http" &&
             provenance.at("endpoint_kind") != "embedded") ||
            (provenance.at("endpoint_zone_verification") != "configured" &&
             provenance.at("endpoint_zone_verification") != "wallet_resolved"))
            return std::nullopt;

        const auto& block = response.at("block");

        const auto id = activityParseU64(
            block.at("block_id").get<std::string>());

        const auto response_id = activityParseU64(
            response.at("block_id").get<std::string>());

        const auto hash = activityCanonicalHash(
            block.at("hash").get<std::string>());

        const auto previous = activityCanonicalHash(
            block.at("prev_block_hash").get<std::string>());

        const auto count = activityParseU64(
            block.at("transaction_count").get<std::string>());

        const auto receipts = activityParseU64(
            block.at("receipt_count").get<std::string>());

        const auto& transactions = block.at("transactions");

        if (!id || !response_id || *id != requested_block ||
            *response_id != requested_block ||
            !hash || !previous || !count || !receipts ||
            !activityParseU64(
                block.at("timestamp").get<std::string>()) ||
            !transactions.is_array() ||
            *count != transactions.size() ||
            *count < 2 ||
            *count > kActivityMaxBlockTransactions ||
            *receipts != *count - 2)
            return std::nullopt;

        const auto& reported_status = block.at("bedrock_status");

        if (reported_status != "pending" &&
            reported_status != "safe" &&
            reported_status != "finalized")
            return std::nullopt;

        const auto inventory = activityPublicAccountIds(accounts);

        if (!inventory)
            return std::nullopt;

        ActivityBlockBatch batch{
            *id, *hash, *previous, {}, 0,
            scope, *endpoint, *inventory
        };
        std::set<std::string> seen;
        std::set<std::string> trailing_roles;

        for (std::size_t i = 0; i < transactions.size(); ++i) {
            const auto& tx = transactions.at(i);

            const auto position = activityParseU64(
                tx.at("position").get<std::string>());

            const auto tx_hash = activityCanonicalHash(
                tx.at("hash").get<std::string>());

            const auto role = tx.at("role").get<std::string>();

            if (!position || *position != i || !tx_hash ||
                !seen.insert(*tx_hash).second)
                return std::nullopt;

            if (i >= *receipts) {
                if ((role != "fee" && role != "clock") ||
                    !tx.at("receipt").is_null() ||
                    !trailing_roles.insert(role).second)
                    return std::nullopt;

                continue;
            }

            const auto receipt =
                decodeActivityReceipt(tx.at("receipt"), *tx_hash);

            if (!receipt)
                return std::nullopt;

            if (role != "user") {
                if (role != "genesis" &&
                    role != "bridge_deposit" &&
                    role != "system_upgrade")
                    return std::nullopt;

                continue;
            }

            const auto decoded =
                decodeNativeTransfer(tx, accounts);

            using D = NativeTransferDisposition;

            if (decoded.disposition == D::Malformed)
                return std::nullopt;

            if (decoded.disposition == D::Unsupported) {
                ++batch.unsupported_user_transactions;
                continue;
            }

            if (decoded.disposition == D::Unrelated)
                continue;

            if (!decoded.intent)
                return std::nullopt;

            std::optional<std::string> payer;
            const auto& fee = tx.at("fee");

            if (!fee.is_null()) {
                payer = activityAccountHex(
                    fee.at("payer").get<std::string>());

                if (!payer)
                    return std::nullopt;
            }

            ActivityObservation evidence{
                scope,
                *tx_hash,
                *endpoint,
                ActivityInclusion{*id, *hash, *position},
                *receipt,
                ActivityNativeTransfer{
                    decoded.intent->sender,
                    decoded.intent->recipient,
                    decoded.intent->amount_le16_hex,
                    std::move(payer)
                }
            };

            if (!normalizeActivityObservation(evidence))
                return std::nullopt;

            batch.transfers.push_back({
                std::move(evidence),
                decoded.disposition
            });
        }

        return batch;
    } catch (const nlohmann::json::exception&) {
        return std::nullopt;
    }
}

} // namespace field

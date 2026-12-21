#pragma once

#include "activity_block_ingestion.h"

#include <limits>
#include <set>

namespace field {

// Local scan coverage only. Never an authenticated chain checkpoint.
struct ActivityScanCursor {
    std::string endpoint_id;
    std::vector<std::string> public_accounts;
    std::uint64_t first_block;
    std::uint64_t last_block;
    std::string last_hash;
    std::uint64_t unsupported_user_transactions = 0;

    bool operator==(const ActivityScanCursor&) const = default;
};

inline bool activityCanonicalId(const std::string& value)
{
    const auto normalized = activityCanonicalHash(value);
    return normalized && *normalized == value;
}

inline bool validActivityScanCursor(const ActivityScanCursor& cursor)
{
    if (!activityCanonicalId(cursor.endpoint_id) ||
        !activityCanonicalId(cursor.last_hash) ||
        cursor.first_block == 0 ||
        cursor.first_block > cursor.last_block ||
        cursor.public_accounts.empty() ||
        cursor.public_accounts.size() > 4096)
        return false;

    if (!std::is_sorted(cursor.public_accounts.begin(),
                        cursor.public_accounts.end()) ||
        std::adjacent_find(cursor.public_accounts.begin(),
                           cursor.public_accounts.end())
            != cursor.public_accounts.end())
        return false;

    return std::all_of(
        cursor.public_accounts.begin(),
        cursor.public_accounts.end(),
        activityCanonicalId);
}

inline std::optional<ActivityScanCursor> nextActivityScanCursor(
    const ActivityScope& scope,
    const std::string& endpoint,
    const std::vector<OwnedAccount>& accounts,
    std::uint64_t first_block,
    const std::optional<ActivityScanCursor>& previous,
    const ActivityBlockBatch& batch)
{
    const auto inventory = activityPublicAccountIds(accounts);

    if (scope.wallet.empty() ||
        !activityCanonicalId(scope.zone) ||
        !activityCanonicalId(endpoint) ||
        !inventory || inventory->empty() ||
        !(batch.scope == scope) ||
        batch.endpoint_id != endpoint ||
        batch.public_accounts != *inventory ||
        !activityCanonicalId(batch.block_hash) ||
        !activityCanonicalId(batch.previous_hash))
        return std::nullopt;

    if (previous) {
        if (!validActivityScanCursor(*previous) ||
            previous->endpoint_id != endpoint ||
            previous->public_accounts != *inventory ||
            previous->first_block != first_block ||
            previous->last_block ==
                std::numeric_limits<std::uint64_t>::max() ||
            batch.block_id != previous->last_block + 1 ||
            batch.previous_hash != previous->last_hash)
            return std::nullopt;
    } else if (batch.block_id != first_block) {
        return std::nullopt;
    }

    if (batch.transfers.size() > kActivityMaxBlockTransactions ||
        batch.unsupported_user_transactions >
            kActivityMaxBlockTransactions ||
        batch.transfers.size() + batch.unsupported_user_transactions >
            kActivityMaxBlockTransactions)
        return std::nullopt;

    std::set<std::string> hashes;
    std::set<std::uint64_t> positions;

    for (const auto& item : batch.transfers) {
        auto evidence = item.observation;

        if (!normalizeActivityObservation(evidence) ||
            !(evidence == item.observation) ||
            !(evidence.scope == scope) ||
            evidence.endpoint_id != endpoint ||
            !evidence.native_transfer ||
            !evidence.inclusion ||
            !evidence.receipt ||
            evidence.inclusion->block_id != batch.block_id ||
            evidence.inclusion->block_hash != batch.block_hash ||
            evidence.inclusion->transaction_index >=
                kActivityMaxBlockTransactions ||
            !hashes.insert(evidence.tx_hash).second ||
            !positions.insert(
                evidence.inclusion->transaction_index).second)
            return std::nullopt;

        const auto& transfer = *evidence.native_transfer;

        const bool sender = std::binary_search(
            inventory->begin(), inventory->end(), transfer.sender);

        const bool recipient = std::binary_search(
            inventory->begin(), inventory->end(), transfer.recipient);

        if (!sender && !recipient)
            return std::nullopt;

        using D = NativeTransferDisposition;

        const auto direction =
            sender && recipient ? D::SelfTransfer :
            sender ? D::Outgoing : D::Incoming;

        if (item.direction != direction)
            return std::nullopt;
    }

    const std::uint64_t old_unsupported =
        previous ? previous->unsupported_user_transactions : 0;

    if (batch.unsupported_user_transactions >
            std::numeric_limits<std::uint64_t>::max() - old_unsupported)
        return std::nullopt;

    ActivityScanCursor next{
        endpoint,
        *inventory,
        first_block,
        batch.block_id,
        batch.block_hash,
        old_unsupported + batch.unsupported_user_transactions
    };

    if (!validActivityScanCursor(next))
        return std::nullopt;

    return next;
}

inline nlohmann::json activityScanCursorToJson(
    const ActivityScanCursor& cursor)
{
    return nlohmann::json::array({
        cursor.endpoint_id,
        cursor.public_accounts,
        cursor.first_block,
        cursor.last_block,
        cursor.last_hash,
        cursor.unsupported_user_transactions
    });
}

inline std::optional<ActivityScanCursor> activityScanCursorFromJson(
    const nlohmann::json& value)
{
    try {
        if (!value.is_array() || value.size() != 6 ||
            !value[1].is_array() ||
            value[1].size() > 4096 ||
            !value[2].is_number_unsigned() ||
            !value[3].is_number_unsigned() ||
            !value[5].is_number_unsigned())
            return std::nullopt;

        ActivityScanCursor cursor{
            value[0].get<std::string>(),
            value[1].get<std::vector<std::string>>(),
            value[2].get<std::uint64_t>(),
            value[3].get<std::uint64_t>(),
            value[4].get<std::string>(),
            value[5].get<std::uint64_t>()
        };

        if (!validActivityScanCursor(cursor))
            return std::nullopt;

        return cursor;

    } catch (const nlohmann::json::exception&) {
        return std::nullopt;
    }
}

} // namespace field

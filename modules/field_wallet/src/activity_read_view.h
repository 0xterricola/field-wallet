#pragma once

#include "activity_persistence.h"

namespace field {

// Display evidence without establishing balance changes,
// authenticated finality or historical local request ownership.
inline std::optional<nlohmann::json> activityReadView(
    const ActivityScope& scope,
    const std::vector<OwnedAccount>& accounts,
    const ActivityObservations& observations,
    const std::optional<ActivityScanCursor>& cursor)
{
    using nlohmann::json;

    const auto inventory = activityPublicAccountIds(accounts);

    if (!inventory || !activityValidScope(scope) ||
        (cursor && !validActivityScanCursor(*cursor)))
        return std::nullopt;

    const auto projected = reconcileActivity(
        scope, {}, observations);

    if (!projected || projected->rejected_observations != 0)
        return std::nullopt;

    const auto owns = [&](const std::string& account) {
        return std::binary_search(
            inventory->begin(), inventory->end(), account);
    };

    json rows = json::array();

    for (const auto& [hash, record] : projected->transactions) {
        bool relevant = false;
        json evidence = json::array();

        for (const auto& item : record.observations) {
            json entry{
                {"endpointId", item.endpoint_id},
                {"inclusion", nullptr},
                {"receipt", nullptr},
                {"nativeTransfer", nullptr}
            };

            if (item.inclusion) {
                const auto& i = *item.inclusion;

                entry["inclusion"] = {
                    {"blockId", std::to_string(i.block_id)},
                    {"blockHash", i.block_hash},
                    {"transactionIndex",
                        std::to_string(i.transaction_index)}
                };
            }

            if (item.receipt) {
                const auto& r = *item.receipt;

                entry["receipt"] = {
                    {"outcome",
                        r.outcome == ActivityReceiptOutcome::Applied
                            ? "applied" : "reverted"},
                    {"chargedFee", r.charged_fee}
                };
            }

            if (item.native_transfer) {
                const auto& t = *item.native_transfer;

                const bool sender = owns(t.sender);
                const bool recipient = owns(t.recipient);

                relevant = relevant || sender || recipient;

                entry["nativeTransfer"] = {
                    {"sender", t.sender},
                    {"recipient", t.recipient},
                    {"amountLe16Hex", t.amount_le16_hex},
                    {"feePayer",
                        t.fee_payer ? json(*t.fee_payer)
                                    : json(nullptr)},
                    {"feePayerOwned",
                        t.fee_payer ? json(owns(*t.fee_payer))
                                    : json(nullptr)},
                    {"direction",
                        sender && recipient ? "self" :
                        sender ? "outgoing" :
                        recipient ? "incoming" : "unrelated"}
                };
            }

            evidence.push_back(std::move(entry));
        }

        if (!relevant)
            continue;

        rows.push_back({
            {"txHash", hash},
            {"inclusionConflict", record.inclusion_conflict},
            {"receiptConflict", record.receipt_conflict},
            {"transferConflict", record.native_transfer_conflict},
            {"creditDelivery", "unverified"},
            {"observations", std::move(evidence)}
        });
    }

    json coverage = nullptr;

    if (cursor) {
        coverage = {
            {"endpointId", cursor->endpoint_id},
            {"firstBlock", std::to_string(cursor->first_block)},
            {"lastBlock", std::to_string(cursor->last_block)},
            {"lastHash", cursor->last_hash},
            {"inventoryMatches",
                cursor->public_accounts == *inventory},
            {"unsupportedUserTransactions",
                std::to_string(cursor->unsupported_user_transactions)}
        };
    }

    return json{
        {"ok", true},
        {"zoneId", scope.zone},
        {"source", "persisted_sequencer_observations"},
        {"finality", "unproven"},
        {"blockZoneBinding", "unbound"},
        {"completeHistory", false},
        {"coverage", std::move(coverage)},
        {"transactions", std::move(rows)}
    };
}

} // namespace field

#ifndef FIELD_ACTIVITY_RECONCILIATION_H
#define FIELD_ACTIVITY_RECONCILIATION_H

#include "transaction_request_store.h"

#include <algorithm>
#include <cstdint>
#include <map>
#include <optional>
#include <string>
#include <vector>

namespace field {

// Internal scope, supplied by the trusted wallet context.
// A zone identifier alone does not authenticate chain evidence.
struct ActivityScope {
    std::string wallet;
    std::string zone;

    bool operator==(const ActivityScope&) const = default;
};

inline std::optional<std::string> activityCanonicalHash(
    std::string value)
{
    if (value.size() != 64)
        return std::nullopt;

    for (char& c : value) {
        if (c >= 'A' && c <= 'F')
            c = static_cast<char>(c - 'A' + 'a');

        if (!((c >= 'a' && c <= 'f') ||
              (c >= '0' && c <= '9')))
            return std::nullopt;
    }

    return value;
}

// Canonical decimal u128; never convert monetary values to double.
inline bool activityValidU128(const std::string& value)
{
    static const std::string maximum =
        "340282366920938463463374607431768211455";

    if (value.empty() || value.size() > maximum.size())
        return false;

    if (value.size() > 1 && value.front() == '0')
        return false;

    if (!std::all_of(value.begin(), value.end(),
            [](char c) { return c >= '0' && c <= '9'; }))
        return false;

    return value.size() < maximum.size() || value <= maximum;
}

// References the existing journal. Never authorizes execution.
struct ActivityLocalRef {
    std::string wallet;
    std::uint64_t request_id = 0;

    // Unknown historical zones remain unknown.
    std::optional<std::string> zone;

    // Only supplied from validated local transaction evidence.
    // Unverified diagnostic hashes must never populate this field.
    std::optional<std::string> link_hash;

    TransactionRequestStatus status =
        TransactionRequestStatus::Pending;

    bool quarantined = false;

    bool operator==(const ActivityLocalRef&) const = default;
};

enum class ActivityReceiptOutcome {
    Applied,
    Reverted
};

// Sequencer-reported evidence, not authenticated finality.
struct ActivityInclusion {
    std::uint64_t block_id = 0;
    std::string block_hash;
    std::uint64_t transaction_index = 0;

    bool operator==(const ActivityInclusion&) const = default;
};

struct ActivityReceipt {
    std::string tx_hash;
    ActivityReceiptOutcome outcome =
        ActivityReceiptOutcome::Applied;

    std::string charged_fee;

    bool operator==(const ActivityReceipt&) const = default;
};

// Public transfer instruction details, not a balance credit.
struct ActivityNativeTransfer {
    std::string sender;
    std::string recipient;
    std::string amount_le16_hex;
    std::optional<std::string> fee_payer;

    bool operator==(const ActivityNativeTransfer&) const = default;
};

struct ActivityObservation {
    ActivityScope scope;
    std::string tx_hash;
    std::string endpoint_id;

    std::optional<ActivityInclusion> inclusion;
    std::optional<ActivityReceipt> receipt;
    std::optional<ActivityNativeTransfer> native_transfer = std::nullopt;

    bool operator==(const ActivityObservation&) const = default;
};

inline bool normalizeActivityObservation(
    ActivityObservation& observation)
{
    const auto hash =
        activityCanonicalHash(observation.tx_hash);

    if (!hash || observation.endpoint_id.empty() ||
        (!observation.inclusion && !observation.receipt))
        return false;

    observation.tx_hash = *hash;

    if (observation.inclusion) {
        auto& inclusion = *observation.inclusion;
        const auto block_hash =
            activityCanonicalHash(inclusion.block_hash);

        if (!block_hash || inclusion.block_id == 0)
            return false;

        inclusion.block_hash = *block_hash;
    }

    if (observation.receipt) {
        auto& receipt = *observation.receipt;
        const auto receipt_hash =
            activityCanonicalHash(receipt.tx_hash);

        if (!receipt_hash || *receipt_hash != *hash ||
            !activityValidU128(receipt.charged_fee))
            return false;

        if (receipt.outcome != ActivityReceiptOutcome::Applied &&
            receipt.outcome != ActivityReceiptOutcome::Reverted)
            return false;

        receipt.tx_hash = *receipt_hash;
    }

    if (observation.native_transfer) {
        auto& transfer = *observation.native_transfer;

        const auto sender = activityCanonicalHash(transfer.sender);
        const auto recipient = activityCanonicalHash(transfer.recipient);

        if (!sender || !recipient ||
            !observation.inclusion || !observation.receipt ||
            transfer.amount_le16_hex.size() != 32)
            return false;

        transfer.sender = *sender;
        transfer.recipient = *recipient;

        for (char& c : transfer.amount_le16_hex) {
            if (c >= 'A' && c <= 'F')
                c = static_cast<char>(c - 'A' + 'a');

            if (!((c >= 'a' && c <= 'f') ||
                  (c >= '0' && c <= '9')))
                return false;
        }

        if (transfer.fee_payer) {
            const auto payer =
                activityCanonicalHash(*transfer.fee_payer);

            if (!payer)
                return false;

            transfer.fee_payer = *payer;
        }
    }

    return true;
}

struct ActivityRecord {
    std::string tx_hash;
    std::vector<ActivityObservation> observations;
    std::vector<ActivityLocalRef> local_requests;

    bool inclusion_conflict = false;
    bool receipt_conflict = false;
    bool native_transfer_conflict = false;
    bool ambiguous_local_link = false;
};

struct ActivityProjection {
    ActivityScope scope;

    // Transaction identity is (scope.wallet, scope.zone, hash).
    std::map<std::string, ActivityRecord> transactions;

    // Includes pending, quarantined and historically unbound requests.
    std::vector<ActivityLocalRef> unlinked_requests;

    std::size_t rejected_observations = 0;
};

inline bool activityLinkable(const ActivityLocalRef& local)
{
    return !local.quarantined &&
        (local.status == TransactionRequestStatus::Succeeded ||
         local.status == TransactionRequestStatus::Included ||
         local.status == TransactionRequestStatus::Indeterminate);
}

// Pure projection. Does not mutate the journal, wallet or network.
// The future ingestion layer must establish account relevance,
// verified context and bounded resource usage before calling this.
inline std::optional<ActivityProjection> reconcileActivity(
    const ActivityScope& scope,
    const std::vector<ActivityLocalRef>& locals,
    const std::vector<ActivityObservation>& observations)
{
    if (scope.wallet.empty() || scope.zone.empty())
        return std::nullopt;

    ActivityProjection result;
    result.scope = scope;

    for (auto observation : observations) {
        if (!(observation.scope == scope))
            continue;

        if (!normalizeActivityObservation(observation)) {
            ++result.rejected_observations;
            continue;
        }

        auto& record = result.transactions[observation.tx_hash];
        record.tx_hash = observation.tx_hash;

        if (std::find(record.observations.begin(),
                      record.observations.end(), observation)
                != record.observations.end())
            continue;

        for (const auto& previous : record.observations) {
            if (previous.inclusion && observation.inclusion &&
                *previous.inclusion != *observation.inclusion)
                record.inclusion_conflict = true;

            if (previous.receipt && observation.receipt &&
                *previous.receipt != *observation.receipt)
                record.receipt_conflict = true;

            if (previous.native_transfer && observation.native_transfer &&
                *previous.native_transfer != *observation.native_transfer)
                record.native_transfer_conflict = true;
        }

        record.observations.push_back(std::move(observation));
    }

    std::map<std::uint64_t, ActivityLocalRef> seen;

    for (auto local : locals) {
        if (local.wallet != scope.wallet ||
            (local.zone && *local.zone != scope.zone))
            continue;

        if (local.request_id == 0)
            return std::nullopt;

        if (local.link_hash)
            local.link_hash =
                activityCanonicalHash(*local.link_hash);

        const auto [position, inserted] =
            seen.emplace(local.request_id, local);

        if (!inserted) {
            if (!(position->second == local))
                return std::nullopt;
            continue;
        }

        if (local.zone && local.link_hash &&
            activityLinkable(local)) {
            auto found = result.transactions.find(*local.link_hash);

            if (found != result.transactions.end()) {
                auto& record = found->second;
                record.local_requests.push_back(local);
                record.ambiguous_local_link =
                    record.local_requests.size() > 1;
                continue;
            }
        }

        result.unlinked_requests.push_back(std::move(local));
    }

    return result;
}

} // namespace field

#endif

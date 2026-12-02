#ifndef FIELD_TRANSACTION_STATE_H
#define FIELD_TRANSACTION_STATE_H

#include "transaction_request_repository.h"

#include <filesystem>
#include <mutex>
#include <set>
#include <optional>
#include <string>
#include <utility>
#include <vector>

namespace field {

enum class TransactionStateStatus {
    Uninitialized,
    Ready,
    InvalidStore,
    IoError,
};

class TransactionState {
public:
    void initialize(
        const std::filesystem::path& persistence_dir)
    {
        std::lock_guard<std::mutex> lock(
            mutex_);

        store_ = TransactionRequestStore{};
        repository_.reset();
        status_ =
            TransactionStateStatus::Uninitialized;

        if (persistence_dir.empty())
            return;

        repository_.emplace(
            persistence_dir /
                "transactions.json");

        const TransactionLoadResult result =
            repository_->load();

        switch (result.status) {
        case TransactionLoadStatus::NotFound:
            status_ =
                TransactionStateStatus::Ready;
            return;

        case TransactionLoadStatus::Invalid:
            status_ =
                TransactionStateStatus::InvalidStore;
            return;

        case TransactionLoadStatus::IoError:
            status_ =
                TransactionStateStatus::IoError;
            return;

        case TransactionLoadStatus::Loaded:
            break;
        }

        TransactionRequestStore candidate =
            result.store;

        bool recovered_execution = false;

        for (const auto& request :
             candidate.all()) {
            if (request.status !=
                TransactionRequestStatus::
                    Executing) {
                continue;
            }

            if (!candidate.markIndeterminate(
                    request.id,
                    "recovered_after_restart")) {
                status_ =
                    TransactionStateStatus::
                        InvalidStore;
                return;
            }

            recovered_execution = true;
        }

        if (recovered_execution &&
            !repository_->save(candidate)) {
            status_ =
                TransactionStateStatus::IoError;
            return;
        }

        store_ = std::move(candidate);
        status_ =
            TransactionStateStatus::Ready;
    }

    bool ready() const
    {
        std::lock_guard<std::mutex> lock(
            mutex_);

        return status_ ==
            TransactionStateStatus::Ready;
    }

    TransactionStateStatus status() const
    {
        std::lock_guard<std::mutex> lock(
            mutex_);
        return status_;
    }

    std::optional<TransactionRequest> find(
        std::uint64_t id) const
    {
        std::lock_guard<std::mutex> lock(
            mutex_);

        if (status_ !=
            TransactionStateStatus::Ready) {
            return std::nullopt;
        }

        return store_.find(id);
    }

    std::vector<TransactionRequest> all() const
    {
        std::lock_guard<std::mutex> lock(
            mutex_);

        if (status_ !=
            TransactionStateStatus::Ready) {
            return {};
        }

        return store_.all();
    }

    std::optional<std::uint64_t>
    createWalletPublicTransfer(
        const std::string& account_id,
        const std::string& destination_account_id,
        const std::string& amount_le16_hex,
        SigningSource signing_source,
        const std::string& wallet_storage_path = {})
    {
        std::lock_guard<std::mutex> lock(mutex_);

        if (!writable())
            return std::nullopt;

        // Reuse an identical pending wallet-owned request atomically.
        // Provider requests and nonpending requests are never reused.
        for (const auto& request : store_.all()) {
            if (request.origin == TransactionOrigin::Wallet &&
                request.status == TransactionRequestStatus::Pending &&
                request.account_id == account_id &&
                request.destination_account_id == destination_account_id &&
                request.amount_le16_hex == amount_le16_hex &&
                request.signing_source == signing_source &&
                request.wallet_storage_path == wallet_storage_path) {
                return request.id;
            }
        }

        TransactionRequestStore candidate = store_;

        const auto id = candidate.createWalletPublicTransfer(
            account_id,
            destination_account_id,
            amount_le16_hex,
            signing_source,
            wallet_storage_path);

        if (!id.has_value() ||
            !repository_->save(candidate)) {
            return std::nullopt;
        }

        store_ = std::move(candidate);
        return id;
    }

    std::optional<std::uint64_t>
    createPublicTransfer(
        const std::string& caller_key,
        const std::string& module_name,
        const std::string& module_instance,
        const std::string& account_id,
        const std::string& destination_account_id,
        const std::string& amount_le16_hex,
        SigningSource signing_source,
        const std::string& wallet_storage_path = {})
    {
        std::lock_guard<std::mutex> lock(
            mutex_);

        if (!writable())
            return std::nullopt;

        TransactionRequestStore candidate =
            store_;

        const auto id =
            candidate.createPublicTransfer(
                caller_key,
                module_name,
                module_instance,
                account_id,
                destination_account_id,
                amount_le16_hex,
                signing_source,
                wallet_storage_path);

        if (!id.has_value() ||
            !repository_->save(candidate)) {
            return std::nullopt;
        }

        store_ = std::move(candidate);
        return id;
    }

    std::optional<std::uint64_t>
    createPrivateToPublicTransfer(
        const std::string& caller_key,
        const std::string& module_name,
        const std::string& module_instance,
        const std::string& account_id,
        const std::string& destination_account_id,
        const std::string& amount_le16_hex,
        SigningSource signing_source,
        const std::string& wallet_storage_path = {})
    {
        std::lock_guard<std::mutex> lock(
            mutex_);

        if (!writable())
            return std::nullopt;

        TransactionRequestStore candidate =
            store_;

        const auto id =
            candidate.createPrivateToPublicTransfer(
                caller_key,
                module_name,
                module_instance,
                account_id,
                destination_account_id,
                amount_le16_hex,
                signing_source,
                wallet_storage_path);

        if (!id.has_value() ||
            !repository_->save(candidate)) {
            return std::nullopt;
        }

        store_ = std::move(candidate);
        return id;
    }

    std::optional<std::uint64_t>
    createPublicToOwnedPrivateTransfer(
        const std::string& caller_key,
        const std::string& module_name,
        const std::string& module_instance,
        const std::string& account_id,
        const std::string& destination_account_id,
        const std::string& amount_le16_hex,
        SigningSource signing_source,
        const std::string& wallet_storage_path = {})
    {
        std::lock_guard<std::mutex> lock(
            mutex_);

        if (!writable())
            return std::nullopt;

        TransactionRequestStore candidate =
            store_;

        const auto id =
            candidate.
                createPublicToOwnedPrivateTransfer(
                    caller_key,
                    module_name,
                    module_instance,
                    account_id,
                    destination_account_id,
                    amount_le16_hex,
                    signing_source,
                    wallet_storage_path);

        if (!id.has_value() ||
            !repository_->save(candidate)) {
            return std::nullopt;
        }

        store_ = std::move(candidate);
        return id;
    }

    std::optional<std::uint64_t>
    createPrivateToOwnedPrivateTransfer(
        const std::string& caller_key,
        const std::string& module_name,
        const std::string& module_instance,
        const std::string& account_id,
        const std::string& destination_account_id,
        const std::string& amount_le16_hex,
        SigningSource signing_source,
        const std::string& wallet_storage_path = {})
    {
        std::lock_guard<std::mutex> lock(
            mutex_);

        if (!writable())
            return std::nullopt;

        TransactionRequestStore candidate =
            store_;

        const auto id =
            candidate.
                createPrivateToOwnedPrivateTransfer(
                    caller_key,
                    module_name,
                    module_instance,
                    account_id,
                    destination_account_id,
                    amount_le16_hex,
                    signing_source,
                    wallet_storage_path);

        if (!id.has_value() ||
            !repository_->save(candidate)) {
            return std::nullopt;
        }

        store_ = std::move(candidate);
        return id;
    }

    bool beginExecution(std::uint64_t id)
    {
        if (isQuarantined(id))
            return false;
        return persistMutation(
            [id](TransactionRequestStore& store) {
                return store.beginExecution(id);
            });
    }

    // In-memory only. A request that may have been broadcast (a dry run
    // returned a hash) but whose indeterminate record could not be
    // persisted stays Pending in memory; quarantine keeps it from ever being
    // executed or reviewed again in this process. After a restart the
    // journal is authoritative again.
    void quarantine(std::uint64_t id)
    {
        std::lock_guard<std::mutex> lock(mutex_);
        quarantined_.insert(id);
    }

    bool isQuarantined(std::uint64_t id) const
    {
        std::lock_guard<std::mutex> lock(mutex_);
        return quarantined_.count(id) != 0;
    }

    bool markSucceeded(
        std::uint64_t id,
        const std::string& result)
    {
        return persistMutation(
            [&result, id](
                TransactionRequestStore& store) {
                return store.markSucceeded(
                    id,
                    result);
            });
    }

    bool markExecutionFailed(
        std::uint64_t id,
        const std::string& result)
    {
        return persistMutation(
            [&result, id](
                TransactionRequestStore& store) {
                return store.markExecutionFailed(
                    id,
                    result);
            });
    }

    bool markIndeterminate(
        std::uint64_t id,
        const std::string& result)
    {
        return persistMutation(
            [&result, id](
                TransactionRequestStore& store) {
                return store.markIndeterminate(
                    id,
                    result);
            });
    }

    bool attachFeeReview(
        std::uint64_t id,
        const std::string& wallet_storage_path,
        const FeeReview& review)
    {
        // A quarantined request must stay visible as possibly sent.
        if (isQuarantined(id))
            return false;
        return persistMutation(
            [&](TransactionRequestStore& store) {
                return store.attachFeeReview(id, wallet_storage_path, review);
            });
    }

    bool markIncluded(std::uint64_t id)
    {
        return persistMutation(
            [id](TransactionRequestStore& store) {
                return store.markIncluded(id);
            });
    }

    bool cancelWalletPending(std::uint64_t id)
    {
        // A quarantined request must stay visible as possibly sent.
        if (isQuarantined(id))
            return false;
        return persistMutation(
            [id](TransactionRequestStore& store) {
                return store.cancelWalletPending(id);
            });
    }

    bool reject(std::uint64_t id)
    {
        // A quarantined request must stay visible as possibly sent.
        if (isQuarantined(id))
            return false;
        return persistMutation(
            [id](TransactionRequestStore& store) {
                return store.reject(id);
            });
    }

private:
    bool writable() const
    {
        return status_ ==
                   TransactionStateStatus::Ready &&
               repository_.has_value();
    }

    template <typename Mutation>
    bool persistMutation(Mutation mutation)
    {
        std::lock_guard<std::mutex> lock(
            mutex_);

        if (!writable())
            return false;

        TransactionRequestStore candidate =
            store_;

        if (!mutation(candidate))
            return false;

        if (!repository_->save(candidate))
            return false;

        store_ = std::move(candidate);
        return true;
    }

    mutable std::mutex mutex_;

    TransactionStateStatus status_ =
        TransactionStateStatus::Uninitialized;

    TransactionRequestStore store_;

    std::set<std::uint64_t> quarantined_;

    std::optional<
        TransactionRequestRepository>
        repository_;
};

} // namespace field

#endif

#ifndef FIELD_TRANSACTION_STATE_H
#define FIELD_TRANSACTION_STATE_H

#include "transaction_request_repository.h"
#include "transfer_identity.h"

#include <nlohmann/json.hpp>

#include <filesystem>
#include <fstream>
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
        quarantined_.clear();
        quarantine_records_ = nlohmann::json::array();
        unmatched_quarantine_ = 0;
        unsafe_ = false;
        status_ =
            TransactionStateStatus::Uninitialized;

        if (persistence_dir.empty())
            return;

        quarantine_path_ = persistence_dir / "transactions.quarantine.json";

        repository_.emplace(
            persistence_dir /
                "transactions.json");

        const TransactionLoadResult result =
            repository_->load();

        TransactionRequestStore candidate;

        switch (result.status) {
        case TransactionLoadStatus::NotFound:
            break;

        case TransactionLoadStatus::Invalid:
            status_ =
                TransactionStateStatus::InvalidStore;
            return;

        case TransactionLoadStatus::IoError:
            status_ =
                TransactionStateStatus::IoError;
            return;

        case TransactionLoadStatus::Loaded:
            candidate = result.store;
            break;
        }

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
                    kRecoveredAfterRestart)) {
                status_ =
                    TransactionStateStatus::
                        InvalidStore;
                return;
            }

            recovered_execution = true;
        }

        // Possible broadcasts that could not be journaled last time.
        bool recovered_quarantine = false;
        if (!applyQuarantineRecords(candidate, recovered_quarantine)) {
            status_ =
                TransactionStateStatus::InvalidStore;
            return;
        }

        if ((recovered_execution || recovered_quarantine) &&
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

    std::optional<std::uint64_t> createWalletTokenTransfer(
        const std::string& sender,
        const std::string& recipient,
        const std::string& definition,
        const std::string& program,
        const std::string& amount,
        const std::string& storage,
        std::optional<std::uint64_t>* blocking_request = nullptr)
    {
        std::lock_guard<std::mutex> lock(mutex_);

        if (blocking_request)
            blocking_request->reset();

        if (!writable() || unsafe_)
            return std::nullopt;

        TransactionRequestStore candidate = store_;

        const auto id = candidate.createWalletTokenTransfer(
            sender, recipient, definition, program, amount, storage);

        if (!id)
            return std::nullopt;

        const auto request = candidate.find(*id);

        if (!request)
            return std::nullopt;

        const auto blocked = equivalentUnresolvedLocked(
            store_, *request, 0);

        if (blocked) {
            if (blocking_request)
                *blocking_request = blocked;
            return std::nullopt;
        }

        const auto wanted = transferIdentity(*request, "");

        if (!wanted)
            return std::nullopt;

        for (const auto& existing : store_.all()) {
            if (existing.status != TransactionRequestStatus::Pending)
                continue;

            const auto identity = transferIdentity(existing, "");

            if (identity && *identity == *wanted)
                return existing.id;
        }

        if (!repository_->save(candidate))
            return std::nullopt;

        store_ = std::move(candidate);
        return id;
    }

    std::optional<std::uint64_t>
    createWalletTokenInitializeHolding(
        const std::string& account_id,
        const std::string& definition_id,
        const std::string& program_id,
        const std::string& wallet_storage_path,
        std::optional<std::uint64_t>* blocking_request = nullptr)
    {
        std::lock_guard<std::mutex> lock(mutex_);

        if (blocking_request)
            blocking_request->reset();

        if (!writable() || unsafe_)
            return std::nullopt;

        TransactionRequest request;
        request.origin = TransactionOrigin::Wallet;
        request.kind = TransactionRequestKind::TokenInitializeHolding;
        request.account_kind = AccountKind::Public;
        request.signing_source = SigningSource::Software;
        request.wallet_storage_path = wallet_storage_path;
        request.account_id = account_id;
        request.token_definition_id = definition_id;
        request.token_program_id = program_id;

        if (!isValidTokenInitializationRequest(request))
            return std::nullopt;

        if (const auto blocking =
                equivalentUnresolvedLocked(store_, request, 0)) {
            if (blocking_request)
                *blocking_request = blocking;
            return std::nullopt;
        }

        for (const auto& existing : store_.all()) {
            if (existing.kind != request.kind ||
                existing.status != TransactionRequestStatus::Pending ||
                existing.wallet_storage_path != wallet_storage_path ||
                existing.account_id != account_id ||
                existing.token_program_id != program_id)
                continue;

            if (existing.token_definition_id == definition_id)
                return existing.id;

            if (blocking_request)
                *blocking_request = existing.id;
            return std::nullopt;
        }

        TransactionRequestStore candidate = store_;

        const auto id = candidate.createWalletTokenInitializeHolding(
            account_id, definition_id, program_id, wallet_storage_path);

        if (!id.has_value() || !repository_->save(candidate))
            return std::nullopt;

        store_ = std::move(candidate);
        return id;
    }

    std::optional<std::uint64_t>
    createWalletShieldingTransfer(
        const std::string& account_id,
        const std::string& destination_account_id,
        const std::string& amount_le16_hex,
        const std::string& wallet_storage_path,
        std::optional<std::uint64_t>* equivalent_unresolved = nullptr)
    {
        std::lock_guard<std::mutex> lock(mutex_);

        if (!writable())
            return std::nullopt;

        TransactionRequest proposed;
        proposed.origin = TransactionOrigin::Wallet;
        proposed.wallet_storage_path = wallet_storage_path;
        proposed.kind =
            TransactionRequestKind::PublicToOwnedPrivateNativeTransfer;
        proposed.account_kind = AccountKind::Public;
        proposed.signing_source = SigningSource::Software;
        proposed.account_id = account_id;
        proposed.destination_account_id = destination_account_id;
        proposed.amount_le16_hex = amount_le16_hex;

        if (!isValidWalletShieldingRequest(proposed))
            return std::nullopt;

        if (const auto blocking =
                equivalentUnresolvedLocked(store_, proposed, 0)) {
            if (equivalent_unresolved)
                *equivalent_unresolved = blocking;
            return std::nullopt;
        }

        for (const auto& request : store_.all()) {
            if (request.origin == TransactionOrigin::Wallet &&
                request.status == TransactionRequestStatus::Pending &&
                request.kind == proposed.kind &&
                request.account_kind == proposed.account_kind &&
                request.account_id == account_id &&
                request.destination_account_id == destination_account_id &&
                request.amount_le16_hex == amount_le16_hex &&
                request.destination_initial_key.empty() &&
                request.signing_source == SigningSource::Software &&
                request.wallet_storage_path == wallet_storage_path) {
                return request.id;
            }
        }

        TransactionRequestStore candidate = store_;
        const auto id = candidate.createWalletShieldingTransfer(
            account_id, destination_account_id, amount_le16_hex,
            wallet_storage_path);

        if (!id.has_value() || !repository_->save(candidate))
            return std::nullopt;

        store_ = std::move(candidate);
        return id;
    }

    // Owned private-to-owned private: same duplicate refusal and pending
    // reuse as shielding, for the private route.
    std::optional<std::uint64_t>
    createWalletPrivateTransfer(
        const std::string& account_id,
        const std::string& destination_account_id,
        const std::string& amount_le16_hex,
        const std::string& wallet_storage_path,
        std::optional<std::uint64_t>* equivalent_unresolved = nullptr)
    {
        std::lock_guard<std::mutex> lock(mutex_);

        if (!writable())
            return std::nullopt;

        TransactionRequest proposed;
        proposed.origin = TransactionOrigin::Wallet;
        proposed.wallet_storage_path = wallet_storage_path;
        proposed.kind =
            TransactionRequestKind::PrivateToOwnedPrivateNativeTransfer;
        proposed.account_kind = AccountKind::Private;
        proposed.signing_source = SigningSource::Software;
        proposed.account_id = account_id;
        proposed.destination_account_id = destination_account_id;
        proposed.amount_le16_hex = amount_le16_hex;

        if (!isValidWalletPrivateTransferRequest(proposed))
            return std::nullopt;

        if (const auto blocking =
                equivalentUnresolvedLocked(store_, proposed, 0)) {
            if (equivalent_unresolved)
                *equivalent_unresolved = blocking;
            return std::nullopt;
        }

        for (const auto& request : store_.all()) {
            if (request.origin == TransactionOrigin::Wallet &&
                request.status == TransactionRequestStatus::Pending &&
                request.kind == proposed.kind &&
                request.account_kind == proposed.account_kind &&
                request.account_id == account_id &&
                request.destination_account_id == destination_account_id &&
                request.amount_le16_hex == amount_le16_hex &&
                request.destination_initial_key.empty() &&
                request.signing_source == SigningSource::Software &&
                request.wallet_storage_path == wallet_storage_path) {
                return request.id;
            }
        }

        TransactionRequestStore candidate = store_;
        const auto id = candidate.createWalletPrivateTransfer(
            account_id, destination_account_id, amount_le16_hex,
            wallet_storage_path);

        if (!id.has_value() || !repository_->save(candidate))
            return std::nullopt;

        store_ = std::move(candidate);
        return id;
    }

    // Owned private -> owned public (deshielding): same duplicate refusal and
    // pending reuse as the private route.
    std::optional<std::uint64_t>
    createWalletDeshieldingTransfer(
        const std::string& account_id,
        const std::string& destination_account_id,
        const std::string& amount_le16_hex,
        const std::string& wallet_storage_path,
        std::optional<std::uint64_t>* equivalent_unresolved = nullptr)
    {
        std::lock_guard<std::mutex> lock(mutex_);

        if (!writable())
            return std::nullopt;

        TransactionRequest proposed;
        proposed.origin = TransactionOrigin::Wallet;
        proposed.wallet_storage_path = wallet_storage_path;
        proposed.kind =
            TransactionRequestKind::PrivateToPublicNativeTransfer;
        proposed.account_kind = AccountKind::Private;
        proposed.signing_source = SigningSource::Software;
        proposed.account_id = account_id;
        proposed.destination_account_id = destination_account_id;
        proposed.amount_le16_hex = amount_le16_hex;

        if (!isValidWalletDeshieldingRequest(proposed))
            return std::nullopt;

        if (const auto blocking =
                equivalentUnresolvedLocked(store_, proposed, 0)) {
            if (equivalent_unresolved)
                *equivalent_unresolved = blocking;
            return std::nullopt;
        }

        for (const auto& request : store_.all()) {
            if (request.origin == TransactionOrigin::Wallet &&
                request.status == TransactionRequestStatus::Pending &&
                request.kind == proposed.kind &&
                request.account_kind == proposed.account_kind &&
                request.account_id == account_id &&
                request.destination_account_id == destination_account_id &&
                request.amount_le16_hex == amount_le16_hex &&
                request.destination_initial_key.empty() &&
                request.signing_source == SigningSource::Software &&
                request.wallet_storage_path == wallet_storage_path) {
                return request.id;
            }
        }

        TransactionRequestStore candidate = store_;
        const auto id = candidate.createWalletDeshieldingTransfer(
            account_id, destination_account_id, amount_le16_hex,
            wallet_storage_path);

        if (!id.has_value() || !repository_->save(candidate))
            return std::nullopt;

        store_ = std::move(candidate);
        return id;
    }

    std::optional<std::uint64_t>
    createWalletPublicTransfer(
        const std::string& account_id,
        const std::string& destination_account_id,
        const std::string& amount_le16_hex,
        SigningSource signing_source,
        const std::string& wallet_storage_path = {},
        std::optional<std::uint64_t>* equivalent_unresolved = nullptr,
        const std::string& destination_initial_key = {})
    {
        std::lock_guard<std::mutex> lock(mutex_);

        if (!writable())
            return std::nullopt;

        // Refuse a transfer equivalent to one whose outcome is unresolved or
        // already submitted, under the same lock as the creation itself.
        {
            TransactionRequest candidate;
            candidate.origin = TransactionOrigin::Wallet;
            candidate.wallet_storage_path = wallet_storage_path;
            candidate.kind = TransactionRequestKind::PublicNativeTransfer;
            candidate.account_kind = AccountKind::Public;
            candidate.account_id = account_id;
            candidate.destination_account_id = destination_account_id;
            candidate.amount_le16_hex = amount_le16_hex;
            if (const auto blocking = equivalentUnresolvedLocked(store_, candidate, 0)) {
                if (equivalent_unresolved)
                    *equivalent_unresolved = blocking;
                return std::nullopt;
            }
        }

        // Reuse an identical pending wallet-owned request atomically.
        // Provider requests and nonpending requests are never reused.
        for (const auto& request : store_.all()) {
            if (request.origin == TransactionOrigin::Wallet &&
                request.status == TransactionRequestStatus::Pending &&
                request.kind == TransactionRequestKind::PublicNativeTransfer &&
                request.account_id == account_id &&
                request.destination_account_id == destination_account_id &&
                request.amount_le16_hex == amount_le16_hex &&
                request.destination_initial_key == destination_initial_key &&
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
            wallet_storage_path,
            destination_initial_key);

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

    // ---- Field-local exclusive operation slot ----
    //
    // At most one execution, final fee re-check, fee review dry run or wallet
    // lifecycle change runs at a time in this Field process. Entering never
    // waits: a second operation, including one dispatched re-entrantly on the
    // same thread while the first waits on LEZ Core, is refused at once.
    //
    // This serializes Field's own calls only. LEZ Core is shared: another
    // module that the access policy lets call lez_core directly can still
    // sign and submit from the same wallet concurrently, and Field cannot
    // see or prevent that (docs/BASECAMP_SECURITY.md).
    bool tryEnterExclusive()
    {
        std::lock_guard<std::mutex> lock(mutex_);
        if (exclusive_busy_)
            return false;
        exclusive_busy_ = true;
        return true;
    }

    void leaveExclusive()
    {
        std::lock_guard<std::mutex> lock(mutex_);
        exclusive_busy_ = false;
    }

    bool exclusiveBusy() const
    {
        std::lock_guard<std::mutex> lock(mutex_);
        return exclusive_busy_;
    }

    // The durable safety barrier: the request is journaled as Executing
    // before any call that could broadcast it (the final dry run and the
    // submission). A crash or a failure to record the outcome afterwards
    // leaves it Executing on disk, and initialize() turns that into
    // Indeterminate, which is never executed again.
    //
    // It also refuses, in the same locked step, a request equivalent to
    // another whose outcome is unresolved or already submitted
    // (transfer_identity.h), so two equivalent requests can never both
    // reach a call that could broadcast.
    bool beginExecution(std::uint64_t id)
    {
        if (isQuarantined(id) || executionUnsafe())
            return false;
        return persistMutation(
            [this, id](TransactionRequestStore& store) {
                const auto request = store.find(id);
                if (request.has_value() &&
                    equivalentUnresolvedLocked(store, *request, id).has_value())
                    return false;
                return store.beginExecution(id);
            });
    }

    // The request (other than `id` itself) whose transfer is equivalent to
    // request `id` and whose outcome is unresolved or submitted, if any.
    std::optional<std::uint64_t> equivalentUnresolvedTransfer(std::uint64_t id) const
    {
        std::lock_guard<std::mutex> lock(mutex_);
        const auto request = store_.find(id);
        if (!request.has_value())
            return std::nullopt;
        return equivalentUnresolvedLocked(store_, *request, id);
    }

    // A request that may have been broadcast (a dry run returned a hash)
    // but whose indeterminate record could not be journaled. It is blocked
    // in memory at once and recorded in a separate durable sidecar file,
    // which the next initialize() applies to the journal, so the block
    // survives a restart. If the sidecar cannot be written either, every
    // execution is refused for the rest of the process. Returns whether the
    // quarantine was made durable.
    bool quarantine(std::uint64_t id, const std::string& evidence)
    {
        std::lock_guard<std::mutex> lock(mutex_);
        quarantined_.insert(id);

        nlohmann::json record;
        record["id"] = id;
        if (const auto request = store_.find(id)) {
            record["walletStoragePath"] = request->wallet_storage_path;
            record["accountId"] = request->account_id;
            record["destinationAccountId"] = request->destination_account_id;
            record["amountLe16Hex"] = request->amount_le16_hex;
            if (request->kind == TransactionRequestKind::TokenInitializeHolding ||
                request->kind == TransactionRequestKind::TokenTransfer) {
                record["kind"] =
                    request->kind == TransactionRequestKind::TokenTransfer
                        ? "token_transfer" : "token_initialize_holding";
                record["tokenDefinitionId"] = request->token_definition_id;
                record["tokenProgramId"] = request->token_program_id;
            }
        }
        record["evidence"] = evidence;

        nlohmann::json records = quarantine_records_;
        records.push_back(std::move(record));
        if (quarantine_path_.empty() ||
            !writeFileDurably(quarantine_path_, records.dump(2) + "\n")) {
            unsafe_ = true;
            return false;
        }
        quarantine_records_ = std::move(records);
        return true;
    }

    // Set when a possible broadcast could be recorded nowhere: no execution
    // may start in this process.
    bool executionUnsafe() const
    {
        std::lock_guard<std::mutex> lock(mutex_);
        return unsafe_;
    }

    // Sidecar records whose request is no longer in the journal (for example
    // a journal older than the request). Kept on disk; surfaced for review.
    std::size_t unmatchedQuarantineCount() const
    {
        std::lock_guard<std::mutex> lock(mutex_);
        return unmatched_quarantine_;
    }

    bool isQuarantined(std::uint64_t id) const
    {
        std::lock_guard<std::mutex> lock(mutex_);
        return quarantined_.count(id) != 0;
    }

    // Executing -> Pending, journaled, only when nothing was sent. If this
    // cannot be saved the request stays Executing (and is recovered as
    // Indeterminate): safe, though it then needs manual review.
    bool abortUnsentExecution(std::uint64_t id)
    {
        if (isQuarantined(id))
            return false;
        return persistMutation(
            [id](TransactionRequestStore& store) {
                return store.abortUnsentExecution(id);
            });
    }

    // A fee preview made behind the barrier that provably sent nothing:
    // back to Pending with its validated review, journaled atomically. If
    // this cannot be saved the request stays Executing (recovered as
    // Indeterminate after a restart).
    bool completeUnsentPreview(
        std::uint64_t id,
        const std::string& wallet_storage_path,
        const FeeReview& review)
    {
        if (isQuarantined(id))
            return false;
        return persistMutation(
            [&](TransactionRequestStore& store) {
                return store.completeUnsentPreview(id, wallet_storage_path, review);
            });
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
    // Applies sidecar quarantine records to a freshly loaded journal. A
    // record whose request is still Pending (or Executing) with matching
    // details is recovered as indeterminate. Returns false if the sidecar
    // exists but cannot be trusted, which fails initialization closed.
    bool applyQuarantineRecords(TransactionRequestStore& candidate, bool& changed)
    {
        changed = false;
        std::error_code ec;
        if (!std::filesystem::exists(quarantine_path_, ec))
            return !ec;

        std::ifstream input(quarantine_path_);
        const nlohmann::json records = nlohmann::json::parse(input, nullptr, false);
        if (!input.good() && !input.eof())
            return false;
        if (records.is_discarded() || !records.is_array())
            return false;

        for (const auto& record : records) {
            if (!record.is_object() || !record.contains("id") ||
                !record["id"].is_number_unsigned() ||
                !record.contains("evidence") || !record["evidence"].is_string())
                return false;

            const std::uint64_t id = record["id"].get<std::uint64_t>();
            const auto request = candidate.find(id);
            const auto field = [&record](const char* key) {
                return record.contains(key) && record[key].is_string()
                    ? record[key].get<std::string>() : std::string();
            };
            const bool token_record = record.contains("kind");
            const bool token_transfer = field("kind") == "token_transfer";
            const auto token_kind = token_transfer
                ? TransactionRequestKind::TokenTransfer
                : TransactionRequestKind::TokenInitializeHolding;

            if (token_record) {
                if (!token_transfer &&
                    field("kind") != "token_initialize_holding")
                    return false;

                TransactionRequest recorded;
                recorded.origin = TransactionOrigin::Wallet;
                recorded.kind = token_kind;
                recorded.account_kind = AccountKind::Public;
                recorded.signing_source = SigningSource::Software;
                recorded.wallet_storage_path = field("walletStoragePath");
                recorded.account_id = field("accountId");
                recorded.token_definition_id = field("tokenDefinitionId");
                recorded.token_program_id = field("tokenProgramId");

                recorded.destination_account_id = field("destinationAccountId");
                recorded.amount_le16_hex = field("amountLe16Hex");

                const bool valid = token_transfer
                    ? isValidTokenTransferRequest(recorded)
                    : isValidTokenInitializationRequest(recorded);

                if (!valid ||
                    !record.contains("destinationAccountId") ||
                    !record["destinationAccountId"].is_string() ||
                    !record.contains("amountLe16Hex") ||
                    !record["amountLe16Hex"].is_string())
                    return false;
            } else if (record.contains("tokenDefinitionId") ||
                       record.contains("tokenProgramId")) {
                return false;
            }

            const bool matches = request.has_value() &&
                (token_record
                    ? request->kind == token_kind &&
                      field("tokenDefinitionId") == request->token_definition_id &&
                      field("tokenProgramId") == request->token_program_id
                    // Native records carry no kind; any native route matches
                    // (public, shielding, private transfer, deshielding).
                    : request->kind != TransactionRequestKind::TokenInitializeHolding &&
                      request->kind != TransactionRequestKind::TokenTransfer) &&
                field("walletStoragePath") == request->wallet_storage_path &&
                field("accountId") == request->account_id &&
                field("destinationAccountId") == request->destination_account_id &&
                field("amountLe16Hex") == request->amount_le16_hex;

            if (!matches) {
                ++unmatched_quarantine_;
                continue;
            }

            quarantined_.insert(id);
            if (request->status == TransactionRequestStatus::Pending) {
                if (!candidate.beginExecution(id))
                    return false;
            }
            if (candidate.find(id)->status == TransactionRequestStatus::Executing) {
                if (!candidate.markIndeterminate(id, record["evidence"].get<std::string>()))
                    return false;
                changed = true;
            } else if (candidate.attachRecoveredEvidence(
                           id, record["evidence"].get<std::string>())) {
                // Recovered from Executing just above: keep the evidence
                // (and any hash) instead of the bare recovery marker.
                changed = true;
            }
        }
        quarantine_records_ = records;
        return true;
    }

    bool writable() const
    {
        return status_ ==
                   TransactionStateStatus::Ready &&
               repository_.has_value();
    }

    // Caller holds mutex_. Every request of the candidate's wallet scope is
    // compared; within one scope the verified zone is common (see
    // transfer_identity.h), so the same scope zone is used on both sides.
    // Blocking: a journaled Executing, Succeeded or Indeterminate request, a
    // quarantined request whatever its journal says, and a quarantine record
    // whose request is missing from the journal (its own fields are used).
    std::optional<std::uint64_t> equivalentUnresolvedLocked(
        const TransactionRequestStore& store,
        const TransactionRequest& candidate,
        std::uint64_t exclude_id) const
    {
        const auto wanted = transferIdentity(candidate, std::string());
        if (!wanted.has_value())
            return std::nullopt;

        for (const auto& request : store.all()) {
            if (request.id == exclude_id)
                continue;
            if (!blocksEquivalentTransfer(request.status) &&
                quarantined_.count(request.id) == 0)
                continue;
            const auto identity = transferIdentity(request, std::string());
            if (identity.has_value() && *identity == *wanted)
                return request.id;
        }

        for (const auto& record : quarantine_records_) {
            if (!record.is_object() || !record.contains("id") ||
                !record["id"].is_number_unsigned())
                continue;
            const std::uint64_t id = record["id"].get<std::uint64_t>();
            if (id == exclude_id || quarantined_.count(id) != 0)
                continue;   // matched records are covered above
            const auto field = [&record](const char* key) {
                return record.contains(key) && record[key].is_string()
                    ? record[key].get<std::string>() : std::string();
            };
            TransactionRequest recorded;
            recorded.id = id;
            recorded.origin = TransactionOrigin::Wallet;
            recorded.account_kind = AccountKind::Public;
            recorded.signing_source = SigningSource::Software;
            recorded.kind = field("kind") == "token_transfer"
                ? TransactionRequestKind::TokenTransfer
                : field("kind") == "token_initialize_holding"
                    ? TransactionRequestKind::TokenInitializeHolding
                    : TransactionRequestKind::PublicNativeTransfer;
            recorded.token_definition_id = field("tokenDefinitionId");
            recorded.token_program_id = field("tokenProgramId");
            recorded.wallet_storage_path = field("walletStoragePath");
            recorded.account_id = field("accountId");
            recorded.destination_account_id = field("destinationAccountId");
            recorded.amount_le16_hex = field("amountLe16Hex");
            const auto identity = transferIdentity(recorded, std::string());
            if (identity.has_value() && *identity == *wanted)
                return id;
        }
        return std::nullopt;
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
    std::filesystem::path quarantine_path_;
    nlohmann::json quarantine_records_ = nlohmann::json::array();
    std::size_t unmatched_quarantine_ = 0;
    bool unsafe_ = false;
    bool exclusive_busy_ = false;

    std::optional<
        TransactionRequestRepository>
        repository_;
};

// Holds the exclusive slot for one scope; acquired() is false when another
// operation already holds it. Never blocks.
class ExclusiveOperation {
public:
    explicit ExclusiveOperation(TransactionState& state)
        : state_(state), acquired_(state.tryEnterExclusive()) {}

    ~ExclusiveOperation()
    {
        if (acquired_)
            state_.leaveExclusive();
    }

    ExclusiveOperation(const ExclusiveOperation&) = delete;
    ExclusiveOperation& operator=(const ExclusiveOperation&) = delete;

    bool acquired() const { return acquired_; }

private:
    TransactionState& state_;
    bool acquired_;
};

} // namespace field

#endif

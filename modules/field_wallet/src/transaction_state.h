#ifndef FIELD_TRANSACTION_STATE_H
#define FIELD_TRANSACTION_STATE_H

#include "transaction_request_repository.h"
#include "transfer_identity.h"
#include "token_attempt_journal.h"
#include "token_foreign_private_scope.h"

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
    struct ProgramCallCreateResult {
        std::optional<std::uint64_t> id;
        const char* code = nullptr;
    };

    // One open (non-rejected) review per app, wallet, account and program: the app
    // waits for the user's decision before proposing another call to it.
    ProgramCallCreateResult createProgramCallReview(const TransactionRequest& request,
        const PermissionStore* permissions=nullptr)
    {
        std::lock_guard<std::mutex> lock(mutex_);
        if (!writable())
            return {std::nullopt, "request_failed"};
        if(foreignPrivateTokenRequest(request)&&request.origin==TransactionOrigin::Provider&&
           (!permissions||!authorizedForeignPrivateTokenSource(*permissions,request.caller_key,request.account_id,
             request.wallet_storage_path,request.program_zone_id,request.token_route==token_review::kForeignPrivateSource)))
            return {std::nullopt,"permission_denied"};
        for (const auto& existing : store_.all())
            if (existing.kind == TransactionRequestKind::PublicProgramCallReview &&
                existing.wallet_storage_path == request.wallet_storage_path &&
                existing.account_id == request.account_id &&
                existing.caller_key == request.caller_key &&
                existing.program_id == request.program_id &&
                existing.status != TransactionRequestStatus::Rejected &&
                !(existing.status == TransactionRequestStatus::Included && !existing.private_token_preview &&
                  !existing.token_definition.empty() && !request.token_definition.empty()))
                return {std::nullopt, "program_proposal_pending"};
        TransactionRequestStore candidate = store_;
        const auto id = candidate.createProgramCallReview(request);
        if (!id || !repository_->save(candidate))
            return {std::nullopt, "request_failed"};
        store_ = std::move(candidate);
        return {id, nullptr};
    }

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

    bool associatedExecutionBlocked(std::uint64_t id) const {
        std::lock_guard<std::mutex> lock(mutex_);
        return status_!=TransactionStateStatus::Ready || store_.associatedExecutionBlocked(id);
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
    createWalletShieldingTransfer(
        const std::string& account_id,
        const std::string& destination_account_id,
        const std::string& amount_le16_hex,
        const std::string& wallet_storage_path,
        std::optional<std::uint64_t>* equivalent_unresolved = nullptr,
        bool allow_wallet_repeat = false)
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
                equivalentUnresolvedLocked(store_, proposed, 0, allow_wallet_repeat)) {
            if (equivalent_unresolved)
                *equivalent_unresolved = blocking;
            return std::nullopt;
        }

        for (const auto& request : store_.all()) {
            if (request.origin == TransactionOrigin::Wallet &&
                request.source_request_id == 0 &&   // never an app-adopted Send
                request.status == TransactionRequestStatus::Pending &&
                request.kind == proposed.kind &&
                request.account_kind == proposed.account_kind &&
                request.account_id == account_id &&
                request.destination_account_id == destination_account_id &&
                request.amount_le16_hex == amount_le16_hex &&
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

    // The three foreign sends (foreign_transfer.h): same rules as the owned
    // routes. An equivalent unresolved transfer blocks the new one, and an
    // identical pending one (same kind, sender, recipient keys or account
    // and amount) is reused.
    std::optional<std::uint64_t>
    createWalletForeignTransfer(
        TransactionRequestKind kind,
        const std::string& account_id,
        const std::string& destination_account_id,
        const std::optional<PrivateRecipientKeys>& recipient,
        const std::string& amount_le16_hex,
        const std::string& wallet_storage_path,
        std::optional<std::uint64_t>* equivalent_unresolved = nullptr,
        bool allow_wallet_repeat = false)
    {
        std::lock_guard<std::mutex> lock(mutex_);
        if (!writable() || !isForeignTransferKind(kind))
            return std::nullopt;

        TransactionRequest proposed;
        proposed.origin = TransactionOrigin::Wallet;
        proposed.wallet_storage_path = wallet_storage_path;
        proposed.kind = kind;
        proposed.account_kind = kind == TransactionRequestKind::PublicToForeignPrivateNativeTransfer
            ? AccountKind::Public : AccountKind::Private;
        proposed.signing_source = SigningSource::Software;
        proposed.account_id = account_id;
        proposed.destination_account_id = recipient ? recipient->npk_hex : destination_account_id;
        proposed.destination_viewing_key_hex = recipient ? recipient->vpk_hex : std::string();
        proposed.amount_le16_hex = amount_le16_hex;
        if (!(isValidWalletForeignPrivateRequest(proposed) ||
              isValidWalletForeignDeshieldingRequest(proposed)))
            return std::nullopt;

        if (const auto blocking =
                equivalentUnresolvedLocked(store_, proposed, 0, allow_wallet_repeat)) {
            if (equivalent_unresolved)
                *equivalent_unresolved = blocking;
            return std::nullopt;
        }
        for (const auto& request : store_.all())
            if (request.origin == TransactionOrigin::Wallet &&
                request.source_request_id == 0 &&   // never an app-adopted Send
                request.status == TransactionRequestStatus::Pending &&
                request.kind == proposed.kind &&
                request.account_id == proposed.account_id &&
                request.destination_account_id == proposed.destination_account_id &&
                request.destination_viewing_key_hex == proposed.destination_viewing_key_hex &&
                request.amount_le16_hex == proposed.amount_le16_hex &&
                request.wallet_storage_path == wallet_storage_path)
                return request.id;

        TransactionRequestStore candidate = store_;
        const auto id = candidate.createWalletForeignTransfer(kind, account_id,
            destination_account_id, recipient, amount_le16_hex, wallet_storage_path);
        if (!id || !repository_->save(candidate))
            return std::nullopt;
        store_ = std::move(candidate);
        return id;
    }

    // Owned private -> owned private (transfer_private_owned).
    std::optional<std::uint64_t>
    createWalletPrivateTransfer(
        const std::string& account_id,
        const std::string& destination_account_id,
        const std::string& amount_le16_hex,
        const std::string& wallet_storage_path,
        std::optional<std::uint64_t>* equivalent_unresolved = nullptr,
        bool allow_wallet_repeat = false)
    {
        return createWalletPrivateSourceTransfer(
            TransactionRequestKind::PrivateToOwnedPrivateNativeTransfer,
            account_id, destination_account_id, amount_le16_hex,
            wallet_storage_path, equivalent_unresolved, allow_wallet_repeat);
    }

    // Owned private -> owned public, deshielding (transfer_deshielded).
    std::optional<std::uint64_t>
    createWalletDeshieldingTransfer(
        const std::string& account_id,
        const std::string& destination_account_id,
        const std::string& amount_le16_hex,
        const std::string& wallet_storage_path,
        std::optional<std::uint64_t>* equivalent_unresolved = nullptr,
        bool allow_wallet_repeat = false)
    {
        return createWalletPrivateSourceTransfer(
            TransactionRequestKind::PrivateToPublicNativeTransfer,
            account_id, destination_account_id, amount_le16_hex,
            wallet_storage_path, equivalent_unresolved, allow_wallet_repeat);
    }

    std::optional<std::uint64_t>
    createWalletPublicTransfer(
        const std::string& account_id,
        const std::string& destination_account_id,
        const std::string& amount_le16_hex,
        SigningSource signing_source,
        const std::string& wallet_storage_path = {},
        std::optional<std::uint64_t>* equivalent_unresolved = nullptr,
        bool allow_wallet_repeat = false)
    {
        std::lock_guard<std::mutex> lock(mutex_);

        if (!writable())
            return std::nullopt;

        // Check the remaining conflicts under the same lock as creation.
        {
            TransactionRequest candidate;
            candidate.origin = TransactionOrigin::Wallet;
            candidate.wallet_storage_path = wallet_storage_path;
            candidate.kind = TransactionRequestKind::PublicNativeTransfer;
            candidate.account_kind = AccountKind::Public;
            candidate.signing_source = signing_source;
            candidate.account_id = account_id;
            candidate.destination_account_id = destination_account_id;
            candidate.amount_le16_hex = amount_le16_hex;
            if (const auto blocking = equivalentUnresolvedLocked(
                    store_, candidate, 0, allow_wallet_repeat)) {
                if (equivalent_unresolved)
                    *equivalent_unresolved = blocking;
                return std::nullopt;
            }
        }

        // Reuse an identical pending wallet-owned request atomically.
        // Provider requests and nonpending requests are never reused.
        for (const auto& request : store_.all()) {
            if (request.origin == TransactionOrigin::Wallet &&
                request.source_request_id == 0 &&   // never an app-adopted Send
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
        const std::string& wallet_storage_path = {},
        const std::string& app_zone_id = {})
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
                wallet_storage_path,
                app_zone_id);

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
    // another that is executing or quarantined (transfer_identity.h). With
    // allow_wallet_repeat, a separately approved wallet-owned software
    // payment may repeat an ordinary submitted or indeterminate transfer
    // under a new request ID; the same request must still be Pending, so an
    // unknown submission is never retried.
    bool beginExecution(std::uint64_t id, bool allow_wallet_repeat = false)
    {
        if (isQuarantined(id) || executionUnsafe())
            return false;
        return persistMutation(
            [this, id, allow_wallet_repeat](TransactionRequestStore& store) {
                const auto request = store.find(id);
                if (request.has_value() &&
                    equivalentUnresolvedLocked(store, *request, id, allow_wallet_repeat).has_value())
                    return false;
                return store.beginExecution(id);
            });
    }

    bool beginOwnedPrivatePreview(uint64_t id)
    {
        return persistMutation([&](TransactionRequestStore& store){
            if(unsafe_||unmatched_quarantine_||!quarantined_.empty())return false;
            return store.beginOwnedPrivatePreview(id);
        });
    }

    bool completeOwnedPrivatePreview(uint64_t id)
    {
        return persistMutation([&](TransactionRequestStore& store){
            if(unsafe_||unmatched_quarantine_||!quarantined_.empty())return false;
            return store.completeOwnedPrivatePreview(id);
        });
    }

    // Certify only the exact wallet-origin Public ATA -> foreign-private
    // draft, after a refused preflight or lost response, without authorizing
    // execution. The caller holds the wallet lease and exclusive operation.
    bool certifiedUnsignedAssociatedForeign(uint64_t id,const std::string& scope,const std::string& zone) const {
        std::lock_guard<std::mutex> lock(mutex_);
        if(status_!=TransactionStateStatus::Ready||unsafe_||unmatched_quarantine_||!quarantined_.empty()||
           scope.empty()||zone.empty())return false;
        const auto q=store_.find(id);
        if(!q||q->wallet_storage_path!=scope||q->program_zone_id!=zone||
           q->token_route!=token_review::kAssociatedForeignPrivateRoute||!keylessPublicForeignPreview(*q)||
           q->status!=TransactionRequestStatus::Pending||q->private_token_preview||q->initial_fee_check_unverified||
           q->program_approval||q->token_approval||q->private_token_approval||q->foreign_token_approval||
           q->token_link_approval||q->associated_token_approval||q->associated_private_approval||!q->program_approval_digest.empty()||
           !q->result.empty()||store_.associatedExecutionBlocked(id))return false;
        return token_review::noTokenAttemptForRequest(std::filesystem::path(scope).parent_path(),id);
    }

    // Exact wallet-origin receive-link initialization; no approved attempt or quarantined evidence.
    bool certifiedUnsignedReceiveLink(uint64_t id,const std::string& scope,const std::string& zone) const {
        std::lock_guard<std::mutex> lock(mutex_);
        if(status_!=TransactionStateStatus::Ready||unsafe_||unmatched_quarantine_||!quarantined_.empty()||
           scope.empty()||zone.empty())return false;
        const auto q=store_.find(id);
        if(!q||q->wallet_storage_path!=scope||q->program_zone_id!=zone||
           !receiveLinkTokenRequest(*q)||
           q->status!=TransactionRequestStatus::Pending||q->private_token_preview||q->initial_fee_check_unverified||
           q->program_approval||q->token_approval||q->private_token_approval||q->foreign_token_approval||
           q->token_link_approval||q->associated_token_approval||q->associated_private_approval||!q->program_approval_digest.empty()||
           !q->result.empty()||store_.associatedExecutionBlocked(id))return false;
        return token_review::noTokenAttemptForRequest(std::filesystem::path(scope).parent_path(),id);
    }

    // Exact wallet-origin private source foreign-token payment only.
    bool certifiedUnsignedPrivateForeign(uint64_t id,const std::string& scope,const std::string& zone) const {
        std::lock_guard<std::mutex> lock(mutex_);
        if(status_!=TransactionStateStatus::Ready||unsafe_||unmatched_quarantine_||!quarantined_.empty()||
           scope.empty()||zone.empty())return false;
        const auto q=store_.find(id);
        if(!q||q->wallet_storage_path!=scope||q->program_zone_id!=zone||
           !foreignPrivateTokenRequest(*q)||q->origin!=TransactionOrigin::Wallet||q->token_route!=token_review::kForeignPrivateSource||
           q->status!=TransactionRequestStatus::Pending||q->private_token_preview||q->initial_fee_check_unverified||
           q->program_approval||q->token_approval||q->private_token_approval||q->foreign_token_approval||
           q->token_link_approval||q->associated_token_approval||q->associated_private_approval||!q->program_approval_digest.empty()||
           !q->result.empty()||store_.associatedExecutionBlocked(id))return false;
        return token_review::noTokenAttemptForRequest(std::filesystem::path(scope).parent_path(),id);
    }

    // Trusted local presentation only. The caller must hold the wallet
    // lease and exclusive operation; this reads no network or wallet keys.
    const char* unsignedForeignPreviewRecoveryBlocker(uint64_t id,const std::string& scope,const std::string& zone) const {
        std::lock_guard<std::mutex> lock(mutex_);
        const auto q=store_.find(id);
        if(!q||scope.empty()||zone.empty()||q->wallet_storage_path!=scope||q->program_zone_id!=zone)
            return "preview_scope_unverified";
        if(unsafe_||unmatched_quarantine_||!quarantined_.empty())return "preview_quarantine";
        if(!supportsUnsignedForeignPreviewRecovery(*q)||!q->private_token_preview||!q->initial_fee_check_unverified||
           q->status!=TransactionRequestStatus::Indeterminate)return "preview_phase_unverified";
        if(!recoverableUnsignedForeignPreview(*q))return "preview_result_unverified";
        if(!token_review::noTokenAttemptForRequest(std::filesystem::path(scope).parent_path(),id))
            return "preview_attempt_unverified";
        return "preview_recovery_pending";
    }

    bool recoverUnsignedForeignPreview(uint64_t id,const std::string& scope,const std::string& zone){
        return persistMutation([&](TransactionRequestStore& store){
            if(unsafe_||unmatched_quarantine_||!quarantined_.empty()||scope.empty()||zone.empty())return false;
            const auto q=store.find(id);
            if(!q||q->wallet_storage_path!=scope||q->program_zone_id!=zone||!recoverableUnsignedForeignPreview(*q))return false;
            if(!token_review::noTokenAttemptForRequest(std::filesystem::path(scope).parent_path(),id))return false;
            return store.recoverUnsignedForeignPreview(id);
        });
    }

    bool beginOwnedPrivateExecution(uint64_t id,const token_review::OwnedPrivateIntent& review,
                                   const std::string& digest)
    {
        return persistMutation([&](TransactionRequestStore& store){
            if(unsafe_||unmatched_quarantine_||!quarantined_.empty())return false;
            return store.beginOwnedPrivateExecution(id,review,digest);
        });
    }

    // Reserve the existing nonce/request journal before persisting Executing.
    // A failed persistence leaves a consumed marker and forbids retry.
    bool beginForeignPrivateExecution(uint64_t id,const token_review::ForeignPrivateIntent& review,
        const std::string& command,const token_review::ForeignPrivateIntent& fresh,
        const token_review::ForeignPrivateFreshQuote& evidence,bool deployment,bool mutable_ack,
        const PermissionStore* permissions=nullptr) {
        const auto raw=token_review::foreignExecutionDigest(command);if(!raw)return false;
        const auto& digest=*raw;
        return persistMutation([&](TransactionRequestStore& store){
            if(unsafe_||unmatched_quarantine_||!quarantined_.empty())return false;
            auto q=store.find(id);
            if(!q)return false;
            if(q->origin==TransactionOrigin::Provider&&
               (!permissions||!authorizedForeignPrivateTokenSource(*permissions,q->caller_key,q->account_id,
                  q->wallet_storage_path,q->program_zone_id,token_review::foreignPrivateSource(review))))return false;
            if(!store.beginForeignPrivateExecution(id,review,digest))return false;
            const auto dir=std::filesystem::path(q->wallet_storage_path).parent_path();
            return token_review::recordAttempt(dir,review,digest,fresh,evidence,true,deployment,mutable_ack);
        });
    }

    bool beginAssociatedPrivateExecution(uint64_t id,const token_review::AssociatedPrivateIntent& review,const std::string& command,
       const token_review::AssociatedPrivateIntent& fresh,const token_review::AssociatedPrivateFreshQuote& evidence,bool deployment,bool mutable_ack,
       const PermissionStore* permissions=nullptr){
        if(!command.starts_with(token_review::kAssociatedPrivateAckPrefix))return false;
        const auto digest=command.substr(std::char_traits<char>::length(token_review::kAssociatedPrivateAckPrefix));
        if(!isProgramCallId(digest))return false;
        return persistMutation([&](TransactionRequestStore& store){
            if(unsafe_||unmatched_quarantine_||!quarantined_.empty())return false;
            const auto q=store.find(id);if(!q||!associatedPrivateTokenRequest(*q))return false;
            if(q->origin==TransactionOrigin::Provider){
                if(!permissions||!authorizedForeignPrivateTokenSource(*permissions,q->caller_key,q->account_id,q->wallet_storage_path,q->program_zone_id,false))return false;
                if(!token_review::associatedPrivateForeign(review)){
                    const auto g=permissions->find(q->caller_key,q->token_private_recipient,q->wallet_storage_path,q->program_zone_id);
                    if(!g||g->account_kind!=AccountKind::Private||!connectionCapabilitiesAllowed(g->capabilities)||!g->allows(Capability::AccountIdentityRead)||!g->allows(Capability::PrivateAccountAccess)||!g->allows(Capability::TransactionPropose))return false;
                }
            }
            if(!store.beginAssociatedPrivateExecution(id,review,digest))return false;
            const auto dir=std::filesystem::path(q->wallet_storage_path).parent_path();
            return token_review::recordAttempt(dir,review,digest,fresh,evidence,true,deployment,mutable_ack);
        });
    }

    bool beginAssociatedExecution(uint64_t id,const token_review::AssociatedIntent& review,
        const std::string& command,const token_review::AssociatedIntent& fresh,const generic_approval::FreshQuote& evidence,
        bool deployment,bool mutable_ack,const PermissionStore* permissions=nullptr){
        if(!command.starts_with(token_review::kAtaAckPrefix))return false;
        const auto digest=command.substr(std::char_traits<char>::length(token_review::kAtaAckPrefix));
        if(!isProgramCallId(digest))return false;
        return persistMutation([&](TransactionRequestStore& store){
            if(unsafe_||unmatched_quarantine_||!quarantined_.empty())return false;
            const auto q=store.find(id);if(!q||!associatedTokenRequest(*q))return false;
            if(q->origin==TransactionOrigin::Provider&&(!permissions||!token_review::authorizedAssociatedTokenSource(
                *permissions,q->caller_key,review.call,q->wallet_storage_path,q->program_zone_id)))return false;
            if(!store.beginAssociatedExecution(id,review,digest))return false;
            const auto dir=std::filesystem::path(q->wallet_storage_path).parent_path();
            return token_review::recordAttempt(dir,review,digest,fresh,evidence,true,deployment,mutable_ack);
        });
    }

    bool beginReceiveLinkExecution(uint64_t id,const token_review::ReceiveLinkIntent& review,
        const std::string& command,const token_review::ReceiveLinkIntent& fresh,
        const token_review::ReceiveLinkFreshQuote& evidence,bool deployment,bool mutable_ack) {
        const auto raw=token_review::receiveLinkExecutionDigest(command);if(!raw)return false;
        const auto& digest=*raw;
        return persistMutation([&](TransactionRequestStore& store){
            if(unsafe_||unmatched_quarantine_||!quarantined_.empty())return false;
            auto q=store.find(id);
            if(!q||!store.beginReceiveLinkExecution(id,review,digest))return false;
            const auto dir=std::filesystem::path(q->wallet_storage_path).parent_path();
            return token_review::recordAttempt(dir,review,digest,fresh,evidence,true,deployment,mutable_ack);
        });
    }
    bool recordAssociatedPrivateReceipt(uint64_t id,const std::string& expected_hash,const nlohmann::json& receipt,const nlohmann::json& evidence){
        return persistMutation([&](TransactionRequestStore& store){return store.recordAssociatedPrivateReceipt(id,expected_hash,receipt,evidence);});
    }
    bool recordAssociatedReceipt(uint64_t id,const std::string& expected_hash,const nlohmann::json& receipt,const nlohmann::json& evidence){
        return persistMutation([&](TransactionRequestStore& store){return store.recordAssociatedReceipt(id,expected_hash,receipt,evidence);});
    }
    bool recordForeignPrivateSenderReceipt(uint64_t id,const std::string& expected_hash,
        const nlohmann::json& receipt,const nlohmann::json& evidence) {
        return persistMutation([&](TransactionRequestStore& store){
            return store.recordForeignPrivateSenderReceipt(id,expected_hash,receipt,evidence);
        });
    }
    bool recordReceiveLinkCapture(uint64_t id,const std::string& expected_hash,
        const nlohmann::json& receipt,const token_review::ReceiveLinkCapture& capture) {
        return persistMutation([&](TransactionRequestStore& store){
            return store.recordReceiveLinkCapture(id,expected_hash,receipt,capture);
        });
    }

    bool beginProgramExecution(std::uint64_t id,const generic_approval::Review& review,
                               const std::string& digest,
                               const std::optional<token_review::Intent>& token = std::nullopt)
    {
        return persistMutation([&](TransactionRequestStore& store) {
            // Unknown or quarantined records are fail-closed. No other app
            // may bypass the same signer/program barrier.
            if(unsafe_||unmatched_quarantine_||!quarantined_.empty()) return false;
            return store.beginProgramExecution(id,review,digest,token);
        });
    }

    // The request (other than `id` itself) whose transfer is equivalent to
    // request `id` and whose outcome is unresolved or submitted, if any.
    std::optional<std::uint64_t> equivalentUnresolvedTransfer(std::uint64_t id,
        bool allow_wallet_repeat = false) const
    {
        std::lock_guard<std::mutex> lock(mutex_);
        const auto request = store_.find(id);
        if (!request.has_value())
            return std::nullopt;
        return equivalentUnresolvedLocked(store_, *request, id, allow_wallet_repeat);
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
            if(request->kind==TransactionRequestKind::PublicProgramCallReview) {
                record["programId"]=request->program_id;
                record["programApprovalDigest"]=request->program_approval_digest;
                if(ownedPrivateTokenRequest(*request)) {
                    record["tokenRoute"]=request->token_route;
                    record["tokenPrivateRecipient"]=request->token_private_recipient;
                    record["tokenDefinition"]=request->token_definition;
                    record["programZoneId"]=request->program_zone_id;
                    record["programInstructionHex"]=request->program_instruction_hex;
                    record["callerKey"]=request->caller_key;
                    record["privateTokenPreview"]=request->private_token_preview;
                }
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

    // Only after reopening this wallet. A matching hash is a lookup hint.
    bool recoverTokenHash(const TransactionRequest& request, const std::string& scope)
    {
        if (scope.empty() || request.wallet_storage_path != scope ||
            request.result != kRecoveredAfterRestart || (!request.token_approval&&!request.private_token_approval&&!request.foreign_token_approval&&!request.token_link_approval&&!request.associated_token_approval&&!request.associated_private_approval) ||
            request.status != TransactionRequestStatus::Indeterminate) return false;
        const auto dir=std::filesystem::path(scope).parent_path();
        const auto hash=request.associated_private_approval?token_review::recoveredHash(dir,*request.associated_private_approval):request.associated_token_approval?
            token_review::recoveredHash(dir,*request.associated_token_approval):request.token_link_approval?
            token_review::recoveredHash(dir,*request.token_link_approval):request.foreign_token_approval?
            token_review::recoveredHash(dir,*request.foreign_token_approval):request.private_token_approval?
            token_review::recoveredHash(dir,*request.private_token_approval):
            token_review::recoveredHash(dir,*request.token_approval);
        if (!hash) return false;
        return persistMutation([&](TransactionRequestStore& store) {
            const auto now=store.find(request.id);
            return now && now->wallet_storage_path==scope &&
                now->program_approval_digest==request.program_approval_digest &&
                store.attachRecoveredEvidence(request.id,nlohmann::json{{"tx_hash",*hash}}.dump());
        });
    }

    bool markIndeterminate(
        std::uint64_t id,
        const std::string& result,
        bool initial_fee_check_unverified = false)
    {
        return persistMutation(
            [&result, id, initial_fee_check_unverified](
                TransactionRequestStore& store) {
                return store.markIndeterminate(
                    id,
                    result,
                    initial_fee_check_unverified);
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

    bool attachUserMaximumReview(
        std::uint64_t id,
        const std::string& wallet_storage_path,
        const UserMaximumReview& review)
    {
        if (isQuarantined(id))
            return false;
        return persistMutation(
            [&](TransactionRequestStore& store) {
                return store.attachUserMaximumReview(id, wallet_storage_path, review);
            });
    }

    bool markIncluded(std::uint64_t id)
    {
        return persistMutation(
            [id](TransactionRequestStore& store) {
                return store.markIncluded(id);
            });
    }

    bool recordSequencerReceipt(std::uint64_t id,const std::string& hash,const nlohmann::json& receipt)
    {
        if(isQuarantined(id))return false;
        return persistMutation([&](TransactionRequestStore& store){return store.recordSequencerReceipt(id,hash,receipt);});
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

    struct AdoptionResult {
        std::optional<std::uint64_t> id;
        const char* code = nullptr;
    };

    // Adopts one pending app proposal into a wallet Public Send, atomically:
    // the link, the new request and the conflict checks are one durable
    // write. An already adopted proposal returns its wallet request ID
    // (no second request is ever created for it).
    // An app proposal of any supported native route (zone-bound). An
    // identical pending proposal from the same app is reused.
    std::optional<std::uint64_t> createAppTransfer(const TransactionRequest& proposal)
    {
        std::lock_guard<std::mutex> lock(mutex_);
        if (!writable())
            return std::nullopt;
        for (const auto& request : store_.all())
            if (request.origin == TransactionOrigin::Provider &&
                request.status == TransactionRequestStatus::Pending &&
                request.adopted_request_id == 0 &&
                request.caller_key == proposal.caller_key &&
                request.kind == proposal.kind &&
                request.account_id == proposal.account_id &&
                request.destination_account_id == proposal.destination_account_id &&
                request.destination_viewing_key_hex == proposal.destination_viewing_key_hex &&
                request.amount_le16_hex == proposal.amount_le16_hex &&
                request.wallet_storage_path == proposal.wallet_storage_path &&
                request.app_zone_id == proposal.app_zone_id)
                return request.id;
        TransactionRequestStore candidate = store_;
        const auto id = candidate.createAppTransfer(proposal);
        if (!id || !repository_->save(candidate))
            return std::nullopt;
        store_ = std::move(candidate);
        return id;
    }

    AdoptionResult adoptProviderTransfer(std::uint64_t provider_id,
                                         const std::string& wallet_storage_path,
                                         TransactionRequestKind wallet_kind =
                                             TransactionRequestKind::PublicNativeTransfer)
    {
        std::lock_guard<std::mutex> lock(mutex_);
        if (!writable())
            return {std::nullopt, "request_failed"};
        const auto source = store_.find(provider_id);
        if (!source)
            return {std::nullopt, "request_not_found"};
        if (source->adopted_request_id != 0) {
            const auto adopted = store_.find(source->adopted_request_id);
            if (adopted && adopted->status == TransactionRequestStatus::Pending &&
                source->status == TransactionRequestStatus::Pending)
                return {source->adopted_request_id, nullptr};
            return {std::nullopt, "request_not_pending"};
        }
        if (quarantined_.contains(provider_id))
            return {std::nullopt, "request_quarantined"};
        const auto proposed = TransactionRequestStore::adoptionCandidate(
            *source, wallet_storage_path, wallet_kind);
        if (!proposed)
            return {std::nullopt, "request_not_adoptable"};
        // An equivalent executing, submitted, unknown or quarantined wallet
        // transfer blocks adoption: an app never causes a second payment of
        // the same terms while the first is unresolved.
        if (equivalentUnresolvedLocked(store_, *proposed, 0, false))
            return {std::nullopt, "equivalent_transfer_unresolved"};
        TransactionRequestStore candidate = store_;
        const auto id = candidate.adoptProviderTransfer(provider_id, wallet_storage_path,
                                                        wallet_kind);
        if (!id)
            return {std::nullopt, "request_not_adoptable"};
        if (!repository_->save(candidate))
            return {std::nullopt, "request_failed"};
        store_ = std::move(candidate);
        return {id, nullptr};
    }

    // Disconnect: closes one app's pending proposals in one wallet. nullopt
    // when the change could not be saved (nothing changed).
    std::optional<std::size_t> rejectCallerProposals(const std::string& caller_key,
                                                     const std::string& wallet_storage_path)
    {
        std::lock_guard<std::mutex> lock(mutex_);
        if (!writable())
            return std::nullopt;
        TransactionRequestStore candidate = store_;
        const auto rejected = candidate.rejectCallerProposals(caller_key, wallet_storage_path);
        if (rejected == 0)
            return std::size_t{0};
        if (!repository_->save(candidate))
            return std::nullopt;
        store_ = std::move(candidate);
        return rejected;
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
    // Same rules as shielding: the request must be valid for its route, an
    // equivalent unresolved request blocks it, and an identical pending one
    // is reused. The private-source routes are wallet-owned and software
    // signed; their fee is reviewed by dry run before any execution.
    std::optional<std::uint64_t>
    createWalletPrivateSourceTransfer(
        TransactionRequestKind kind,
        const std::string& account_id,
        const std::string& destination_account_id,
        const std::string& amount_le16_hex,
        const std::string& wallet_storage_path,
        std::optional<std::uint64_t>* equivalent_unresolved,
        bool allow_wallet_repeat)
    {
        std::lock_guard<std::mutex> lock(mutex_);

        if (!writable())
            return std::nullopt;

        TransactionRequest proposed;
        proposed.origin = TransactionOrigin::Wallet;
        proposed.wallet_storage_path = wallet_storage_path;
        proposed.kind = kind;
        proposed.account_kind = AccountKind::Private;
        proposed.signing_source = SigningSource::Software;
        proposed.account_id = account_id;
        proposed.destination_account_id = destination_account_id;
        proposed.amount_le16_hex = amount_le16_hex;

        if (!isValidWalletPrivateSourceRequest(proposed))
            return std::nullopt;

        if (const auto blocking =
                equivalentUnresolvedLocked(store_, proposed, 0, allow_wallet_repeat)) {
            if (equivalent_unresolved)
                *equivalent_unresolved = blocking;
            return std::nullopt;
        }

        for (const auto& request : store_.all()) {
            if (request.origin == TransactionOrigin::Wallet &&
                request.source_request_id == 0 &&   // never an app-adopted Send
                request.status == TransactionRequestStatus::Pending &&
                request.kind == proposed.kind &&
                request.account_kind == proposed.account_kind &&
                request.account_id == account_id &&
                request.destination_account_id == destination_account_id &&
                request.amount_le16_hex == amount_le16_hex &&
                request.signing_source == SigningSource::Software &&
                request.wallet_storage_path == wallet_storage_path) {
                return request.id;
            }
        }

        TransactionRequestStore candidate = store_;
        const auto id =
            kind == TransactionRequestKind::PrivateToOwnedPrivateNativeTransfer
                ? candidate.createWalletPrivateTransfer(
                      account_id, destination_account_id, amount_le16_hex,
                      wallet_storage_path)
                : candidate.createWalletDeshieldingTransfer(
                      account_id, destination_account_id, amount_le16_hex,
                      wallet_storage_path);

        if (!id.has_value() || !repository_->save(candidate))
            return std::nullopt;

        store_ = std::move(candidate);
        return id;
    }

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
            const bool private_route=request&&ownedPrivateTokenRequest(*request);
            const bool private_marker=private_route&&
                record.contains("privateTokenPreview")&&record["privateTokenPreview"].is_boolean()&&
                record.contains("programApprovalDigest")&&record["programApprovalDigest"].is_string()&&
                record["privateTokenPreview"]==request->private_token_preview&&
                field("tokenRoute")==request->token_route&&
                field("tokenPrivateRecipient")==request->token_private_recipient&&
                field("tokenDefinition")==request->token_definition&&
                field("programZoneId")==request->program_zone_id&&
                field("programInstructionHex")==request->program_instruction_hex&&
                field("callerKey")==request->caller_key&&
                field("programId")==request->program_id&&
                field("programApprovalDigest")==request->program_approval_digest&&
                (request->private_token_preview||!request->program_approval_digest.empty());
            const bool matches = request.has_value() &&
                field("walletStoragePath") == request->wallet_storage_path &&
                field("accountId") == request->account_id &&
                field("destinationAccountId") == request->destination_account_id &&
                field("amountLe16Hex") == request->amount_le16_hex &&
                (private_route?private_marker:
                 (request->kind!=TransactionRequestKind::PublicProgramCallReview ||
                  (!record.contains("tokenRoute")&&!request->program_approval_digest.empty()&&
                   field("programId")==request->program_id&&
                   field("programApprovalDigest")==request->program_approval_digest)));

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
                // Recovered from Executing at this start: keep the unrecorded
                // LEZ result (and any hash) instead of the bare recovery
                // marker, so the outcome can still be checked.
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
    //
    // allow_wallet_repeat (Dec 20 candidate, ef37cfb): a wallet-owned
    // software request may repeat an ordinary Succeeded (submitted) or
    // Indeterminate transfer as a new, separately reviewed and approved
    // payment. Executing requests, quarantine and unmatched quarantine
    // records still block; provider and non-software requests keep the
    // conservative policy.
    std::optional<std::uint64_t> equivalentUnresolvedLocked(
        const TransactionRequestStore& store,
        const TransactionRequest& candidate,
        std::uint64_t exclude_id,
        bool allow_wallet_repeat = false) const
    {
        const bool repeat = allow_wallet_repeat &&
            candidate.origin == TransactionOrigin::Wallet &&
            candidate.signing_source == SigningSource::Software;
        const auto wanted = transferIdentity(candidate, std::string());
        if (!wanted.has_value())
            return std::nullopt;

        for (const auto& request : store.all()) {
            if (request.id == exclude_id)
                continue;
            if (!blocksEquivalentTransfer(request.status) &&
                quarantined_.count(request.id) == 0)
                continue;
            if (repeat && quarantined_.count(request.id) == 0 &&
                (request.status == TransactionRequestStatus::Succeeded ||
                 request.status == TransactionRequestStatus::Indeterminate))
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
            // Quarantine is only ever recorded for wallet public transfers.
            TransactionRequest recorded;
            recorded.id = id;
            recorded.kind = TransactionRequestKind::PublicNativeTransfer;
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

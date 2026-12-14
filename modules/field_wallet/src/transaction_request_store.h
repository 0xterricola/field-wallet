#ifndef FIELD_TRANSACTION_REQUEST_STORE_H
#define FIELD_TRANSACTION_REQUEST_STORE_H

#include "fee_review.h"
#include "token_transfer_plan.h"
#include "public_initial_key.h"
#include "provider_validation.h"

#include "provider_permissions.h"

#include <cstdint>
#include <limits>
#include <map>
#include <optional>
#include <string>
#include <vector>

namespace field {

enum class TransactionRequestStatus {
    Pending,
    Executing,
    Succeeded,
    Rejected,
    ExecutionFailed,
    Indeterminate,
    // Seen on chain by a status poll after submission (or after an
    // indeterminate outcome that carried a hash). Inclusion is not proof
    // of successful execution: a reverted public action is included too.
    Included
};

enum class TransactionRequestKind {
    PublicNativeTransfer,
    PrivateToPublicNativeTransfer,
    PublicToOwnedPrivateNativeTransfer,
    PrivateToOwnedPrivateNativeTransfer,
    TokenInitializeHolding,
    TokenTransfer
};

enum class TransactionOrigin {
    Provider,
    Wallet
};

inline bool isProviderTransaction(TransactionOrigin origin)
{
    return origin == TransactionOrigin::Provider;
}

inline bool isWalletTransaction(TransactionOrigin origin)
{
    return origin == TransactionOrigin::Wallet;
}

enum class SigningSource {
    Unknown,
    Software,
    Keycard
};

struct TransactionRequest {
    TransactionOrigin origin = TransactionOrigin::Provider;
    std::uint64_t id = 0;
    // Empty for requests written before wallet scoping was introduced.
    std::string wallet_storage_path;

    TransactionRequestKind kind =
        TransactionRequestKind::PublicNativeTransfer;

    std::string caller_key;
    std::string module_name;
    std::string module_instance;

    std::string account_id;
    AccountKind account_kind = AccountKind::Public;

    // Independent of active hardware connection state.
    SigningSource signing_source = SigningSource::Unknown;

    std::string destination_account_id;
    // First-credit evidence for a wallet public transfer: empty, or the
    // canonical 66-hex initial key that derives destination_account_id
    // (journal v6). Not part of the transfer identity.
    std::string destination_initial_key;
    std::string amount_le16_hex;

    std::string token_definition_id;
    std::string token_program_id;

    TransactionRequestStatus status =
        TransactionRequestStatus::Pending;

    std::string result;

    // Dry-run fee review for this exact request (gate 4). Requests without
    // one, including every request written before journal v5, are not
    // eligible for execution.
    std::optional<FeeReview> fee_review;
};

// The result an Executing request receives when a restart recovers it as
// Indeterminate without any recorded outcome.
inline constexpr const char* kRecoveredAfterRestart = "recovered_after_restart";

// The hash a submitted or indeterminate request can be polled by: the
// stored LEZ result's 64-hex tx_hash. Requests without one stay as they are.
inline std::optional<std::string> pollableTxHash(const TransactionRequest& request)
{
    if (request.status != TransactionRequestStatus::Succeeded &&
        request.status != TransactionRequestStatus::Indeterminate)
        return std::nullopt;

    const auto doc = nlohmann::json::parse(request.result, nullptr, false);
    if (!doc.is_object() || !doc.contains("tx_hash") || !doc["tx_hash"].is_string())
        return std::nullopt;

    const std::string hash = doc["tx_hash"].get<std::string>();
    if (hash.size() != 64)
        return std::nullopt;
    for (const char c : hash) {
        const bool hex = (c >= '0' && c <= '9') || (c >= 'a' && c <= 'f') ||
                         (c >= 'A' && c <= 'F');
        if (!hex)
            return std::nullopt;
    }
    return hash;
}

inline TransferRoute transferRouteFor(TransactionRequestKind kind)
{
    return (kind == TransactionRequestKind::PublicNativeTransfer ||
            kind == TransactionRequestKind::TokenInitializeHolding ||
            kind == TransactionRequestKind::TokenTransfer)
        ? TransferRoute::PublicTransaction
        : TransferRoute::PrivacyPreserving;
}

inline bool isWalletRequestForStorage(
    const TransactionRequest& request,
    const std::string& storage_path)
{
    return request.origin == TransactionOrigin::Wallet &&
           !storage_path.empty() &&
           request.wallet_storage_path == storage_path;
}

inline bool isProviderRequestForStorage(
    const TransactionRequest& request,
    const std::string& storage_path)
{
    return request.origin == TransactionOrigin::Provider &&
           !storage_path.empty() &&
           request.wallet_storage_path == storage_path;
}


// Wallet-owned, software-signed transfer between two distinct private
// accounts of this wallet (LEZ Core transfer_private_owned; the fee is paid
// inside the proof by the sender, see private_fee_safety in
// public_fee_safety.h).
inline bool isValidWalletPrivateTransferRequest(
    const TransactionRequest& request)
{
    return request.origin == TransactionOrigin::Wallet &&
           request.kind ==
               TransactionRequestKind::PrivateToOwnedPrivateNativeTransfer &&
           request.account_kind == AccountKind::Private &&
           request.signing_source == SigningSource::Software &&
           !request.wallet_storage_path.empty() &&
           request.caller_key.empty() &&
           request.module_name.empty() &&
           request.module_instance.empty() &&
           request.destination_initial_key.empty() &&
           request.token_definition_id.empty() &&
           request.token_program_id.empty() &&
           isAccountIdHex(request.account_id) &&
           isAccountIdHex(request.destination_account_id) &&
           request.account_id != request.destination_account_id &&
           isAmountLe16Hex(request.amount_le16_hex) &&
           request.amount_le16_hex.find_first_not_of('0') !=
               std::string::npos;
}

// Wallet-owned, software-signed deshielding: from an owned private account
// to an owned public account of this wallet (LEZ Core transfer_deshielded:
// PrivateOwned -> PublicNoSign, CreditDelivery::Automatic). It reuses the
// legacy PrivateToPublicNativeTransfer kind with wallet origin; provider
// requests of that kind keep their legacy shape and are never executed.
// No first-credit key: the recipient must already be in the public state.
inline bool isValidWalletDeshieldingRequest(
    const TransactionRequest& request)
{
    return request.origin == TransactionOrigin::Wallet &&
           request.kind ==
               TransactionRequestKind::PrivateToPublicNativeTransfer &&
           request.account_kind == AccountKind::Private &&
           request.signing_source == SigningSource::Software &&
           !request.wallet_storage_path.empty() &&
           request.caller_key.empty() &&
           request.module_name.empty() &&
           request.module_instance.empty() &&
           request.destination_initial_key.empty() &&
           request.token_definition_id.empty() &&
           request.token_program_id.empty() &&
           isAccountIdHex(request.account_id) &&
           isAccountIdHex(request.destination_account_id) &&
           request.account_id != request.destination_account_id &&
           isAmountLe16Hex(request.amount_le16_hex) &&
           request.amount_le16_hex.find_first_not_of('0') !=
               std::string::npos;
}

// The wallet-owned routes whose source is a private account: the fee is a
// private fee paid inside the proof by the sender, and the sender's private
// state must be current and synchronized.
inline bool isValidWalletPrivateSourceRequest(
    const TransactionRequest& request)
{
    return isValidWalletPrivateTransferRequest(request) ||
           isValidWalletDeshieldingRequest(request);
}

inline bool isValidWalletShieldingRequest(
    const TransactionRequest& request)
{
    return request.origin == TransactionOrigin::Wallet &&
           request.kind ==
               TransactionRequestKind::PublicToOwnedPrivateNativeTransfer &&
           request.account_kind == AccountKind::Public &&
           request.signing_source == SigningSource::Software &&
           !request.wallet_storage_path.empty() &&
           request.caller_key.empty() &&
           request.module_name.empty() &&
           request.module_instance.empty() &&
           request.destination_initial_key.empty() &&
           request.token_definition_id.empty() &&
           request.token_program_id.empty() &&
           isAccountIdHex(request.account_id) &&
           isAccountIdHex(request.destination_account_id) &&
           request.account_id != request.destination_account_id &&
           isAmountLe16Hex(request.amount_le16_hex) &&
           request.amount_le16_hex.find_first_not_of('0') !=
               std::string::npos;
}

inline bool isValidWalletExecutionRequest(
    const TransactionRequest& request)
{
    return request.origin == TransactionOrigin::Wallet &&
           request.kind ==
               TransactionRequestKind::PublicNativeTransfer &&
           request.account_kind == AccountKind::Public &&
           request.caller_key.empty() &&
           request.module_name.empty() &&
           request.module_instance.empty() &&
           isAccountIdHex(request.account_id) &&
           isAccountIdHex(request.destination_account_id) &&
           destinationInitialKeyValid(request.destination_initial_key,
                                      request.destination_account_id) &&
           isAmountLe16Hex(request.amount_le16_hex) &&
           request.amount_le16_hex.find_first_not_of('0') !=
               std::string::npos &&
           (request.signing_source == SigningSource::Software ||
            request.signing_source == SigningSource::Keycard);
}

inline bool isValidTokenInitializationRequest(
    const TransactionRequest& request)
{
    const auto valid_id = [](const std::string& id) {
        return id.size() == 64 &&
               id.find_first_not_of("0123456789abcdef") == std::string::npos &&
               id.find_first_not_of('0') != std::string::npos;
    };

    return request.kind == TransactionRequestKind::TokenInitializeHolding &&
           request.origin == TransactionOrigin::Wallet &&
           request.account_kind == AccountKind::Public &&
           request.signing_source == SigningSource::Software &&
           !request.wallet_storage_path.empty() &&
           request.caller_key.empty() &&
           request.module_name.empty() &&
           request.module_instance.empty() &&
           valid_id(request.account_id) &&
           valid_id(request.token_definition_id) &&
           valid_id(request.token_program_id) &&
           request.account_id != request.token_definition_id &&
           request.account_id != request.token_program_id &&
           request.token_definition_id != request.token_program_id &&
           request.destination_account_id.empty() &&
           request.destination_initial_key.empty() &&
           request.amount_le16_hex.empty();
}

inline bool isValidTokenTransferRequest(
    const TransactionRequest& request)
{
    return request.kind == TransactionRequestKind::TokenTransfer &&
           request.origin == TransactionOrigin::Wallet &&
           request.account_kind == AccountKind::Public &&
           request.signing_source == SigningSource::Software &&
           !request.wallet_storage_path.empty() &&
           request.caller_key.empty() &&
           request.module_name.empty() &&
           request.module_instance.empty() &&
           request.destination_initial_key.empty() &&
           buildTokenTransferPlan(
               request.account_id,
               request.destination_account_id,
               request.token_definition_id,
               request.token_program_id,
               request.amount_le16_hex).has_value();
}

class TransactionRequestStore {
public:

    std::optional<std::uint64_t> createWalletTokenTransfer(
        const std::string& sender,
        const std::string& recipient,
        const std::string& definition,
        const std::string& program,
        const std::string& amount,
        const std::string& storage)
    {
        TransactionRequest request;
        request.id = next_id_;
        request.origin = TransactionOrigin::Wallet;
        request.kind = TransactionRequestKind::TokenTransfer;
        request.account_kind = AccountKind::Public;
        request.signing_source = SigningSource::Software;
        request.wallet_storage_path = storage;
        request.account_id = sender;
        request.destination_account_id = recipient;
        request.token_definition_id = definition;
        request.token_program_id = program;
        request.amount_le16_hex = amount;

        if (!restore(request))
            return std::nullopt;

        return request.id;
    }

    std::optional<std::uint64_t> createWalletTokenInitializeHolding(
        const std::string& account_id,
        const std::string& definition_id,
        const std::string& program_id,
        const std::string& wallet_storage_path)
    {
        TransactionRequest request;
        request.id = next_id_;
        request.origin = TransactionOrigin::Wallet;
        request.kind = TransactionRequestKind::TokenInitializeHolding;
        request.account_kind = AccountKind::Public;
        request.signing_source = SigningSource::Software;
        request.wallet_storage_path = wallet_storage_path;
        request.account_id = account_id;
        request.token_definition_id = definition_id;
        request.token_program_id = program_id;

        if (!restore(request))
            return std::nullopt;

        return request.id;
    }

    std::optional<std::uint64_t> createWalletShieldingTransfer(
        const std::string& account_id,
        const std::string& destination_account_id,
        const std::string& amount_le16_hex,
        const std::string& wallet_storage_path)
    {
        TransactionRequest request;
        request.id = next_id_;
        request.origin = TransactionOrigin::Wallet;
        request.kind =
            TransactionRequestKind::PublicToOwnedPrivateNativeTransfer;
        request.account_kind = AccountKind::Public;
        request.signing_source = SigningSource::Software;
        request.wallet_storage_path = wallet_storage_path;
        request.account_id = account_id;
        request.destination_account_id = destination_account_id;
        request.amount_le16_hex = amount_le16_hex;

        if (!isValidWalletShieldingRequest(request) || !restore(request))
            return std::nullopt;

        return request.id;
    }

    std::optional<std::uint64_t> createWalletPrivateTransfer(
        const std::string& account_id,
        const std::string& destination_account_id,
        const std::string& amount_le16_hex,
        const std::string& wallet_storage_path)
    {
        TransactionRequest request;
        request.id = next_id_;
        request.origin = TransactionOrigin::Wallet;
        request.kind =
            TransactionRequestKind::PrivateToOwnedPrivateNativeTransfer;
        request.account_kind = AccountKind::Private;
        request.signing_source = SigningSource::Software;
        request.wallet_storage_path = wallet_storage_path;
        request.account_id = account_id;
        request.destination_account_id = destination_account_id;
        request.amount_le16_hex = amount_le16_hex;

        if (!isValidWalletPrivateTransferRequest(request) || !restore(request))
            return std::nullopt;

        return request.id;
    }

    std::optional<std::uint64_t> createWalletDeshieldingTransfer(
        const std::string& account_id,
        const std::string& destination_account_id,
        const std::string& amount_le16_hex,
        const std::string& wallet_storage_path)
    {
        TransactionRequest request;
        request.id = next_id_;
        request.origin = TransactionOrigin::Wallet;
        request.kind =
            TransactionRequestKind::PrivateToPublicNativeTransfer;
        request.account_kind = AccountKind::Private;
        request.signing_source = SigningSource::Software;
        request.wallet_storage_path = wallet_storage_path;
        request.account_id = account_id;
        request.destination_account_id = destination_account_id;
        request.amount_le16_hex = amount_le16_hex;

        if (!isValidWalletDeshieldingRequest(request) || !restore(request))
            return std::nullopt;

        return request.id;
    }

    std::optional<std::uint64_t> createWalletPublicTransfer(
        const std::string& account_id,
        const std::string& destination_account_id,
        const std::string& amount_le16_hex,
        SigningSource signing_source,
        const std::string& wallet_storage_path = {},
        const std::string& destination_initial_key = {})
    {
        if (!isAccountIdHex(account_id) ||
            !isAccountIdHex(destination_account_id) ||
            !destinationInitialKeyValid(destination_initial_key, destination_account_id) ||
            !isAmountLe16Hex(amount_le16_hex) ||
            amount_le16_hex.find_first_not_of('0') ==
                std::string::npos ||
            signing_source == SigningSource::Unknown) {
            return std::nullopt;
        }

        const std::uint64_t id = next_id_++;

        TransactionRequest request;
        request.id = id;
        request.origin = TransactionOrigin::Wallet;
        request.wallet_storage_path = wallet_storage_path;
        request.kind = TransactionRequestKind::PublicNativeTransfer;
        request.account_id = account_id;
        request.account_kind = AccountKind::Public;
        request.signing_source = signing_source;
        request.destination_account_id = destination_account_id;
        request.destination_initial_key = destination_initial_key;
        request.amount_le16_hex = amount_le16_hex;

        requests_.emplace(id, std::move(request));
        return id;
    }

    std::optional<std::uint64_t> createPublicTransfer(
        const std::string& caller_key,
        const std::string& module_name,
        const std::string& module_instance,
        const std::string& account_id,
        const std::string& destination_account_id,
        const std::string& amount_le16_hex,
        SigningSource signing_source,
        const std::string& wallet_storage_path = {})
    {
        if (caller_key.empty() ||
            module_name.empty() ||
            account_id.empty() ||
            destination_account_id.empty() ||
            amount_le16_hex.empty()) {
            return std::nullopt;
        }

        const std::uint64_t id = next_id_++;

        TransactionRequest request;
        request.id = id;
        request.wallet_storage_path = wallet_storage_path;
        request.kind =
            TransactionRequestKind::PublicNativeTransfer;
        request.caller_key = caller_key;
        request.module_name = module_name;
        request.module_instance = module_instance;
        request.account_id = account_id;
        request.account_kind = AccountKind::Public;
        request.signing_source = signing_source;
        request.destination_account_id = destination_account_id;
        request.amount_le16_hex = amount_le16_hex;

        requests_.emplace(id, std::move(request));

        return id;
    }

    std::optional<std::uint64_t> createPrivateToPublicTransfer(
        const std::string& caller_key,
        const std::string& module_name,
        const std::string& module_instance,
        const std::string& account_id,
        const std::string& destination_account_id,
        const std::string& amount_le16_hex,
        SigningSource signing_source,
        const std::string& wallet_storage_path = {})
    {
        if (caller_key.empty() ||
            module_name.empty() ||
            account_id.empty() ||
            destination_account_id.empty() ||
            amount_le16_hex.empty()) {
            return std::nullopt;
        }

        const std::uint64_t id = next_id_++;

        TransactionRequest request;
        request.id = id;
        request.wallet_storage_path = wallet_storage_path;
        request.kind =
            TransactionRequestKind::PrivateToPublicNativeTransfer;
        request.caller_key = caller_key;
        request.module_name = module_name;
        request.module_instance = module_instance;
        request.account_id = account_id;
        request.account_kind = AccountKind::Private;
        request.signing_source = signing_source;
        request.destination_account_id =
            destination_account_id;
        request.amount_le16_hex = amount_le16_hex;

        requests_.emplace(id, std::move(request));

        return id;
    }

    std::optional<std::uint64_t> createPublicToOwnedPrivateTransfer(
        const std::string& caller_key,
        const std::string& module_name,
        const std::string& module_instance,
        const std::string& account_id,
        const std::string& destination_account_id,
        const std::string& amount_le16_hex,
        SigningSource signing_source,
        const std::string& wallet_storage_path = {})
    {
        if (caller_key.empty() ||
            module_name.empty() ||
            account_id.empty() ||
            destination_account_id.empty() ||
            amount_le16_hex.empty()) {
            return std::nullopt;
        }

        const std::uint64_t id = next_id_++;

        TransactionRequest request;
        request.id = id;
        request.wallet_storage_path = wallet_storage_path;
        request.kind =
            TransactionRequestKind::
                PublicToOwnedPrivateNativeTransfer;
        request.caller_key = caller_key;
        request.module_name = module_name;
        request.module_instance = module_instance;
        request.account_id = account_id;
        request.account_kind = AccountKind::Public;
        request.signing_source = signing_source;
        request.destination_account_id =
            destination_account_id;
        request.amount_le16_hex = amount_le16_hex;

        requests_.emplace(id, std::move(request));

        return id;
    }

    std::optional<std::uint64_t> createPrivateToOwnedPrivateTransfer(
        const std::string& caller_key,
        const std::string& module_name,
        const std::string& module_instance,
        const std::string& account_id,
        const std::string& destination_account_id,
        const std::string& amount_le16_hex,
        SigningSource signing_source,
        const std::string& wallet_storage_path = {})
    {
        if (caller_key.empty() ||
            module_name.empty() ||
            account_id.empty() ||
            destination_account_id.empty() ||
            amount_le16_hex.empty()) {
            return std::nullopt;
        }

        const std::uint64_t id = next_id_++;

        TransactionRequest request;
        request.id = id;
        request.wallet_storage_path = wallet_storage_path;
        request.kind =
            TransactionRequestKind::
                PrivateToOwnedPrivateNativeTransfer;
        request.caller_key = caller_key;
        request.module_name = module_name;
        request.module_instance = module_instance;
        request.account_id = account_id;
        request.account_kind = AccountKind::Private;
        request.signing_source = signing_source;
        request.destination_account_id =
            destination_account_id;
        request.amount_le16_hex = amount_le16_hex;

        requests_.emplace(id, std::move(request));

        return id;
    }

    std::optional<TransactionRequest> find(
        std::uint64_t id) const
    {
        const auto it = requests_.find(id);

        if (it == requests_.end())
            return std::nullopt;

        return it->second;
    }

    // Attach or replace the fee review of a pending request owned by the
    // open wallet. Executing or finished requests keep the review they ran
    // with.
    bool attachFeeReview(
        std::uint64_t id,
        const std::string& wallet_storage_path,
        const FeeReview& review)
    {
        const auto it = requests_.find(id);

        if (it == requests_.end() ||
            it->second.status != TransactionRequestStatus::Pending ||
            wallet_storage_path.empty() ||
            it->second.wallet_storage_path != wallet_storage_path) {
            return false;
        }

        it->second.fee_review = review;
        return true;
    }

    bool beginExecution(
        std::uint64_t id)
    {
        const auto it = requests_.find(id);

        if (it == requests_.end() ||
            it->second.status !=
                TransactionRequestStatus::Pending) {
            return false;
        }

        it->second.status =
            TransactionRequestStatus::Executing;

        return true;
    }

    // Returns an Executing request to Pending. Only for a request whose
    // execution provably sent nothing (the final dry run proved it), so it
    // keeps its review state and may be reviewed or cancelled again.
    bool abortUnsentExecution(
        std::uint64_t id)
    {
        const auto it = requests_.find(id);

        if (it == requests_.end() ||
            it->second.status !=
                TransactionRequestStatus::Executing) {
            return false;
        }

        it->second.status =
            TransactionRequestStatus::Pending;

        return true;
    }

    // Ends a fee preview that provably sent nothing: Executing -> Pending
    // with the validated review attached, in one step.
    bool completeUnsentPreview(
        std::uint64_t id,
        const std::string& wallet_storage_path,
        const FeeReview& review)
    {
        const auto it = requests_.find(id);

        if (it == requests_.end() ||
            it->second.status != TransactionRequestStatus::Executing ||
            wallet_storage_path.empty() ||
            it->second.wallet_storage_path != wallet_storage_path) {
            return false;
        }

        it->second.status = TransactionRequestStatus::Pending;
        it->second.fee_review = review;
        return true;
    }

    bool markSucceeded(
        std::uint64_t id,
        const std::string& result)
    {
        const auto it = requests_.find(id);

        if (it == requests_.end() ||
            it->second.status !=
                TransactionRequestStatus::Executing) {
            return false;
        }

        it->second.status =
            TransactionRequestStatus::Succeeded;

        it->second.result = result;

        return true;
    }

    bool markExecutionFailed(
        std::uint64_t id,
        const std::string& result)
    {
        const auto it = requests_.find(id);

        if (it == requests_.end() ||
            it->second.status !=
                TransactionRequestStatus::Executing) {
            return false;
        }

        it->second.status =
            TransactionRequestStatus::ExecutionFailed;

        it->second.result = result;

        return true;
    }

    bool markIndeterminate(
        std::uint64_t id,
        const std::string& result)
    {
        const auto it = requests_.find(id);

        if (it == requests_.end() ||
            it->second.status !=
                TransactionRequestStatus::Executing) {
            return false;
        }

        it->second.status =
            TransactionRequestStatus::Indeterminate;

        it->second.result = result;

        return true;
    }

    // A request recovered as Indeterminate after a restart carries only the
    // recovery marker; durable quarantine evidence for it (the unrecorded
    // LEZ result, with any transaction hash) replaces that marker so the
    // hash stays pollable. Nothing else is ever overwritten.
    bool attachRecoveredEvidence(std::uint64_t id, const std::string& evidence)
    {
        const auto it = requests_.find(id);
        if (it == requests_.end() ||
            it->second.status != TransactionRequestStatus::Indeterminate ||
            it->second.result != kRecoveredAfterRestart)
            return false;
        it->second.result = evidence;
        return true;
    }

    // Only a positive poll moves a request forward; nothing here ever
    // downgrades or fails a submitted or indeterminate request.
    bool markIncluded(std::uint64_t id)
    {
        const auto it = requests_.find(id);

        if (it == requests_.end() || !pollableTxHash(it->second).has_value())
            return false;

        it->second.status = TransactionRequestStatus::Included;
        return true;
    }

    bool cancelWalletPending(std::uint64_t id)
    {
        const auto it = requests_.find(id);

        if (it == requests_.end() ||
            it->second.origin != TransactionOrigin::Wallet ||
            it->second.status !=
                TransactionRequestStatus::Pending) {
            return false;
        }

        it->second.status =
            TransactionRequestStatus::Rejected;

        return true;
    }

    bool reject(std::uint64_t id)
    {
        const auto it = requests_.find(id);

        if (it == requests_.end() ||
            it->second.status !=
                TransactionRequestStatus::Pending) {
            return false;
        }

        it->second.status =
            TransactionRequestStatus::Rejected;

        return true;
    }

    bool remove(std::uint64_t id)
    {
        return requests_.erase(id) != 0;
    }

    std::size_t size() const
    {
        return requests_.size();
    }

    std::vector<TransactionRequest> all() const
    {
        std::vector<TransactionRequest> result;
        result.reserve(requests_.size());

        for (const auto& [id, request] : requests_)
            result.push_back(request);

        return result;
    }

    bool restore(
        const TransactionRequest& request)
    {
        const bool token_init =
            request.kind == TransactionRequestKind::TokenInitializeHolding;

        const bool token_transfer =
            request.kind == TransactionRequestKind::TokenTransfer;

        if (token_transfer) {
            if (!isValidTokenTransferRequest(request))
                return false;
        } else if (token_init) {
            if (!isValidTokenInitializationRequest(request))
                return false;
        } else if (!request.token_definition_id.empty() ||
                   !request.token_program_id.empty()) {
            return false;
        }

        if (request.id == 0 ||
            request.id ==
                std::numeric_limits<std::uint64_t>::max() ||
            (request.origin == TransactionOrigin::Provider &&
             (request.caller_key.empty() ||
              request.module_name.empty() ||
              !request.destination_initial_key.empty())) ||
            // A persisted key must be canonical and derive the destination.
            !destinationInitialKeyValid(request.destination_initial_key,
                                        request.destination_account_id) ||
            (!token_init && !token_transfer &&
             request.origin == TransactionOrigin::Wallet &&
             (!request.caller_key.empty() ||
              !request.module_name.empty() ||
              !request.module_instance.empty() ||
              (request.kind !=
                   TransactionRequestKind::PublicNativeTransfer &&
               !isValidWalletShieldingRequest(request) &&
               !isValidWalletPrivateSourceRequest(request)) ||
              (request.account_kind != AccountKind::Public &&
               !isValidWalletPrivateSourceRequest(request)) ||
              !isAccountIdHex(request.account_id) ||
              !isAccountIdHex(request.destination_account_id) ||
              !isAmountLe16Hex(request.amount_le16_hex) ||
              request.amount_le16_hex.find_first_not_of('0') ==
                  std::string::npos ||
              request.signing_source == SigningSource::Unknown)) ||
            request.account_id.empty() ||
            (!token_init &&
             (request.destination_account_id.empty() ||
              request.amount_le16_hex.empty()))) {
            return false;
        }

        const bool source_should_be_public =
            token_init || token_transfer ||
            request.kind ==
                TransactionRequestKind::PublicNativeTransfer ||
            request.kind ==
                TransactionRequestKind::
                    PublicToOwnedPrivateNativeTransfer;

        if (source_should_be_public !=
            (request.account_kind ==
                AccountKind::Public)) {
            return false;
        }

        const auto [it, inserted] =
            requests_.emplace(
                request.id,
                request);

        if (!inserted)
            return false;

        if (request.id >= next_id_)
            next_id_ = request.id + 1;

        return true;
    }

private:
    std::uint64_t next_id_ = 1;
    std::map<std::uint64_t, TransactionRequest> requests_;
};

} // namespace field

#endif

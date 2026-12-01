#ifndef FIELD_TRANSACTION_REQUEST_STORE_H
#define FIELD_TRANSACTION_REQUEST_STORE_H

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
    Indeterminate
};

enum class TransactionRequestKind {
    PublicNativeTransfer,
    PrivateToPublicNativeTransfer,
    PublicToOwnedPrivateNativeTransfer,
    PrivateToOwnedPrivateNativeTransfer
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
    std::string amount_le16_hex;

    TransactionRequestStatus status =
        TransactionRequestStatus::Pending;

    std::string result;
};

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
           isAmountLe16Hex(request.amount_le16_hex) &&
           request.amount_le16_hex.find_first_not_of('0') !=
               std::string::npos &&
           (request.signing_source == SigningSource::Software ||
            request.signing_source == SigningSource::Keycard);
}

class TransactionRequestStore {
public:

    std::optional<std::uint64_t> createWalletPublicTransfer(
        const std::string& account_id,
        const std::string& destination_account_id,
        const std::string& amount_le16_hex,
        SigningSource signing_source,
        const std::string& wallet_storage_path = {})
    {
        if (!isAccountIdHex(account_id) ||
            !isAccountIdHex(destination_account_id) ||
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
        if (request.id == 0 ||
            request.id ==
                std::numeric_limits<std::uint64_t>::max() ||
            (request.origin == TransactionOrigin::Provider &&
             (request.caller_key.empty() ||
              request.module_name.empty())) ||
            (request.origin == TransactionOrigin::Wallet &&
             (!request.caller_key.empty() ||
              !request.module_name.empty() ||
              !request.module_instance.empty() ||
              request.kind !=
                  TransactionRequestKind::PublicNativeTransfer ||
              request.account_kind != AccountKind::Public ||
              !isAccountIdHex(request.account_id) ||
              !isAccountIdHex(request.destination_account_id) ||
              !isAmountLe16Hex(request.amount_le16_hex) ||
              request.amount_le16_hex.find_first_not_of('0') ==
                  std::string::npos ||
              request.signing_source == SigningSource::Unknown)) ||
            request.account_id.empty() ||
            request.destination_account_id.empty() ||
            request.amount_le16_hex.empty()) {
            return false;
        }

        const bool source_should_be_public =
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

#ifndef FIELD_TRANSACTION_REQUEST_PERSISTENCE_H
#define FIELD_TRANSACTION_REQUEST_PERSISTENCE_H

#include "transaction_request_store.h"

#include <cstdint>
#include <optional>
#include <string>

#include <nlohmann/json.hpp>

namespace field {

inline const char* transactionKindName(
    TransactionRequestKind kind)
{
    switch (kind) {
    case TransactionRequestKind::PublicNativeTransfer:
        return "public_native_transfer";
    case TransactionRequestKind::PrivateToPublicNativeTransfer:
        return "private_to_public_native_transfer";
    case TransactionRequestKind::PublicToOwnedPrivateNativeTransfer:
        return "public_to_owned_private_native_transfer";
    case TransactionRequestKind::PrivateToOwnedPrivateNativeTransfer:
        return "private_to_owned_private_native_transfer";
    case TransactionRequestKind::TokenInitializeHolding:
        return "token_initialize_holding";
    case TransactionRequestKind::TokenTransfer:
        return "token_transfer";
    }

    return "";
}

inline std::optional<TransactionRequestKind>
parseTransactionKind(const std::string& value)
{
    if (value == "token_transfer")
        return TransactionRequestKind::TokenTransfer;

    if (value == "token_initialize_holding")
        return TransactionRequestKind::TokenInitializeHolding;

    if (value == "public_native_transfer")
        return TransactionRequestKind::PublicNativeTransfer;

    if (value == "private_to_public_native_transfer")
        return TransactionRequestKind::
            PrivateToPublicNativeTransfer;

    if (value == "public_to_owned_private_native_transfer")
        return TransactionRequestKind::
            PublicToOwnedPrivateNativeTransfer;

    if (value == "private_to_owned_private_native_transfer")
        return TransactionRequestKind::
            PrivateToOwnedPrivateNativeTransfer;

    return std::nullopt;
}

inline const char* transactionStatusName(
    TransactionRequestStatus status)
{
    switch (status) {
    case TransactionRequestStatus::Pending:
        return "pending";
    case TransactionRequestStatus::Executing:
        return "executing";
    case TransactionRequestStatus::Succeeded:
        return "succeeded";
    case TransactionRequestStatus::Rejected:
        return "rejected";
    case TransactionRequestStatus::ExecutionFailed:
        return "execution_failed";
    case TransactionRequestStatus::Indeterminate:
        return "indeterminate";
    case TransactionRequestStatus::Included:
        return "included";
    }

    return "";
}

inline std::optional<TransactionRequestStatus>
parseTransactionStatus(const std::string& value)
{
    if (value == "pending")
        return TransactionRequestStatus::Pending;

    if (value == "executing")
        return TransactionRequestStatus::Executing;

    if (value == "succeeded")
        return TransactionRequestStatus::Succeeded;

    if (value == "rejected")
        return TransactionRequestStatus::Rejected;

    if (value == "execution_failed")
        return TransactionRequestStatus::ExecutionFailed;

    if (value == "indeterminate")
        return TransactionRequestStatus::Indeterminate;

    if (value == "included")
        return TransactionRequestStatus::Included;

    return std::nullopt;
}

inline const char* persistedAccountKindName(
    AccountKind kind)
{
    return kind == AccountKind::Public
        ? "public"
        : "private";
}

inline std::optional<AccountKind>
parsePersistedAccountKind(const std::string& value)
{
    if (value == "public")
        return AccountKind::Public;

    if (value == "private")
        return AccountKind::Private;

    return std::nullopt;
}

inline const char* signingSourceName(SigningSource source)
{
    switch (source) {
    case SigningSource::Unknown:
        return "unknown";
    case SigningSource::Software:
        return "software";
    case SigningSource::Keycard:
        return "keycard";
    }

    return "unknown";
}

inline std::optional<SigningSource>
parseSigningSource(const std::string& value)
{
    if (value == "unknown")
        return SigningSource::Unknown;

    if (value == "software")
        return SigningSource::Software;

    if (value == "keycard")
        return SigningSource::Keycard;

    return std::nullopt;
}

inline std::string transactionStoreToJsonString(
    const TransactionRequestStore& store)
{
    nlohmann::json root;
    root["version"] = 8;
    root["requests"] = nlohmann::json::array();

    for (const auto& request : store.all()) {
        root["requests"].push_back({
            {"id", request.id},
            {"kind", transactionKindName(request.kind)},
            {"origin", request.origin == TransactionOrigin::Wallet
                ? "wallet" : "provider"},
            {"walletStoragePath", request.wallet_storage_path},
            {"callerKey", request.caller_key},
            {"moduleName", request.module_name},
            {"moduleInstance", request.module_instance},
            {"accountId", request.account_id},
            {"accountKind",
             persistedAccountKindName(
                 request.account_kind)},
            {"signingSource",
             signingSourceName(
                 request.signing_source)},
            {"destinationAccountId",
             request.destination_account_id},
            {"destinationInitialKey",
             request.destination_initial_key},
            {"amountLe16Hex",
             request.amount_le16_hex},
            {"tokenDefinitionId", request.token_definition_id},
            {"tokenProgramId", request.token_program_id},
            {"status",
             transactionStatusName(
                 request.status)},
            {"result", request.result},
            {"feeReview", request.fee_review.has_value()
                ? feeReviewToJson(*request.fee_review)
                : nlohmann::json(nullptr)},
        });
    }

    return root.dump();
}

inline std::optional<TransactionRequestStore>
transactionStoreFromJsonString(
    const std::string& raw)
{
    const auto root =
        nlohmann::json::parse(
            raw,
            nullptr,
            false);

    if (root.is_discarded() ||
        !root.is_object() ||
        !root.contains("version") ||
        !root["version"].is_number_integer() ||
        (root["version"].get<int>() != 1 &&
         root["version"].get<int>() != 2 &&
         root["version"].get<int>() != 3 &&
         root["version"].get<int>() != 4 &&
         root["version"].get<int>() != 5 &&
         root["version"].get<int>() != 6 &&
         root["version"].get<int>() != 7 &&
         root["version"].get<int>() != 8) ||
        !root.contains("requests") ||
        !root["requests"].is_array()) {
        return std::nullopt;
    }

    const int version = root["version"].get<int>();

    TransactionRequestStore store;

    for (const auto& value : root["requests"]) {
        if (!value.is_object())
            return std::nullopt;

        const char* required_strings[] = {
            "kind",
            "callerKey",
            "moduleName",
            "moduleInstance",
            "accountId",
            "accountKind",
            "destinationAccountId",
            "amountLe16Hex",
            "status",
            "result",
        };

        for (const char* key : required_strings) {
            if (!value.contains(key) ||
                !value[key].is_string()) {
                return std::nullopt;
            }
        }

        if (!value.contains("id") ||
            (!value["id"].is_number_unsigned() &&
             !value["id"].is_number_integer())) {
            return std::nullopt;
        }

        std::uint64_t id = 0;

        if (value["id"].is_number_unsigned()) {
            id = value["id"].get<std::uint64_t>();
        } else {
            const auto signed_id =
                value["id"].get<std::int64_t>();

            if (signed_id <= 0)
                return std::nullopt;

            id =
                static_cast<std::uint64_t>(
                    signed_id);
        }

        const auto kind =
            parseTransactionKind(
                value["kind"].get<std::string>());

        const auto status =
            parseTransactionStatus(
                value["status"].get<std::string>());

        const auto account_kind =
            parsePersistedAccountKind(
                value["accountKind"].
                    get<std::string>());

        if (!kind.has_value() ||
            !status.has_value() ||
            !account_kind.has_value() ||
            (version < 8 &&
             *kind == TransactionRequestKind::TokenTransfer) ||
            (version < 7 &&
             *kind == TransactionRequestKind::TokenInitializeHolding) ||
            (version < 5 &&
             *status == TransactionRequestStatus::Included)) {
            return std::nullopt;
        }

        SigningSource signing_source = SigningSource::Unknown;

        if (version >= 2) {
            if (!value.contains("signingSource") ||
                !value["signingSource"].is_string()) {
                return std::nullopt;
            }

            const auto parsed_source =
                parseSigningSource(
                    value["signingSource"].
                        get<std::string>());

            if (!parsed_source.has_value())
                return std::nullopt;

            signing_source = *parsed_source;
        }

        TransactionOrigin origin = TransactionOrigin::Provider;

        if (version >= 3) {
            if (!value.contains("origin") ||
                !value["origin"].is_string()) {
                return std::nullopt;
            }

            const std::string origin_name =
                value["origin"].get<std::string>();

            if (origin_name == "wallet") {
                origin = TransactionOrigin::Wallet;
            } else if (origin_name != "provider") {
                return std::nullopt;
            }
        }

        TransactionRequest request;
        request.origin = origin;
        if (version >= 4) {
            if (!value.contains("walletStoragePath") ||
                !value["walletStoragePath"].is_string()) {
                return std::nullopt;
            }
            request.wallet_storage_path =
                value["walletStoragePath"].get<std::string>();
        }
        // v6: first-credit initial key (empty when absent); v1-v5 have none.
        if (version >= 6) {
            if (!value.contains("destinationInitialKey") ||
                !value["destinationInitialKey"].is_string())
                return std::nullopt;
            request.destination_initial_key =
                value["destinationInitialKey"].get<std::string>();
        }
        if (version >= 5) {
            if (!value.contains("feeReview"))
                return std::nullopt;
            if (!value["feeReview"].is_null()) {
                auto review = feeReviewFromJson(value["feeReview"]);
                if (!review.has_value())
                    return std::nullopt;
                request.fee_review = std::move(*review);
            }
        }
        if (version >= 7) {
            if (!value.contains("tokenDefinitionId") ||
                !value["tokenDefinitionId"].is_string() ||
                !value.contains("tokenProgramId") ||
                !value["tokenProgramId"].is_string())
                return std::nullopt;

            request.token_definition_id =
                value["tokenDefinitionId"].get<std::string>();
            request.token_program_id =
                value["tokenProgramId"].get<std::string>();
        }

        request.signing_source = signing_source;
        request.id = id;
        request.kind = *kind;
        request.caller_key =
            value["callerKey"].get<std::string>();
        request.module_name =
            value["moduleName"].get<std::string>();
        request.module_instance =
            value["moduleInstance"].get<std::string>();
        request.account_id =
            value["accountId"].get<std::string>();
        request.account_kind = *account_kind;
        request.destination_account_id =
            value["destinationAccountId"].
                get<std::string>();
        request.amount_le16_hex =
            value["amountLe16Hex"].
                get<std::string>();
        request.status = *status;
        request.result =
            value["result"].get<std::string>();

        if (!store.restore(request))
            return std::nullopt;
    }

    return store;
}

} // namespace field

#endif

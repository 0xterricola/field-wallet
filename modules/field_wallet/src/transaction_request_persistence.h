#ifndef FIELD_TRANSACTION_REQUEST_PERSISTENCE_H
#define FIELD_TRANSACTION_REQUEST_PERSISTENCE_H
#include <set>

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
    case TransactionRequestKind::PublicProgramCallReview:
        return "public_program_call_review";
    case TransactionRequestKind::PublicToForeignPrivateNativeTransfer:
        return "public_to_foreign_private_native_transfer";
    case TransactionRequestKind::PrivateToForeignPrivateNativeTransfer:
        return "private_to_foreign_private_native_transfer";
    case TransactionRequestKind::PrivateToForeignPublicNativeTransfer:
        return "private_to_foreign_public_native_transfer";
    }

    return "";
}

inline std::optional<TransactionRequestKind>
parseTransactionKind(const std::string& value)
{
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

    if (value == "public_program_call_review")
        return TransactionRequestKind::PublicProgramCallReview;

    if (value == "public_to_foreign_private_native_transfer")
        return TransactionRequestKind::PublicToForeignPrivateNativeTransfer;
    if (value == "private_to_foreign_private_native_transfer")
        return TransactionRequestKind::PrivateToForeignPrivateNativeTransfer;
    if (value == "private_to_foreign_public_native_transfer")
        return TransactionRequestKind::PrivateToForeignPublicNativeTransfer;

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
    // v8: app-origin program calls are generic ("public_program_call_review",
    // programZoneId / programId / programInstructionHex). Version 7 is unsupported;
    // preserve an unrecognized journal without rewriting it.
    // v8 also records app transfer bindings: appZoneId, and the mutual
    // sourceRequestId / adoptedRequestId links (0 when absent); and the three
    // foreign send kinds with destinationViewingKey (empty unless the
    // recipient is a foreign private account).
    // V9 is used only when a distinct owned-private token route is present.
    // An older V8 reader refuses the journal rather than treating that route
    // as an ordinary public program request.
    const auto all=store.all();
    const bool v13=std::any_of(all.begin(),all.end(),[](const auto& q){return associatedPrivateTokenRequest(q);});
    const bool v12=v13||std::any_of(all.begin(),all.end(),[](const auto& q){return associatedTokenRequest(q);});
    const bool v11=v12||std::any_of(all.begin(),all.end(),[](const auto& q){return receiveLinkTokenRequest(q);});
    const bool v10=v11||std::any_of(all.begin(),all.end(),[](const auto& q){return foreignPrivateTokenRequest(q)||receiveLinkTokenRequest(q);});
    const bool v9=v10||std::any_of(all.begin(),all.end(),[](const auto& q){return ownedPrivateTokenRequest(q);});
    root["version"] = v13?13:(v12?12:(v11?11:(v10?10:(v9?9:8))));
    root["requests"] = nlohmann::json::array();

    for (const auto& request : all) {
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
            {"amountLe16Hex",
             request.amount_le16_hex},
            {"destinationViewingKey", request.destination_viewing_key_hex},
            {"appZoneId", request.app_zone_id},
            {"sourceRequestId", request.source_request_id},
            {"adoptedRequestId", request.adopted_request_id},
            {"programZoneId", request.program_zone_id},
            {"programId", request.program_id},
            {"programInstructionHex", request.program_instruction_hex},
            {"tokenDefinition", request.token_definition},
            {"tokenApproval", request.token_approval
                ? *token_review::canonicalTerms(*request.token_approval) : nlohmann::json(nullptr)},
            {"programApproval", request.program_approval
                ? *generic_approval::canonicalTerms(*request.program_approval)
                : nlohmann::json(nullptr)},
            {"programApprovalDigest", request.program_approval_digest},
            {"status",
             transactionStatusName(
                 request.status)},
            {"result", request.result},
            {"initialFeeCheckUnverified", request.initial_fee_check_unverified},
            {"feeReview", request.fee_review.has_value()
                ? feeReviewToJson(*request.fee_review)
                : nlohmann::json(nullptr)},
            {"userMaximumReview", request.user_maximum_review.has_value()
                ? userMaximumReviewToJson(*request.user_maximum_review)
                : nlohmann::json(nullptr)},
        });
        if(v9){
            auto& row=root["requests"].back();
            row["tokenRoute"]=request.token_route;
            row["tokenPrivateRecipient"]=request.token_private_recipient;
            row["privateTokenApproval"]=request.private_token_approval
                ? *token_review::canonicalTerms(*request.private_token_approval):nlohmann::json(nullptr);
            row["privateTokenPreview"]=request.private_token_preview;
            if(v10){
                row["tokenReceiveRequest"]=request.token_receive_request;
                row["tokenReceiveRequestSha256"]=request.token_receive_request_sha256;
                row["foreignTokenApproval"]=request.foreign_token_approval?
                    *token_review::canonicalTerms(*request.foreign_token_approval):nlohmann::json(nullptr);
                if(v11){
                    row["tokenLinkApproval"]=request.token_link_approval?*token_review::canonicalTerms(*request.token_link_approval):nlohmann::json(nullptr);
                    row["tokenLinkMetadata"]=request.token_link_metadata?*request.token_link_metadata:nlohmann::json(nullptr);
                    if(v12){
                        row["associatedTokenPayload"]=request.associated_token_payload;
                        row["associatedTokenApproval"]=request.associated_token_approval?*token_review::canonicalTerms(*request.associated_token_approval):nlohmann::json(nullptr);
                        if(v13)row["associatedPrivateApproval"]=request.associated_private_approval?*token_review::canonicalTerms(*request.associated_private_approval):nlohmann::json(nullptr);
                    }
                }
            }
        }
    }

    return root.dump();
}

inline std::optional<TransactionRequestStore>
transactionStoreFromJsonString(
    const std::string& raw)
{
    bool duplicate=false;
    std::map<int,std::set<std::string>> object_keys;
    const auto root = nlohmann::json::parse(raw,
        [&](int depth,nlohmann::json::parse_event_t event,nlohmann::json& parsed){
            if(event==nlohmann::json::parse_event_t::object_start)object_keys[depth+1].clear();
            if(event==nlohmann::json::parse_event_t::key&&
                !object_keys[depth].insert(parsed.get<std::string>()).second)duplicate=true;
            return true;
        },false);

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
         root["version"].get<int>() != 8 &&
         root["version"].get<int>() != 9 && root["version"].get<int>() != 10 && root["version"].get<int>() != 11 && root["version"].get<int>() != 12 && root["version"].get<int>() != 13) ||
        !root.contains("requests") ||
        !root["requests"].is_array()) {
        return std::nullopt;
    }

    const int version = root["version"].get<int>();
    if(version>=10&&duplicate)return std::nullopt;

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

        const std::string kind_name = value["kind"].get<std::string>();
        const auto kind = ((kind_name == "public_program_call_review" ||
                kind_name == "public_to_foreign_private_native_transfer" ||
                kind_name == "private_to_foreign_private_native_transfer" ||
                kind_name == "private_to_foreign_public_native_transfer") && version < 8
                   ? std::nullopt : parseTransactionKind(kind_name));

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
        if (version >= 6) {
            if (!value.contains("userMaximumReview"))
                return std::nullopt;
            if (!value["userMaximumReview"].is_null()) {
                auto review = userMaximumReviewFromJson(value["userMaximumReview"]);
                if (!review.has_value() || *kind != TransactionRequestKind::PublicNativeTransfer)
                    return std::nullopt;
                request.user_maximum_review = std::move(*review);
            }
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
        if (version >= 8) {
            for (const char* key : {"programZoneId", "programId", "programInstructionHex"})
                if (!value.contains(key) || !value[key].is_string()) return std::nullopt;
            request.program_zone_id = value["programZoneId"].get<std::string>();
            request.program_id = value["programId"].get<std::string>();
            request.program_instruction_hex = value["programInstructionHex"].get<std::string>();
            if (value.contains("tokenDefinition") || value.contains("tokenApproval")) {
                if (!value.contains("tokenDefinition") || !value["tokenDefinition"].is_string() ||
                    !value.contains("tokenApproval")) return std::nullopt;
                request.token_definition=value["tokenDefinition"].get<std::string>();
                if (!value["tokenApproval"].is_null()) {
                    request.token_approval=token_review::parseTerms(value["tokenApproval"]);
                    if (!request.token_approval) return std::nullopt;
                }
            }
            if(value.contains("programApproval")||value.contains("programApprovalDigest")) {
                if(!value.contains("programApproval")||!value.contains("programApprovalDigest")||
                   !value["programApprovalDigest"].is_string()) return std::nullopt;
                request.program_approval_digest=value["programApprovalDigest"].get<std::string>();
                if(!value["programApproval"].is_null()) {
                    request.program_approval=generic_approval::parseTerms(value["programApproval"]);
                    if(!request.program_approval) return std::nullopt;
                }
            }
        }
        if(version>=9) {
            for(const char* key:{"tokenRoute","tokenPrivateRecipient"})
                if(!value.contains(key)||!value[key].is_string())return std::nullopt;
            if(!value.contains("privateTokenApproval")||!value.contains("privateTokenPreview")||
               !value["privateTokenPreview"].is_boolean())return std::nullopt;
            request.token_route=value["tokenRoute"].get<std::string>();
            request.token_private_recipient=value["tokenPrivateRecipient"].get<std::string>();
            request.private_token_preview=value["privateTokenPreview"].get<bool>();
            if(!value["privateTokenApproval"].is_null()){
                request.private_token_approval=token_review::parseOwnedPrivateTerms(value["privateTokenApproval"]);
                if(!request.private_token_approval)return std::nullopt;
            }
        } else {
            for(const char* key:{"tokenRoute","tokenPrivateRecipient","privateTokenApproval","privateTokenPreview"})
                if(value.contains(key))return std::nullopt; // never downgrade a V9 record
        }
        if(version>=10){
            for(const char* key:{"tokenReceiveRequest","tokenReceiveRequestSha256"})
                if(!value.contains(key)||!value[key].is_string())return std::nullopt;
            if(!value.contains("foreignTokenApproval"))return std::nullopt;
            request.token_receive_request=value["tokenReceiveRequest"].get<std::string>();
            request.token_receive_request_sha256=value["tokenReceiveRequestSha256"].get<std::string>();
            if(!value["foreignTokenApproval"].is_null()){
                request.foreign_token_approval=token_review::parseForeignPrivateTerms(value["foreignTokenApproval"]);
                if(!request.foreign_token_approval)return std::nullopt;
            }
        }else for(const char* key:{"tokenReceiveRequest","tokenReceiveRequestSha256","foreignTokenApproval"})
            if(value.contains(key))return std::nullopt;
        if(version>=11){
            if(!value.contains("tokenLinkApproval")||!value.contains("tokenLinkMetadata"))return std::nullopt;
            if(!value["tokenLinkApproval"].is_null()){
                request.token_link_approval=token_review::parseReceiveLinkTerms(value["tokenLinkApproval"]);
                if(!request.token_link_approval)return std::nullopt;
            }
            if(!value["tokenLinkMetadata"].is_null()){
                if(!value["tokenLinkMetadata"].is_object())return std::nullopt;
                request.token_link_metadata=value["tokenLinkMetadata"];
            }
        }else if(value.contains("tokenLinkApproval")||value.contains("tokenLinkMetadata"))return std::nullopt;
        if(version>=12){
            if(!value.contains("associatedTokenPayload")||!value["associatedTokenPayload"].is_string()||!value.contains("associatedTokenApproval"))return std::nullopt;
            request.associated_token_payload=value["associatedTokenPayload"].get<std::string>();
            if(!value["associatedTokenApproval"].is_null()){
                request.associated_token_approval=token_review::parseAssociatedTerms(value["associatedTokenApproval"]);
                if(!request.associated_token_approval)return std::nullopt;
            }
        }else if(value.contains("associatedTokenPayload")||value.contains("associatedTokenApproval"))return std::nullopt;
        if(version>=13){
            if(!value.contains("associatedPrivateApproval"))return std::nullopt;
            if(!value["associatedPrivateApproval"].is_null()){
                request.associated_private_approval=token_review::parseAssociatedPrivateTerms(value["associatedPrivateApproval"]);
                if(!request.associated_private_approval)return std::nullopt;
            }
        }else if(value.contains("associatedPrivateApproval"))return std::nullopt;
        if (version >= 8) {
            if (!value.contains("appZoneId") || !value["appZoneId"].is_string() ||
                !value.contains("sourceRequestId") ||
                !value["sourceRequestId"].is_number_unsigned() ||
                !value.contains("adoptedRequestId") ||
                !value["adoptedRequestId"].is_number_unsigned())
                return std::nullopt;
            request.app_zone_id = value["appZoneId"].get<std::string>();
            request.source_request_id = value["sourceRequestId"].get<std::uint64_t>();
            request.adopted_request_id = value["adoptedRequestId"].get<std::uint64_t>();
            // The foreign private recipient's viewing public key (empty for
            // every other kind; restore() checks the shape per kind).
            if (!value.contains("destinationViewingKey") ||
                !value["destinationViewingKey"].is_string())
                return std::nullopt;
            request.destination_viewing_key_hex = value["destinationViewingKey"].get<std::string>();
        }
        // Older journals predate app transfer bindings: they are never read
        // from them, so every older request stays unbound.
        request.status = *status;
        request.result =
            value["result"].get<std::string>();

        // Optional presentation-only addition to v8; old journals never
        // infer a phase from an ambiguous raw LEZ result or absent hash.
        if (version >= 8 && value.contains("initialFeeCheckUnverified")) {
            if (!value["initialFeeCheckUnverified"].is_boolean())
                return std::nullopt;
            request.initial_fee_check_unverified =
                value["initialFeeCheckUnverified"].get<bool>();
        }
        if (!store.restore(request))
            return std::nullopt;
    }

    if (!store.linksConsistent())
        return std::nullopt;

    return store;
}

} // namespace field

#endif

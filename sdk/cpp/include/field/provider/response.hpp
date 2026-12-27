#pragma once

#include "contract.hpp"

#include <nlohmann/json.hpp>
#include <set>
#include <stdexcept>

namespace field::provider {

namespace detail {

using Json = nlohmann::json;

inline Error invalidResponse()
{
    return {ErrorKind::InvalidResponse, "invalid_response"};
}

inline Error unknownProposalOutcome()
{
    return {ErrorKind::UnknownOutcome, "proposal_outcome_unknown"};
}

inline std::optional<Json> parseResponse(std::string_view wire)
{
    if (wire.empty() || wire.size() > 262144 ||
        wire.find('\0') != std::string_view::npos)
        return std::nullopt;

    std::vector<std::set<std::string>> objectKeys;

    try {
        auto callback = [&](int depth, Json::parse_event_t event,
                            Json& value) {
            if (depth > 16)
                throw std::runtime_error("response_depth");

            if (event == Json::parse_event_t::object_start)
                objectKeys.emplace_back();

            if (event == Json::parse_event_t::key) {
                if (objectKeys.empty() ||
                    !objectKeys.back().insert(
                        value.get<std::string>()).second)
                    throw std::runtime_error("duplicate_key");
            }

            if (event == Json::parse_event_t::object_end)
                objectKeys.pop_back();

            return true;
        };

        auto response = Json::parse(
            wire.begin(), wire.end(), callback, true);

        if (!response.is_object() ||
            !response.contains("ok") ||
            !response["ok"].is_boolean())
            return std::nullopt;

        return response;
    } catch (const std::exception&) {
        return std::nullopt;
    }
}

inline std::optional<Error> refusal(const Json& response)
{
    if (response["ok"].get<bool>())
        return std::nullopt;

    if (!response.contains("code") ||
        !response["code"].is_string())
        return invalidResponse();

    const auto code = response["code"].get<std::string>();

    static const std::set<std::string> allowed{
        "provider_not_ready",
        "wallet_not_ready",
        "caller_not_eligible",
        "invalid_caller",
        "invalid_capability",
        "connection_request_pending",
        "operation_in_progress",
        "permission_update_failed",
        "permission_denied",
        "account_kind_mismatch",
        "invalid_request",
        "signing_source_unavailable",
        "request_failed",
        "request_not_found",
        "lez_error",
        "sync_incomplete",
        "connection_required",
        "transfer_zone_mismatch"
    };

    return Error{
        ErrorKind::WalletRefusal,
        allowed.contains(code) ? code : "wallet_refused"
    };
}

inline std::optional<std::string> requestId(const Json& value)
{
    std::string id;

    if (value.is_number_unsigned())
        id = std::to_string(value.get<std::uint64_t>());
    else if (value.is_string())
        id = value.get<std::string>();
    else
        return std::nullopt;

    const auto parsed = parseRequestId(id);

    if (!parsed || *parsed == 0)
        return std::nullopt;

    return id;
}

} // namespace detail


namespace detail {

inline Error unknownConnectionOutcome()
{
    return {
        ErrorKind::UnknownOutcome,
        "connection_request_outcome_unknown"
    };
}

inline bool contradictoryRefusal(const Json& r)
{
    return r.contains("requestId") ||
           r.contains("status") ||
           r.contains("capability") ||
           r.contains("capabilities");
}

inline bool definiteConnectionRefusal(
    const Error& error, bool requesting)
{
    if (error.kind != ErrorKind::WalletRefusal)
        return false;

    static const std::set<std::string> common{
        "provider_not_ready",
        "wallet_not_ready",
        "caller_not_eligible",
        "invalid_caller",
        "operation_in_progress"
    };

    return common.contains(error.code) ||
        (requesting && (
            error.code == "invalid_request" ||
            error.code == "invalid_capability" ||
            error.code == "connection_request_pending"));
}

inline std::optional<ConnectionStatus>
connectionStatus(std::string_view value)
{
    if (value == "pending")
        return ConnectionStatus::Pending;
    if (value == "approved")
        return ConnectionStatus::Approved;
    if (value == "rejected")
        return ConnectionStatus::Rejected;
    if (value == "expired")
        return ConnectionStatus::Expired;

    return std::nullopt;
}

inline std::optional<std::vector<Capability>>
decodeCapabilitySet(const Json& value)
{
    if (!value.is_array() ||
        value.empty() || value.size() > 4)
        return std::nullopt;

    std::vector<Capability> result;

    for (const auto& item : value) {
        if (!item.is_string())
            return std::nullopt;

        const auto name = item.get<std::string>();

        if (name == "account.identity.read")
            result.push_back(Capability::AccountIdentityRead);
        else if (name == "account.balance.read")
            result.push_back(Capability::AccountBalanceRead);
        else if (name == "transaction.propose")
            result.push_back(Capability::TransactionPropose);
        else if (name == "public_program.propose")
            result.push_back(Capability::PublicProgramPropose);
        else if (name == "account.private.access")
            result.push_back(Capability::PrivateAccountAccess);
        else
            return std::nullopt;
    }

    return canonicalCapabilities(result);
}

} // namespace detail

inline Result<std::string>
encodeConnectionCapabilities(
    const std::vector<Capability>& capabilities)
{
    const auto normalized =
        canonicalCapabilities(capabilities);

    if (!normalized)
        return Error{
            ErrorKind::InvalidInput,
            "invalid_capabilities"
        };

    if (!connectionScopesSupported(*normalized))
        return Error{
            ErrorKind::InvalidInput,
            "unsupported_connection_scopes"
        };

    auto wire = detail::Json::array();

    for (const auto cap : *normalized)
        wire.push_back(std::string(*capabilityName(cap)));

    return wire.dump();
}

inline Result<ConnectionAcknowledgement>
decodeConnectionAcknowledgement(
    std::string_view wire,
    const std::vector<Capability>& expected)
{
    const auto normalized = canonicalCapabilities(expected);

    if (!normalized)
        return Error{
            ErrorKind::InvalidInput,
            "invalid_capabilities"
        };

    const auto r = detail::parseResponse(wire);

    if (!r)
        return detail::unknownConnectionOutcome();

    if (auto error = detail::refusal(*r)) {
        if (detail::contradictoryRefusal(*r) ||
            !detail::definiteConnectionRefusal(*error, true))
            return detail::unknownConnectionOutcome();

        return *error;
    }

    if (r->contains("code") ||
        !r->contains("requestId") ||
        !(*r)["requestId"].is_string() ||
        !r->contains("status") ||
        (*r)["status"] != "pending" ||
        !r->contains("capabilities"))
        return detail::unknownConnectionOutcome();

    const auto id =
        (*r)["requestId"].get<std::string>();

    const auto caps =
        detail::decodeCapabilitySet((*r)["capabilities"]);

    if (!canonicalConnectionRequestId(id) ||
        !caps || *caps != *normalized)
        return detail::unknownConnectionOutcome();

    if (r->contains("capability")) {
        if (caps->size() != 1 ||
            !(*r)["capability"].is_string() ||
            (*r)["capability"].get<std::string>() !=
                *capabilityName(caps->front()))
            return detail::unknownConnectionOutcome();
    }

    return ConnectionAcknowledgement{
        id, *caps, ConnectionStatus::Pending
    };
}

inline Result<ConnectionOutcome>
decodeConnectionStatus(
    std::string_view wire, std::string_view expectedId)
{
    if (!canonicalConnectionRequestId(expectedId))
        return Error{
            ErrorKind::InvalidInput,
            "invalid_connection_request_id"
        };

    const auto r = detail::parseResponse(wire);

    if (!r)
        return detail::invalidResponse();

    if (auto error = detail::refusal(*r)) {
        if (detail::contradictoryRefusal(*r))
            return detail::invalidResponse();

        return *error;
    }

    if (r->contains("code") ||
        !r->contains("requestId") ||
        !(*r)["requestId"].is_string() ||
        !r->contains("status") ||
        !(*r)["status"].is_string())
        return detail::invalidResponse();

    const auto id =
        (*r)["requestId"].get<std::string>();

    const auto status = detail::connectionStatus(
        (*r)["status"].get<std::string>());

    if (id != expectedId || !status)
        return detail::invalidResponse();

    return ConnectionOutcome{id, *status};
}

// Field's legacy capability request (provider_request_capability) answers
// {"ok":true,"capability":"<name>"} and carries no request ID. A program
// capability is never granted this way: Field answers connection_required.
inline Result<CapabilityAcknowledgement>
decodeCapabilityAcknowledgement(
    std::string_view wire, Capability expected)
{
    const auto unknown = Error{
        ErrorKind::UnknownOutcome,
        "capability_request_outcome_unknown"
    };

    const auto name = capabilityName(expected);

    if (!name)
        return Error{ErrorKind::InvalidInput, "invalid_capability"};

    const auto r = detail::parseResponse(wire);

    if (!r)
        return unknown;

    if (auto error = detail::refusal(*r)) {
        const bool definite =
            detail::definiteConnectionRefusal(*error, true) ||
            error->code == "request_failed" ||
            error->code == "connection_required";

        if (detail::contradictoryRefusal(*r) || !definite)
            return unknown;

        return *error;
    }

    if (r->size() != 2 ||
        !r->contains("capability") ||
        !(*r)["capability"].is_string() ||
        (*r)["capability"].get<std::string>() != *name)
        return unknown;

    return CapabilityAcknowledgement{expected};
}

inline Result<std::vector<Account>>
decodeAccounts(std::string_view wire)
{
    const auto response = detail::parseResponse(wire);

    if (!response)
        return detail::invalidResponse();

    if (auto error = detail::refusal(*response))
        return *error;

    if (!response->contains("accounts") ||
        !(*response)["accounts"].is_array())
        return detail::invalidResponse();

    std::vector<Account> result;
    std::set<std::string> seen;

    for (const auto& item : (*response)["accounts"]) {
        if (!item.is_object() ||
            !item.contains("accountId") ||
            !item["accountId"].is_string() ||
            !item.contains("accountKind") ||
            !item["accountKind"].is_string())
            return detail::invalidResponse();

        const auto id = item["accountId"].get<std::string>();
        const auto kind = item["accountKind"].get<std::string>();

        if (!canonicalAccountId(id) ||
            !seen.insert(id).second)
            return detail::invalidResponse();

        if (kind == "public")
            result.push_back({id, AccountKind::Public});
        else if (kind == "private")
            result.push_back({id, AccountKind::Private});
        else
            return detail::invalidResponse();
    }

    return result;
}


inline Result<NativeBalance>
decodeBalance(std::string_view wire, std::string_view accountId)
{
    if (!canonicalAccountId(accountId))
        return Error{
            ErrorKind::InvalidInput, "invalid_account_id"
        };

    const auto response = detail::parseResponse(wire);

    if (!response)
        return detail::invalidResponse();

    if (auto error = detail::refusal(*response))
        return *error;

    if (!response->contains("balance") ||
        !(*response)["balance"].is_string())
        return detail::invalidResponse();

    const auto amount =
        (*response)["balance"].get<std::string>();

    if (amount.size() > 39 || !encodeAmountLe16Hex(amount))
        return detail::invalidResponse();

    if (response->contains("accountId") &&
        (!(*response)["accountId"].is_string() ||
         (*response)["accountId"].get<std::string>() != accountId))
        return detail::invalidResponse();

    return NativeBalance{std::string(accountId), amount};
}

inline Result<TransferProposal>
decodeTransferProposal(std::string_view wire)
{
    const auto response = detail::parseResponse(wire);

    // A malformed acknowledgement does not prove that
    // the wallet failed to persist the proposal.
    if (!response)
        return detail::unknownProposalOutcome();

    if (auto error = detail::refusal(*response)) {
        static const std::set<std::string> preProposalRefusals{
            "provider_not_ready",
            "wallet_not_ready",
            "caller_not_eligible",
            "invalid_caller",
            "permission_denied",
            "account_kind_mismatch",
            "invalid_request",
            "signing_source_unavailable",
            "sync_incomplete",
            "transfer_zone_mismatch"
        };

        if (error->kind != ErrorKind::WalletRefusal ||
            response->contains("requestId") ||
            !preProposalRefusals.contains(error->code))
            return detail::unknownProposalOutcome();

        return *error;
    }

    if (!response->contains("requestId"))
        return detail::unknownProposalOutcome();

    const auto id = detail::requestId((*response)["requestId"]);

    if (!id)
        return detail::unknownProposalOutcome();

    return TransferProposal{*id};
}

// provider_propose_program_call: the transfer refusals, plus the named
// refusals Field returns before anything is journaled. Anything else stays
// an unknown outcome.
inline Result<TransferProposal>
decodeProgramCallProposal(std::string_view wire)
{
    const auto response = detail::parseResponse(wire);
    if (!response)
        return detail::unknownProposalOutcome();
    if (auto error = detail::refusal(*response)) {
        // Only an explicit pre-proposal verification refusal with no
        // request ID is retryable by the caller; never auto-resubmit.
        if(response->size()==3&&response->contains("code")&&response->at("code")=="recipient_verification_in_progress"&&
           response->contains("retryable")&&response->at("retryable")==true&&!response->contains("requestId"))
            return Error{ErrorKind::WalletRefusal,"recipient_verification_in_progress"};
        static const std::set<std::string> programCallRefusals{
            "program_zone_mismatch",
            "program_proposal_pending",
            "program_id_invalid",
            "program_instruction_empty",
            "program_instruction_invalid",
            "program_instruction_too_long",
            "program_handled_by_wallet",
            "wallet_context_changed"
        };
        const auto code = (*response)["code"];   // refusal() checked it is a string
        if (error->kind == ErrorKind::WalletRefusal &&
            !response->contains("requestId") &&
            programCallRefusals.contains(code.get<std::string>()))
            return Error{ErrorKind::WalletRefusal, code.get<std::string>()};
    }
    return decodeTransferProposal(wire);
}

// provider_attach_program_idl: {"ok":true,"requestId":N,"idlSha256":hex,
// "idlSize":N} for exactly the request asked about, or a refusal. Attaching
// is idempotent (content-addressed), so a refusal or a lost reply changes
// nothing that matters: the review then shows the raw bytes.
inline Result<ProgramIdlAttachment>
decodeProgramIdlAttachment(std::string_view wire, std::string_view expectedId)
{
    const auto response = detail::parseResponse(wire);
    if (!response)
        return detail::invalidResponse();
    if (auto error = detail::refusal(*response))
        return *error;
    if (response->size() != 4 || !response->contains("requestId") ||
        !response->contains("idlSha256") || !response->contains("idlSize"))
        return detail::invalidResponse();
    const auto id = detail::requestId((*response)["requestId"]);
    const auto& sha = (*response)["idlSha256"];
    const auto& size = (*response)["idlSize"];
    if (!id || *id != expectedId || !sha.is_string() || sha.get<std::string>().size() != 64 ||
        sha.get<std::string>().find_first_not_of("0123456789abcdef") != std::string::npos ||
        !size.is_number_unsigned() || size.get<std::uint64_t>() == 0 ||
        size.get<std::uint64_t>() > kProgramIdlMaxBytes)
        return detail::invalidResponse();
    return ProgramIdlAttachment{*id, sha.get<std::string>(),
                                static_cast<std::uint32_t>(size.get<std::uint64_t>())};
}

inline Result<std::optional<std::string>>
decodePendingProgramCall(std::string_view wire)
{
    const auto response = detail::parseResponse(wire);
    if (!response)
        return detail::invalidResponse();
    if (auto error = detail::refusal(*response))
        return *error;
    if (response->size() != 2 || !response->contains("requestId"))
        return detail::invalidResponse();
    const auto& value = (*response)["requestId"];
    if (value.is_null())
        return std::optional<std::string>{};
    const auto id = detail::requestId(value);
    if (!id)
        return detail::invalidResponse();
    return std::optional<std::string>{*id};
}

inline Result<TransactionOutcome>
decodeTransactionOutcome(
    std::string_view wire, std::string_view expectedId)
{
    const auto expected = parseRequestId(expectedId);

    if (!expected || *expected == 0)
        return Error{ErrorKind::InvalidInput, "invalid_request_id"};

    const auto response = detail::parseResponse(wire);

    if (!response)
        return detail::invalidResponse();

    if (auto error = detail::refusal(*response))
        return *error;

    if (!response->contains("requestId") ||
        !response->contains("status") ||
        !(*response)["status"].is_string())
        return detail::invalidResponse();

    const auto id = detail::requestId((*response)["requestId"]);

    if (!id || *id != expectedId)
        return detail::invalidResponse();

    const auto status = (*response)["status"].get<std::string>();

    TransactionStatus normalized;

    if (status == "pending")
        normalized = TransactionStatus::Pending;
    else if (status == "in_wallet_review")
        normalized = TransactionStatus::InWalletReview;
    else if (status == "executing" || status == "submitting")
        normalized = TransactionStatus::Executing;
    else if (status == "submitted")
        normalized = TransactionStatus::Submitted;
    else if (status == "included")
        normalized = TransactionStatus::Included;
    else if (status == "rejected")
        normalized = TransactionStatus::Rejected;
    else if (status == "execution_failed" || status == "failed")
        normalized = TransactionStatus::ExecutionFailed;
    else if (status == "indeterminate" || status == "unknown" || status == "succeeded")
        // Legacy succeeded is not independently verified execution.
        normalized = TransactionStatus::Indeterminate;
    else
        return detail::invalidResponse();

    // A transaction hash, when Field reports one, must be canonical.
    std::optional<std::string> tx_hash;
    if (response->contains("txHash")) {
        const auto& hash = (*response)["txHash"];
        if (!hash.is_string() || hash.get<std::string>().size() != 64 ||
            hash.get<std::string>().find_first_not_of("0123456789abcdef") != std::string::npos)
            return detail::invalidResponse();
        tx_hash = hash.get<std::string>();
    }

    std::optional<ProgramCallReadback> readback;
    if(response->contains("programReadback")){
        const auto& p=(*response)["programReadback"];
        if(normalized!=TransactionStatus::Included||!tx_hash||!p.is_object())return detail::invalidResponse();
        ProgramCallReadback value;
        auto read=[&](const char* key,std::string& dest,std::size_t max,bool id){
            if(!p.contains(key)||!p[key].is_string())return false;
            dest=p[key].get<std::string>();
            return dest.size()<=max&&dest.size()%2==0&&(!id||dest.size()==64)&&
                dest.find_first_not_of("0123456789abcdef")==std::string::npos;
        };
        if(!read("accountId",value.accountId,64,true)||!read("programId",value.programId,64,true)||
           !read("zoneId",value.zoneId,64,true)||!read("instructionHex",value.instructionHex,4096,false)||
           value.instructionHex.empty()||!read("stateHex",value.stateHex,131072,false))return detail::invalidResponse();
        readback=std::move(value);
    }
    // Deliberately discard raw upstream result and diagnostics.
    return TransactionOutcome{*id, normalized, tx_hash, readback};
}

} // namespace field::provider

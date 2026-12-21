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
        "zone_mismatch",
        "public_state_unavailable",
        "public_state_malformed",
        "public_state_too_large"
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

inline Error unknownDisconnectOutcome()
{
    return {
        ErrorKind::UnknownOutcome,
        "disconnect_outcome_unknown"
    };
}

inline bool contradictoryRefusal(const Json& r)
{
    return r.contains("requestId") ||
           r.contains("status") ||
           r.contains("capability") ||
           r.contains("capabilities") ||
           r.contains("disconnected");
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
        else if (name == "program.public.propose")
            result.push_back(Capability::PublicProgramPropose);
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

inline Result<DisconnectAcknowledgement>
decodeDisconnectAcknowledgement(std::string_view wire)
{
    const auto r = detail::parseResponse(wire);

    if (!r)
        return detail::unknownDisconnectOutcome();

    if (auto error = detail::refusal(*r)) {
        if (detail::contradictoryRefusal(*r) ||
            !detail::definiteConnectionRefusal(*error, false))
            return detail::unknownDisconnectOutcome();

        return *error;
    }

    if (r->contains("code") ||
        r->contains("requestId") ||
        r->contains("capabilities") ||
        r->contains("capability") ||
        !r->contains("status") || (*r)["status"] != "disconnected")
        return detail::unknownDisconnectOutcome();

    return DisconnectAcknowledgement{};
}

inline Result<CapabilityAcknowledgement>
decodeCapabilityAcknowledgement(
    std::string_view wire, Capability expected)
{
    const auto result =
        decodeConnectionAcknowledgement(wire, {expected});

    if (const auto* error = std::get_if<Error>(&result)) {
        if (error->kind == ErrorKind::UnknownOutcome)
            return Error{
                ErrorKind::UnknownOutcome,
                "capability_request_outcome_unknown"
            };

        return *error;
    }

    return CapabilityAcknowledgement{
        expected,
        std::get<ConnectionAcknowledgement>(result).requestId
    };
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

inline Result<PublicActorState>
decodePublicActorState(std::string_view wire, const PublicActorQuery& query)
{
    if (!validPublicActorQuery(query))
        return Error{ErrorKind::InvalidInput, "invalid_request"};
    const auto response = detail::parseResponse(wire);
    if (!response)
        return detail::invalidResponse();
    if (auto error = detail::refusal(*response))
        return *error;
    const auto& r = *response;
    const auto matches = [&](const char* key, const std::string& expected) {
        return r.contains(key) && r[key].is_string() && r[key] == expected;
    };
    if (!matches("connectionAccountId", query.connectionAccountId) ||
        !matches("accountId", query.accountId) ||
        !matches("programId", query.programId) ||
        !matches("zoneId", query.zoneId) ||
        !r.contains("found") || !r["found"].is_boolean())
        return detail::invalidResponse();
    if (!r["found"].get<bool>()) {
        if (r.size() != 6 || r.contains("dataHex"))
            return detail::invalidResponse();
        return PublicActorState{query, std::nullopt};
    }
    if (r.size() != 7 || !r.contains("dataHex") || !r["dataHex"].is_string())
        return detail::invalidResponse();
    const auto data = r["dataHex"].get<std::string>();
    if (!validPublicActorData(data))
        return detail::invalidResponse();
    return PublicActorState{query, data};
}

inline Result<ProgramSourceVerification>
decodeProgramSourceVerification(
    std::string_view wire,
    const ProgramSourceQuery& query)
{
    if (!validProgramSourceQuery(query))
        return Error{ErrorKind::InvalidInput, "invalid_request"};

    const auto response = detail::parseResponse(wire);

    if (!response)
        return detail::invalidResponse();

    if (auto error = detail::refusal(*response))
        return *error;

    const auto& r = *response;

    const auto matches = [&](const char* key,
                             const std::string& expected) {
        return r.contains(key) &&
            r[key].is_string() &&
            r[key] == expected;
    };

    if (r.size() != 6 ||
        !r.contains("ok") ||
        !r["ok"].is_boolean() ||
        !r["ok"].get<bool>() ||
        !matches("connectionAccountId", query.connectionAccountId) ||
        !matches("programId", query.programId) ||
        !matches("zoneId", query.zoneId) ||
        !r.contains("artifactStatus") ||
        !r["artifactStatus"].is_string() ||
        !r.contains("executionAuthorized") ||
        !r["executionAuthorized"].is_boolean() ||
        r["executionAuthorized"].get<bool>())
        return detail::invalidResponse();

    using S = ProgramArtifactStatus;

    const auto status = r["artifactStatus"].get<std::string>();

    if (status == "artifact_match_immutable")
        return ProgramSourceVerification{query, S::MatchImmutable};

    if (status == "artifact_match_mutable")
        return ProgramSourceVerification{query, S::MatchMutable};

    if (status == "not_registered")
        return ProgramSourceVerification{query, S::NotRegistered};

    if (status == "evidence_unavailable")
        return ProgramSourceVerification{query, S::EvidenceUnavailable};

    if (status == "context_unavailable")
        return ProgramSourceVerification{query, S::ContextUnavailable};

    if (status == "context_mismatch")
        return ProgramSourceVerification{query, S::ContextMismatch};

    if (status == "artifact_mismatch")
        return ProgramSourceVerification{query, S::ArtifactMismatch};

    return detail::invalidResponse();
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
            "sync_incomplete"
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

// provider_propose_testimonial: the transfer refusals, plus the named
// refusals Field returns before anything is journaled. Anything else stays
// an unknown outcome.
inline Result<TransferProposal>
decodeTestimonialProposal(std::string_view wire)
{
    const auto response = detail::parseResponse(wire);
    if (!response)
        return detail::unknownProposalOutcome();
    if (auto error = detail::refusal(*response)) {
        static const std::set<std::string> testimonialRefusals{
            "testimonial_requires_testnet_zone",
            "testimonial_proposal_pending",
            "testimonial_already_submitted",
            "testimonial_outcome_unknown_do_not_resend",
            "testimonial_text_empty",
            "testimonial_text_invalid",
            "testimonial_text_too_long",
            "testimonial_username_invalid",
            "testimonial_username_too_long"
        };
        const auto code = (*response)["code"];   // refusal() checked it is a string
        if (error->kind == ErrorKind::WalletRefusal &&
            !response->contains("requestId") &&
            testimonialRefusals.contains(code.get<std::string>()))
            return Error{ErrorKind::WalletRefusal, code.get<std::string>()};
    }
    return decodeTransferProposal(wire);
}

inline Result<std::optional<std::string>>
decodePendingTestimonial(std::string_view wire)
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
    else if (status == "executing")
        normalized = TransactionStatus::Executing;
    else if (status == "submitted")
        normalized = TransactionStatus::Submitted;
    else if (status == "included")
        normalized = TransactionStatus::Included;
    else if (status == "rejected")
        normalized = TransactionStatus::Rejected;
    else if (status == "execution_failed")
        normalized = TransactionStatus::ExecutionFailed;
    else if (status == "indeterminate" || status == "succeeded")
        // Legacy succeeded is not independently verified execution.
        normalized = TransactionStatus::Indeterminate;
    else
        return detail::invalidResponse();

    // Deliberately discard raw upstream result and diagnostics.
    return TransactionOutcome{*id, normalized};
}

} // namespace field::provider

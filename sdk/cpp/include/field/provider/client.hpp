#pragma once

#include "response.hpp"

namespace field::provider {

template<typename Transport>
class Client {
public:
    explicit Client(Transport& transport)
        : transport_(transport) {}

    Result<CapabilityAcknowledgement>
    requestCapability(Capability capability)
    {
        const auto name = capabilityName(capability);

        if (!name)
            return Error{
                ErrorKind::InvalidInput, "invalid_capability"
            };

        const auto wire = connectionCall([&] {
            return transport_.requestCapability(*name);
        });

        if (!wire)
            return Error{
                ErrorKind::UnknownOutcome,
                "capability_request_outcome_unknown"
            };

        auto result = decodeCapabilityAcknowledgement(
            *wire, capability);

        if (const auto* error = std::get_if<Error>(&result);
            error && error->kind == ErrorKind::InvalidResponse)
            return Error{
                ErrorKind::UnknownOutcome,
                "capability_request_outcome_unknown"
            };

        return result;
    }

    Result<ConnectionAcknowledgement>
    requestConnection(
        const std::vector<Capability>& capabilities)
    {
        const auto encoded =
            encodeConnectionCapabilities(capabilities);

        if (const auto* error = std::get_if<Error>(&encoded))
            return *error;

        const auto wire = connectionCall([&] {
            return transport_.requestConnection(
                std::get<std::string>(encoded));
        });

        if (!wire)
            return detail::unknownConnectionOutcome();

        return decodeConnectionAcknowledgement(
            *wire, capabilities);
    }

    Result<ConnectionOutcome>
    getConnectionStatus(std::string_view id)
    {
        if (!canonicalConnectionRequestId(id))
            return Error{
                ErrorKind::InvalidInput,
                "invalid_connection_request_id"
            };

        const auto wire = connectionCall([&] {
            return transport_.getConnectionStatus(id);
        });

        if (!wire)
            return transportFailure();

        return decodeConnectionStatus(*wire, id);
    }

    Result<DisconnectAcknowledgement> disconnect()
    {
        const auto wire = connectionCall([&] {
            return transport_.disconnect();
        });

        if (!wire)
            return detail::unknownDisconnectOutcome();

        return decodeDisconnectAcknowledgement(*wire);
    }

    Result<std::vector<Account>> getAccounts()
    {
        const auto wire = transport_.getAccounts();

        if (!wire)
            return transportFailure();

        return decodeAccounts(*wire);
    }


    Result<NativeBalance> getBalance(std::string_view accountId)
    {
        if (!canonicalAccountId(accountId))
            return Error{
                ErrorKind::InvalidInput, "invalid_account_id"
            };

        const auto wire = transport_.getBalance(accountId);

        if (!wire)
            return transportFailure();

        return decodeBalance(*wire, accountId);
    }

    Result<PublicActorState> getPublicActorState(const PublicActorQuery& query)
    {
        if (!validPublicActorQuery(query))
            return Error{ErrorKind::InvalidInput, "invalid_request"};
        const auto wire = connectionCall([&] {
            return transport_.getPublicActorState(query);
        });
        if (!wire)
            return transportFailure();
        return decodePublicActorState(*wire, query);
    }

    Result<ProgramSourceVerification>
    verifyProgramSource(const ProgramSourceQuery& query)
    {
        if (!validProgramSourceQuery(query))
            return Error{ErrorKind::InvalidInput, "invalid_request"};

        const auto wire = connectionCall([&] {
            return transport_.verifyProgramSource(query);
        });

        if (!wire)
            return transportFailure();

        return decodeProgramSourceVerification(*wire, query);
    }

    Result<PublicProgramProposal> requestPublicProgram(const PublicProgramIntent& intent)
    {
        if (!validPublicProgramIntent(intent))
            return Error{ErrorKind::InvalidInput, "invalid_request"};
        const auto accounts = nlohmann::json(intent.orderedAccounts).dump();
        const auto wire = connectionCall([&] {
            return transport_.proposePublicProgram(intent, accounts);
        });
        if (!wire) return detail::unknownProposalOutcome();
        const auto decoded = decodeTransferProposal(*wire);
        if (const auto* error = std::get_if<Error>(&decoded)) return *error;
        return PublicProgramProposal{std::get<TransferProposal>(decoded).requestId};
    }

    // Queues a Testimonial for review in Field. Acknowledgement means
    // queued, not approved or published: poll getTransactionStatus. Exactly
    // one invocation; an unclear reply is an unknown outcome, never retried.
    Result<PublicProgramProposal> requestTestimonial(const TestimonialIntent& intent)
    {
        if (!validTestimonialIntent(intent))
            return Error{ErrorKind::InvalidInput, "invalid_request"};
        const auto wire = connectionCall([&] {
            return transport_.proposeTestimonial(intent);
        });
        if (!wire) return detail::unknownProposalOutcome();
        const auto decoded = decodeTestimonialProposal(*wire);
        if (const auto* error = std::get_if<Error>(&decoded)) return *error;
        return PublicProgramProposal{std::get<TransferProposal>(decoded).requestId};
    }

    Result<TransferProposal>
    requestTransfer(const NativeTransferIntent& intent)
    {
        const auto encoded = encodeNativeTransfer(intent);

        if (const auto* error = std::get_if<Error>(&encoded))
            return *error;

        const auto wire = transport_.propose(
            std::get<WireNativeTransfer>(encoded));

        // Exactly one invocation. No automatic retries.
        if (!wire)
            return detail::unknownProposalOutcome();

        return decodeTransferProposal(*wire);
    }

    Result<TransactionOutcome>
    getTransactionStatus(std::string_view requestId)
    {
        const auto id = parseRequestId(requestId);

        if (!id || *id == 0)
            return Error{
                ErrorKind::InvalidInput, "invalid_request_id"
            };

        const auto wire = transport_.getTransactionStatus(*id);

        if (!wire)
            return transportFailure();

        return decodeTransactionOutcome(*wire, requestId);
    }

    Result<std::optional<std::string>> getPendingTestimonial()
    {
        const auto wire = transport_.getPendingTestimonial();
        if (!wire)
            return transportFailure();
        return decodePendingTestimonial(*wire);
    }

private:
    template<typename Operation>
    static std::optional<std::string>
    connectionCall(Operation operation)
    {
        try {
            return operation();
        } catch (...) {
            return std::nullopt;
        }
    }

    static Error transportFailure()
    {
        return {
            ErrorKind::TransportFailure,
            "transport_failure"
        };
    }

    Transport& transport_;
};

} // namespace field::provider

#pragma once

#include "response.hpp"

namespace field::provider {

template<typename Transport>
class Client {
public:
    explicit Client(Transport& transport)
        : transport_(transport) {}

    // Retired in Field: zone-less capability requests are refused with
    // connection_required. Kept for interface stability; use
    // requestConnection.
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

    // Queues one public program call (the app's exact instruction bytes) for
    // review in Field. Acknowledgement means queued, not approved or sent:
    // poll getTransactionStatus. Exactly one invocation; an unclear reply is
    // an unknown outcome and is never retried.
    Result<PublicProgramProposal> requestProgramCall(const ProgramIntent& intent)
    {
        if (!validProgramIntent(intent))
            return Error{ErrorKind::InvalidInput, "invalid_request"};
        const auto wire = connectionCall([&] {
            return transport_.proposeProgramCall(intent);
        });
        if (!wire) return detail::unknownProposalOutcome();
        const auto decoded = decodeProgramCallProposal(*wire);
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

    // Attaches the program's registered IDL (its exact canonical bytes) to this
    // app's pending program-call review, so Field can decode the instruction for
    // the user. Field checks the bytes against the program's fresh registry
    // entry; the app's copy is never trusted. Idempotent and safe to repeat
    // after a restart. Not an approval: nothing is signed or sent.
    Result<ProgramIdlAttachment> attachProgramIdl(std::string_view requestId,
                                                  std::string_view idlBytes)
    {
        const auto id = parseRequestId(requestId);
        if (!id || *id == 0)
            return Error{ErrorKind::InvalidInput, "invalid_request_id"};
        if (idlBytes.empty() || idlBytes.size() > kProgramIdlMaxBytes)
            return Error{ErrorKind::InvalidInput, "invalid_program_idl"};
        static constexpr char digits[] = "0123456789abcdef";
        std::string hex;
        hex.reserve(idlBytes.size() * 2);
        for (const unsigned char c : idlBytes) {
            hex += digits[c >> 4];
            hex += digits[c & 15];
        }
        const auto wire = connectionCall([&] { return transport_.attachProgramIdl(*id, hex); });
        if (!wire)
            return transportFailure();
        return decodeProgramIdlAttachment(*wire, requestId);
    }

    // This app's pending review for one program, if any (read-only), so an
    // app can recover after a restart instead of proposing again.
    Result<std::optional<std::string>> getPendingProgramCall(std::string_view programId)
    {
        if (!canonicalProgramId(programId))
            return Error{ErrorKind::InvalidInput, "invalid_program_id"};
        const auto wire = transport_.getPendingProgramCall(programId);
        if (!wire)
            return transportFailure();
        return decodePendingProgramCall(*wire);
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

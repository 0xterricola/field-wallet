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

    // Existing account.balance.read grant, public accounts only.
    Result<PublicTokenBalance> getPublicTokenBalance(const PublicToken& asset)
    {
        if (!validPublicToken(asset)) return Error{ErrorKind::InvalidInput,"invalid_token"};
        const auto wire=transport_.getPublicTokenBalance(asset);
        if (!wire) return transportFailure();
        const auto reply=detail::parseResponse(*wire);
        if (!reply) return detail::invalidResponse();
        if (auto error=detail::refusal(*reply)) return *error;
        for (const auto& [key,value] : std::initializer_list<std::pair<const char*,std::string>>{
                {"accountId",asset.accountId},{"zoneId",asset.zoneId},
                {"programId",asset.programId},{"definitionId",asset.definitionId}})
            if (!reply->contains(key) || reply->at(key)!=value) return detail::invalidResponse();
        if (!reply->contains("balance") || !reply->at("balance").is_string())
            return detail::invalidResponse();
        const auto raw=reply->at("balance").template get<std::string>();
        if (!encodeAmountLe16Hex(raw)) return detail::invalidResponse();
        return PublicTokenBalance{asset,raw};
    }

    // public_program.propose queues a typed request, never an approval.
    Result<PublicProgramProposal> requestPublicTokenInitialization(const PublicToken& asset)
    {
        if (!validPublicToken(asset)) return Error{ErrorKind::InvalidInput,"invalid_token"};
        return queueToken(asset,"01"+asset.definitionId);
    }

    Result<PublicProgramProposal> requestPublicTokenTransfer(const PublicToken& asset,
        const std::string& recipient, std::string_view rawUnits)
    {
        const auto amount=encodeTransferAmount(rawUnits);
        if (!amount || !validPublicToken(asset) || !canonicalProgramId(recipient) ||
            recipient==asset.accountId || recipient==asset.programId || recipient==asset.definitionId)
            return Error{ErrorKind::InvalidInput,"invalid_token_transfer"};
        return queueToken(asset,"02"+recipient+*amount);
    }

    // Explicitly request a public token transfer into an owned private
    // holding. The app must already have separate private-account access
    // and TransactionPropose for that exact recipient, and public program
    // propose for the public source. Wallet enforces every grant; this queues
    // a request only and does not sign, execute, or read private token state.
    Result<PublicProgramProposal> requestPublicTokenTransferToOwnedPrivate(
        const PublicToken& asset,const std::string& recipient,std::string_view rawUnits)
    {
        const auto amount=encodeTransferAmount(rawUnits);
        if(!amount||!validPublicToken(asset)||!canonicalProgramId(recipient)||
           recipient==asset.accountId||recipient==asset.programId||recipient==asset.definitionId)
            return Error{ErrorKind::InvalidInput,"invalid_token_transfer"};
        return queueToken(asset,"02"+recipient+*amount,true);
    }

    // Private-source token sends are typed, proposal-only. Requires scoped
    // TransactionPropose for source, plus separate grant for owned private destination.
    Result<PublicProgramProposal> requestPrivateTokenTransferToPublic(
        const PrivateToken& asset,const std::string& recipient,std::string_view units)
    {return requestPrivateTokenTransfer(asset,recipient,units,false);}
    Result<PublicProgramProposal> requestPrivateTokenTransferToOwnedPrivate(
        const PrivateToken& asset,const std::string& recipient,std::string_view units)
    {return requestPrivateTokenTransfer(asset,recipient,units,true);}

    // Foreign private fungible tokens require a token-specific, initialized
    // holding receive request. This only queues a proposal in the wallet.
    // Field verifies its full protocol evidence and obtains user consent.
    Result<PublicProgramProposal> requestPublicTokenTransferToForeignPrivate(
        const PublicToken& asset,const std::string& request,std::string_view units)
    {return requestForeignPrivateToken(asset,request,units,false);}
    Result<PublicProgramProposal> requestPrivateTokenTransferToForeignPrivate(
        const PrivateToken& asset,const std::string& request,std::string_view units)
    {return requestForeignPrivateToken(PublicToken{asset.accountId,asset.zoneId,asset.programId,asset.definitionId},request,units,true);}

private:
    Result<PublicProgramProposal> requestForeignPrivateToken(const PublicToken& asset,
        const std::string& request,std::string_view rawUnits,bool privateSource)
    {
        const auto amount=encodeTransferAmount(rawUnits);
        constexpr std::string_view prefix="field-token-receive:v1:";
        constexpr std::string_view alphabet="ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789-_";
        constexpr std::string_view finalAlphabet="AEIMQUYcgkosw048";
        if(!amount||!validPublicToken(asset)||
           asset.zoneId!="52a0e23142834d7fd34215a14622015982d3c0b2e5c0252a74addf9bb6671bcb"||
           asset.programId!="d7938095a321baf0b3acfd5837434c0694e32afeb3a948f1725fe3215997d6c9"||request.size()!=2018||
           !std::string_view(request).starts_with(prefix)||
           request.find_first_not_of(alphabet,prefix.size())!=std::string::npos||
           finalAlphabet.find(request.back())==std::string_view::npos)
            return Error{ErrorKind::InvalidInput,"invalid_token_receive_request"};
        return queueTokenEnvelope(asset,*amount+"/"+request,
            privateSource?"token-private-to-foreign-private-v1/":"token-public-to-foreign-private-v1/");
    }
    Result<PublicProgramProposal> requestPrivateTokenTransfer(const PrivateToken& asset,
        const std::string& recipient,std::string_view rawUnits,bool private_destination)
    {
        const PublicToken ids{asset.accountId,asset.zoneId,asset.programId,asset.definitionId};
        const auto amount=encodeTransferAmount(rawUnits);
        if(!amount||!validPublicToken(ids)||!canonicalProgramId(recipient)||
           recipient==ids.accountId||recipient==ids.programId||recipient==ids.definitionId)
            return Error{ErrorKind::InvalidInput,"invalid_token_transfer"};
        return queueTokenEnvelope(ids,"02"+recipient+*amount,
            private_destination?"token-private-to-owned-private-v1/":"token-private-to-public-v1/");
    }
    Result<PublicProgramProposal> queueToken(const PublicToken& asset,const std::string& instruction,
                                            bool ownedPrivate=false)
    {return queueTokenEnvelope(asset,instruction,ownedPrivate?"token-owned-private-v1/":"token-v1/");}
    Result<PublicProgramProposal> queueTokenEnvelope(const PublicToken& asset,const std::string& instruction,
        const std::string& prefix)
    {
        const ProgramIntent wireIntent{asset.accountId,asset.zoneId,asset.programId,
            prefix+asset.definitionId+"/"+instruction};
        const auto wire=connectionCall([&]{return transport_.proposeProgramCall(wireIntent);});
        if (!wire) return detail::unknownProposalOutcome();
        const auto result=decodeProgramCallProposal(*wire);
        if (const auto* error=std::get_if<Error>(&result)) return *error;
        return PublicProgramProposal{std::get<TransferProposal>(result).requestId};
    }

public:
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

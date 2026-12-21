#pragma once

#include "types.hpp"

#include <set>
#include <variant>
#include <vector>

namespace field::provider {

enum class Capability {
    AccountIdentityRead,
    AccountBalanceRead,
    TransactionPropose,
    PublicProgramPropose,
};

enum class AccountKind {
    Public,
    Private
};

enum class TransferRoute {
    PublicToPublic,
    PublicToPrivate,
    PrivateToPublic,
    PrivateToPrivate
};

enum class ConnectionStatus {
    Pending,
    Approved,
    Rejected,
    Expired
};

enum class TransactionStatus {
    Pending,
    Executing,
    Submitted,
    Included,
    Succeeded,
    Rejected,
    ExecutionFailed,
    Indeterminate
};

enum class ErrorKind {
    InvalidInput,
    Unsupported,
    TransportFailure,
    InvalidResponse,
    WalletRefusal,
    UnknownOutcome
};

struct Error {
    ErrorKind kind;
    std::string code;
};

template<typename T>
using Result = std::variant<Error, T>;

struct Account {
    std::string accountId;
    AccountKind kind;
};


struct NativeBalance {
    std::string accountId;
    std::string amountBaseUnits;
};

// Query public chain state only; connectionAccountId identifies an existing
// account-identity grant, not the target of the chain lookup.
struct PublicActorQuery {
    std::string connectionAccountId;
    std::string accountId;
    std::string programId;
    std::string zoneId;
};

struct PublicActorState {
    PublicActorQuery query;
    // nullopt = actor absent from a successfully returned public account.
    // Empty string = actor present with empty bytes. RPC errors are Error.
    std::optional<std::string> dataHex;
};

// Preliminary public single-program proposal shape. There is deliberately
// no submission method yet; this value does not represent approval.
// Read-only verification against Field's application-controlled registry.
struct ProgramSourceQuery {
    std::string connectionAccountId;
    std::string programId;
    std::string zoneId;
};

enum class ProgramArtifactStatus {
    MatchImmutable,
    MatchMutable,
    NotRegistered,
    EvidenceUnavailable,
    ContextUnavailable,
    ContextMismatch,
    ArtifactMismatch
};

struct ProgramSourceVerification {
    ProgramSourceQuery query;
    ProgramArtifactStatus artifactStatus;

    // Artifact identity is never execution authorization.
    static constexpr bool executionAuthorized = false;
};

struct PublicProgramIntent {
    std::string selectedAccount;
    std::string programId;
    std::string zoneId;
    std::vector<std::string> orderedAccounts;
    std::string instructionHex;
};

// A Testimonial (testnet v1) for Field to compose, review and publish. The app
// supplies text and an optional username; Field encodes the instruction,
// sets the timestamp, and publishes only after the user approves it in Field.
struct TestimonialIntent {
    std::string selectedAccount;
    std::string zoneId;
    std::string text;
    std::string username;   // empty: anonymous
};

struct CapabilityRequest {
    Capability capability;
};

// Acknowledgement of a queued request, not a permission grant.
struct CapabilityAcknowledgement {
    Capability capability;
    std::string requestId{};
};

struct ConnectionAcknowledgement {
    std::string requestId;
    std::vector<Capability> capabilities;
    ConnectionStatus status;
};

// Historical consent, not a current permission grant.
struct ConnectionOutcome {
    std::string requestId;
    ConnectionStatus status;
};

struct DisconnectAcknowledgement {};

struct NativeTransferIntent {
    TransferRoute route;
    std::string sender;
    std::string recipient;
    std::string amountBaseUnits;
};

struct PublicProgramProposal {
    std::string requestId;
};

struct TransferProposal {
    std::string requestId;
};

struct TransactionOutcome {
    std::string requestId;
    TransactionStatus status;
};

struct WireNativeTransfer {
    std::string_view method;
    std::string sender;
    std::string recipient;
    std::string amountLe16Hex;
};

inline std::optional<std::string_view>
capabilityName(Capability capability)
{
    switch (capability) {
    case Capability::AccountIdentityRead:
        return "account.identity.read";
    case Capability::AccountBalanceRead:
        return "account.balance.read";
    case Capability::TransactionPropose:
        return "transaction.propose";
    case Capability::PublicProgramPropose:
        return "program.public.propose";
    }

    return std::nullopt;
}

inline bool canonicalConnectionRequestId(
    std::string_view id)
{
    if (id.size() != 32)
        return false;

    bool nonzero = false;

    for (const char c : id) {
        if (!((c >= '0' && c <= '9') ||
              (c >= 'a' && c <= 'f')))
            return false;

        nonzero = nonzero || c != '0';
    }

    return nonzero;
}

inline std::optional<std::vector<Capability>>
canonicalCapabilities(
    const std::vector<Capability>& capabilities)
{
    if (capabilities.empty() || capabilities.size() > 4)
        return std::nullopt;

    std::set<Capability> seen;

    for (const auto capability : capabilities) {
        if (!capabilityName(capability) ||
            !seen.insert(capability).second)
            return std::nullopt;
    }

    return std::vector<Capability>(
        seen.begin(), seen.end());
}

inline std::optional<std::string_view>
transferMethod(TransferRoute route)
{
    switch (route) {
    case TransferRoute::PublicToPublic:
        return "provider_propose_public_transfer";
    case TransferRoute::PublicToPrivate:
        return "provider_propose_public_to_private_transfer";
    case TransferRoute::PrivateToPublic:
        return "provider_propose_private_to_public_transfer";
    case TransferRoute::PrivateToPrivate:
        return "provider_propose_private_to_private_transfer";
    }

    return std::nullopt;
}

inline bool canonicalAccountId(std::string_view value)
{
    if (value.size() != 64)
        return false;

    for (const char c : value) {
        if (!((c >= '0' && c <= '9') ||
              (c >= 'a' && c <= 'f')))
            return false;
    }

    return true;
}

inline bool validPublicActorQuery(const PublicActorQuery& query)
{
    return canonicalAccountId(query.connectionAccountId) &&
           canonicalAccountId(query.accountId) &&
           canonicalAccountId(query.programId) &&
           canonicalAccountId(query.zoneId);
}

inline bool validProgramSourceQuery(const ProgramSourceQuery& query)
{
    return validPublicActorQuery(PublicActorQuery{
        query.connectionAccountId,
        query.programId,
        query.programId,
        query.zoneId
    });
}


inline bool validPublicActorData(std::string_view data)
{
    if (data.size() > 131072 || data.size() % 2 != 0)
        return false;
    for (char c : data)
        if (!((c >= '0' && c <= '9') || (c >= 'a' && c <= 'f')))
            return false;
    return true;
}

// Local shape checks only; Field applies the full text rules (UTF-8, no
// control or bidi characters, non-blank) and refuses with a named code.
inline bool validTestimonialIntent(const TestimonialIntent& intent)
{
    return canonicalAccountId(intent.selectedAccount) &&
        canonicalAccountId(intent.zoneId) &&
        !intent.text.empty() && intent.text.size() <= 512 &&
        intent.username.size() <= 64 &&
        intent.text.find('\0') == std::string::npos &&
        intent.username.find('\0') == std::string::npos;
}

inline bool validPublicProgramIntent(const PublicProgramIntent& intent)
{
    if (!canonicalAccountId(intent.selectedAccount) ||
        !canonicalAccountId(intent.programId) ||
        !canonicalAccountId(intent.zoneId) ||
        intent.orderedAccounts.empty() || intent.orderedAccounts.size() > 32 ||
        intent.orderedAccounts.front() != intent.selectedAccount ||
        !validPublicActorData(intent.instructionHex))
        return false;

    std::set<std::string> seen;
    for (const auto& account : intent.orderedAccounts)
        if (!canonicalAccountId(account) || !seen.insert(account).second)
            return false;
    return true;
}

inline Result<WireNativeTransfer>
encodeNativeTransfer(const NativeTransferIntent& intent)
{
    const auto method = transferMethod(intent.route);

    if (!method)
        return Error{
            ErrorKind::Unsupported,
            "unsupported_transfer_route"
        };

    if (!canonicalAccountId(intent.sender) ||
        !canonicalAccountId(intent.recipient))
        return Error{
            ErrorKind::InvalidInput,
            "invalid_account_id"
        };

    const auto amount =
        encodeTransferAmount(intent.amountBaseUnits);

    if (!amount)
        return Error{
            ErrorKind::InvalidInput,
            "invalid_amount"
        };

    return WireNativeTransfer{
        *method,
        intent.sender,
        intent.recipient,
        *amount
    };
}

} // namespace field::provider

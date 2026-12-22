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
// Field records the request but returns no request ID on this path.
struct CapabilityAcknowledgement {
    Capability capability;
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
        return "public_program.propose";   // Field's own name (provider_persistence.h)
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

// The scopes Field accepts in one connection (Field's
// connectionCapabilitiesAllowed): account identity, plus balance reads and/or
// public program proposals, each only if the app asks for it. Native transfer
// proposals are not a connection scope.
inline bool connectionScopesSupported(
    const std::vector<Capability>& capabilities)
{
    const auto normalized = canonicalCapabilities(capabilities);
    if (!normalized)
        return false;
    bool identity = false;
    for (const auto capability : *normalized) {
        switch (capability) {
        case Capability::AccountIdentityRead:
            identity = true;
            break;
        case Capability::AccountBalanceRead:
        case Capability::PublicProgramPropose:
            break;
        default:
            return false;
        }
    }
    return identity;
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

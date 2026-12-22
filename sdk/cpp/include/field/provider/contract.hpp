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
    // Adopted by the wallet user into a Send that is being reviewed; the app
    // cannot advance it.
    InWalletReview,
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

// One call to a public program, for Field to review. App-neutral: the app
// names the account Field authorized for it, the zone it built the call for,
// the program, and the exact instruction bytes it encoded (lowercase hex).
// Field binds the request to the app, wallet, account and verified zone,
// keeps it durably, and shows the user those exact bytes; it never rewrites
// them. Field decodes only programs it ships a reference evidence adapter for
// and otherwise shows the raw bytes. Review only in this release: official
// LEZ Core 0.8.1 cannot carry the signer's authorization for a program call,
// so Field does not execute it.
struct ProgramIntent {
    std::string selectedAccount;
    std::string zoneId;
    std::string programId;
    std::string instructionHex;
};

// Field's bound for one reviewed instruction, in bytes.
inline constexpr std::size_t kProgramInstructionMaxBytes = 2048;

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
    // The zone the app built the request for (64 lowercase hex): it must be
    // the wallet's verified zone, the one the app's transfer-proposal grant
    // is bound to. Field refuses any other zone (transfer_zone_mismatch).
    std::string zoneId;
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
    // Known once Field submitted the adopted Send (64 lowercase hex).
    std::optional<std::string> txHash = std::nullopt;
};

struct WireNativeTransfer {
    std::string_view method;
    std::string sender;
    std::string recipient;
    std::string amountLe16Hex;
    std::string zoneId;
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
// connectionCapabilitiesAllowed): account identity, plus balance reads,
// native transfer proposals and/or public program proposals, each only if the
// app asks for it.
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
        case Capability::TransactionPropose:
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

inline bool canonicalProgramId(std::string_view value)
{
    return canonicalAccountId(value) &&
        value.find_first_not_of('0') != std::string_view::npos;
}

// Local shape checks, the same Field applies before anything is journaled.
inline bool validProgramIntent(const ProgramIntent& intent)
{
    const auto& hex = intent.instructionHex;
    if (!canonicalAccountId(intent.selectedAccount) ||
        !canonicalProgramId(intent.zoneId) ||
        !canonicalProgramId(intent.programId) ||
        hex.empty() || hex.size() % 2 != 0 ||
        hex.size() > 2 * kProgramInstructionMaxBytes)
        return false;
    for (const char c : hex)
        if (!((c >= '0' && c <= '9') || (c >= 'a' && c <= 'f')))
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

    if (!canonicalProgramId(intent.zoneId))
        return Error{
            ErrorKind::InvalidInput,
            "invalid_zone_id"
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
        *amount,
        intent.zoneId
    };
}

} // namespace field::provider

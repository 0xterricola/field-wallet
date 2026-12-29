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
    // Separate, explicit user approval for one of the wallet's private
    // accounts (requested on its own, after a public connection).
    PrivateAccountAccess,
};

enum class AccountKind {
    Public,
    Private
};

// Every native route Field supports on official Core 0.8.1. "Private"
// recipients of PublicToPrivate / PrivateToPrivate are the wallet's own
// private accounts approved for this app; foreign private recipients are
// named by their public receive keys. PrivateToPublic covers the wallet's
// own public accounts and other users' admitted public accounts.
enum class TransferRoute {
    PublicToPublic,
    PublicToPrivate,
    PrivateToPublic,
    PrivateToPrivate,
    PublicToForeignPrivate,
    PrivateToForeignPrivate
};

// Another user's PUBLIC receive keys (never a secret): the nullifier public
// key (64 lowercase hex) and the ML-KEM-768 viewing public key (2368
// lowercase hex).
struct RecipientKeys {
    std::string nullifierPublicKey;
    std::string viewingPublicKey;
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
// them. Field decodes them only with the program's registered IDL: an app may
// attach those IDL bytes (attachProgramIdl), and Field keeps them only when
// they hash to the IDL reference of the program's fresh LEZ Program Registry
// entry. Otherwise it shows the raw bytes. Review only in this release: official
// LEZ Core 0.8.1 cannot carry the signer's authorization for a program call,
// so Field does not execute it.
struct PublicToken {
    std::string accountId, zoneId, programId, definitionId;
};
struct PrivateToken {
    std::string accountId, zoneId, programId, definitionId;
};
struct PublicTokenBalance {
    PublicToken asset;
    std::string rawUnits;
};
// Public assets may coexist at the owner and a public associated holding.
// Neither balance replaces the other. Recipient input semantics are explicit.
enum class PublicTokenHoldingKind { Direct, Associated };
enum class PublicTokenRecipientKind { DirectOwner, AssociatedOwner, RawHolding };
struct PublicTokenHolding {
    PublicTokenHoldingKind kind;
    std::string holdingAccountId, status;
    std::optional<std::string> rawUnits;
};
struct PublicTokenHoldings {
    PublicToken asset;
    std::vector<PublicTokenHolding> holdings;
    bool associatedProgramVerified=false;
};
struct ProgramIntent {
    std::string selectedAccount;
    std::string zoneId;
    std::string programId;
    std::string instructionHex;
};

// Field's bound for one reviewed instruction, in bytes.
inline constexpr std::size_t kProgramInstructionMaxBytes = 2048;

// The registry's bound for one IDL document, in bytes (lezreg MAX_IDL).
inline constexpr std::size_t kProgramIdlMaxBytes = 120 * 1024;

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
    // Foreign private routes only, with `recipient` empty (appended last so
    // existing positional initializers keep compiling).
    std::optional<RecipientKeys> recipientKeys = std::nullopt;
};

struct PublicProgramProposal {
    std::string requestId;
};

// Field accepted the IDL bytes for this request: they are the program's
// registered IDL (sha256 and size of the fresh registry entry's reference).
// A description of the data only; it never approves or executes anything.
struct ProgramIdlAttachment {
    std::string requestId;
    std::string idlSha256;
    std::uint32_t idlSize = 0;
};

struct TransferProposal {
    std::string requestId;
};

struct ProgramCallReadback {
    std::string accountId,programId,zoneId,instructionHex,stateHex;
};

struct TransactionOutcome {
    std::string requestId;
    TransactionStatus status;
    // Known once Field submitted the adopted Send (64 lowercase hex).
    std::optional<std::string> txHash = std::nullopt;
    std::optional<ProgramCallReadback> programReadback = std::nullopt;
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
    case Capability::PrivateAccountAccess:
        return "account.private.access";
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

// The scopes Field accepts in one request (Field's
// connectionCapabilitiesAllowed):
// - a public connection: account identity, plus balance reads, native
//   transfer proposals and/or public program proposals, each only if asked;
// - a private-access request: identity and PrivateAccountAccess, plus balance
//   reads and/or native transfer proposals (never program proposals). The
//   user approves it separately for one private account, after the app's
//   public connection.
inline bool connectionScopesSupported(
    const std::vector<Capability>& capabilities)
{
    const auto normalized = canonicalCapabilities(capabilities);
    if (!normalized)
        return false;
    bool identity = false, privateAccess = false, program = false;
    for (const auto capability : *normalized) {
        switch (capability) {
        case Capability::AccountIdentityRead:
            identity = true;
            break;
        case Capability::AccountBalanceRead:
        case Capability::TransactionPropose:
            break;
        case Capability::PublicProgramPropose:
            program = true;
            break;
        case Capability::PrivateAccountAccess:
            privateAccess = true;
            break;
        default:
            return false;
        }
    }
    return identity && !(privateAccess && program);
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
    case TransferRoute::PublicToForeignPrivate:
    case TransferRoute::PrivateToForeignPrivate:
        return "provider_propose_foreign_private_transfer";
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

inline bool validPublicToken(const PublicToken& asset)
{
    return canonicalProgramId(asset.accountId) && canonicalProgramId(asset.zoneId) &&
        canonicalProgramId(asset.programId) && canonicalProgramId(asset.definitionId) &&
        asset.accountId != asset.programId && asset.accountId != asset.definitionId &&
        asset.programId != asset.definitionId;
}

inline bool foreignPrivateRoute(TransferRoute route)
{
    return route == TransferRoute::PublicToForeignPrivate ||
           route == TransferRoute::PrivateToForeignPrivate;
}

// The same check Field makes (private_recipient_keys.h): exact lengths,
// lowercase hex, not all zero, and every ML-KEM-768 12-bit coefficient below
// 3329. Field checks again; this only refuses obvious mistakes locally.
inline bool wellFormedRecipientKeys(const RecipientKeys& keys)
{
    auto hex = [](const std::string& value, std::size_t size) {
        if (value.size() != size || value.find_first_not_of('0') == std::string::npos)
            return false;
        for (const char c : value)
            if (!((c >= '0' && c <= '9') || (c >= 'a' && c <= 'f')))
                return false;
        return true;
    };
    if (!hex(keys.nullifierPublicKey, 64) || !hex(keys.viewingPublicKey, 2368))
        return false;
    auto byte = [&](std::size_t i) {
        return std::stoi(keys.viewingPublicKey.substr(2 * i, 2), nullptr, 16);
    };
    for (std::size_t i = 0; i < 1152; i += 3) {
        const int b0 = byte(i), b1 = byte(i + 1), b2 = byte(i + 2);
        if ((b0 | ((b1 & 0x0f) << 8)) >= 3329 || ((b1 >> 4) | (b2 << 4)) >= 3329)
            return false;
    }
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

    const bool foreign = foreignPrivateRoute(intent.route);
    if (!canonicalAccountId(intent.sender) ||
        (!foreign && (!canonicalAccountId(intent.recipient) ||
                      intent.recipient == intent.sender)))
        return Error{
            ErrorKind::InvalidInput,
            "invalid_account_id"
        };
    // A foreign private recipient is named only by its complete public
    // receive keys; every other route names an account and no keys.
    if (foreign != intent.recipientKeys.has_value() ||
        (foreign && (!intent.recipient.empty() ||
                     !wellFormedRecipientKeys(*intent.recipientKeys))))
        return Error{
            ErrorKind::InvalidInput,
            "invalid_recipient_keys"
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
        foreign ? intent.recipientKeys->nullifierPublicKey + "\n" +
                      intent.recipientKeys->viewingPublicKey + "\n"
                : intent.recipient,
        *amount,
        intent.zoneId
    };
}

} // namespace field::provider

#pragma once

// Native Routes: the reference app for every native transfer route an app can
// propose through Field Wallet's SDK on official LEZ Core 0.8.1.
//
//   connect (identity + transfer proposals) -> Field shows the request in
//   Connected apps; the user approves ONE public account
//   -> optionally requestPrivateAccess(): a SEPARATE request the user approves
//      for one private account (repeat for a second private account)
//   -> propose(route, ...): one call per proposal, queued for review
//   -> the user opens it in Field (Requests -> Review in Send), reviews the
//      route's fee and approves; Field signs and submits. The app never signs,
//      never sees keys, never submits and never resends an unclear reply.
//   -> refreshStatus(): the sender side only. For a foreign private payment,
//      submitted or included is NOT the recipient's receipt.
//
// Routes and what the app must hold (Field checks again on adoption and just
// before submission):
//   PublicToPublic          granted public sender
//   PublicToPrivate         granted public sender + a private recipient the
//                           user approved for this app
//   PublicToForeignPrivate  granted public sender + the recipient's PUBLIC
//                           receive keys
//   PrivateToPrivate        a private sender approved with transfer proposals
//                           + another approved private recipient
//   PrivateToPublic         an approved private sender; recipient is the
//                           wallet's public account or another user's public
//                           account that already exists on chain
//   PrivateToForeignPrivate an approved private sender + receive keys

#include <field/provider/client.hpp>

#include <map>
#include <optional>
#include <string>
#include <variant>
#include <vector>

namespace field::native_routes {

using provider::Account;
using provider::AccountKind;
using provider::Capability;
using provider::ConnectionStatus;
using provider::Error;
using provider::ErrorKind;
using provider::NativeTransferIntent;
using provider::RecipientKeys;
using provider::TransactionStatus;
using provider::TransferRoute;

enum class Stage { Idle, AwaitingConnection, Connected, AwaitingPrivateAccess };

// What the app can say about one proposal it made.
enum class Proposal { Queued, InReview, Submitted, Included, Rejected, Failed, Unknown };

inline const char* recipientSideText(TransferRoute route, Proposal state)
{
    const bool foreign = route == TransferRoute::PublicToForeignPrivate ||
                         route == TransferRoute::PrivateToForeignPrivate;
    if (!foreign || (state != Proposal::Submitted && state != Proposal::Included))
        return "";
    return "The recipient's wallet must still receive this payment; Field cannot confirm it.";
}

template<typename Client>
class NativeRoutesFlow {
public:
    NativeRoutesFlow(Client& client, std::string zone_id)
        : client_(client), zone_(std::move(zone_id)) {}

    Stage stage() const { return stage_; }
    const std::string& lastError() const { return error_; }
    const std::vector<std::string>& publicAccounts() const { return public_; }
    const std::vector<std::string>& privateAccounts() const { return private_; }

    bool connect()
    {
        if (stage_ != Stage::Idle) return fail("already_connecting");
        return request({Capability::AccountIdentityRead, Capability::TransactionPropose},
                       Stage::AwaitingConnection);
    }

    // A separate, explicit request for one private account (with balance
    // reads and transfer proposals). Only after the public connection.
    bool requestPrivateAccess()
    {
        if (stage_ != Stage::Connected) return fail("public_connection_required");
        return request({Capability::AccountIdentityRead, Capability::PrivateAccountAccess,
                        Capability::AccountBalanceRead, Capability::TransactionPropose},
                       Stage::AwaitingPrivateAccess);
    }

    bool refresh()
    {
        if (stage_ != Stage::AwaitingConnection && stage_ != Stage::AwaitingPrivateAccess)
            return fail("nothing_awaiting");
        const auto outcome = client_.getConnectionStatus(connection_);
        if (const auto* e = std::get_if<Error>(&outcome)) return fail(e->code);
        const auto status = std::get<1>(outcome).status;
        if (status == ConnectionStatus::Pending) return ok();
        if (status != ConnectionStatus::Approved) {
            stage_ = stage_ == Stage::AwaitingConnection ? Stage::Idle : Stage::Connected;
            return fail("connection_not_approved");
        }
        const auto listed = client_.getAccounts();
        if (const auto* e = std::get_if<Error>(&listed)) return fail(e->code);
        public_.clear();
        private_.clear();
        for (const Account& a : std::get<1>(listed))
            (a.kind == AccountKind::Public ? public_ : private_).push_back(a.accountId);
        stage_ = Stage::Connected;
        return ok();
    }

    // One proposal; returns Field's request ID. `recipient` is an account ID,
    // except for the foreign private routes, which take `keys` instead.
    std::optional<std::string> propose(TransferRoute route, const std::string& sender,
                                       const std::string& recipient,
                                       const std::optional<RecipientKeys>& keys,
                                       const std::string& amount_base_units)
    {
        if (stage_ != Stage::Connected) { fail("not_connected"); return std::nullopt; }
        const bool private_sender = route == TransferRoute::PrivateToPublic ||
                                    route == TransferRoute::PrivateToPrivate ||
                                    route == TransferRoute::PrivateToForeignPrivate;
        if (!granted(private_sender ? private_ : public_, sender)) {
            fail(private_sender ? "private_access_required" : "account_not_authorized");
            return std::nullopt;
        }
        // An owned private recipient must be one the user approved for this app.
        if ((route == TransferRoute::PublicToPrivate || route == TransferRoute::PrivateToPrivate) &&
            !granted(private_, recipient)) {
            fail("private_access_required");
            return std::nullopt;
        }
        NativeTransferIntent intent{route, sender, recipient, amount_base_units, zone_, keys};
        const auto queued = client_.requestTransfer(intent);   // exactly one call
        if (const auto* e = std::get_if<Error>(&queued)) {
            if (e->kind == ErrorKind::UnknownOutcome)
                locked_ = true;   // never resent; recover from Field's Requests
            fail(e->code);
            return std::nullopt;
        }
        const auto id = std::get<1>(queued).requestId;
        routes_[id] = route;
        return id;
    }

    bool locked() const { return locked_; }

    std::optional<Proposal> refreshStatus(const std::string& request_id)
    {
        const auto outcome = client_.getTransactionStatus(request_id);
        if (const auto* e = std::get_if<Error>(&outcome)) { fail(e->code); return std::nullopt; }
        switch (std::get<1>(outcome).status) {
        case TransactionStatus::Pending: return Proposal::Queued;
        case TransactionStatus::InWalletReview:
        case TransactionStatus::Executing: return Proposal::InReview;
        case TransactionStatus::Submitted: return Proposal::Submitted;
        case TransactionStatus::Included:
        case TransactionStatus::Succeeded: return Proposal::Included;
        case TransactionStatus::Rejected: return Proposal::Rejected;
        case TransactionStatus::ExecutionFailed: return Proposal::Failed;
        case TransactionStatus::Indeterminate: return Proposal::Unknown;
        }
        return Proposal::Unknown;
    }

private:
    bool request(const std::vector<Capability>& capabilities, Stage next)
    {
        if (locked_) return fail("outcome_unknown_do_not_resend");
        const auto ack = client_.requestConnection(capabilities);
        if (const auto* e = std::get_if<Error>(&ack)) return fail(e->code);
        connection_ = std::get<1>(ack).requestId;
        stage_ = next;
        return ok();
    }
    static bool granted(const std::vector<std::string>& accounts, const std::string& id)
    {
        for (const auto& a : accounts)
            if (a == id) return true;
        return false;
    }
    bool ok() { error_.clear(); return true; }
    bool fail(const std::string& code) { error_ = code; return false; }

    Client& client_;
    std::string zone_;
    Stage stage_ = Stage::Idle;
    std::string error_, connection_;
    std::vector<std::string> public_, private_;
    std::map<std::string, TransferRoute> routes_;
    bool locked_ = false;
};

} // namespace field::native_routes

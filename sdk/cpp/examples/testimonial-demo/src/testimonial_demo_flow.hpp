#pragma once

// Testimonial reference mini-app: the app-side flow, independent of Qt and
// of the Logos runtime so it can be unit tested. The Basecamp module
// (testimonial_demo_module.*) drives it from its QML view.
//
//   connect -> (user approves the connection in Field) -> pick one of the
//   authorized public accounts -> propose text/username -> (user reviews,
//   sets the cap and approves once in Field) -> poll the status.
//
// The app never builds instruction bytes, never sees a fee, never signs and
// never resends: an unclear proposal reply is an unknown outcome, and a
// proposal that Field holds (pending, executing, submitted, included or
// unknown) blocks another one. Only a rejected proposal frees the app to
// propose again.

#include <optional>
#include <string>
#include <variant>
#include <vector>

// Packaged module: build.sh copies the SDK headers next to src/. Source tree
// and SDK tests: the installed include path.
#if __has_include("../include/field/provider/client.hpp")
#include "../include/field/provider/client.hpp"
#else
#include <field/provider/client.hpp>
#endif

namespace field::testimonial_demo {

using provider::Account;
using provider::AccountKind;
using provider::Capability;
using provider::ConnectionStatus;
using provider::Error;
using provider::ErrorKind;
using provider::TestimonialIntent;
using provider::TransactionStatus;

enum class Stage {
    Idle,                 // not connected
    AwaitingConnection,   // connection requested; approve it in Field
    Connected,            // pick an account and write the testimonial
    AwaitingApproval,     // proposal queued; review and approve it in Field
    Publishing,           // Field is sending it
    Submitted,            // Field has a transaction hash; not yet included
    Included,             // the sequencer reports it in a block
    Rejected,             // the user rejected it, or Field closed it unsent
    Unknown,              // outcome unknown: never proposed again from here
};

inline const char* stageName(Stage stage)
{
    switch (stage) {
    case Stage::Idle: return "idle";
    case Stage::AwaitingConnection: return "awaiting_connection";
    case Stage::Connected: return "connected";
    case Stage::AwaitingApproval: return "awaiting_approval";
    case Stage::Publishing: return "publishing";
    case Stage::Submitted: return "submitted";
    case Stage::Included: return "included";
    case Stage::Rejected: return "rejected";
    case Stage::Unknown: return "unknown";
    }
    return "unknown";
}

// Client: field::provider::Client<Transport> or anything with the same calls.
template<typename Client>
class TestimonialDemoFlow {
public:
    explicit TestimonialDemoFlow(Client& client) : client_(client) {}

    Stage stage() const { return stage_; }
    const std::string& lastError() const { return error_; }
    const std::vector<std::string>& accounts() const { return accounts_; }
    const std::string& selectedAccount() const { return selected_; }
    const std::string& requestId() const { return request_id_; }

    // Asks Field for account identity and Testimonial proposal permission.
    bool connect()
    {
        if (stage_ != Stage::Idle)
            return fail("already_connecting");
        const auto ack = client_.requestConnection(
            {Capability::AccountIdentityRead, Capability::PublicProgramPropose});
        if (const auto* e = std::get_if<Error>(&ack))
            return fail(e->code);
        connection_id_ = std::get<1>(ack).requestId;
        stage_ = Stage::AwaitingConnection;
        return ok();
    }

    // Read-only. Approved -> Connected (and loads the authorized accounts).
    bool refreshConnection()
    {
        if (stage_ != Stage::AwaitingConnection)
            return fail("not_awaiting_connection");
        const auto outcome = client_.getConnectionStatus(connection_id_);
        if (const auto* e = std::get_if<Error>(&outcome)) {
            if (e->code == "request_not_found") {
                stage_ = Stage::Idle;
                connection_id_.clear();
            }
            return fail(e->code);
        }
        switch (std::get<1>(outcome).status) {
        case ConnectionStatus::Pending:
            return ok();
        case ConnectionStatus::Approved:
            stage_ = Stage::Connected;
            if (!loadAccounts())
                return false;
            return recoverPending();
        case ConnectionStatus::Rejected:
        case ConnectionStatus::Expired:
            stage_ = Stage::Idle;
            return fail("connection_not_approved");
        }
        return fail("connection_not_approved");
    }

    // Only public accounts Field granted to this app; refreshed on demand so
    // a revoked account disappears and a stale selection is dropped.
    bool loadAccounts()
    {
        if (stage_ == Stage::Idle || stage_ == Stage::AwaitingConnection)
            return fail("not_connected");
        const auto listed = client_.getAccounts();
        if (const auto* e = std::get_if<Error>(&listed))
            return fail(e->code);
        accounts_.clear();
        for (const Account& account : std::get<1>(listed))
            if (account.kind == AccountKind::Public)
                accounts_.push_back(account.accountId);
        if (!selected_.empty() && !isAuthorized(selected_))
            selected_.clear();
        return ok();
    }

    bool selectAccount(const std::string& account_id)
    {
        if (stage_ != Stage::Connected && stage_ != Stage::Rejected)
            return fail("selection_locked");
        if (!isAuthorized(account_id))
            return fail("account_not_authorized");
        selected_ = account_id;
        return ok();
    }

    // Queues the testimonial in Field. Exactly one call; never retried.
    bool propose(const std::string& zone_id, const std::string& text,
                 const std::string& username)
    {
        if (stage_ != Stage::Connected && stage_ != Stage::Rejected)
            return fail(stage_ == Stage::Unknown ? "outcome_unknown_do_not_resend"
                                                 : "proposal_in_progress");
        if (selected_.empty() || !isAuthorized(selected_))
            return fail("account_not_authorized");
        const auto queued = client_.requestTestimonial(
            TestimonialIntent{selected_, zone_id, text, username});
        if (const auto* e = std::get_if<Error>(&queued)) {
            if (e->kind == ErrorKind::UnknownOutcome) {
                // Field may hold it: lock, and let the user check in Field.
                stage_ = Stage::Unknown;
            }
            return fail(e->code);
        }
        request_id_ = std::get<1>(queued).requestId;
        stage_ = Stage::AwaitingApproval;
        return ok();
    }

    // Read-only status from Field for the proposal this app made.
    bool refreshStatus()
    {
        if (request_id_.empty() && !recoverPending())
            return false;
        if (request_id_.empty())
            return fail("no_proposal");
        const auto outcome = client_.getTransactionStatus(request_id_);
        if (const auto* e = std::get_if<Error>(&outcome))
            return fail(e->code);   // the stage is kept: nothing is resent
        switch (std::get<1>(outcome).status) {
        case TransactionStatus::Pending: stage_ = Stage::AwaitingApproval; break;
        case TransactionStatus::Executing: stage_ = Stage::Publishing; break;
        case TransactionStatus::Submitted:
        case TransactionStatus::Succeeded: stage_ = Stage::Submitted; break;
        case TransactionStatus::Included: stage_ = Stage::Included; break;
        case TransactionStatus::Rejected: stage_ = Stage::Rejected; break;
        case TransactionStatus::ExecutionFailed:
        case TransactionStatus::Indeterminate: stage_ = Stage::Unknown; break;
        }
        return ok();
    }

private:
    bool recoverPending()
    {
        if (!request_id_.empty())
            return true;
        const auto pending = client_.getPendingTestimonial();
        if (const auto* error = std::get_if<Error>(&pending)) {
            stage_ = Stage::Unknown;
            return fail(error->code);
        }
        const auto& id = std::get<1>(pending);
        if (id) {
            request_id_ = *id;
            stage_ = Stage::AwaitingApproval;
        }
        return ok();
    }
    bool isAuthorized(const std::string& account_id) const
    {
        for (const auto& a : accounts_)
            if (a == account_id)
                return true;
        return false;
    }
    bool ok() { error_.clear(); return true; }
    bool fail(const std::string& code) { error_ = code; return false; }

    Client& client_;
    Stage stage_ = Stage::Idle;
    std::string error_;
    std::string connection_id_;
    std::vector<std::string> accounts_;
    std::string selected_;
    std::string request_id_;
};

} // namespace field::testimonial_demo

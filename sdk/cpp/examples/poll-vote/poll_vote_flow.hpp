#pragma once

// Poll Vote: a second, minimal app on the app-neutral Field Wallet SDK.
//
// It exists to show that nothing in the SDK is specific to Testimonial: a
// different app, with a different (illustrative) program and its own message
// format, uses the same calls.
//
//   connect (identity + public program proposals) -> pick an authorized
//   public account -> encode a vote -> requestProgramCall -> poll the status.
//
// Field reviews the exact bytes. It has no decoder for this program, so the
// user sees the raw instruction and its size, plus whatever program evidence
// exists. Review only in this release: official LEZ Core 0.8.1 cannot carry
// the signer's authorization for a program call, so Field does not execute
// it. The app never signs, never sees a fee and never resends: an unclear
// reply is an unknown outcome.
//
// Instruction (this example's own format): version byte 1, the 32-byte poll
// ID, then one choice byte.

#include <field/provider/client.hpp>

#include <cstdint>
#include <string>
#include <variant>
#include <vector>

namespace field::poll_vote {

using provider::Account;
using provider::AccountKind;
using provider::Capability;
using provider::ConnectionStatus;
using provider::Error;
using provider::ErrorKind;
using provider::ProgramIntent;
using provider::TransactionStatus;

// Lowercase hex instruction, or empty when the poll ID or choice is invalid.
inline std::string encodeVote(const std::string& poll_id_hex, unsigned choice)
{
    if (!provider::canonicalProgramId(poll_id_hex) || choice > 15)
        return {};
    constexpr char hex[] = "0123456789abcdef";
    std::string out = "01" + poll_id_hex;
    out += hex[(choice >> 4) & 15];
    out += hex[choice & 15];
    return out;
}

enum class Stage { Idle, AwaitingConnection, Connected, AwaitingReview, Rejected, Unknown, Other };

template<typename Client>
class PollVoteFlow {
public:
    PollVoteFlow(Client& client, std::string program_id, std::string zone_id)
        : client_(client), program_(std::move(program_id)), zone_(std::move(zone_id)) {}

    Stage stage() const { return stage_; }
    const std::string& lastError() const { return error_; }
    const std::string& requestId() const { return request_id_; }

    bool connect()
    {
        if (stage_ != Stage::Idle) return fail("already_connecting");
        const auto ack = client_.requestConnection(
            {Capability::AccountIdentityRead, Capability::PublicProgramPropose});
        if (const auto* e = std::get_if<Error>(&ack)) return fail(e->code);
        connection_ = std::get<1>(ack).requestId;
        stage_ = Stage::AwaitingConnection;
        return ok();
    }

    bool refreshConnection()
    {
        if (stage_ != Stage::AwaitingConnection) return fail("not_awaiting_connection");
        const auto outcome = client_.getConnectionStatus(connection_);
        if (const auto* e = std::get_if<Error>(&outcome)) return fail(e->code);
        if (std::get<1>(outcome).status != ConnectionStatus::Approved)
            return std::get<1>(outcome).status == ConnectionStatus::Pending ? ok()
                                                                            : fail("connection_not_approved");
        const auto listed = client_.getAccounts();
        if (const auto* e = std::get_if<Error>(&listed)) return fail(e->code);
        for (const Account& a : std::get<1>(listed))
            if (a.kind == AccountKind::Public) accounts_.push_back(a.accountId);
        stage_ = Stage::Connected;
        // Recover a review this app already queued for this program.
        const auto pending = client_.getPendingProgramCall(program_);
        if (const auto* e = std::get_if<Error>(&pending)) { stage_ = Stage::Unknown; return fail(e->code); }
        if (const auto& id = std::get<1>(pending)) { request_id_ = *id; stage_ = Stage::AwaitingReview; }
        return ok();
    }

    bool vote(const std::string& account, const std::string& poll_id_hex, unsigned choice)
    {
        if (stage_ != Stage::Connected && stage_ != Stage::Rejected)
            return fail(stage_ == Stage::Unknown ? "outcome_unknown_do_not_resend" : "vote_in_progress");
        bool authorized = false;
        for (const auto& a : accounts_) authorized = authorized || a == account;
        if (!authorized) return fail("account_not_authorized");
        const auto instruction = encodeVote(poll_id_hex, choice);
        if (instruction.empty()) return fail("vote_invalid");
        const auto queued = client_.requestProgramCall(ProgramIntent{account, zone_, program_, instruction});
        if (const auto* e = std::get_if<Error>(&queued)) {
            if (e->kind == ErrorKind::UnknownOutcome) stage_ = Stage::Unknown;
            return fail(e->code);
        }
        request_id_ = std::get<1>(queued).requestId;
        stage_ = Stage::AwaitingReview;
        return ok();
    }

    bool refreshStatus()
    {
        if (request_id_.empty()) return fail("no_vote");
        const auto outcome = client_.getTransactionStatus(request_id_);
        if (const auto* e = std::get_if<Error>(&outcome)) return fail(e->code);
        switch (std::get<1>(outcome).status) {
        case TransactionStatus::Pending:
        case TransactionStatus::InWalletReview: stage_ = Stage::AwaitingReview; break;
        case TransactionStatus::Rejected: stage_ = Stage::Rejected; break;
        case TransactionStatus::ExecutionFailed:
        case TransactionStatus::Indeterminate: stage_ = Stage::Unknown; break;
        default: stage_ = Stage::Other; break;
        }
        return ok();
    }

private:
    bool ok() { error_.clear(); return true; }
    bool fail(const std::string& code) { error_ = code; return false; }

    Client& client_;
    std::string program_, zone_;
    Stage stage_ = Stage::Idle;
    std::string error_, connection_, request_id_;
    std::vector<std::string> accounts_;
};

} // namespace field::poll_vote

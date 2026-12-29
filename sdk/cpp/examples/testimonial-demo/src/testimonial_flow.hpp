#pragma once

// Testimonial app: the app-side flow, independent of Qt and
// of the Logos runtime so it can be unit tested. The Basecamp module
// (testimonial.h/.cpp) drives it from its QML view.
//
//   connect -> (user approves the connection in Field) -> pick one of the
//   authorized public accounts -> propose text/username -> attach the
//   registered IDL -> (user reviews the exact, decoded bytes in Field) ->
//   poll the status, and independently compare the public record returned
//   for the exact proposal. Older runtimes may still be review-only.
//
// The app owns its message format: it encodes the Testimonial V2 instruction
// itself (testimonial_encoding.hpp) and proposes it through the app-neutral
// SDK call, requestProgramCall. It then attaches the program's registered IDL
// (testimonial_idl.hpp, attachProgramIdl), which Field checks against the
// LEZ Program Registry and uses only to decode the exact bytes for the user.
// Attaching is idempotent and never changes the proposal: if it fails, the
// review shows the raw bytes and the app tries again on the next status read.
// Field reviews the exact bytes; the app never
// sees a fee, never signs and never resends: an unclear proposal reply is an
// unknown outcome, and a proposal that Field holds (pending, executing,
// submitted, included or unknown) blocks another one. Only a rejected
// proposal frees the app to propose again.

#include <optional>
#include <algorithm>
#include <string>
#include <variant>
#include <vector>

// The SDK headers come from the committed sdk/cpp/include: the module flake
// adds that directory to the include path; the SDK tests link Field::Provider.
#include <field/provider/client.hpp>

#include "testimonial_encoding.hpp"
#include "testimonial_idl.hpp"

#include <chrono>
#include <functional>

namespace field::testimonial {

using provider::Account;
using provider::AccountKind;
using provider::Capability;
using provider::ConnectionStatus;
using provider::Error;
using provider::ErrorKind;
using provider::ProgramIntent;
using provider::TransactionStatus;

enum class Stage {
    Idle,                 // not connected
    AwaitingConnection,   // connection requested; approve it in Field
    Connected,            // pick an account and write the testimonial
    AwaitingApproval,     // proposal queued; review and approve it in Field
    Publishing,           // Field is sending it
    Submitted,            // Field has a transaction hash; not yet included
    Included,             // included; exact root state not verified
    Published,            // exact public V2 record independently read back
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
    case Stage::Published: return "published";
    case Stage::Rejected: return "rejected";
    case Stage::Unknown: return "unknown";
    }
    return "unknown";
}

// Client: field::provider::Client<Transport> or anything with the same calls.
template<typename Client>
class TestimonialFlow {
public:
    // `now_ms` supplies the instruction timestamp (milliseconds since the
    // epoch); tests pass a fixed clock.
    explicit TestimonialFlow(Client& client,
                             std::function<std::uint64_t()> now_ms = systemNowMs)
        : client_(client), now_ms_(std::move(now_ms)) {}

    static std::uint64_t systemNowMs()
    {
        return static_cast<std::uint64_t>(std::chrono::duration_cast<std::chrono::milliseconds>(
            std::chrono::system_clock::now().time_since_epoch()).count());
    }

    Stage stage() const { return stage_; }
    const std::string& lastError() const { return error_; }
    const std::vector<std::string>& accounts() const { return accounts_; }
    const std::string& selectedAccount() const { return selected_; }
    const std::string& requestId() const { return request_id_; }
    bool proposalBound() const { return proposal_bound_; }
    bool connectionCheckRequired() const { return grant_check_required_; }
    const std::optional<PublishedRecord>& publishedRecord() const { return published_record_; }
    bool publicationRecovered() const { return publication_recovered_; }
    // "none" (no open proposal), "attached", or why Field has not kept the
    // registered IDL yet (its refusal code). Shown to the user; never blocks.
    const std::string& idlStatus() const { return idl_status_; }

    // Asks Field for account identity and Testimonial proposal permission.
    bool connect()
    {
        if (stage_ != Stage::Idle || uncertain_attempt_ || grant_check_required_)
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
        case ConnectionStatus::Approved: {
            // Do not expose a composer after an approved connection until
            // the current grant list and durable request lookup succeed.
            // A failed account read remains in Check connection.
            const auto listed=client_.getAccounts();
            if(const auto* error=std::get_if<Error>(&listed))return fail(error->code);
            auto current=publicAccounts(std::get<1>(listed));
            if(current.empty()){
                const auto pending=client_.getPendingProgramCall(kProgramId);
                if(const auto* error=std::get_if<Error>(&pending))return fail(error->code);
                if(std::get<1>(pending))return fail("connection_request_unresolved");
                accounts_.clear();selected_.clear();connection_id_.clear();
                stage_=Stage::Idle;return ok();
            }
            accounts_=std::move(current);
            stage_=Stage::Connected;
            if (!recoverPending()) return false;
            // The provider returns the latest non-rejected durable request,
            // which may already be included. Resolve its exact status before
            // presenting a pending review or trying to attach an IDL.
            return request_id_.empty() ? ok() : refreshStatus();
        }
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
        // Refreshing grants is not an escape hatch from an unresolved or
        // unknown proposal. Preserve the exact selected/request binding.
        if (stage_ != Stage::Connected && stage_ != Stage::Rejected && stage_ != Stage::Published)
            return fail("selection_locked");
        if(uncertain_attempt_) return fail("selection_locked");
        const auto listed = client_.getAccounts();
        if (const auto* e = std::get_if<Error>(&listed))
            return fail(e->code); // no positive evidence of missing grant
        auto current=publicAccounts(std::get<1>(listed));
        const bool selected_missing=!selected_.empty()&&
            std::find(current.begin(),current.end(),selected_)==current.end();
        if(current.empty()||selected_missing||grant_check_required_) {
            // Only enter the reconnect path after a successful current-scope
            // grant absence read, and a successful lookup with no visible
            // pending request. The lookup is grant-scoped: this is not proof
            // that revoked grants had no records. Reconnect must check
            // again after Field grants access, before compose is enabled.
            grant_check_required_=true;
            const auto pending=client_.getPendingProgramCall(kProgramId);
            if(const auto* error=std::get_if<Error>(&pending))return fail(error->code);
            if(std::get<1>(pending))return fail("connection_request_unresolved");
            // Never discard a locally unresolved attempt. The allowed
            // stages above are terminal or have no attempted proposal.
            if((stage_==Stage::Published&&!published_record_)||
                (stage_==Stage::Connected&&!request_id_.empty()))
                return fail("connection_request_unresolved");
            if(current.empty()||selected_missing){
                request_id_.clear();expected_instruction_.clear();expected_zone_.clear();
                selected_.clear();connection_id_.clear();idl_status_="none";
                published_record_.reset();publication_recovered_=false;
                proposal_bound_=false;
                stage_=current.empty()?Stage::Idle:Stage::Connected;
            }
            grant_check_required_=false;
        }
        accounts_=std::move(current);
        return ok();
    }

    bool selectAccount(const std::string& account_id)
    {
        if (grant_check_required_ || (stage_ != Stage::Connected && stage_ != Stage::Rejected))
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
        if (grant_check_required_) return fail("connection_check_required");
        if (stage_ != Stage::Connected && stage_ != Stage::Rejected)
            return fail(stage_ == Stage::Unknown ? "outcome_unknown_do_not_resend"
                                                 : "proposal_in_progress");
        if (selected_.empty() || !isAuthorized(selected_))
            return fail("account_not_authorized");
        if (const char* refused = inputRefusal(text, username))
            return fail(refused);
        const auto instruction = encodeInstruction(text, username, now_ms_());
        if (!instruction)
            return fail("testimonial_text_invalid");
        published_record_.reset();publication_recovered_=false;
        const auto queued = client_.requestProgramCall(ProgramIntent{
            selected_, zone_id, std::string(kProgramId), *instruction});
        if (const auto* e = std::get_if<Error>(&queued)) {
            if (e->kind == ErrorKind::UnknownOutcome) {
                // Field may hold it: lock, and let the user check in Field.
                // Do not poll the previous rejected request or lose the new
                // attempted instruction. The pending lookup returns only an
                // ID, not enough to prove an exact match until readback.
                request_id_.clear();
                expected_instruction_ = *instruction;
                expected_zone_ = zone_id;
                uncertain_attempt_ = true;
                proposal_bound_ = false;
                stage_ = Stage::Unknown;
            }
            return fail(e->code);
        }
        request_id_ = std::get<1>(queued).requestId;
        expected_instruction_=*instruction;expected_zone_=zone_id;
        proposal_bound_=true;uncertain_attempt_=false;
        stage_ = Stage::AwaitingApproval;
        idl_status_ = "not_attached";
        attachIdl();
        return ok();
    }

    // Read-only status from Field for the proposal this app made.
    bool refreshStatus()
    {
        if (uncertain_attempt_) return recoverUncertain();
        if(grant_check_required_)return fail("connection_check_required");
        if (request_id_.empty() && !recoverPending())
            return false;
        if (request_id_.empty())
            return fail("no_proposal");
        const auto outcome = client_.getTransactionStatus(request_id_);
        if (const auto* e = std::get_if<Error>(&outcome))
            return fail(e->code);   // the stage is kept: nothing is resent
        if(std::get<1>(outcome).requestId!=request_id_)return fail("proposal_recovery_unverified");
        const bool was_recovered=publication_recovered_;
        published_record_.reset();publication_recovered_=false;
        switch (std::get<1>(outcome).status) {
        case TransactionStatus::Pending:
        case TransactionStatus::InWalletReview:
            stage_ = Stage::AwaitingApproval;
            if (idl_status_ != "attached")
                attachIdl(); // same proposal, only after confirming it is still pending
            break;
        case TransactionStatus::Executing: stage_ = Stage::Publishing; break;
        case TransactionStatus::Submitted:
        case TransactionStatus::Succeeded: stage_ = Stage::Submitted; break;
        case TransactionStatus::Included: {
            stage_=Stage::Included;
            const auto& proof=std::get<1>(outcome).programReadback;
            const auto record=proof?decodeRecordHex(proof->stateHex):std::nullopt;
            if(proof&&record&&proof->programId==kProgramId&&proof->zoneId==kTestnetZoneId&&
                isAuthorized(proof->accountId)&&proof->stateHex==proof->instructionHex&&
                (expected_instruction_.empty()||(expected_instruction_==proof->instructionHex&&expected_zone_==proof->zoneId&&selected_==proof->accountId))){
                selected_=proof->accountId;stage_=Stage::Published;
                published_record_=*record;
                publication_recovered_=was_recovered||expected_instruction_.empty();
            }
            break;
        }
        case TransactionStatus::Rejected: stage_ = Stage::Rejected; break;
        case TransactionStatus::ExecutionFailed:
        case TransactionStatus::Indeterminate: stage_ = Stage::Unknown; break;
        }
        return ok();
    }

private:
    static std::vector<std::string> publicAccounts(const std::vector<Account>& listed){
        std::vector<std::string> out;
        for(const auto& account:listed)
            if(account.kind==AccountKind::Public)out.push_back(account.accountId);
        return out;
    }
    bool recoverUncertain()
    {
        // Only the current selected public account may be considered. The
        // wallet also checks caller, grant, zone and wallet scope itself.
        const auto listed = client_.getAccounts();
        if (const auto* e = std::get_if<Error>(&listed)) return fail(e->code);
        bool granted=false;
        for (const auto& a : std::get<1>(listed))
            granted |= a.kind==AccountKind::Public && a.accountId==selected_;
        if (!granted) return fail("account_not_authorized");
        const auto pending = client_.getPendingProgramCall(kProgramId);
        if (const auto* e = std::get_if<Error>(&pending)) return fail(e->code);
        const auto& id = std::get<1>(pending);
        if (!id) return fail("proposal_recovery_unverified");
        const auto status = client_.getTransactionStatus(*id);
        if (const auto* e = std::get_if<Error>(&status)) return fail(e->code);
        const auto& result=std::get<1>(status);
        // ID alone, even for an apparently pending call, cannot bind the
        // lost ACK to its instruction. Never attach, adopt or unlock it.
        const auto& proof=result.programReadback;
        const auto record=proof?decodeRecordHex(proof->stateHex):std::nullopt;
        if (result.requestId!=*id || result.status!=TransactionStatus::Included ||
            !proof || !record || proof->programId!=kProgramId || proof->zoneId!=expected_zone_ ||
            proof->zoneId!=kTestnetZoneId || proof->accountId!=selected_ ||
            proof->instructionHex!=expected_instruction_ || proof->stateHex!=expected_instruction_)
            return fail("proposal_recovery_unverified");
        request_id_=*id;
        uncertain_attempt_=false;
        proposal_bound_=true;
        stage_=Stage::Published;
        published_record_=*record;
        publication_recovered_=true;
        return ok();
    }

    bool recoverPending()
    {
        if (!request_id_.empty())
            return true;
        const auto pending = client_.getPendingProgramCall(kProgramId);
        if (const auto* error = std::get_if<Error>(&pending)) {
            stage_ = Stage::Unknown;
            return fail(error->code);
        }
        const auto& id = std::get<1>(pending);
        if (id) {
            request_id_ = *id;
            // The ID alone does not establish Pending. Lock until the exact
            // status read succeeds. refreshStatus attaches only if pending.
            stage_ = Stage::Unknown;
            idl_status_ = "not_attached";
        }
        return ok();
    }
    // Field keeps the bytes only if they are the program's registered IDL.
    void attachIdl()
    {
        const auto attached = client_.attachProgramIdl(request_id_, kRegisteredIdl);
        if (const auto* e = std::get_if<Error>(&attached)) {
            idl_status_ = e->code;
            return;
        }
        const auto& a = std::get<1>(attached);
        idl_status_ = a.idlSha256 == kRegisteredIdlSha256 && a.idlSize == kRegisteredIdlBytes
            ? "attached" : "idl_reference_changed";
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
    std::function<std::uint64_t()> now_ms_;
    Stage stage_ = Stage::Idle;
    std::string error_;
    std::string connection_id_;
    std::vector<std::string> accounts_;
    std::string selected_;
    std::string request_id_;
    std::string expected_instruction_;
    std::string expected_zone_;
    std::string idl_status_ = "none";
    bool uncertain_attempt_ = false;
    bool proposal_bound_ = false;
    bool grant_check_required_ = false;
    std::optional<PublishedRecord> published_record_;
    bool publication_recovered_=false;
};

} // namespace field::testimonial

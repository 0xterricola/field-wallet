#include "../examples/testimonial-demo/src/testimonial_flow.hpp"
#include "../examples/testimonial-demo/src/testimonial_encoding.hpp"
#include "../examples/testimonial-demo/src/testimonial_idl.hpp"

#include <iostream>

using namespace field::provider;
using field::testimonial::Stage;
using field::testimonial::TestimonialFlow;

namespace {

int failures = 0;
int passed = 0;

void check(bool condition, const char* label)
{
    if (condition) { ++passed; return; }
    ++failures;
    std::cout << "FAIL: " << label << '\n';
}

const std::string kPublic(64, 'a');
const std::string kOtherPublic(64, 'b');
const std::string kPrivate(64, 'c');
const std::string kZone(64, 'd');

struct FakeClient {
    int connections = 0, proposals = 0, statusReads = 0, attachments = 0, accountReads = 0, pendingReads = 0;
    std::string attachedRequest, attachedIdl;
    Result<ProgramIdlAttachment> attachment = ProgramIdlAttachment{"21",
        std::string(field::testimonial::kRegisteredIdlSha256),
        static_cast<std::uint32_t>(field::testimonial::kRegisteredIdlBytes)};
    std::vector<Capability> requested;
    ProgramIntent lastIntent;
    std::string pendingProgram;
    Result<ConnectionAcknowledgement> ack =
        ConnectionAcknowledgement{std::string(32, '1'), {}, ConnectionStatus::Pending};
    Result<ConnectionOutcome> connection =
        ConnectionOutcome{std::string(32, '1'), ConnectionStatus::Pending};
    Result<std::vector<Account>> accounts = std::vector<Account>{
        {kPublic, AccountKind::Public}, {kPrivate, AccountKind::Private}};
    Result<PublicProgramProposal> proposal = PublicProgramProposal{"21"};
    Result<TransactionOutcome> status = TransactionOutcome{"21", TransactionStatus::Pending};
    Result<std::optional<std::string>> pending = std::optional<std::string>{};

    Result<ConnectionAcknowledgement> requestConnection(const std::vector<Capability>& c)
    { ++connections; requested = c; return ack; }
    Result<ConnectionOutcome> getConnectionStatus(std::string_view) { return connection; }
    Result<std::vector<Account>> getAccounts() { ++accountReads; return accounts; }
    Result<PublicProgramProposal> requestProgramCall(const ProgramIntent& intent)
    { ++proposals; lastIntent = intent; return proposal; }
    Result<TransactionOutcome> getTransactionStatus(std::string_view)
    { ++statusReads; return status; }
    Result<std::optional<std::string>> getPendingProgramCall(std::string_view program)
    { ++pendingReads; pendingProgram = std::string(program); return pending; }
    Result<ProgramIdlAttachment> attachProgramIdl(std::string_view id, std::string_view idl)
    { ++attachments; attachedRequest = std::string(id); attachedIdl = std::string(idl); return attachment; }
};

void setStatus(FakeClient& c, TransactionStatus s) { c.status = TransactionOutcome{"21", s}; }

} // namespace

int main()
{
    { // Inclusion alone never claims publication. Exact public V2 readback does.
        FakeClient client; TestimonialFlow flow(client,[]{return std::uint64_t{1766400000000};});
        flow.connect();client.connection=ConnectionOutcome{std::string(32,'1'),ConnectionStatus::Approved};
        flow.refreshConnection();flow.selectAccount(kPublic);
        check(flow.propose(std::string(field::testimonial::kTestnetZoneId),"Field works","terricola"),"testnet proposal queued");
        auto record=client.lastIntent.instructionHex;
        ProgramCallReadback proof{kPublic,std::string(field::testimonial::kProgramId),
            std::string(field::testimonial::kTestnetZoneId),record,record};
        auto hash=std::string(64,'5');
        client.status=TransactionOutcome{"21",TransactionStatus::Included,hash};
        check(flow.refreshStatus()&&flow.stage()==Stage::Included&&!flow.publishedRecord(),"inclusion alone is not publication");
        auto wrong=proof;wrong.stateHex="02";client.status=TransactionOutcome{"21",TransactionStatus::Included,hash,wrong};
        check(flow.refreshStatus()&&flow.stage()==Stage::Included&&!flow.publishedRecord(),"wrong state does not verify publication");
        wrong=proof;wrong.zoneId=std::string(64,'1');client.status=TransactionOutcome{"21",TransactionStatus::Included,hash,wrong};
        check(flow.refreshStatus()&&flow.stage()==Stage::Included,"wrong zone does not verify publication");
        client.status=TransactionOutcome{"21",TransactionStatus::Included,hash,proof};
        check(flow.refreshStatus()&&flow.stage()==Stage::Published&&flow.publishedRecord()&&
            flow.publishedRecord()->text=="Field works"&&flow.publishedRecord()->username=="terricola"&&
            !flow.publicationRecovered(),"exact record readback provides published content, not the draft");
        check(!flow.propose(std::string(field::testimonial::kTestnetZoneId),"again",""),"published record cannot be reproposed");
    }

    {   // Happy path: connect, approve, select, propose, follow status.
        FakeClient client;
        TestimonialFlow flow(client, [] { return std::uint64_t{1766400000000}; });
        check(!flow.propose(kZone, "Field works", ""), "no proposal before connecting");
        check(flow.connect() && flow.stage() == Stage::AwaitingConnection, "connection requested");
        check(client.requested == std::vector<Capability>{Capability::AccountIdentityRead,
                                                          Capability::PublicProgramPropose},
              "asks only for identity and program-call proposal");
        check(flow.refreshConnection() && flow.stage() == Stage::AwaitingConnection,
              "pending connection keeps waiting");
        client.connection = ConnectionOutcome{std::string(32, '1'), ConnectionStatus::Approved};
        check(flow.refreshConnection() && flow.stage() == Stage::Connected, "approved connection");
        check(flow.accounts() == std::vector<std::string>{kPublic}, "only public accounts listed");
        check(!flow.selectAccount(kPrivate) && flow.lastError() == "account_not_authorized",
              "private account cannot be selected");
        check(!flow.selectAccount(kOtherPublic), "unauthorized account cannot be selected");
        check(flow.selectAccount(kPublic), "authorized public account selected");
        check(flow.propose(kZone, "Field works", "terricola") &&
              flow.stage() == Stage::AwaitingApproval && flow.requestId() == "21", "proposal queued");
        check(client.lastIntent.selectedAccount == kPublic && client.lastIntent.zoneId == kZone &&
              client.lastIntent.programId == field::testimonial::kProgramId &&
              client.lastIntent.instructionHex ==
                  *field::testimonial::encodeInstruction("Field works", "terricola", 1766400000000),
              "the app encodes its own instruction and proposes it as a generic program call");
        check(client.attachments == 1 && client.attachedRequest == "21" &&
              client.attachedIdl == field::testimonial::kRegisteredIdl && flow.idlStatus() == "attached",
              "the registered IDL is attached to that request, exactly");
        // Duplicate approval/proposal from the app: refused locally.
        check(!flow.propose(kZone, "Field works", "terricola") &&
              flow.lastError() == "proposal_in_progress" && client.proposals == 1,
              "second proposal blocked while the first is open");
        check(!flow.selectAccount(kOtherPublic) && flow.lastError() == "selection_locked",
              "account locked while a proposal is open");
        // A status read can race Field's publication gate. The app must keep
        // the same request and reconcile it later, without another proposal.
        client.status = Error{ErrorKind::WalletRefusal, "operation_in_progress"};
        check(!flow.refreshStatus() && flow.lastError() == "operation_in_progress" &&
              flow.stage() == Stage::AwaitingApproval && flow.requestId() == "21" &&
              client.proposals == 1, "busy status keeps the original proposal");
        check(!flow.propose(kZone, "Field works", "terricola") &&
              client.proposals == 1, "busy status cannot trigger a duplicate proposal");
        setStatus(client, TransactionStatus::Executing);
        check(flow.refreshStatus() && flow.stage() == Stage::Publishing, "publishing");
        setStatus(client, TransactionStatus::Submitted);
        check(flow.refreshStatus() && flow.stage() == Stage::Submitted, "submitted is not included");
        client.status = Error{ErrorKind::TransportFailure, "transport_failure"};
        check(!flow.refreshStatus() && flow.stage() == Stage::Submitted && client.proposals == 1,
              "status read failure keeps the stage and resends nothing");
        setStatus(client, TransactionStatus::Included);
        check(flow.refreshStatus() && flow.stage() == Stage::Included, "included");
        check(!flow.propose(kZone, "again", "") && client.proposals == 1, "no proposal after inclusion");
    }
    {   // A refused or lost IDL attachment never touches the proposal; status reads retry it.
        FakeClient client;
        client.connection = ConnectionOutcome{std::string(32, '1'), ConnectionStatus::Approved};
        client.attachment = Error{ErrorKind::WalletRefusal, "registry_not_fresh"};
        TestimonialFlow flow(client);
        flow.connect(); flow.refreshConnection(); flow.selectAccount(kPublic);
        check(flow.propose(kZone, "Field works", "") && flow.stage() == Stage::AwaitingApproval &&
              flow.idlStatus() == "registry_not_fresh" && client.proposals == 1,
              "an IDL refusal keeps the queued proposal");
        client.attachment = Error{ErrorKind::TransportFailure, "transport_failure"};
        check(flow.refreshStatus() && flow.idlStatus() == "transport_failure" &&
              client.attachments == 2 && client.proposals == 1,
              "a status read retries the attachment, never the proposal");
        client.attachment = ProgramIdlAttachment{"21", std::string(64, 'f'), 808};
        check(flow.refreshStatus() && flow.idlStatus() == "idl_reference_changed",
              "an attachment naming another IDL hash is not reported as attached");
        client.attachment = ProgramIdlAttachment{"21",
            std::string(field::testimonial::kRegisteredIdlSha256), 808};
        check(flow.refreshStatus() && flow.idlStatus() == "attached" && client.attachments == 4,
              "the attachment succeeds later");
        check(flow.refreshStatus() && client.attachments == 4, "once attached, not sent again");
        setStatus(client, TransactionStatus::Rejected);
        check(flow.refreshStatus() && client.attachments == 4, "no attachment after rejection");
    }
    {   // A terminal response never attaches again, even if the original
        // IDL attachment was refused. Nothing is re-proposed.
        FakeClient client;
        client.connection = ConnectionOutcome{std::string(32, '1'), ConnectionStatus::Approved};
        client.attachment = Error{ErrorKind::WalletRefusal, "registry_not_fresh"};
        TestimonialFlow flow(client);
        flow.connect(); flow.refreshConnection(); flow.selectAccount(kPublic);
        check(flow.propose(kZone, "original", "") && client.attachments == 1, "initial attachment refused");
        setStatus(client, TransactionStatus::Rejected);
        check(flow.refreshStatus() && flow.stage() == Stage::Rejected &&
              client.attachments == 1 && client.proposals == 1, "no retry after terminal status");
    }
    {   // Rejection frees the app to propose again (a new request).
        FakeClient client;
        client.connection = ConnectionOutcome{std::string(32, '1'), ConnectionStatus::Approved};
        TestimonialFlow flow(client);
        flow.connect(); flow.refreshConnection(); flow.selectAccount(kPublic);
        flow.propose(kZone, "first", "");
        setStatus(client, TransactionStatus::Rejected);
        check(flow.refreshStatus() && flow.stage() == Stage::Rejected, "rejected in Field");
        client.proposal = PublicProgramProposal{"22"};
        check(flow.propose(kZone, "second", "") && flow.requestId() == "22" && client.proposals == 2,
              "new proposal after rejection");
    }
    {   // A restarted app recovers the durable request through the generated API.
        FakeClient client;
        client.connection = ConnectionOutcome{std::string(32, '1'), ConnectionStatus::Approved};
        client.pending = std::optional<std::string>{"21"};
        TestimonialFlow restarted(client);
        check(restarted.connect() && restarted.refreshConnection() &&
              restarted.stage() == Stage::AwaitingApproval &&
              restarted.requestId() == "21" && client.proposals == 0 &&
              client.pendingProgram == field::testimonial::kProgramId,
              "restart recovers the same pending request for its program without proposing");
        check(client.attachments == 1 && client.attachedRequest == "21" &&
              restarted.idlStatus() == "attached", "the recovered request gets the registered IDL");
        check(restarted.refreshStatus() && restarted.stage() == Stage::AwaitingApproval &&
              client.statusReads == 2 && client.proposals == 0,
              "restart refreshes the same request without resending");
    }
    { // Historical included request is resolved at reconnect, not presented as new.
        using namespace field::testimonial;
        FakeClient c;
        c.connection=ConnectionOutcome{std::string(32,'1'),ConnectionStatus::Approved};
        c.pending=std::optional<std::string>{"14"};
        const auto record=*encodeInstruction("gmgm","terricola",1766400000000);
        const ProgramCallReadback proof{kPublic,std::string(kProgramId),std::string(kTestnetZoneId),record,record};
        c.status=TransactionOutcome{"14",TransactionStatus::Included,std::string(64,'5'),proof};
        TestimonialFlow f(c);
        check(f.connect()&&f.refreshConnection()&&f.stage()==Stage::Published&&f.publishedRecord()&&
            f.publishedRecord()->text=="gmgm"&&f.publishedRecord()->username=="terricola"&&
            f.publicationRecovered()&&c.statusReads==1&&c.attachments==0&&c.proposals==0,
            "reconnect verifies the historical record immediately without attaching or proposing");
        FakeClient lost;lost.connection=c.connection;lost.pending=c.pending;
        lost.status=Error{ErrorKind::TransportFailure,"transport_failure"};
        TestimonialFlow g(lost);
        check(g.connect()&&!g.refreshConnection()&&g.stage()==Stage::Unknown&&g.requestId()=="14"&&
            lost.attachments==0&&!g.propose(kZone,"do not resend","")&&lost.proposals==0,
            "unverified recovered ID shows unknown and cannot be proposed again");
        lost.status=TransactionOutcome{"15",TransactionStatus::Pending};
        check(!g.refreshStatus()&&g.stage()==Stage::Unknown&&lost.attachments==0,
            "wrong recovered status ID never enables review");
        lost.status=TransactionOutcome{"14",TransactionStatus::Included,std::string(64,'5'),proof};
        check(g.refreshStatus()&&g.stage()==Stage::Published&&lost.attachments==0&&lost.proposals==0,
            "recovered status later verifies the same historical record");
    }
    {   // Unknown outcomes lock the flow: never resent.
        FakeClient client;
        client.connection = ConnectionOutcome{std::string(32, '1'), ConnectionStatus::Approved};
        client.proposal = Error{ErrorKind::UnknownOutcome, "proposal_outcome_unknown"};
        TestimonialFlow flow(client);
        flow.connect(); flow.refreshConnection(); flow.selectAccount(kPublic);
        check(!flow.propose(kZone, "Field works", "") && flow.stage() == Stage::Unknown,
              "unclear proposal reply is unknown");
        check(!flow.propose(kZone, "Field works", "") &&
              flow.lastError() == "outcome_unknown_do_not_resend" && client.proposals == 1,
              "unknown proposal never resent");

        FakeClient indeterminate;
        indeterminate.connection = ConnectionOutcome{std::string(32, '1'), ConnectionStatus::Approved};
        TestimonialFlow second(indeterminate);
        second.connect(); second.refreshConnection(); second.selectAccount(kPublic);
        second.propose(kZone, "x", "");
        setStatus(indeterminate, TransactionStatus::Indeterminate);
        check(second.refreshStatus() && second.stage() == Stage::Unknown, "indeterminate is unknown");
        check(!second.propose(kZone, "x", "") && indeterminate.proposals == 1,
              "indeterminate never resent");
    }
    {   // Lost acknowledgement after a rejected request never polls that old ID.
        FakeClient c;
        c.connection=ConnectionOutcome{std::string(32,'1'),ConnectionStatus::Approved};
        TestimonialFlow f(c, []{return std::uint64_t{1766400000000};});
        const std::string zone(field::testimonial::kTestnetZoneId);
        f.connect(); f.refreshConnection(); f.selectAccount(kPublic);
        check(f.propose(zone,"old",""), "first call queued");
        setStatus(c,TransactionStatus::Rejected);
        check(f.refreshStatus() && f.stage()==Stage::Rejected, "first call rejected");
        c.proposal=Error{ErrorKind::UnknownOutcome,"proposal_outcome_unknown"};
        check(!f.propose(zone,"new","") && f.stage()==Stage::Unknown && f.requestId().empty() &&
              !f.proposalBound(), "lost ACK clears previous rejected ID");
        const auto attempts=c.proposals, attaches=c.attachments;
        check(!f.refreshStatus() && f.stage()==Stage::Unknown && f.requestId().empty(),
              "absence does not unlock");
        c.pending=std::optional<std::string>{"21"};
        check(!f.refreshStatus() && f.stage()==Stage::Unknown && f.requestId().empty(),
              "old rejected candidate not adopted");
        c.pending=std::optional<std::string>{"22"};
        c.status=TransactionOutcome{"22",TransactionStatus::Pending};
        check(!f.refreshStatus() && f.stage()==Stage::Unknown && c.attachments==attaches,
              "pending ID alone cannot bind exact intent");
        c.accounts=std::vector<Account>{{kOtherPublic,AccountKind::Public}};
        check(!f.refreshStatus() && f.stage()==Stage::Unknown, "changed grant fails closed");
        c.accounts=std::vector<Account>{{kPublic,AccountKind::Public}};
        auto record=c.lastIntent.instructionHex;
        ProgramCallReadback proof{kPublic,std::string(field::testimonial::kProgramId),zone,record,record};
        auto wrong=proof; wrong.accountId=kOtherPublic;
        const std::string hash(64,'5');
        c.status=TransactionOutcome{"22",TransactionStatus::Included,hash,wrong};
        check(!f.refreshStatus() && f.requestId().empty(), "other account cannot resolve lost ACK");
        wrong=proof; wrong.instructionHex="02";
        c.status=TransactionOutcome{"22",TransactionStatus::Included,hash,wrong};
        check(!f.refreshStatus() && f.requestId().empty(), "different instruction cannot resolve lost ACK");
        c.status=TransactionOutcome{"22",TransactionStatus::Included,hash,proof};
        check(f.refreshStatus() && f.stage()==Stage::Published && f.requestId()=="22" &&
              f.proposalBound() && f.publishedRecord() && f.publishedRecord()->text=="new" &&
              !f.publishedRecord()->username && f.publicationRecovered(), "exact included readback recovers original publication");
        check(f.refreshStatus()&&f.publicationRecovered(),"subsequent status read preserves recovery provenance");
        check(!f.propose(zone,"again","") && c.proposals==attempts && c.attachments==attaches,
              "recovery never submits or attaches to unbound request");
    }
    {   // Refusals and revocation.
        FakeClient client;
        client.connection = ConnectionOutcome{std::string(32, '1'), ConnectionStatus::Approved};
        TestimonialFlow flow(client);
        flow.connect(); flow.refreshConnection(); flow.selectAccount(kPublic);
        {
            const auto calls = client.proposals;
            check(!flow.propose(kZone, "", "") && flow.lastError() == "testimonial_text_empty" &&
                  !flow.propose(kZone, "x\x01", "") && flow.lastError() == "testimonial_text_invalid" &&
                  !flow.propose(kZone, std::string(513, 'x'), "") &&
                  flow.lastError() == "testimonial_text_too_long" && client.proposals == calls,
                  "the app's own encoder refuses bad text before anything reaches Field");
        }
        client.proposal = Error{ErrorKind::WalletRefusal, "permission_denied"};
        check(!flow.propose(kZone, "x", "") && flow.stage() == Stage::Connected &&
              flow.lastError() == "permission_denied", "permission refusal keeps the app connected");
        // The account's grant is revoked: it disappears and the selection drops.
        client.accounts = std::vector<Account>{{kOtherPublic, AccountKind::Public}};
        check(flow.loadAccounts() && flow.selectedAccount().empty(), "revoked account deselected");
        const auto before = client.proposals;
        check(!flow.propose(kZone, "x", "") && client.proposals == before,
              "no proposal for a revoked account");

        FakeClient rejectedConnection;
        rejectedConnection.connection =
            ConnectionOutcome{std::string(32, '1'), ConnectionStatus::Rejected};
        TestimonialFlow denied(rejectedConnection);
        denied.connect();
        check(!denied.refreshConnection() && denied.stage() == Stage::Idle,
              "rejected connection returns to idle");

        FakeClient lost;
        lost.connection = Error{ErrorKind::WalletRefusal, "request_not_found"};
        TestimonialFlow restarted(lost);
        restarted.connect();
        check(!restarted.refreshConnection() && restarted.stage() == Stage::Idle &&
              restarted.connect(), "lost session-only connection can be requested again");
    }

    { // Restored exact on-chain content, including literal markup, and safe reconnect.
        using namespace field::testimonial;
        FakeClient c;c.connection=ConnectionOutcome{std::string(32,'1'),ConnectionStatus::Approved};
        c.pending=std::optional<std::string>{"21"};
        TestimonialFlow f(c);
        f.connect();f.refreshConnection();
        const auto record=*encodeInstruction("<b>Previously published</b>","",1766400000000);
        ProgramCallReadback proof{kPublic,std::string(kProgramId),std::string(kTestnetZoneId),record,record};
        const std::string hash(64,'5');
        c.status=TransactionOutcome{"22",TransactionStatus::Included,hash,proof};
        check(!f.refreshStatus()&&!f.publishedRecord(),"different request ID cannot present a record");
        auto bad=proof;bad.stateHex+= "00";bad.instructionHex=bad.stateHex;
        c.status=TransactionOutcome{"21",TransactionStatus::Included,hash,bad};
        check(f.refreshStatus()&&f.stage()==Stage::Included&&!f.publishedRecord(),"trailing bytes refuse record");
        c.status=TransactionOutcome{"21",TransactionStatus::Included,hash,proof};
        check(f.refreshStatus()&&f.stage()==Stage::Published&&f.publishedRecord()&&
            f.publishedRecord()->text=="<b>Previously published</b>"&&!f.publishedRecord()->username&&f.publicationRecovered(),
            "restored record is exact verified content, not guessed from the form");
        const auto reads=c.pendingReads, calls=c.connections;
        c.accounts=Error{ErrorKind::TransportFailure,"transport_failure"};
        check(!f.loadAccounts()&&f.stage()==Stage::Published&&f.publishedRecord()&&
              c.pendingReads==reads&&!f.connect(),"transport failure is not grant absence");
        c.accounts=std::vector<Account>{};
        c.pending=Error{ErrorKind::WalletRefusal,"operation_in_progress"};
        check(!f.loadAccounts()&&f.connectionCheckRequired()&&f.stage()==Stage::Published&&f.publishedRecord()&&!f.connect(),
            "verified grant absence with failed pending lookup keeps exact prior record, blocks reconnect");
        c.pending=std::optional<std::string>{"22"};
        check(!f.loadAccounts()&&f.connectionCheckRequired()&&f.stage()==Stage::Published&&!f.connect(),
            "visible unresolved candidate prevents reconnect");
        c.pending=std::optional<std::string>{};
        check(f.loadAccounts()&&f.stage()==Stage::Idle&&!f.connectionCheckRequired()&&!f.publishedRecord()&&
              f.accounts().empty()&&f.selectedAccount().empty()&&f.requestId().empty()&&c.connections==calls,
            "verified absent current grant and no unresolved local attempt permits explicit reconnect only");
        check(f.connect()&&c.connections==calls+1,"new grant requires explicit connection");
        c.accounts=std::vector<Account>{{kOtherPublic,AccountKind::Public}};
        c.pending=std::optional<std::string>{"22"};
        c.status=TransactionOutcome{"22",TransactionStatus::Pending};
        check(f.refreshConnection()&&f.stage()==Stage::AwaitingApproval&&f.requestId()=="22"&&c.proposals==0,
            "after new grant durable pending request is recovered before compose");
    }
    { // Rejected with revoked selected grant: other authorized account may be explicitly picked only after safe check.
        FakeClient c;c.connection=ConnectionOutcome{std::string(32,'1'),ConnectionStatus::Approved};
        TestimonialFlow f(c);f.connect();f.refreshConnection();f.selectAccount(kPublic);
        f.propose(kZone,"draft","");setStatus(c,TransactionStatus::Rejected);f.refreshStatus();
        c.accounts=std::vector<Account>{{kOtherPublic,AccountKind::Public}};
        c.pending=std::optional<std::string>{"22"};
        check(!f.loadAccounts()&&f.connectionCheckRequired()&&!f.selectAccount(kOtherPublic)&&
              !f.propose(kZone,"again","")&&c.proposals==1,"revoked rejected request cannot escape visible held proposal");
        c.pending=std::optional<std::string>{};
        check(f.loadAccounts()&&f.stage()==Stage::Connected&&f.selectedAccount().empty()&&
              f.requestId().empty()&&f.selectAccount(kOtherPublic)&&c.proposals==1,
              "verified selected grant absence allows explicit selection of different existing grant");
    }
    { // Unresolved, lost ACK, and unverified included states never reset by revoked grant.
        for(const auto status:{TransactionStatus::Pending,TransactionStatus::Executing,TransactionStatus::Submitted,
              TransactionStatus::Included,TransactionStatus::Indeterminate}){
            FakeClient c;c.connection=ConnectionOutcome{std::string(32,'1'),ConnectionStatus::Approved};
            TestimonialFlow f(c);f.connect();f.refreshConnection();f.selectAccount(kPublic);f.propose(kZone,"draft","");
            setStatus(c,status);f.refreshStatus();
            const auto old=f.stage();const auto reads=c.accountReads;
            c.accounts=std::vector<Account>{};c.pending=std::optional<std::string>{};
            check(!f.loadAccounts()&&!f.connect()&&f.stage()==old&&f.requestId()=="21"&&
                  c.accountReads==reads&&c.proposals==1,"pending/included/unknown request stays locked after revocation");
        }
        FakeClient c;c.connection=ConnectionOutcome{std::string(32,'1'),ConnectionStatus::Approved};
        TestimonialFlow f(c);f.connect();f.refreshConnection();f.selectAccount(kPublic);
        c.proposal=Error{ErrorKind::UnknownOutcome,"proposal_outcome_unknown"};f.propose(kZone,"lost","");
        c.accounts=std::vector<Account>{};c.pending=std::optional<std::string>{};
        check(!f.loadAccounts()&&!f.connect()&&f.stage()==Stage::Unknown&&!f.publishedRecord()&&c.proposals==1,
              "lost ACK and revoked grant never unlock for another connection/proposal");
    }
    { // Connection approval + failed account read cannot enable composer ahead of recovery.
        FakeClient c;c.connection=ConnectionOutcome{std::string(32,'1'),ConnectionStatus::Approved};
        c.accounts=Error{ErrorKind::TransportFailure,"transport_failure"};
        TestimonialFlow f(c);
        check(f.connect()&&!f.refreshConnection()&&f.stage()==Stage::AwaitingConnection&&!f.loadAccounts()&&
              !f.propose(kZone,"unsafe",""),"failed grant list keeps connection pending, not a composer");
        c.accounts=std::vector<Account>{{kPublic,AccountKind::Public}};
        c.pending=std::optional<std::string>{"21"};
        check(f.refreshConnection()&&f.stage()==Stage::AwaitingApproval&&f.requestId()=="21"&&c.proposals==0,
            "connection retry recovers known request before compose");
    }

    std::cout << (failures ? "FAILED: " : "PASS: ") << passed << " passed, "
              << failures << " failed\n";
    return failures ? 1 : 0;
}

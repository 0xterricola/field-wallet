// A second, app-neutral program proposal through the real SDK client and
// LogosTransport: the Poll Vote example (examples/poll-vote) against a
// recording Field, with nothing Testimonial-specific anywhere on the path.

#include "../examples/poll-vote/poll_vote_flow.hpp"

#include <field/provider/logos_transport.hpp>

#include <iostream>
#include <map>

using namespace field::provider;
using field::poll_vote::PollVoteFlow;
using field::poll_vote::Stage;

namespace {
int failures = 0;
int passed = 0;
void check(bool condition, const char* label)
{
    if (condition) { ++passed; return; }
    ++failures;
    std::cout << "FAIL: " << label << '\n';
}

struct CallError {
    bool failed = false;
    bool ok() const { return !failed; }
};

// Records every Field call; replies are scripted per method.
struct Field {
    std::map<std::string, std::string> replies;
    std::vector<std::string> calls;
    std::vector<std::string> lastArgs;
    std::string reply(const std::string& method, std::vector<std::string> args, CallError* e)
    {
        calls.push_back(method);
        lastArgs = std::move(args);
        if (!replies.contains(method)) { e->failed = true; return {}; }
        return replies[method];
    }
    std::string provider_request_capability(const std::string& c, CallError* e) { return reply("capability", {c}, e); }
    std::string provider_request_connection(const std::string& c, CallError* e) { return reply("connection", {c}, e); }
    std::string provider_get_connection_status(const std::string& id, CallError* e) { return reply("connection_status", {id}, e); }
    std::string provider_get_accounts(CallError* e) { return reply("accounts", {}, e); }
    std::string provider_get_balance(const std::string& a, CallError* e) { return reply("balance", {a}, e); }
    std::string provider_propose_program_call(const std::string& a, const std::string& z, const std::string& p,
                                              const std::string& i, CallError* e) { return reply("program_call", {a, z, p, i}, e); }
    std::string provider_get_my_pending_program_call(const std::string& p, CallError* e) { return reply("pending", {p}, e); }
    std::string provider_attach_program_idl(std::uint64_t id, const std::string& h, CallError* e) { return reply("attach_idl", {std::to_string(id), h}, e); }
    std::string provider_get_transaction_status(std::uint64_t id, CallError* e) { return reply("status", {std::to_string(id)}, e); }
    std::string provider_propose_public_transfer(const std::string&, const std::string&, const std::string&, const std::string&, CallError* e) { return reply("transfer", {}, e); }
    std::string provider_propose_public_to_private_transfer(const std::string&, const std::string&, const std::string&, const std::string&, CallError* e) { return reply("transfer", {}, e); }
    std::string provider_propose_private_to_public_transfer(const std::string&, const std::string&, const std::string&, const std::string&, CallError* e) { return reply("transfer", {}, e); }
    std::string provider_propose_private_to_private_transfer(const std::string&, const std::string&, const std::string&, const std::string&, CallError* e) { return reply("transfer", {}, e); }
    std::string provider_propose_foreign_private_transfer(const std::string&, const std::string&, const std::string&, const std::string&, CallError* e) { return reply("transfer", {}, e); }
};
struct Modules { Field field_wallet; };

const std::string kAccount(64, 'a');
const std::string kZone(64, 'd');
const std::string kPollProgram(64, '9');
const std::string kPoll(64, '5');
} // namespace

int main()
{
    Modules modules;
    auto& f = modules.field_wallet;
    LogosTransport<Modules, CallError> transport(modules);
    Client<LogosTransport<Modules, CallError>> client(transport);
    f.replies["connection"] = R"({"ok":true,"requestId":"0123456789abcdef0123456789abcdef","capabilities":["account.identity.read","public_program.propose"],"status":"pending"})";
    f.replies["connection_status"] = R"({"ok":true,"requestId":"0123456789abcdef0123456789abcdef","status":"approved"})";
    f.replies["accounts"] = std::string(R"({"ok":true,"accounts":[{"accountId":")") + kAccount + R"(","accountKind":"public"}]})";
    f.replies["pending"] = R"({"ok":true,"requestId":null})";

    PollVoteFlow flow(client, kPollProgram, kZone);
    check(flow.connect() && flow.stage() == Stage::AwaitingConnection, "second app connects with the same scopes");
    check(flow.refreshConnection() && flow.stage() == Stage::Connected, "approved; accounts loaded; nothing pending");
    check(f.lastArgs == std::vector<std::string>{kPollProgram}, "pending lookup names the poll program");

    f.replies["program_call"] = R"({"ok":true,"requestId":31})";
    check(!flow.vote(std::string(64, 'b'), kPoll, 2) && flow.lastError() == "account_not_authorized",
          "unauthorized account refused locally");
    check(!flow.vote(kAccount, "nothex", 2) && flow.lastError() == "vote_invalid", "bad vote refused locally");
    const auto calls = f.calls.size();
    check(flow.vote(kAccount, kPoll, 2) && flow.stage() == Stage::AwaitingReview && flow.requestId() == "31",
          "second app's program call queued for review");
    check(f.calls.size() == calls + 1 && f.calls.back() == "program_call" &&
              f.lastArgs == std::vector<std::string>{kAccount, kZone, kPollProgram, "01" + kPoll + "02"},
          "exactly one call; the app's own bytes reach Field unchanged");
    check(!flow.vote(kAccount, kPoll, 3) && flow.lastError() == "vote_in_progress", "no second vote while one is open");

    f.replies["status"] = R"({"ok":true,"requestId":31,"status":"rejected"})";
    check(flow.refreshStatus() && flow.stage() == Stage::Rejected, "user rejected it in Field");
    f.replies["program_call"] = R"({"ok":false,"code":"program_proposal_pending"})";
    check(!flow.vote(kAccount, kPoll, 3) && flow.lastError() == "program_proposal_pending",
          "Field's named refusal reaches the app");

    {   // Unknown outcome: locked, never resent.
        Modules m2;
        m2.field_wallet = f;
        LogosTransport<Modules, CallError> t2(m2);
        Client<LogosTransport<Modules, CallError>> c2(t2);
        PollVoteFlow second(c2, kPollProgram, kZone);
        second.connect();
        second.refreshConnection();
        m2.field_wallet.replies["program_call"] = "not json";
        const auto before = m2.field_wallet.calls.size();
        check(!second.vote(kAccount, kPoll, 1) && second.stage() == Stage::Unknown &&
                  m2.field_wallet.calls.size() == before + 1, "unclear reply is unknown and sent once");
        check(!second.vote(kAccount, kPoll, 1) && second.lastError() == "outcome_unknown_do_not_resend" &&
                  m2.field_wallet.calls.size() == before + 1, "unknown outcome never resent");
    }
    {   // Restart recovery: the same pending review, no new proposal.
        Modules m3;
        m3.field_wallet = f;
        m3.field_wallet.replies["pending"] = R"({"ok":true,"requestId":31})";
        m3.field_wallet.calls.clear();
        LogosTransport<Modules, CallError> t3(m3);
        Client<LogosTransport<Modules, CallError>> c3(t3);
        PollVoteFlow restarted(c3, kPollProgram, kZone);
        restarted.connect();
        check(restarted.refreshConnection() && restarted.stage() == Stage::AwaitingReview &&
                  restarted.requestId() == "31",
              "restart recovers the pending review");
        bool proposed = false;
        for (const auto& c : m3.field_wallet.calls) proposed = proposed || c == "program_call";
        check(!proposed, "recovery proposes nothing");
    }
    bool transfer = false;
    for (const auto& c : f.calls) transfer = transfer || c == "transfer" || c == "capability";
    check(!transfer, "a program-call app never touches transfer or legacy capability endpoints");

    std::cout << (failures ? "FAILED " : "PASSED ") << passed << " checks, " << failures << " failures\n";
    return failures ? 1 : 0;
}

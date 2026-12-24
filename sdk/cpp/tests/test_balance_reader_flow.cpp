// The balance-reader example against the real SDK decoding: a Client over a
// stub transport that answers as Field does.
#include "../examples/balance-reader/balance_reader_flow.hpp"

#include <field/provider/logos_transport.hpp>

#include <iostream>

using namespace field::provider;
using field::balance_reader::BalanceReaderFlow;
using field::balance_reader::Stage;
using Json = nlohmann::json;

namespace {
int failures = 0, passed = 0;
void check(bool c, const char* label)
{
    if (c) { ++passed; return; }
    ++failures; std::cout << "FAIL: " << label << '\n';
}

struct CallError { bool failed = false; bool ok() const { return !failed; } };

const std::string kId(32, '1');
const std::string kPublic(64, 'a');
const std::string kPrivate(64, 'c');

struct Wallet {
    std::vector<std::string> methods;
    std::string connectionArgument;
    std::string connection, status, accounts, balance;
    std::string reply(const char* m, std::string r) { methods.push_back(m); return r; }
    std::string provider_request_capability(const std::string&, CallError*) { return reply("capability", "{}"); }
    std::string provider_request_connection(const std::string& a, CallError*)
    { connectionArgument = a; return reply("connection", connection); }
    std::string provider_get_connection_status(const std::string&, CallError*) { return reply("status", status); }
    std::string provider_get_accounts(CallError*) { return reply("accounts", accounts); }
    std::string provider_get_balance(const std::string&, CallError*) { return reply("balance", balance); }
    std::string provider_propose_program_call(const std::string&, const std::string&, const std::string&,
                                              const std::string&, CallError*) { return reply("program_call", "{}"); }
    std::string provider_get_transaction_status(const std::string&, CallError*) { return reply("tx", "{}"); }
    std::string provider_get_my_pending_program_call(const std::string&, CallError*) { return reply("pending", "{}"); }
    std::string provider_attach_program_idl(std::uint64_t, const std::string&, CallError*) { return reply("attach_idl", "{}"); }
    std::string provider_propose_public_transfer(const std::string&, const std::string&, const std::string&, const std::string&, CallError*) { return reply("transfer", "{}"); }
    std::string provider_propose_public_to_private_transfer(const std::string&, const std::string&, const std::string&, const std::string&, CallError*) { return reply("transfer", "{}"); }
    std::string provider_propose_private_to_public_transfer(const std::string&, const std::string&, const std::string&, const std::string&, CallError*) { return reply("transfer", "{}"); }
    std::string provider_propose_private_to_private_transfer(const std::string&, const std::string&, const std::string&, const std::string&, CallError*) { return reply("transfer", "{}"); }
    std::string provider_propose_foreign_private_transfer(const std::string&, const std::string&, const std::string&, const std::string&, CallError*) { return reply("transfer", "{}"); }
};
struct Modules { Wallet field_wallet; };
} // namespace

int main()
{
    Modules modules;
    auto& w = modules.field_wallet;
    LogosTransport<Modules, CallError> transport(modules);
    Client client(transport);
    BalanceReaderFlow flow(client);

    w.connection = Json{{"ok", true}, {"requestId", kId}, {"status", "pending"},
        {"capabilities", {"account.identity.read", "account.balance.read"}}}.dump();
    check(flow.connect() && flow.stage() == Stage::AwaitingConnection, "connection requested");
    check(Json::parse(w.connectionArgument) == Json::array({"account.identity.read", "account.balance.read"}),
          "asks only for identity and balance: no program proposals, no transfers");

    w.status = Json{{"ok", true}, {"requestId", kId}, {"status", "pending"}}.dump();
    check(flow.refreshConnection() && flow.stage() == Stage::AwaitingConnection, "waits for the user");

    w.status = Json{{"ok", true}, {"requestId", kId}, {"status", "approved"}}.dump();
    w.accounts = Json{{"ok", true}, {"accounts", {{{"accountId", kPublic}, {"accountKind", "public"}}}}}.dump();
    check(flow.refreshConnection() && flow.stage() == Stage::Connected, "approved");
    check(flow.accounts() == std::vector<std::string>{kPublic}, "lists the one granted public account");

    w.balance = Json{{"ok", true}, {"balance", "1234"}}.dump();
    check(flow.readBalance(kPublic) && flow.balance() == "1234", "reads the granted account's balance");
    check(!flow.readBalance(kPrivate) && flow.lastError() == "account_not_granted",
          "never asks for an account it was not granted");

    // Revoked or disconnected in Field: the next read is refused and the app resets.
    w.balance = Json{{"ok", false}, {"code", "permission_denied"}}.dump();
    check(!flow.readBalance(kPublic) && flow.lastError() == "permission_denied" &&
          flow.stage() == Stage::Idle && flow.accounts().empty(),
          "revocation drops the connection; no retry");

    bool touchedOther = false;
    for (const auto& m : w.methods)
        touchedOther = touchedOther || m == "program_call" || m == "transfer" || m == "capability";
    check(!touchedOther, "never calls program call, transfer or legacy capability endpoints");

    // A rejected connection returns to Idle.
    BalanceReaderFlow second(client);
    check(second.connect(), "second connection requested");
    w.status = Json{{"ok", true}, {"requestId", kId}, {"status", "rejected"}}.dump();
    check(!second.refreshConnection() && second.lastError() == "connection_not_approved" &&
          second.stage() == Stage::Idle, "rejected connection is not retried");

    std::cout << passed << " passed, " << failures << " failed\n";
    return failures == 0 ? 0 : 1;
}

// The Native Routes reference app (examples/native-routes) through the real
// SDK client and LogosTransport against a recording Field: every route
// reaches its Field endpoint exactly once with the app's terms; private
// routes need the separate private-account approval; an unclear reply is
// never resent. Mock evidence (no live Field).

#include "../examples/native-routes/native_routes_flow.hpp"

#include <field/provider/logos_transport.hpp>

#include <iostream>
#include <map>

using namespace field::provider;
using field::native_routes::NativeRoutesFlow;
using field::native_routes::Proposal;
using field::native_routes::Stage;

namespace {
int failures = 0, passed = 0;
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
#define T(name) std::string name(const std::string& a, const std::string& z, const std::string& r, \
                                 const std::string& m, CallError* e) { return reply(#name, {a, z, r, m}, e); }
    T(provider_propose_public_transfer)
    T(provider_propose_public_to_private_transfer)
    T(provider_propose_private_to_public_transfer)
    T(provider_propose_private_to_private_transfer)
    T(provider_propose_foreign_private_transfer)
#undef T
};
struct Modules { Field field_wallet; };

const std::string kPublic(64, 'a');
const std::string kPrivate(64, 'b');
const std::string kPrivate2(64, 'c');
const std::string kOtherPublic(64, 'd');
const std::string kZone(64, 'e');
const std::string kConn = "0123456789abcdef0123456789abcdef";

std::string accounts(bool withPrivate)
{
    std::string out = R"({"ok":true,"accounts":[{"accountId":")" + kPublic + R"(","accountKind":"public"})";
    if (withPrivate)
        out += R"(,{"accountId":")" + kPrivate + R"(","accountKind":"private"},{"accountId":")" + kPrivate2 +
               R"(","accountKind":"private"})";
    return out + "]}";
}
} // namespace

int main()
{
    Modules modules;
    auto& f = modules.field_wallet;
    LogosTransport<Modules, CallError> transport(modules);
    Client<LogosTransport<Modules, CallError>> client(transport);
    f.replies["connection"] = R"({"ok":true,"requestId":")" + kConn +
        R"(","capabilities":["account.identity.read","transaction.propose"],"status":"pending"})";
    f.replies["connection_status"] = R"({"ok":true,"requestId":")" + kConn + R"(","status":"approved"})";
    f.replies["accounts"] = accounts(false);

    NativeRoutesFlow flow(client, kZone);
    check(!flow.requestPrivateAccess() && flow.lastError() == "public_connection_required",
          "private access only after a public connection");
    check(flow.connect() && flow.stage() == Stage::AwaitingConnection, "public connection requested");
    check(f.lastArgs[0].find("account.private.access") == std::string::npos,
          "the public connection never asks for private access");
    check(flow.refresh() && flow.stage() == Stage::Connected && flow.publicAccounts().size() == 1,
          "approved for one public account");

    f.replies["provider_propose_public_transfer"] = R"({"ok":true,"requestId":11})";
    auto id = flow.propose(TransferRoute::PublicToPublic, kPublic, kOtherPublic, std::nullopt, "1000");
    check(id == std::optional<std::string>("11") && f.calls.back() == "provider_propose_public_transfer" &&
              f.lastArgs == std::vector<std::string>{kPublic, kZone, kOtherPublic, "e8030000000000000000000000000000"},
          "public -> public proposed once with the app's exact terms");

    // Private routes refused locally until the user approves private access.
    check(!flow.propose(TransferRoute::PublicToPrivate, kPublic, kPrivate, std::nullopt, "5") &&
              flow.lastError() == "private_access_required", "owned private recipient needs private access");
    check(!flow.propose(TransferRoute::PrivateToPublic, kPrivate, kOtherPublic, std::nullopt, "5") &&
              flow.lastError() == "private_access_required", "private sender needs private access");

    // Foreign private by public receive keys: no private access needed.
    std::string vpk;
    for (int i = 0; i < 384; ++i) vpk += "011000";
    vpk += std::string(64, 'a');
    const RecipientKeys keys{std::string(64, '4'), vpk};
    f.replies["provider_propose_foreign_private_transfer"] = R"({"ok":true,"requestId":12})";
    id = flow.propose(TransferRoute::PublicToForeignPrivate, kPublic, "", keys, "7");
    check(id == std::optional<std::string>("12") &&
              f.lastArgs[2] == std::string(64, '4') + "\n" + vpk + "\n",
          "public -> foreign private sends the public receive keys only");

    // Separate private-access approval.
    f.replies["connection"] = R"({"ok":true,"requestId":")" + kConn +
        R"(","capabilities":["account.identity.read","account.private.access","account.balance.read","transaction.propose"],"status":"pending"})";
    check(flow.requestPrivateAccess() && flow.stage() == Stage::AwaitingPrivateAccess,
          "private access requested separately");
    check(f.lastArgs[0].find("account.private.access") != std::string::npos, "explicit private-access scope");
    f.replies["accounts"] = accounts(true);
    check(flow.refresh() && flow.privateAccounts().size() == 2, "approved private accounts listed");

    struct Case { TransferRoute route; std::string from, to, method; bool keys; };
    const Case cases[] = {
        {TransferRoute::PublicToPrivate, kPublic, kPrivate, "provider_propose_public_to_private_transfer", false},
        {TransferRoute::PrivateToPrivate, kPrivate, kPrivate2, "provider_propose_private_to_private_transfer", false},
        {TransferRoute::PrivateToPublic, kPrivate, kPublic, "provider_propose_private_to_public_transfer", false},
        {TransferRoute::PrivateToPublic, kPrivate, kOtherPublic, "provider_propose_private_to_public_transfer", false},
        {TransferRoute::PrivateToForeignPrivate, kPrivate, "", "provider_propose_foreign_private_transfer", true},
    };
    int n = 20;
    for (const auto& c : cases) {
        f.replies[c.method] = R"({"ok":true,"requestId":)" + std::to_string(n) + "}";
        const auto before = f.calls.size();
        const auto got = flow.propose(c.route, c.from, c.to, c.keys ? std::optional(keys) : std::nullopt, "3");
        check(got == std::optional<std::string>(std::to_string(n)) && f.calls.size() == before + 1 &&
                  f.calls.back() == c.method, "each private route reaches its Field endpoint once");
        ++n;
    }
    check(!flow.propose(TransferRoute::PrivateToPrivate, kPrivate, std::string(64, '9'), std::nullopt, "3"),
          "an unapproved private recipient is refused");

    // Status: sender side; never the foreign recipient's receipt.
    f.replies["status"] = R"({"ok":true,"requestId":12,"status":"submitted","adopted":true,"txHash":")" +
        std::string(64, 'f') + R"("})";
    const auto st = flow.refreshStatus("12");
    check(st == std::optional<Proposal>(Proposal::Submitted), "submitted is reported as submitted");
    check(std::string(field::native_routes::recipientSideText(TransferRoute::PublicToForeignPrivate,
              Proposal::Submitted)).find("must still receive") != std::string::npos,
          "foreign private: submission is not the recipient's receipt");

    // An unclear reply: unknown outcome, sent once, never resent.
    f.replies["provider_propose_public_transfer"] = "not json";
    const auto before = f.calls.size();
    check(!flow.propose(TransferRoute::PublicToPublic, kPublic, kOtherPublic, std::nullopt, "1") &&
              flow.locked() && f.calls.size() == before + 1, "unclear reply is unknown and sent once");

    std::cout << (failures ? "FAILED: " : "PASS: ") << passed << " passed, " << failures << " failed\n";
    return failures == 0 ? 0 : 1;
}

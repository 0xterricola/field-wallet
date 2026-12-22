#include <field/provider/client.hpp>
#include <field/provider/logos_transport.hpp>

#include <cstdlib>
#include <iostream>
#include <stdexcept>

using namespace field::provider;
using Json = nlohmann::json;

static unsigned passed = 0;

static void check(bool value, const char* label)
{
    if (!value) {
        std::cerr << "FAIL: " << label << '\n';
        std::exit(1);
    }

    ++passed;
    std::cout << "PASS: " << label << '\n';
}

template<typename T>
static bool hasError(const Result<T>& r, ErrorKind kind)
{
    const auto* error = std::get_if<Error>(&r);
    return error && error->kind == kind;
}

struct CallError {
    bool failed = false;
    bool ok() const { return !failed; }
};

struct Wallet {
    unsigned calls = 0;
    bool fail = false;
    bool throws = false;

    std::string method;
    std::string argument;
    std::string response;

    std::string invoke(
        const std::string& m,
        const std::string& a,
        CallError* error)
    {
        ++calls;
        method = m;
        argument = a;

        if (throws)
            throw std::runtime_error("private diagnostic");

        error->failed = fail;
        return response;
    }

    std::string provider_request_connection(
        const std::string& v, CallError* e)
    {
        return invoke("connection", v, e);
    }

    std::string provider_request_capability(
        const std::string& v, CallError* e)
    {
        return invoke("legacy", v, e);
    }

    std::string provider_get_connection_status(
        const std::string& v, CallError* e)
    {
        return invoke("status", v, e);
    }
};

struct Modules {
    Wallet field_wallet;
};

int main()
{
    const auto identity = Capability::AccountIdentityRead;
    const auto balance = Capability::AccountBalanceRead;
    const auto propose = Capability::PublicProgramPropose;

    const std::string id =
        "1234567890abcdef1234567890abcdef";

    const std::vector<Capability> requested{
        propose, identity, balance
    };

    const Json ack{
        {"ok", true},
        {"requestId", id},
        {"status", "pending"},
        {"capabilities", {
            "public_program.propose",
            "account.identity.read",
            "account.balance.read"
        }}
    };

    check(canonicalConnectionRequestId(id), "valid ID");

    for (const auto& invalid : std::vector<std::string>{
        "", "1", std::string(32, '0'),
        std::string(32, 'A'), std::string(31, 'a'),
        std::string(33, 'a'), std::string(32, 'g'),
        std::string(31, 'a') + '\0'
    }) {
        check(!canonicalConnectionRequestId(invalid),
              "invalid ID refused");
    }

    Modules modules;
    auto& wallet = modules.field_wallet;

    LogosTransport<Modules, CallError> transport(modules);
    Client client(transport);

    wallet.response = ack.dump();

    const auto result = client.requestConnection(requested);
    const auto* pending =
        std::get_if<ConnectionAcknowledgement>(&result);

    check(pending && pending->requestId == id &&
          pending->status == ConnectionStatus::Pending &&
          pending->capabilities ==
              std::vector<Capability>{identity, balance, propose},
          "exact capability set acknowledged");

    check(wallet.calls == 1 && wallet.method == "connection",
          "single native connection dispatch");

    check(Json::parse(wallet.argument) == Json::array({
        "account.identity.read",
        "account.balance.read",
        "public_program.propose"
    }), "canonical capability encoding");

    auto before = wallet.calls;

    for (const auto& invalid :
         std::vector<std::vector<Capability>>{
             {}, {identity, identity},
             {identity, balance, propose, identity},
             {static_cast<Capability>(99)}
         }) {
        check(hasError(client.requestConnection(invalid),
                       ErrorKind::InvalidInput),
              "invalid capabilities refused locally");
    }

    check(wallet.calls == before, "invalid input not sent");

    // Least privilege: identity alone, or with balance, transfer proposals
    // and/or program proposals, is sent; nothing without identity.
    for (const auto& scopes : std::vector<std::vector<Capability>>{
             {identity}, {identity, balance}, {propose, identity},
             {identity, Capability::TransactionPropose},
             {identity, balance, Capability::TransactionPropose},
             // The separate private-access request must decode too.
             {identity, Capability::PrivateAccountAccess},
             {identity, Capability::PrivateAccountAccess, balance,
              Capability::TransactionPropose}}) {
        Json reply{{"ok", true}, {"requestId", id}, {"status", "pending"},
                   {"capabilities", Json::array()}};
        const auto canonical = canonicalCapabilities(scopes);
        for (const auto c : *canonical)
            reply["capabilities"].push_back(std::string(*capabilityName(c)));
        if (scopes.size() == 1)
            reply["capability"] = "account.identity.read";
        wallet.response = reply.dump();
        before = wallet.calls;
        const auto scoped = client.requestConnection(scopes);
        check(std::holds_alternative<ConnectionAcknowledgement>(scoped) &&
              wallet.calls == before + 1,
              "least-privilege scope set requested and acknowledged");
    }
    before = wallet.calls;
    for (const auto& unsupported : std::vector<std::vector<Capability>>{
             {balance}, {propose}, {balance, propose},
             {Capability::TransactionPropose}, {balance, Capability::TransactionPropose}}) {
        const auto refused = client.requestConnection(unsupported);
        check(hasError(refused, ErrorKind::InvalidInput) &&
              std::get<Error>(refused).code == "unsupported_connection_scopes",
              "unsupported scope set refused locally");
    }
    check(wallet.calls == before, "unsupported scopes not sent");
    wallet.response = ack.dump();

    for (const auto response : {
        "",
        R"({"ok":true})",
        R"({"ok":true,"requestId":7})",
        R"({"ok":false,"code":"request_failed"})",
        R"({"ok":false,"code":"unexpected"})",
        R"({"ok":true,"ok":false})"
    }) {
        wallet.response = response;
        before = wallet.calls;

        check(hasError(client.requestConnection(requested),
                       ErrorKind::UnknownOutcome),
              "ambiguous request outcome");

        check(wallet.calls == before + 1,
              "no automatic request retry");
    }

    auto altered = ack;

    altered["capabilities"] = {"transaction.propose"};

    check(hasError(decodeConnectionAcknowledgement(
                       altered.dump(), requested),
                   ErrorKind::UnknownOutcome),
          "different capabilities refused");

    altered = ack;
    altered["capabilities"] = {
        "account.identity.read",
        "account.identity.read",
        "transaction.propose"
    };

    check(hasError(decodeConnectionAcknowledgement(
                       altered.dump(), requested),
                   ErrorKind::UnknownOutcome),
          "duplicate capabilities refused");

    altered = ack;
    altered["requestId"] = std::string(32, '0');

    check(hasError(decodeConnectionAcknowledgement(
                       altered.dump(), requested),
                   ErrorKind::UnknownOutcome),
          "zero acknowledgement ID refused");

    altered = ack;
    altered["status"] = "approved";

    check(hasError(decodeConnectionAcknowledgement(
                       altered.dump(), requested),
                   ErrorKind::UnknownOutcome),
          "request cannot grant approval");

    altered = ack;
    altered["capability"] = "account.identity.read";

    check(hasError(decodeConnectionAcknowledgement(
                       altered.dump(), requested),
                   ErrorKind::UnknownOutcome),
          "contradictory legacy alias refused");

    altered = Json{
        {"ok", false},
        {"code", "caller_not_eligible"},
        {"requestId", id}
    };

    check(hasError(decodeConnectionAcknowledgement(
                       altered.dump(), requested),
                   ErrorKind::UnknownOutcome),
          "contradictory refusal remains unknown");

    wallet.response =
        R"({"ok":false,"code":"connection_request_pending"})";

    const auto denied = client.requestConnection(requested);

    check(hasError(denied, ErrorKind::WalletRefusal) &&
          std::get<Error>(denied).code ==
              "connection_request_pending",
          "different pending terms refused");

    for (const auto& [name, expected] :
         std::vector<std::pair<std::string, ConnectionStatus>>{
             {"pending", ConnectionStatus::Pending},
             {"approved", ConnectionStatus::Approved},
             {"rejected", ConnectionStatus::Rejected},
             {"expired", ConnectionStatus::Expired}
         }) {
        wallet.response = Json{
            {"ok", true}, {"requestId", id},
            {"status", name}
        }.dump();

        const auto status = client.getConnectionStatus(id);
        const auto* value =
            std::get_if<ConnectionOutcome>(&status);

        check(value && value->requestId == id &&
              value->status == expected,
              "exact lifecycle status");

        check(wallet.method == "status" &&
              wallet.argument == id,
              "opaque status ID preserved");
    }

    wallet.response = Json{
        {"ok", true}, {"requestId", id},
        {"status", "unknown"}
    }.dump();

    check(hasError(client.getConnectionStatus(id),
                   ErrorKind::InvalidResponse),
          "unknown lifecycle status refused");

    wallet.response = Json{
        {"ok", true}, {"requestId", std::string(32, 'b')},
        {"status", "approved"}
    }.dump();

    check(hasError(client.getConnectionStatus(id),
                   ErrorKind::InvalidResponse),
          "mismatched connection ID refused");

    wallet.response =
        R"({"ok":false,"code":"request_not_found"})";

    check(hasError(client.getConnectionStatus(id),
                   ErrorKind::WalletRefusal),
          "missing or foreign request refused");

    before = wallet.calls;

    check(hasError(client.getConnectionStatus("123"),
                   ErrorKind::InvalidInput),
          "transaction ID not a connection ID");

    check(wallet.calls == before, "invalid ID not sent");

    for (const bool throwing : {false, true}) {
        wallet.fail = !throwing;
        wallet.throws = throwing;
        before = wallet.calls;

        check(hasError(client.requestConnection(requested),
                       ErrorKind::UnknownOutcome),
              "request transport outcome unknown");

        check(hasError(client.getConnectionStatus(id),
                       ErrorKind::TransportFailure),
              "status transport failure");

        check(wallet.calls == before + 2,
              "one invocation per failed operation");
    }

    wallet.fail = false;
    wallet.throws = false;

    wallet.response = Json{
        {"ok", true},
        {"capability", "account.identity.read"}
    }.dump();

    const auto legacy = client.requestCapability(identity);

    const auto* legacyAck =
        std::get_if<CapabilityAcknowledgement>(&legacy);

    check(legacyAck && legacyAck->capability == identity,
          "legacy capability request acknowledged in Field's shape");

    check(wallet.method == "legacy",
          "legacy native method preserved");

    std::cout << "PASS: " << passed << '/'
              << passed << " assertions\n";
}

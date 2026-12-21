#include <field/provider/client.hpp>
#include <field/provider/logos_transport.hpp>

#include <cstdlib>
#include <iostream>
#include <stdexcept>

using namespace field::provider;

static unsigned passed = 0;

static void check(bool condition, const char* name)
{
    if (!condition) {
        std::cerr << "FAIL: " << name << '\n';
        std::exit(1);
    }

    ++passed;
    std::cout << "PASS: " << name << '\n';
}

struct MockCallError {
    bool failed = false;
    bool ok() const { return !failed; }
};

struct MockWallet {
    unsigned calls = 0;
    std::uint64_t observedId = 0;
    std::string observedMethod;
    std::string observedAmount;
    std::string response;
    bool fail = false;
    bool throwException = false;

    std::string invoke(
        std::string method, MockCallError* error)
    {
        ++calls;
        observedMethod = method;

        if (throwException)
            throw std::runtime_error("private diagnostic");

        error->failed = fail;
        return response;
    }

    std::string provider_request_capability(
        const std::string&, MockCallError* error)
    {
        return invoke("capability", error);
    }


    std::string provider_get_balance(
        const std::string& accountId, MockCallError* error)
    {
        observedAccount = accountId;
        return invoke("balance", error);
    }

    std::string observedAccount;
    PublicActorQuery observedActor;

    template<class CallError>
    std::string provider_verify_program_source(
        const std::string& connection,
        const std::string& program,
        const std::string& zone,
        CallError*)
    {
        return nlohmann::json{
            {"ok", true},
            {"connectionAccountId", connection},
            {"programId", program},
            {"zoneId", zone},
            {"artifactStatus", "artifact_match_immutable"},
            {"executionAuthorized", false}
        }.dump();
    }

    std::string provider_get_public_actor_state(
        const std::string& connection, const std::string& account,
        const std::string& program, const std::string& zone, MockCallError* error)
    {
        observedActor = {connection, account, program, zone};
        return invoke("public_actor_state", error);
    }

    PublicProgramIntent observedProgram;
    std::string provider_propose_public_program(const std::string& account,
        const std::string& program, const std::string& zone,
        const std::string& accounts, const std::string& instruction, MockCallError* error)
    {
        observedProgram = {account, program, zone,
            nlohmann::json::parse(accounts).get<std::vector<std::string>>(), instruction};
        return invoke("public_program", error);
    }

    TestimonialIntent observedTestimonial;
    std::string provider_propose_testimonial(const std::string& account,
        const std::string& zone, const std::string& text, const std::string& username,
        MockCallError* error)
    {
        observedTestimonial = {account, zone, text, username};
        return invoke("testimonial", error);
    }

    std::string provider_get_accounts(MockCallError* error)
    {
        return invoke("accounts", error);
    }

    std::string provider_get_transaction_status(
        std::uint64_t id, MockCallError* error)
    {
        observedId = id;
        return invoke("status", error);
    }

#define MOCK_TRANSFER(name) \
    std::string name( \
        const std::string&, const std::string&, \
        const std::string& amount, MockCallError* error) \
    { \
        observedAmount = amount; \
        return invoke(#name, error); \
    }

    MOCK_TRANSFER(provider_propose_public_transfer)
    MOCK_TRANSFER(provider_propose_public_to_private_transfer)
    MOCK_TRANSFER(provider_propose_private_to_public_transfer)
    MOCK_TRANSFER(provider_propose_private_to_private_transfer)

#undef MOCK_TRANSFER
};

struct MockModules {
    MockWallet field_wallet;
};

template<typename T>
static bool hasError(const Result<T>& result, ErrorKind kind)
{
    const auto* error = std::get_if<Error>(&result);
    return error && error->kind == kind;
}

int main()
{
    MockModules modules;
    auto& wallet = modules.field_wallet;

    LogosTransport<MockModules, MockCallError> transport(modules);
    Client client(transport);

    wallet.response =
        R"({"ok":true,"requestId":"1234567890abcdef1234567890abcdef","status":"pending","capabilities":["account.identity.read"],"capability":"account.identity.read"})";

    check(std::holds_alternative<CapabilityAcknowledgement>(
        client.requestCapability(Capability::AccountIdentityRead)),
        "capability dispatched");

    check(wallet.calls == 1, "single capability invocation");

    const PublicActorQuery q{std::string(64, 'a'), std::string(64, 'b'),
        std::string(64, '0'), std::string(64, 'c')};
    wallet.response = nlohmann::json{{"ok", true}, {"connectionAccountId", q.connectionAccountId},
        {"accountId", q.accountId}, {"programId", q.programId}, {"zoneId", q.zoneId},
        {"found", true}, {"dataHex", "00ff"}}.dump();

    {
        const ProgramSourceQuery query{
            q.connectionAccountId,
            q.programId,
            q.zoneId
        };

        const auto result = client.verifyProgramSource(query);

        const auto* verified =
            std::get_if<ProgramSourceVerification>(&result);

        check(verified &&
              verified->query.programId == query.programId &&
              verified->artifactStatus ==
                  ProgramArtifactStatus::MatchImmutable &&
              !verified->executionAuthorized,
              "native SDK program verification query");

        auto invalid = query;
        invalid.programId = "invalid";

        check(hasError(
              client.verifyProgramSource(invalid),
              ErrorKind::InvalidInput),
              "invalid program verification query refused");
    }

    const auto state = client.getPublicActorState(q);
    check(std::holds_alternative<PublicActorState>(state) &&
        std::get<PublicActorState>(state).dataHex == "00ff", "public actor bytes decoded");
    check(wallet.observedActor.connectionAccountId == q.connectionAccountId &&
        wallet.observedActor.accountId == q.accountId && wallet.observedActor.programId == q.programId &&
        wallet.observedActor.zoneId == q.zoneId, "public actor query bound to exact inputs");
    auto invalid = q;
    invalid.zoneId = "wrong";
    const auto beforeInvalid = wallet.calls;
    check(hasError(client.getPublicActorState(invalid), ErrorKind::InvalidInput) &&
        wallet.calls == beforeInvalid, "invalid actor query never dispatched");
    wallet.fail = true;
    check(hasError(client.getPublicActorState(q), ErrorKind::TransportFailure), "actor transport failure is not absence");
    wallet.fail = false;

    wallet.response = R"({"ok":true,"accounts":[]})";

    check(std::holds_alternative<std::vector<Account>>(
        client.getAccounts()), "account inventory dispatched");

    NativeTransferIntent intent{
        TransferRoute::PublicToPublic,
        std::string(64, 'a'),
        std::string(64, 'b'),
        "340282366920938463463374607431768211455"
    };

    wallet.response =
        R"({"ok":true,"requestId":18446744073709551615})";

    for (auto route : {
        TransferRoute::PublicToPublic,
        TransferRoute::PublicToPrivate,
        TransferRoute::PrivateToPublic,
        TransferRoute::PrivateToPrivate
    }) {
        intent.route = route;
        auto before = wallet.calls;
        const auto result = client.requestTransfer(intent);
        const auto* proposal = std::get_if<TransferProposal>(&result);

        check(proposal &&
              proposal->requestId == "18446744073709551615",
              "proposal acknowledgement preserved");

        check(wallet.calls == before + 1,
              "exactly one proposal invocation");

        check(wallet.observedMethod == *transferMethod(route),
              "correct native transport method");

        check(wallet.observedAmount == std::string(32, 'f'),
              "exact amount reaches transport");
    }

    wallet.response =
        R"({"ok":true,"requestId":18446744073709551615,"status":"included"})";

    check(std::holds_alternative<TransactionOutcome>(
        client.getTransactionStatus("18446744073709551615")),
        "status lookup dispatched");

    check(wallet.observedId == UINT64_MAX,
          "full-width request ID reaches transport");

    auto before = wallet.calls;

    check(hasError(client.getTransactionStatus("01"),
          ErrorKind::InvalidInput), "invalid ID rejected locally");

    intent.amountBaseUnits = "0";

    check(hasError(client.requestTransfer(intent),
          ErrorKind::InvalidInput), "invalid amount rejected locally");

    check(wallet.calls == before,
          "invalid inputs never reach transport");

    intent.amountBaseUnits = "1";

    wallet.fail = true;
    before = wallet.calls;

    check(hasError(client.requestTransfer(intent),
          ErrorKind::UnknownOutcome), "transport failure is ambiguous");

    check(wallet.calls == before + 1,
          "transport failure never retried");

    wallet.fail = false;
    wallet.throwException = true;
    before = wallet.calls;

    check(hasError(client.requestTransfer(intent),
          ErrorKind::UnknownOutcome), "transport exception is ambiguous");

    check(wallet.calls == before + 1,
          "transport exception never retried");

    wallet.throwException = false;

    for (const auto response : {
        R"({"ok":false,"code":"request_failed"})",
        R"({"ok":false,"code":"unexpected"})",
        R"({"ok":false,"code":"permission_denied","requestId":7})",
        R"({"ok":true})"
    }) {
        wallet.response = response;
        before = wallet.calls;

        check(hasError(client.requestTransfer(intent),
              ErrorKind::UnknownOutcome),
              "ambiguous acknowledgement refused");

        check(wallet.calls == before + 1,
              "ambiguous acknowledgement never retried");
    }

    wallet.response = R"({"ok":false,"code":"permission_denied"})";

    check(hasError(client.requestTransfer(intent),
          ErrorKind::WalletRefusal), "explicit pre-proposal denial");

    wallet.response = R"({"ok":true,"accounts":[]})";
    wallet.response.push_back('\0');
    wallet.response += "trailing";

    check(hasError(client.getAccounts(),
          ErrorKind::InvalidResponse), "embedded NUL rejected");


    const std::string accountId(64, 'a');

    for (const auto amount : {
        "0",
        "9007199254740993",
        "340282366920938463463374607431768211455"
    }) {
        wallet.response = nlohmann::json{
            {"ok", true},
            {"balance", std::string(amount)}
        }.dump();

        const auto result = client.getBalance(accountId);
        const auto* balance = std::get_if<NativeBalance>(&result);

        check(balance &&
              balance->accountId == accountId &&
              balance->amountBaseUnits == amount,
              "exact native balance");

        check(wallet.observedAccount == accountId &&
              wallet.observedMethod == "balance",
              "permission-scoped balance dispatch");
    }

    for (const auto response : {
        R"({"ok":true})",
        R"({"ok":true,"balance":1})",
        R"({"ok":true,"balance":"-1"})",
        R"({"ok":true,"balance":"01"})",
        R"({"ok":true,"balance":"1.0"})",
        R"({"ok":true,"balance":"1e9"})",
        R"({"ok":true,"balance":""})",
        R"({"ok":true,"balance":"340282366920938463463374607431768211456"})",
        R"({"ok":true,"balance":"1","accountId":"different"})"
    }) {
        wallet.response = response;

        check(hasError(client.getBalance(accountId),
              ErrorKind::InvalidResponse),
              "malformed balance refused");
    }

    wallet.response =
        R"({"ok":false,"code":"permission_denied"})";

    check(hasError(client.getBalance(accountId),
          ErrorKind::WalletRefusal),
          "balance permission denial preserved");

    wallet.fail = true;

    check(hasError(client.getBalance(accountId),
          ErrorKind::TransportFailure),
          "balance transport failure is not zero balance");

    wallet.fail = false;

    before = wallet.calls;

    check(hasError(client.getBalance("invalid"),
          ErrorKind::InvalidInput),
          "invalid balance account refused locally");

    check(wallet.calls == before,
          "invalid balance request never dispatched");

    PublicProgramIntent program{std::string(64, 'a'), std::string(64, 'b'),
        std::string(64, 'c'), {std::string(64, 'a'), std::string(64, 'd')}, "00ff"};
    wallet.response = R"({"ok":true,"requestId":12})";
    before = wallet.calls;
    const auto proposal = client.requestPublicProgram(program);
    check(std::holds_alternative<PublicProgramProposal>(proposal) &&
        std::get<PublicProgramProposal>(proposal).requestId == "12", "program proposal acknowledged");
    check(wallet.calls == before + 1 && wallet.observedProgram.orderedAccounts == program.orderedAccounts &&
        wallet.observedProgram.instructionHex == program.instructionHex, "program inputs preserved");
    wallet.response = "bad";
    before = wallet.calls;
    check(hasError(client.requestPublicProgram(program), ErrorKind::UnknownOutcome) &&
        wallet.calls == before + 1, "unknown program outcome not retried");
    program.orderedAccounts.clear();
    before = wallet.calls;
    check(hasError(client.requestPublicProgram(program), ErrorKind::InvalidInput) &&
        wallet.calls == before, "invalid program proposal not dispatched");

    TestimonialIntent testimonial{std::string(64, 'a'), std::string(64, 'c'),
        "Field works", "terricola"};
    wallet.response = R"({"ok":true,"requestId":21})";
    before = wallet.calls;
    const auto queued = client.requestTestimonial(testimonial);
    check(std::holds_alternative<PublicProgramProposal>(queued) &&
        std::get<PublicProgramProposal>(queued).requestId == "21", "testimonial proposal queued");
    check(wallet.calls == before + 1 && wallet.observedTestimonial.text == "Field works" &&
        wallet.observedTestimonial.username == "terricola" &&
        wallet.observedTestimonial.selectedAccount == testimonial.selectedAccount &&
        wallet.observedTestimonial.zoneId == testimonial.zoneId, "testimonial inputs preserved");
    wallet.response = R"({"ok":false,"code":"permission_denied"})";
    check(hasError(client.requestTestimonial(testimonial), ErrorKind::WalletRefusal),
        "testimonial permission denial preserved");
    wallet.response = R"({"ok":false,"code":"testimonial_proposal_pending"})";
    {
        const auto duplicate = client.requestTestimonial(testimonial);
        check(hasError(duplicate, ErrorKind::WalletRefusal) &&
            std::get<Error>(duplicate).code == "testimonial_proposal_pending",
            "duplicate testimonial proposal refused by Field");
    }
    wallet.response = R"({"ok":false,"code":"request_failed"})";
    check(hasError(client.requestTestimonial(testimonial), ErrorKind::UnknownOutcome),
        "testimonial journal failure is an unknown outcome");
    wallet.response = "bad";
    before = wallet.calls;
    check(hasError(client.requestTestimonial(testimonial), ErrorKind::UnknownOutcome) &&
        wallet.calls == before + 1, "unknown testimonial outcome not retried");
    wallet.fail = true;
    before = wallet.calls;
    check(hasError(client.requestTestimonial(testimonial), ErrorKind::UnknownOutcome) &&
        wallet.calls == before + 1, "testimonial transport failure is an unknown outcome");
    wallet.fail = false;
    for (auto bad : {TestimonialIntent{"x", testimonial.zoneId, "t", ""},
                     TestimonialIntent{testimonial.selectedAccount, "x", "t", ""},
                     TestimonialIntent{testimonial.selectedAccount, testimonial.zoneId, "", ""},
                     TestimonialIntent{testimonial.selectedAccount, testimonial.zoneId,
                                       std::string(513, 'x'), ""},
                     TestimonialIntent{testimonial.selectedAccount, testimonial.zoneId, "t",
                                       std::string(65, 'u')}}) {
        before = wallet.calls;
        check(hasError(client.requestTestimonial(bad), ErrorKind::InvalidInput) &&
            wallet.calls == before, "invalid testimonial proposal not dispatched");
    }

    std::cout << "PASS: " << passed << '/'
              << passed << " assertions\n";
}

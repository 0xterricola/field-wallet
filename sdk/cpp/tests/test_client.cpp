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
    std::string observedZone;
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


    std::string provider_get_public_token_balance(const std::string&,const std::string&,
        const std::string&,const std::string&,MockCallError* error)
    {
        return invoke("token_balance", error);
    }

    std::string provider_get_public_token_holdings(const std::string&,const std::string&,const std::string&,const std::string&,MockCallError* error){
        return invoke("token_holdings",error);
    }

    std::string provider_get_balance(
        const std::string& accountId, MockCallError* error)
    {
        observedAccount = accountId;
        return invoke("balance", error);
    }

    std::string observedAccount;
    ProgramIntent observedProgramCall;
    std::string provider_propose_program_call(const std::string& account,
        const std::string& zone, const std::string& program, const std::string& instruction,
        MockCallError* error)
    {
        observedProgramCall = {account, zone, program, instruction};
        return invoke("program_call", error);
    }
    std::uint64_t observedIdlRequest = 0;
    std::string observedIdlHex;
    std::string provider_attach_program_idl(std::uint64_t id, const std::string& idl_hex,
        MockCallError* error)
    {
        observedIdlRequest = id;
        observedIdlHex = idl_hex;
        return invoke("attach_program_idl", error);
    }
    std::string observedPendingProgram;
    std::string provider_get_my_pending_program_call(const std::string& program,
        MockCallError* error)
    {
        observedPendingProgram = program;
        return invoke("pending_program_call", error);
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
        const std::string&, const std::string& zone, const std::string&, \
        const std::string& amount, MockCallError* error) \
    { \
        observedAmount = amount; \
        observedZone = zone; \
        return invoke(#name, error); \
    }

    MOCK_TRANSFER(provider_propose_public_transfer)
    MOCK_TRANSFER(provider_propose_public_to_private_transfer)
    MOCK_TRANSFER(provider_propose_private_to_public_transfer)
    MOCK_TRANSFER(provider_propose_private_to_private_transfer)
    MOCK_TRANSFER(provider_propose_foreign_private_transfer)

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
        R"({"ok":true,"capability":"account.identity.read"})";

    check(std::holds_alternative<CapabilityAcknowledgement>(
        client.requestCapability(Capability::AccountIdentityRead)),
        "capability dispatched");

    check(wallet.calls == 1, "single capability invocation");

    wallet.response = R"({"ok":true,"accounts":[]})";

    check(std::holds_alternative<std::vector<Account>>(
        client.getAccounts()), "account inventory dispatched");

    NativeTransferIntent intent{
        TransferRoute::PublicToPublic,
        std::string(64, 'a'),
        std::string(64, 'b'),
        "340282366920938463463374607431768211455",
        std::string(64, 'e')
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

        check(wallet.observedZone == std::string(64, 'e'),
              "the expected zone reaches transport");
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

    intent.amountBaseUnits = "1";
    for (const auto& zone : {std::string(), std::string(63, 'e'), std::string(64, 'E')}) {
        intent.zoneId = zone;
        check(hasError(client.requestTransfer(intent),
              ErrorKind::InvalidInput), "missing or noncanonical zone rejected locally");
    }
    intent.zoneId = std::string(64, 'e');

    wallet.response = R"({"ok":false,"code":"transfer_zone_mismatch"})";
    check(hasError(client.requestTransfer(intent),
          ErrorKind::WalletRefusal), "zone mismatch is a named pre-proposal refusal");
    before = wallet.calls;
    intent.amountBaseUnits = "0";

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

    // App-neutral program call: the app's exact bytes, any program.
    ProgramIntent call{std::string(64, 'a'), std::string(64, 'c'), std::string(64, 'e'),
        "01deadbeef"};
    wallet.response = R"({"ok":true,"requestId":21})";
    before = wallet.calls;
    const auto queued = client.requestProgramCall(call);
    check(std::holds_alternative<PublicProgramProposal>(queued) &&
        std::get<PublicProgramProposal>(queued).requestId == "21", "program call queued");
    check(wallet.calls == before + 1 && wallet.observedMethod == "program_call" &&
        wallet.observedProgramCall.selectedAccount == call.selectedAccount &&
        wallet.observedProgramCall.zoneId == call.zoneId &&
        wallet.observedProgramCall.programId == call.programId &&
        wallet.observedProgramCall.instructionHex == "01deadbeef",
        "program call reaches Field with the exact bytes, unchanged");
    wallet.response = R"({"ok":false,"code":"permission_denied"})";
    check(hasError(client.requestProgramCall(call), ErrorKind::WalletRefusal),
        "program call permission denial preserved");
    for (const char* code : {"program_proposal_pending", "program_zone_mismatch",
                             "program_handled_by_wallet", "program_instruction_too_long"}) {
        wallet.response = std::string(R"({"ok":false,"code":")") + code + "\"}";
        const auto refused = client.requestProgramCall(call);
        check(hasError(refused, ErrorKind::WalletRefusal) &&
            std::get<Error>(refused).code == code, "named program call refusal preserved");
    }
    wallet.response = R"({"ok":false,"code":"request_failed"})";
    check(hasError(client.requestProgramCall(call), ErrorKind::UnknownOutcome),
        "program call journal failure is an unknown outcome");
    wallet.response = R"({"ok":false,"code":"program_proposal_pending","requestId":3})";
    check(hasError(client.requestProgramCall(call), ErrorKind::UnknownOutcome),
        "a refusal carrying a request ID is an unknown outcome");
    wallet.response = "bad";
    before = wallet.calls;
    check(hasError(client.requestProgramCall(call), ErrorKind::UnknownOutcome) &&
        wallet.calls == before + 1, "unknown program call outcome not retried");
    wallet.fail = true;
    before = wallet.calls;
    check(hasError(client.requestProgramCall(call), ErrorKind::UnknownOutcome) &&
        wallet.calls == before + 1, "program call transport failure is an unknown outcome");
    wallet.fail = false;
    const std::string maxHex(2 * kProgramInstructionMaxBytes, 'a');
    wallet.response = R"({"ok":true,"requestId":22})";
    check(std::holds_alternative<PublicProgramProposal>(client.requestProgramCall(
              ProgramIntent{call.selectedAccount, call.zoneId, call.programId, maxHex})),
          "an instruction at the bound is accepted");
    for (auto bad : {ProgramIntent{"x", call.zoneId, call.programId, "01"},
                     ProgramIntent{call.selectedAccount, "x", call.programId, "01"},
                     ProgramIntent{call.selectedAccount, std::string(64, '0'), call.programId, "01"},
                     ProgramIntent{call.selectedAccount, call.zoneId, std::string(64, '0'), "01"},
                     ProgramIntent{call.selectedAccount, call.zoneId, std::string(64, 'E'), "01"},
                     ProgramIntent{call.selectedAccount, call.zoneId, call.programId, ""},
                     ProgramIntent{call.selectedAccount, call.zoneId, call.programId, "0"},
                     ProgramIntent{call.selectedAccount, call.zoneId, call.programId, "0G"},
                     ProgramIntent{call.selectedAccount, call.zoneId, call.programId, "AB"},
                     ProgramIntent{call.selectedAccount, call.zoneId, call.programId, maxHex + "aa"}}) {
        before = wallet.calls;
        check(hasError(client.requestProgramCall(bad), ErrorKind::InvalidInput) &&
            wallet.calls == before, "invalid program call not dispatched");
    }
    wallet.response = R"({"ok":true,"requestId":21})";
    {
        const auto pending = client.getPendingProgramCall(call.programId);
        const auto* value = std::get_if<std::optional<std::string>>(&pending);
        check(value && *value == "21" && wallet.observedPendingProgram == call.programId,
            "pending program call recovered for that program");
    }
    before = wallet.calls;
    check(hasError(client.getPendingProgramCall("x"), ErrorKind::InvalidInput) &&
        wallet.calls == before, "invalid pending program ID not dispatched");

    // The registered IDL: sent as exact bytes (lowercase hex) for one request;
    // only an answer naming that request and a well-formed reference is accepted.
    {
        const std::string idl = "{\"version\":\"2\"}";
        const std::string sha(64, 'a');
        wallet.response = R"({"ok":true,"requestId":21,"idlSha256":")" + sha + R"(","idlSize":15})";
        const auto attached = client.attachProgramIdl("21", idl);
        const auto* value = std::get_if<ProgramIdlAttachment>(&attached);
        check(value && value->requestId == "21" && value->idlSha256 == sha && value->idlSize == 15 &&
              wallet.observedIdlRequest == 21 &&
              wallet.observedIdlHex == "7b2276657273696f6e223a2232227d",
              "registered IDL attached as exact bytes");
        wallet.response = R"({"ok":true,"requestId":22,"idlSha256":")" + sha + R"(","idlSize":15})";
        check(hasError(client.attachProgramIdl("21", idl), ErrorKind::InvalidResponse),
              "an attachment for another request is not accepted");
        wallet.response = R"({"ok":true,"requestId":21,"idlSha256":"zz","idlSize":15})";
        check(hasError(client.attachProgramIdl("21", idl), ErrorKind::InvalidResponse),
              "a malformed IDL reference is not accepted");
        wallet.response = R"({"ok":false,"code":"program_idl_mismatch"})";
        check(hasError(client.attachProgramIdl("21", idl), ErrorKind::WalletRefusal),
              "a mismatched IDL is refused by Field");
        before = wallet.calls;
        check(hasError(client.attachProgramIdl("0", idl), ErrorKind::InvalidInput) &&
              hasError(client.attachProgramIdl("21", ""), ErrorKind::InvalidInput) &&
              hasError(client.attachProgramIdl("21", std::string(kProgramIdlMaxBytes + 1, ' ')),
                       ErrorKind::InvalidInput) &&
              wallet.calls == before, "invalid IDL attachments are not dispatched");
    }

    {
        wallet.fail=false;
        wallet.throwException=false;
        const PublicToken t{std::string(64,'a'),std::string(64,'b'),std::string(64,'c'),std::string(64,'d')};
        const std::string to(64,'e');
        const auto calls=wallet.calls;
        wallet.response=R"({"ok":true,"requestId":77})";
        check(std::holds_alternative<PublicProgramProposal>(client.requestPublicTokenInitialization(t)) &&
            wallet.observedProgramCall.instructionHex=="token-v1/"+t.definitionId+"/01"+t.definitionId,
            "typed initialization binds definition");
        check(std::holds_alternative<PublicProgramProposal>(client.requestPublicTokenTransfer(t,to,"75")) &&
            wallet.observedProgramCall.instructionHex=="token-v1/"+t.definitionId+"/02"+to+"4b"+std::string(30,'0'),
            "typed transfer binds amount and definition");
        check(hasError(client.requestPublicTokenTransfer(t,to,"0"),ErrorKind::InvalidInput) &&
            hasError(client.requestPublicTokenTransfer(t,t.accountId,"1"),ErrorKind::InvalidInput) &&
            wallet.calls==calls+2,"no invalid proposal dispatch");
        check(std::holds_alternative<PublicProgramProposal>(client.requestPublicTokenTransferToOwnedPrivate(t,to,"75"))&&
            wallet.observedProgramCall.instructionHex=="token-owned-private-v1/"+t.definitionId+"/02"+to+"4b"+std::string(30,'0'),
            "explicit private-destination route queues only");
        check(hasError(client.requestPublicTokenTransferToOwnedPrivate(t,to,"0"),ErrorKind::InvalidInput)&&
            hasError(client.requestPublicTokenTransferToOwnedPrivate(t,t.accountId,"1"),ErrorKind::InvalidInput)&&
            wallet.calls==calls+3,"invalid private-destination proposal not sent");
        const PrivateToken privateToken{t.accountId,t.zoneId,t.programId,t.definitionId};
        check(std::holds_alternative<PublicProgramProposal>(client.requestPrivateTokenTransferToPublic(privateToken,to,"75"))&&
            wallet.observedProgramCall.instructionHex=="token-private-to-public-v1/"+t.definitionId+"/02"+to+"4b"+std::string(30,'0'),
            "typed private to public proposal");
        check(std::holds_alternative<PublicProgramProposal>(client.requestPrivateTokenTransferToOwnedPrivate(privateToken,to,"75"))&&
            wallet.observedProgramCall.instructionHex=="token-private-to-owned-private-v1/"+t.definitionId+"/02"+to+"4b"+std::string(30,'0'),
            "typed private to owned private proposal");
        check(hasError(client.requestPrivateTokenTransferToPublic(privateToken,to,"0"),ErrorKind::InvalidInput)&&
            wallet.calls==calls+5,"invalid private source proposal not sent");
        const std::string receiveRequest="field-token-receive:v1:"+std::string(1995,'A');
        const PublicToken official{t.accountId,"52a0e23142834d7fd34215a14622015982d3c0b2e5c0252a74addf9bb6671bcb","d7938095a321baf0b3acfd5837434c0694e32afeb3a948f1725fe3215997d6c9",t.definitionId};
        const PrivateToken officialPrivate{official.accountId,official.zoneId,official.programId,official.definitionId};
        const auto beforeForeign=wallet.calls;
        check(hasError(client.requestPublicTokenTransferToForeignPrivate(t,receiveRequest,"75"),ErrorKind::InvalidInput) &&
            wallet.calls==beforeForeign,"wrong zone/program no dispatch");
        check(std::holds_alternative<PublicProgramProposal>(client.requestPublicTokenTransferToForeignPrivate(official,receiveRequest,"75")) &&
            wallet.observedProgramCall.instructionHex=="token-public-to-foreign-private-v1/"+t.definitionId+"/4b"+std::string(30,'0')+"/"+receiveRequest,
            "foreign token public source proposal only");
        check(std::holds_alternative<PublicProgramProposal>(client.requestPrivateTokenTransferToForeignPrivate(officialPrivate,receiveRequest,"75")) &&
            wallet.observedProgramCall.instructionHex=="token-private-to-foreign-private-v1/"+t.definitionId+"/4b"+std::string(30,'0')+"/"+receiveRequest,
            "foreign token private source proposal only");
        auto badRequest=receiveRequest;badRequest.back()='B';
        check(hasError(client.requestPublicTokenTransferToForeignPrivate(official,badRequest,"75"),ErrorKind::InvalidInput) &&
            hasError(client.requestPrivateTokenTransferToForeignPrivate(officialPrivate,receiveRequest+"/","75"),ErrorKind::InvalidInput) &&
            hasError(client.requestPrivateTokenTransferToForeignPrivate(officialPrivate,receiveRequest,"0"),ErrorKind::InvalidInput) &&
            wallet.calls==beforeForeign+2,"invalid syntax rejected without proposal");
        wallet.response="{}";
        check(hasError(client.requestPrivateTokenTransferToPublic(privateToken,to,"7"),ErrorKind::UnknownOutcome)&&
            wallet.calls==calls+8,"no private source retry on malformed response");
        check(hasError(client.requestPublicTokenTransfer(t,to,"7"),ErrorKind::UnknownOutcome) &&
            wallet.calls==calls+9,"no token retry on malformed response");
        check(hasError(client.requestPublicTokenTransferToOwnedPrivate(t,to,"7"),ErrorKind::UnknownOutcome) &&
            wallet.calls==calls+10,"no private-destination token retry on malformed response");
        nlohmann::json reply={{"ok",true},{"accountId",t.accountId},{"zoneId",t.zoneId},
            {"programId",t.programId},{"definitionId",t.definitionId},{"balance","0"}};
        wallet.response=reply.dump();
        check(std::holds_alternative<PublicTokenBalance>(client.getPublicTokenBalance(t)),"verified token zero");
        for (auto k:{"zoneId","accountId","programId","definitionId","balance"}) {
            auto bad=reply;bad[k]=to;wallet.response=bad.dump();
            check(hasError(client.getPublicTokenBalance(t),ErrorKind::InvalidResponse),"unbound token read");
        }
    }

    {
        const PublicToken t{std::string(64,'1'),"52a0e23142834d7fd34215a14622015982d3c0b2e5c0252a74addf9bb6671bcb",
            "d7938095a321baf0b3acfd5837434c0694e32afeb3a948f1725fe3215997d6c9",std::string(64,'2')};
        const std::string raw(64,'3'),ata("b1299858809b9be2983f9bb716da31c376bcc5057fb3b6ff22a30ea6e79a5541");
        wallet.response=R"({"ok":true,"requestId":77})";
        check(std::holds_alternative<PublicProgramProposal>(client.requestAssociatedTokenInitialization(t))&&
            wallet.observedProgramCall.programId==ata&&wallet.observedProgramCall.instructionHex=="token-associated-public-v1/"+t.definitionId+"/initialize/associated///","ATA initialization owner fee proposal");
        check(std::holds_alternative<PublicProgramProposal>(client.requestPublicTokenHoldingTransfer(t,PublicTokenHoldingKind::Associated,PublicTokenRecipientKind::RawHolding,raw,"1"))&&
            wallet.observedProgramCall.programId==ata&&wallet.observedProgramCall.instructionHex=="token-associated-public-v1/"+t.definitionId+"/transfer/associated/holding/"+raw+"/01"+std::string(30,'0'),"ATA raw holding no nested derivation");
        check(std::holds_alternative<PublicProgramProposal>(client.requestPublicTokenHoldingTransfer(t,PublicTokenHoldingKind::Direct,PublicTokenRecipientKind::AssociatedOwner,t.accountId,"1"))&&
            wallet.observedProgramCall.programId==t.programId,"legacy direct to associated own owner explicit");
        check(std::holds_alternative<PublicProgramProposal>(client.requestAssociatedTokenTransferToOwnedPrivate(t,raw,"1"))&&
            wallet.observedProgramCall.programId==ata&&wallet.observedProgramCall.instructionHex=="token-associated-to-owned-private-v1/"+t.definitionId+"/01"+std::string(30,'0')+"/"+raw,
            "ATA owned private exact recipient proposal");
        const std::string link="field-token-receive:v1:"+std::string(1995,'A');
        check(std::holds_alternative<PublicProgramProposal>(client.requestAssociatedTokenTransferToForeignPrivate(t,link,"1"))&&
            wallet.observedProgramCall.instructionHex=="token-associated-to-foreign-private-v1/"+t.definitionId+"/01"+std::string(30,'0')+"/"+link,
            "ATA foreign private exact canonical link proposal");
        wallet.response=R"({"ok":false,"code":"recipient_verification_in_progress","retryable":true})";
        auto pendingCalls=wallet.calls;auto pending=client.requestAssociatedTokenTransferToForeignPrivate(t,link,"1");
        auto pendingError=std::get_if<Error>(&pending);
        check(pendingError&&pendingError->kind==ErrorKind::WalletRefusal&&pendingError->code=="recipient_verification_in_progress"&&wallet.calls==pendingCalls+1,
            "explicit receiver history wait is named pre-proposal refusal, no resend");
        wallet.response=R"({"ok":false,"code":"recipient_verification_in_progress","retryable":true,"requestId":77})";
        check(hasError(client.requestAssociatedTokenTransferToForeignPrivate(t,link,"1"),ErrorKind::UnknownOutcome)&&wallet.calls==pendingCalls+2,
            "contradictory history status with request ID remains unknown");
        wallet.response=R"({"ok":false,"code":"recipient_verification_in_progress","retryable":false})";
        check(hasError(client.requestAssociatedTokenTransferToForeignPrivate(t,link,"1"),ErrorKind::UnknownOutcome)&&wallet.calls==pendingCalls+3,
            "nonretryable history status remains unknown");
        wallet.response=R"({"ok":true,"requestId":77})";
        auto beforeBad=wallet.calls;check(hasError(client.requestAssociatedTokenTransferToForeignPrivate(t,link+"/","1"),ErrorKind::InvalidInput)&&
            hasError(client.requestAssociatedTokenTransferToOwnedPrivate(t,raw,"0"),ErrorKind::InvalidInput)&&wallet.calls==beforeBad,
            "invalid ATA private proposals never dispatched");
        auto count=wallet.calls;check(hasError(client.requestPublicTokenHoldingTransfer(t,PublicTokenHoldingKind::Associated,PublicTokenRecipientKind::AssociatedOwner,t.accountId,"1"),ErrorKind::InvalidInput)&&wallet.calls==count,"same holding rejected");
        nlohmann::json response={{"ok",true},{"accountId",t.accountId},{"zoneId",t.zoneId},{"programId",t.programId},{"definitionId",t.definitionId},{"associatedProgramVerified",true},
            {"publicHoldings",nlohmann::json::array({{{"holdingKind","direct"},{"holdingAccountId",t.accountId},{"ownerAccountId",t.accountId},{"holdingStatus","initialized"},{"balanceRaw","10"}},
               {{"holdingKind","associated"},{"holdingAccountId",raw},{"ownerAccountId",t.accountId},{"holdingStatus","initialized"},{"balanceRaw","20"}}})}};
        wallet.response=response.dump();
        auto result=client.getPublicTokenHoldings(t);
        auto holdings=std::get_if<PublicTokenHoldings>(&result);
        check(holdings&&holdings->holdings.size()==2&&holdings->holdings[0].rawUnits=="10"&&holdings->holdings[1].rawUnits=="20","direct and ATA balances distinct");
        response["publicHoldings"][1]["holdingAccountId"]=t.definitionId;wallet.response=response.dump();
        check(hasError(client.getPublicTokenHoldings(t),ErrorKind::InvalidResponse),"reserved definition not a holding");
        response["publicHoldings"][1]["holdingAccountId"]=t.accountId;wallet.response=response.dump();
        check(hasError(client.getPublicTokenHoldings(t),ErrorKind::InvalidResponse),"same holding identity rejected");
    }

    std::cout << "PASS: " << passed << '/'
              << passed << " assertions\n";
}

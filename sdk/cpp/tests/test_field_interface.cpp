// The SDK against Field itself, not against a hand-written mock.
//
// field_interface_mirror.hpp is generated at configure time from Field's
// module header (cmake/FieldInterfaceMirror.cmake): one method per
// provider_* declaration, same arguments, plus the trailing CallError* of
// the generated Logos bindings. Capability and account-kind names come from
// Field's own provider_persistence.h. Reply shapes below are the ones
// field_wallet_module.cpp builds, with Field's own name functions where the
// reply carries a name.

#include <field/provider/client.hpp>
#include <field/provider/logos_transport.hpp>

#include "field_interface_mirror.hpp"
#include "provider_persistence.h"

#include <nlohmann/json.hpp>

#include <cstdint>
#include <cstdlib>
#include <iostream>
#include <map>
#include <set>
#include <sstream>
#include <string>
#include <vector>

namespace {

int passed = 0;

void check(bool condition, const char* name)
{
    if (!condition) {
        std::cerr << "FAIL: " << name << '\n';
        std::exit(1);
    }
    ++passed;
}

struct MirrorCallError {
    bool failed = false;
    bool ok() const { return !failed; }
};

struct Recorder {
    std::string method;
    std::vector<std::string> args;
    std::set<std::string> dispatched;
    std::map<std::string, std::string> replies;

    static std::string text(const std::string& value) { return value; }
    static std::string text(std::uint64_t value) { return std::to_string(value); }

    template<typename... Args>
    std::string record(const char* name, MirrorCallError*, const Args&... values)
    {
        method = name;
        args = {text(values)...};
        dispatched.insert(name);
        const auto reply = replies.find(name);
        return reply == replies.end() ? std::string() : reply->second;
    }
};

using Wallet = field_interface_mirror::FieldWallet<Recorder, MirrorCallError>;

struct MirrorModules {
    Wallet field_wallet;
};

} // namespace

// Every member of the transport is compiled against Field's real interface.
// A call to a method Field lacks, or with the wrong arguments, fails here.
template class field::provider::LogosTransport<MirrorModules, MirrorCallError>;

int main()
{
    namespace sdk = field::provider;
    using nlohmann::json;

    // Capability names: the SDK's and Field's must be the same strings.
    for (const auto capability : {
             sdk::Capability::AccountIdentityRead,
             sdk::Capability::AccountBalanceRead,
             sdk::Capability::TransactionPropose,
             sdk::Capability::PublicProgramPropose}) {
        const auto name = sdk::capabilityName(capability);
        check(name.has_value(), "SDK names every capability");
        const auto parsed = field::parseCapability(std::string(*name));
        check(parsed.has_value(), "Field parses every SDK capability name");
        check(std::string(field::capabilityName(*parsed)) == std::string(*name),
              "capability name round-trips through Field");
    }

    MirrorModules modules;
    auto& recorder = modules.field_wallet.recorder;
    sdk::LogosTransport<MirrorModules, MirrorCallError> transport(modules);
    sdk::Client<decltype(transport)> client(transport);

    const std::string account(64, 'a');
    const std::string other(64, 'b');
    const std::string zone =
        "52a0e23142834d7fd34215a14622015982d3c0b2e5c0252a74addf9bb6671bcb";
    const std::string connectionId = "1234567890abcdef1234567890abcdef";

    // provider_request_connection: an app's scoped request (identity + program proposals).
    recorder.replies["provider_request_connection"] = json{
        {"ok", true}, {"requestId", connectionId}, {"status", "pending"},
        {"capabilities", {
            field::capabilityName(field::Capability::AccountIdentityRead),
            field::capabilityName(field::Capability::PublicProgramPropose)}}
    }.dump();
    {
        const auto ack = client.requestConnection({
            sdk::Capability::AccountIdentityRead,
            sdk::Capability::PublicProgramPropose});
        const auto* value = std::get_if<sdk::ConnectionAcknowledgement>(&ack);
        check(value && value->requestId == connectionId &&
              value->capabilities.size() == 2,
              "scoped connection request decodes Field's reply");
        check(recorder.method == "provider_request_connection",
              "connection request dispatched to Field");
        const auto sent = json::parse(recorder.args.at(0));
        check(sent.is_array() && sent.size() == 2, "capabilities sent as a JSON array");
        for (const auto& item : sent)
            check(field::parseCapability(item.get<std::string>()).has_value(),
                  "Field accepts every requested capability name");
    }

    recorder.replies["provider_get_connection_status"] = json{
        {"ok", true}, {"requestId", connectionId}, {"status", "approved"}}.dump();
    {
        const auto status = client.getConnectionStatus(connectionId);
        const auto* value = std::get_if<sdk::ConnectionOutcome>(&status);
        check(value && value->status == sdk::ConnectionStatus::Approved,
              "connection status decodes Field's reply");
        check(recorder.args == std::vector<std::string>{connectionId},
              "connection ID forwarded unchanged");
    }

    recorder.replies["provider_get_accounts"] = json{
        {"ok", true}, {"accounts", {{
            {"accountId", account},
            {"accountKind", field::accountKindName(field::AccountKind::Public)}}}}
    }.dump();
    {
        const auto accounts = client.getAccounts();
        const auto* value = std::get_if<std::vector<sdk::Account>>(&accounts);
        check(value && value->size() == 1 && value->front().accountId == account &&
              value->front().kind == sdk::AccountKind::Public,
              "granted accounts decode Field's account kind names");
    }

    recorder.replies["provider_request_capability"] = json{
        {"ok", true},
        {"capability", field::capabilityName(field::Capability::AccountBalanceRead)}
    }.dump();
    check(std::holds_alternative<sdk::CapabilityAcknowledgement>(
              client.requestCapability(sdk::Capability::AccountBalanceRead)),
          "legacy capability request decodes Field's reply");

    recorder.replies["provider_get_balance"] =
        json{{"ok", true}, {"balance", "5"}}.dump();
    check(std::holds_alternative<sdk::NativeBalance>(client.getBalance(account)),
          "balance decodes Field's reply");

    const sdk::PublicToken token{account,std::string(64,'e'),std::string(64,'c'),other};
    recorder.replies["provider_get_public_token_balance"] = json{
        {"ok",true},{"balance","5"},{"accountId",account},{"zoneId",token.zoneId},
        {"programId",token.programId},{"definitionId",other}}.dump();
    check(std::holds_alternative<sdk::PublicTokenBalance>(client.getPublicTokenBalance(token)),
          "token balance dispatches through the declared interface");

    // Additive public holding discovery is an actual new provider method.
    // No app may query a wallet_* or approval_* method or sign a PDA.
    const sdk::PublicToken associatedToken{account,
        "52a0e23142834d7fd34215a14622015982d3c0b2e5c0252a74addf9bb6671bcb",
        "d7938095a321baf0b3acfd5837434c0694e32afeb3a948f1725fe3215997d6c9",other};
    const std::string associatedHolding(64,'c'),rawRecipientHolding(64,'d');
    recorder.replies["provider_get_public_token_holdings"] = json{
        {"ok",true},{"accountId",account},{"zoneId",associatedToken.zoneId},
        {"programId",associatedToken.programId},{"definitionId",other},{"associatedProgramVerified",true},
        {"publicHoldings",json::array({
            {{"holdingKind","direct"},{"holdingAccountId",account},{"ownerAccountId",account},
             {"holdingStatus","initialized"},{"balanceRaw","5"}},
            {{"holdingKind","associated"},{"holdingAccountId",associatedHolding},{"ownerAccountId",account},
             {"holdingStatus","initialized"},{"balanceRaw","9"}}
        })}
    }.dump();
    {
        const auto result=client.getPublicTokenHoldings(associatedToken);
        const auto* holdings=std::get_if<sdk::PublicTokenHoldings>(&result);
        check(holdings&&holdings->associatedProgramVerified&&holdings->holdings.size()==2&&
            holdings->holdings[0].kind==sdk::PublicTokenHoldingKind::Direct&&
            holdings->holdings[0].rawUnits=="5"&&
            holdings->holdings[1].kind==sdk::PublicTokenHoldingKind::Associated&&
            holdings->holdings[1].holdingAccountId==associatedHolding&&holdings->holdings[1].rawUnits=="9",
            "public and associated balances remain independent");
        check(recorder.method=="provider_get_public_token_holdings"&&recorder.args==
            std::vector<std::string>{account,associatedToken.zoneId,associatedToken.programId,other},
            "holding discovery uses existing public owner grant and exact definition");
    }
    {
        constexpr const char* ata="b1299858809b9be2983f9bb716da31c376bcc5057fb3b6ff22a30ea6e79a5541";
        recorder.replies["provider_propose_program_call"]=json{{"ok",true},{"requestId",76}}.dump();
        const auto proposal=client.requestAssociatedTokenInitialization(associatedToken);
        check(std::holds_alternative<sdk::PublicProgramProposal>(proposal)&&
            recorder.method=="provider_propose_program_call"&&recorder.args==std::vector<std::string>{
                account,associatedToken.zoneId,ata,"token-associated-public-v1/"+other+"/initialize/associated///"},
            "initialization queues the public owner, never the derived holding as signer");
        const auto transfer=client.requestPublicTokenHoldingTransfer(associatedToken,
            sdk::PublicTokenHoldingKind::Associated,sdk::PublicTokenRecipientKind::RawHolding,rawRecipientHolding,"1");
        check(std::holds_alternative<sdk::PublicProgramProposal>(transfer)&&recorder.args==std::vector<std::string>{
            account,associatedToken.zoneId,ata,"token-associated-public-v1/"+other+"/transfer/associated/holding/"+
                rawRecipientHolding+"/01"+std::string(30,'0')},
            "raw holding destination stays exact and no nested derivation");
        const auto derived=client.requestPublicTokenHoldingTransfer(associatedToken,
            sdk::PublicTokenHoldingKind::Direct,sdk::PublicTokenRecipientKind::AssociatedOwner,account,"1");
        check(std::holds_alternative<sdk::PublicProgramProposal>(derived)&&recorder.args==std::vector<std::string>{
            account,associatedToken.zoneId,associatedToken.programId,"token-associated-public-v1/"+other+"/transfer/direct/associated/"+
                account+"/01"+std::string(30,'0')},
            "direct to selected owner's associated holding stays explicit");
    }

    // provider_propose_program_call: an app's exact bytes for any public
    // program, persisted for review, never executed here. Two unrelated programs
    // use the same call; the SDK names neither.
    recorder.replies["provider_propose_program_call"] =
        json{{"ok", true}, {"requestId", 21}}.dump();
    {
        const std::string firstProgram(64, '5');
        const auto proposal = client.requestProgramCall(
            {account, zone, firstProgram, "02f0b5"});
        const auto* value = std::get_if<sdk::PublicProgramProposal>(&proposal);
        check(value && value->requestId == "21",
              "program call proposal decodes Field's reply");
        check(recorder.args == std::vector<std::string>{
                  account, zone, firstProgram, "02f0b5"},
              "program call arguments reach Field in its declared order");
        const std::string otherProgram(64, '7');
        const auto second = client.requestProgramCall({account, zone, otherProgram, "02aa55"});
        check(std::holds_alternative<sdk::PublicProgramProposal>(second) &&
                  recorder.args == std::vector<std::string>{account, zone, otherProgram, "02aa55"},
              "a second, unrelated program uses the same app-neutral call");
    }

    // provider_attach_program_idl: the request ID, then the exact IDL bytes as hex.
    recorder.replies["provider_attach_program_idl"] =
        json{{"ok", true}, {"requestId", 21}, {"idlSha256", std::string(64, 'b')},
             {"idlSize", 2}}.dump();
    {
        const auto attached = client.attachProgramIdl("21", "{}");
        const auto* value = std::get_if<sdk::ProgramIdlAttachment>(&attached);
        check(value && value->idlSha256 == std::string(64, 'b') && value->idlSize == 2 &&
                  recorder.args == std::vector<std::string>{"21", "7b7d"},
              "IDL attachment arguments reach Field in its declared order");
    }

    recorder.replies["provider_get_my_pending_program_call"] =
        json{{"ok", true}, {"requestId", 21}}.dump();
    {
        const auto pending = client.getPendingProgramCall(std::string(64, '7'));
        const auto* value = std::get_if<std::optional<std::string>>(&pending);
        check(value && *value == "21" &&
                  recorder.args == std::vector<std::string>{std::string(64, '7')},
              "pending program call recovered for the named program");
    }
    recorder.replies["provider_get_my_pending_program_call"] =
        json{{"ok", true}, {"requestId", nullptr}}.dump();
    {
        const auto pending = client.getPendingProgramCall(std::string(64, '7'));
        const auto* value = std::get_if<std::optional<std::string>>(&pending);
        check(value && !value->has_value(), "no pending program call");
    }

    recorder.replies["provider_get_transaction_status"] =
        json{{"ok", true}, {"requestId", 21}, {"status", "pending"}}.dump();
    {
        const auto status = client.getTransactionStatus("21");
        const auto* value = std::get_if<sdk::TransactionOutcome>(&status);
        check(value && value->status == sdk::TransactionStatus::Pending,
              "review status decodes Field's reply");
        check(recorder.args == std::vector<std::string>{"21"},
              "request ID forwarded as Field's uint64");
    }

    const std::pair<sdk::TransferRoute, const char*> routes[] = {
        {sdk::TransferRoute::PublicToPublic, "provider_propose_public_transfer"},
        {sdk::TransferRoute::PublicToPrivate, "provider_propose_public_to_private_transfer"},
        {sdk::TransferRoute::PrivateToPublic, "provider_propose_private_to_public_transfer"},
        {sdk::TransferRoute::PrivateToPrivate, "provider_propose_private_to_private_transfer"}};
    // CK4: the foreign private routes reach Field's keys endpoint.
    {
        std::string vpk;
        for (int i = 0; i < 384; ++i)
            vpk += "011000";
        vpk += std::string(64, 'a');
        for (const auto route : {sdk::TransferRoute::PublicToForeignPrivate,
                                 sdk::TransferRoute::PrivateToForeignPrivate}) {
            recorder.replies["provider_propose_foreign_private_transfer"] =
                json{{"ok", true}, {"requestId", 10}}.dump();
            const auto proposal = client.requestTransfer({route, account, "", "1",
                std::string(64, 'e'), sdk::RecipientKeys{std::string(64, '4'), vpk}});
            check(std::holds_alternative<sdk::TransferProposal>(proposal) &&
                  recorder.method == "provider_propose_foreign_private_transfer",
                  "foreign private route reaches Field's keys endpoint");
        }
    }
    for (const auto& [route, method] : routes) {
        recorder.replies[method] = json{{"ok", true}, {"requestId", 9}}.dump();
        const auto proposal = client.requestTransfer({route, account, other, "1", std::string(64, 'e')});
        check(std::holds_alternative<sdk::TransferProposal>(proposal) &&
              recorder.method == method,
              "transfer route reaches its Field method");
    }

    // The SDK reaches every provider method Field declares, and nothing else:
    // anything else would have failed to compile above.
    for (const auto method : field_interface_mirror::providerMethods)
        check(recorder.dispatched.contains(std::string(method)),
              "SDK covers every provider method Field declares");
    check(recorder.dispatched.size() ==
              field_interface_mirror::providerMethods.size(),
          "SDK dispatches only Field's provider methods");

    std::cout << "PASS: " << passed << '/' << passed << " assertions\n";
    return 0;
}

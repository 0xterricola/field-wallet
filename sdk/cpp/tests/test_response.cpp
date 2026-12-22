#include <field/provider/response.hpp>

#include <cstdlib>
#include <iostream>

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

template<typename T>
static bool hasError(const Result<T>& result, ErrorKind kind)
{
    const auto* error = std::get_if<Error>(&result);
    return error && error->kind == kind;
}

int main()
{
    const auto capability = Capability::AccountIdentityRead;

    // Field's provider_request_capability reply: no request ID, no status.
    check(std::holds_alternative<CapabilityAcknowledgement>(
        decodeCapabilityAcknowledgement(
            R"({"ok":true,"capability":"account.identity.read"})",
            capability)), "capability acknowledgement in Field's shape");

    check(hasError(decodeCapabilityAcknowledgement(
        R"({"ok":true,"requestId":"1234567890abcdef1234567890abcdef","status":"pending","capabilities":["account.identity.read"],"capability":"account.identity.read"})",
        capability), ErrorKind::UnknownOutcome),
        "connection-shaped reply is not a capability acknowledgement");

    check(hasError(decodeCapabilityAcknowledgement(
        R"({"ok":true})", capability), ErrorKind::UnknownOutcome),
        "acknowledgement without its capability rejected");

    for (const char* code : {"invalid_capability", "request_failed",
                             "connection_required", "caller_not_eligible"})
        check(hasError(decodeCapabilityAcknowledgement(
            nlohmann::json{{"ok", false}, {"code", code}}.dump(),
            Capability::PublicProgramPropose), ErrorKind::WalletRefusal),
            code);

    check(hasError(decodeCapabilityAcknowledgement(
        R"({"ok":false,"code":"unexpected"})", capability),
        ErrorKind::UnknownOutcome), "unrecognized refusal stays unknown");

    check(hasError(decodeCapabilityAcknowledgement(
        R"({"ok":true,"capability":"transaction.propose"})",
        capability), ErrorKind::UnknownOutcome),
        "mismatched capability rejected");

    check(hasError(decodeAccounts(
        R"({"ok":true,"ok":false,"accounts":[]})"),
        ErrorKind::InvalidResponse), "duplicate key rejected");

    check(hasError(decodeAccounts(
        R"({"ok":true,"accounts":[{"accountId":"a","accountId":"b"}]})"),
        ErrorKind::InvalidResponse), "nested duplicate rejected");

    for (const auto invalid : {
        "", "null", "[]", "{}", "{",
        R"({"ok":"true","accounts":[]})",
        R"({"ok":true,"accounts":{}})",
        R"({"ok":false})",
        R"({"ok":true,"accounts":[{}]})",
        R"({"ok":true,"accounts":[]} trailing)"
    }) {
        check(hasError(decodeAccounts(invalid),
              ErrorKind::InvalidResponse), "malformed response refused");
    }

    const std::string id(64, 'a');
    const std::string account =
        "{\"accountId\":\"" + id +
        "\",\"accountKind\":\"public\"}";

    const auto accounts = decodeAccounts(
        "{\"ok\":true,\"accounts\":[" + account + "]}");

    const auto* list = std::get_if<std::vector<Account>>(&accounts);

    check(list && list->size() == 1 &&
          list->front().accountId == id,
          "valid account decoded");

    check(hasError(decodeAccounts(
        "{\"ok\":true,\"accounts\":[" +
        account + "," + account + "]}"),
        ErrorKind::InvalidResponse), "duplicate account rejected");

    const auto empty = decodeAccounts(
        R"({"ok":true,"accounts":[]})");

    check(std::holds_alternative<std::vector<Account>>(empty) &&
          std::get<std::vector<Account>>(empty).empty(),
          "empty authorized inventory accepted");

    const auto denied = decodeAccounts(
        R"({"ok":false,"code":"permission_denied"})");

    check(hasError(denied, ErrorKind::WalletRefusal),
          "explicit wallet refusal");

    const auto secret = decodeAccounts(
        R"({"ok":false,"code":"unfiltered_diagnostic"})");

    check(hasError(secret, ErrorKind::WalletRefusal) &&
          std::get<Error>(secret).code == "wallet_refused",
          "unknown diagnostic suppressed");

    for (const auto valid : {
        R"({"ok":true,"requestId":18446744073709551615})",
        R"({"ok":true,"requestId":"18446744073709551615"})"
    }) {
        const auto result = decodeTransferProposal(valid);
        const auto* proposal = std::get_if<TransferProposal>(&result);

        check(proposal &&
              proposal->requestId == "18446744073709551615",
              "lossless full-width proposal ID");
    }

    for (const auto invalid : {
        "",
        R"({"ok":true})",
        R"({"ok":true,"requestId":0})",
        R"({"ok":true,"requestId":-1})",
        R"({"ok":true,"requestId":1.0})",
        R"({"ok":true,"requestId":18446744073709551616})",
        R"({"ok":true,"requestId":"01"})",
        R"({"ok":false})"
    }) {
        check(hasError(decodeTransferProposal(invalid),
              ErrorKind::UnknownOutcome),
              "ambiguous proposal never reported as not created");
    }

    const auto included = decodeTransactionOutcome(
        R"({"ok":true,"requestId":7,"status":"included"})", "7");

    check(std::holds_alternative<TransactionOutcome>(included) &&
          std::get<TransactionOutcome>(included).status ==
              TransactionStatus::Included,
          "inclusion preserved");

    const auto submitted = decodeTransactionOutcome(
        R"({"ok":true,"requestId":7,"status":"submitted"})", "7");
    check(std::holds_alternative<TransactionOutcome>(submitted) &&
          std::get<TransactionOutcome>(submitted).status == TransactionStatus::Submitted,
          "submission is distinct from inclusion or execution success");

    const auto legacy = decodeTransactionOutcome(
        R"({"ok":true,"requestId":7,"status":"succeeded"})", "7");

    check(std::holds_alternative<TransactionOutcome>(legacy) &&
          std::get<TransactionOutcome>(legacy).status ==
              TransactionStatus::Indeterminate,
          "legacy success never overclaims execution");

    const auto busy = decodeTransactionOutcome(
        R"({"ok":false,"code":"operation_in_progress"})", "7");
    check(hasError(busy, ErrorKind::WalletRefusal),
          "publication-gate status refusal is not a terminal outcome");

    check(hasError(decodeTransactionOutcome(
        R"({"ok":true,"requestId":8,"status":"pending"})", "7"),
        ErrorKind::InvalidResponse), "request ID mismatch rejected");

    check(hasError(decodeTransactionOutcome(
        R"({"ok":true,"requestId":7,"status":"mystery"})", "7"),
        ErrorKind::InvalidResponse), "unrecognised status rejected");

    // An adopted app transfer reports the wallet Send's outcome: review,
    // submitted (hash known), included and unknown are kept apart.
    const std::pair<const char*, TransactionStatus> adopted[] = {
        {"in_wallet_review", TransactionStatus::InWalletReview},
        {"submitting", TransactionStatus::Executing},
        {"submitted", TransactionStatus::Submitted},
        {"included", TransactionStatus::Included},
        {"failed", TransactionStatus::ExecutionFailed},
        {"unknown", TransactionStatus::Indeterminate}};
    for (const auto& [name, expected] : adopted) {
        const auto decoded = decodeTransactionOutcome(
            std::string(R"({"ok":true,"requestId":7,"adopted":true,"status":")") + name + "\"}", "7");
        check(std::holds_alternative<TransactionOutcome>(decoded) &&
              std::get<TransactionOutcome>(decoded).status == expected, name);
    }
    const auto hashed = decodeTransactionOutcome(
        std::string(R"({"ok":true,"requestId":7,"status":"submitted","txHash":")") +
        std::string(64, 'f') + "\"}", "7");
    check(std::holds_alternative<TransactionOutcome>(hashed) &&
          std::get<TransactionOutcome>(hashed).txHash == std::string(64, 'f'),
          "canonical tx hash preserved");
    check(hasError(decodeTransactionOutcome(
        R"({"ok":true,"requestId":7,"status":"submitted","txHash":"ABC"})", "7"),
        ErrorKind::InvalidResponse), "noncanonical tx hash rejected");

    check(hasError(decodeAccounts(std::string(262145, ' ')),
          ErrorKind::InvalidResponse), "oversized response rejected");

    const auto recovered = decodePendingProgramCall(R"({"ok":true,"requestId":21})");
    check(std::holds_alternative<std::optional<std::string>>(recovered) &&
          std::get<std::optional<std::string>>(recovered) == "21",
          "pending program call ID decoded exactly");
    const auto emptyPending = decodePendingProgramCall(R"({"ok":true,"requestId":null})");
    check(std::holds_alternative<std::optional<std::string>>(emptyPending) &&
          !std::get<std::optional<std::string>>(emptyPending),
          "no pending program call remains distinct");
    for (const auto* invalid : {
             R"({"ok":true,"requestId":0})",
             R"({"ok":true,"requestId":"01"})",
             R"({"ok":true,"requestId":21,"status":"pending"})",
             R"({"ok":true,"requestId":21,"requestId":22})"})
        check(hasError(decodePendingProgramCall(invalid), ErrorKind::InvalidResponse),
              "malformed pending request ID refused");

    std::cout << "PASS: " << passed << '/'
              << passed << " assertions\n";
}

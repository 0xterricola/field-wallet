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

    check(std::holds_alternative<CapabilityAcknowledgement>(
        decodeCapabilityAcknowledgement(
            R"({"ok":true,"requestId":"1234567890abcdef1234567890abcdef","status":"pending","capabilities":["account.identity.read"],"capability":"account.identity.read"})",
            capability)), "capability acknowledgement");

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
        R"({"ok":true,"requestId":7,"status":"unknown"})", "7"),
        ErrorKind::InvalidResponse), "unknown status rejected");

    check(hasError(decodeAccounts(std::string(262145, ' ')),
          ErrorKind::InvalidResponse), "oversized response rejected");

    const PublicActorQuery query{std::string(64, 'a'), std::string(64, 'b'),
        std::string(64, '0'), std::string(64, 'c')};
    auto actor = nlohmann::json{{"ok", true}, {"connectionAccountId", query.connectionAccountId},
        {"accountId", query.accountId}, {"programId", query.programId}, {"zoneId", query.zoneId},
        {"found", true}, {"dataHex", ""}};

    {
        const ProgramSourceQuery q{
            query.connectionAccountId,
            query.programId,
            query.zoneId
        };

        using S = ProgramArtifactStatus;

        const std::pair<const char*, S> statuses[] = {
            {"artifact_match_immutable", S::MatchImmutable},
            {"artifact_match_mutable", S::MatchMutable},
            {"not_registered", S::NotRegistered},
            {"evidence_unavailable", S::EvidenceUnavailable},
            {"context_unavailable", S::ContextUnavailable},
            {"context_mismatch", S::ContextMismatch},
            {"artifact_mismatch", S::ArtifactMismatch}
        };

        nlohmann::json response{
            {"ok", true},
            {"connectionAccountId", q.connectionAccountId},
            {"programId", q.programId},
            {"zoneId", q.zoneId},
            {"artifactStatus", "artifact_match_immutable"},
            {"executionAuthorized", false}
        };

        const auto baseline = response;

        for (const auto& [name, expected] : statuses) {
            response["artifactStatus"] = name;

            auto result = decodeProgramSourceVerification(
                response.dump(), q);

            const auto* verified =
                std::get_if<ProgramSourceVerification>(&result);

            check(verified &&
                  verified->artifactStatus == expected &&
                  !verified->executionAuthorized,
                  name);
        }

        auto rejected = [&](const nlohmann::json& bad) {
            return hasError(
                decodeProgramSourceVerification(bad.dump(), q),
                ErrorKind::InvalidResponse);
        };

        for (const char* key : {
            "connectionAccountId", "programId", "zoneId"
        }) {
            response = baseline;
            response[key] = "wrong";
            check(rejected(response), key);
        }

        response = baseline;
        response["executionAuthorized"] = true;

        check(rejected(response),
              "verification cannot authorize execution");

        response["executionAuthorized"] = "false";

        check(rejected(response),
              "nonboolean authorization rejected");

        response = baseline;
        response.erase("executionAuthorized");

        check(rejected(response),
              "missing authorization field rejected");

        response = baseline;
        response["artifactStatus"] = "verified_and_safe";

        check(rejected(response),
              "unknown verification status rejected");

        response["artifactStatus"] = 1;

        check(rejected(response),
              "nonstring verification status rejected");

        response = baseline;
        response["sourceVerified"] = true;

        check(rejected(response),
              "unexpected verification claim rejected");

        auto invalid = q;
        invalid.zoneId = "wrong";

        check(hasError(
              decodeProgramSourceVerification(
                  baseline.dump(), invalid),
              ErrorKind::InvalidInput),
              "invalid verification query rejected");
    }

    const auto present = decodePublicActorState(actor.dump(), query);
    check(std::holds_alternative<PublicActorState>(present) &&
        std::get<PublicActorState>(present).dataHex == "", "present empty actor bytes");
    for (const auto* key : {"connectionAccountId", "accountId", "programId", "zoneId"}) {
        auto wrong = actor;
        wrong[key] = std::string(64, 'd');
        check(hasError(decodePublicActorState(wrong.dump(), query), ErrorKind::InvalidResponse),
            "actor response correlation mismatch refused");
    }
    for (const auto& bytes : {std::string("0"), std::string("AA"), std::string("zz"), std::string(131074, 'a')}) {
        auto wrong = actor;
        wrong["dataHex"] = bytes;
        check(hasError(decodePublicActorState(wrong.dump(), query), ErrorKind::InvalidResponse),
            "invalid actor data refused");
    }
    actor["found"] = false;
    check(hasError(decodePublicActorState(actor.dump(), query), ErrorKind::InvalidResponse),
        "missing actor cannot include data");
    actor.erase("dataHex");
    const auto missing = decodePublicActorState(actor.dump(), query);
    check(std::holds_alternative<PublicActorState>(missing) &&
        !std::get<PublicActorState>(missing).dataHex, "absent actor distinct from empty bytes");
    check(hasError(decodePublicActorState(R"({"ok":false,"code":"public_state_unavailable"})", query),
        ErrorKind::WalletRefusal), "account query failure distinct from absent actor");

    const auto recovered = decodePendingTestimonial(R"({"ok":true,"requestId":21})");
    check(std::holds_alternative<std::optional<std::string>>(recovered) &&
          std::get<std::optional<std::string>>(recovered) == "21",
          "pending Testimonial ID decoded exactly");
    const auto emptyPending = decodePendingTestimonial(R"({"ok":true,"requestId":null})");
    check(std::holds_alternative<std::optional<std::string>>(emptyPending) &&
          !std::get<std::optional<std::string>>(emptyPending),
          "no pending Testimonial remains distinct");
    for (const auto* invalid : {
             R"({"ok":true,"requestId":0})",
             R"({"ok":true,"requestId":"01"})",
             R"({"ok":true,"requestId":21,"status":"pending"})",
             R"({"ok":true,"requestId":21,"requestId":22})"})
        check(hasError(decodePendingTestimonial(invalid), ErrorKind::InvalidResponse),
              "malformed pending request ID refused");

    std::cout << "PASS: " << passed << '/'
              << passed << " assertions\n";
}

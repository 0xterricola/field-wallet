#include <logos_test.h>

// LP-0021 readiness on official Core 0.8.1 (mock evidence): the
// private-payment inbox against the exact PR #101 contract (unavailable on
// stock Core), the reviewed receipt state machine, the disabled generic
// program execution gate, the token transfer effect preview, and the
// Testimonial submission identifier's derivation.

#include "generic_execution_gate.h"
#include "private_inbox.h"
#include "testimonial_effect.h"
#include "token_effect_preview.h"

#include <QCryptographicHash>
#include <QByteArray>

#include <string>

using namespace field;

namespace {

const std::string kModuleSource =
#include "fw_module_source.inc"
    ;

const std::string kMine(64, 'a');
const std::string kOther(64, 'b');

std::string message(const std::string& position, const std::string& to = kMine,
                    const std::string& bytes = "0102")
{
    return nlohmann::json{{"position", position}, {"receiving_account", to},
        {"from_account", std::string(64, 'c')}, {"from_program", std::string(64, 'd')},
        {"to_program", std::string(64, 'e')}, {"message_hex", bytes}}.dump();
}

std::string listing(const std::string& messages, bool success = true)
{
    return "{\"success\":" + std::string(success ? "true" : "false") + ",\"messages\":[" +
           messages + "],\"error\":\"\",\"ffi_error\":null}";
}

} // namespace

LOGOS_TEST(inbox_parses_the_exact_pr101_contract_strictly)
{
    const auto parsed = parsePendingMessages(
        listing(message("0") + "," + message("18446744073709551615", kMine, "")), {kMine});
    LOGOS_ASSERT_TRUE(parsed.has_value());
    LOGOS_ASSERT_EQ(parsed->size(), std::size_t(2));
    LOGOS_ASSERT_EQ((*parsed)[1].position, std::uint64_t(18446744073709551615ULL));
    LOGOS_ASSERT_EQ((*parsed)[0].message_bytes, std::size_t(2));
    // Refused as a whole: failure envelope, malformed or non-canonical
    // positions, duplicates, another account's message, bad hex.
    for (const auto& bad : {listing(message("1"), false), listing(message("01")),
                            listing(message("-1")), listing(message("18446744073709551616")),
                            listing(message("1") + "," + message("1")),
                            listing(message("2", kOther)), listing(message("3", kMine, "0g")),
                            listing(message("3", std::string(63, 'a'))), std::string("[]")})
        LOGOS_ASSERT_FALSE(parsePendingMessages(bad, {kMine}).has_value());
}

LOGOS_TEST(inbox_is_unavailable_on_official_core_and_export_stays_closed)
{
    LOGOS_ASSERT_FALSE(kPrivateInboxAvailable);
    const auto status = privateInboxStatus();
    LOGOS_ASSERT_FALSE(status["available"].get<bool>());
    LOGOS_ASSERT_FALSE(status["receiveKeysExport"].get<bool>());
    LOGOS_ASSERT_EQ(status["blocker"].get<std::string>(), std::string(kPrivateInboxBlocker));
    // Field never calls the #101 methods on stock Core.
    LOGOS_ASSERT_TRUE(kModuleSource.find("lez_core.list_pending_messages(") == std::string::npos);
    LOGOS_ASSERT_TRUE(kModuleSource.find("lez_core.receive_pending_message(") == std::string::npos);
    LOGOS_ASSERT_TRUE(kModuleSource.find("out[\"privateInbox\"] = field::privateInboxStatus();") !=
                      std::string::npos);
}

LOGOS_TEST(receipt_state_machine_never_confirms_without_inclusion_or_resends)
{
    using S = ReceiptState;
    using E = ReceiptEvent;
    auto s = S::Pending;
    LOGOS_ASSERT_FALSE(nextReceiptState(s, E::Approve).has_value());   // review first
    s = *nextReceiptState(s, E::ReviewOk);
    s = *nextReceiptState(s, E::Approve);
    LOGOS_ASSERT_TRUE(s == S::Submitting);
    LOGOS_ASSERT_FALSE(nextReceiptState(s, E::Approve).has_value());   // one dispatch
    const auto submitted = *nextReceiptState(s, E::SubmitOk);
    LOGOS_ASSERT_FALSE(receiptStateConfirmsCredit(submitted));          // submission != receipt
    LOGOS_ASSERT_FALSE(nextReceiptState(submitted, E::Approve).has_value());
    LOGOS_ASSERT_TRUE(*nextReceiptState(submitted, E::ObservedIncluded) == S::Included);
    LOGOS_ASSERT_TRUE(receiptStateConfirmsCredit(S::Included));
    // Unknown outcome: only observation resolves it; never a resend.
    const auto unknown = *nextReceiptState(S::Submitting, E::SubmitUnknown);
    LOGOS_ASSERT_FALSE(nextReceiptState(unknown, E::Approve).has_value());
    LOGOS_ASSERT_FALSE(nextReceiptState(unknown, E::ReviewOk).has_value());
    // A duplicate receive (MessageNotFound) credits nothing and ends there.
    LOGOS_ASSERT_TRUE(*nextReceiptState(S::Reviewed, E::MessageNotFound) == S::Gone);
    LOGOS_ASSERT_FALSE(nextReceiptState(S::Gone, E::Approve).has_value());
    // A provable refusal returns to Pending for a fresh review.
    LOGOS_ASSERT_TRUE(*nextReceiptState(S::Submitting, E::SubmitRefused) == S::Pending);
}

LOGOS_TEST(generic_program_execution_cannot_run_on_official_core)
{
    GenericPublicPlan plan;
    plan.account_ids = {kMine};
    plan.signing_requirements = {true};
    plan.payer_account_id = kMine;
    plan.message = {1, 2};
    plan.actor_program_ids = {std::string(64, 'f')};
    const std::set<std::string> verified{std::string(64, 'f')};
    LOGOS_ASSERT_FALSE(kGenericProgramExecutionCapability);
    LOGOS_ASSERT_EQ(std::string(genericExecutionRefusal(plan, verified, officialCore081Capabilities())),
                    std::string("generic_execution_capability_disabled"));
    // Even with the capability forced on, stock Core is refused (actor
    // authorization is not preserved).
    LOGOS_ASSERT_EQ(std::string(genericExecutionRefusal(plan, verified, officialCore081Capabilities(), true)),
                    std::string(kGenericExecutionBlocker));
    // The plan checks never relax actor verification.
    CoreExecutionCapabilities future{true};
    LOGOS_ASSERT_TRUE(genericExecutionRefusal(plan, verified, future, true) == nullptr);
    auto unverified = plan;
    unverified.actor_program_ids = {std::string(64, '9')};
    LOGOS_ASSERT_EQ(std::string(genericExecutionRefusal(unverified, verified, future, true)),
                    std::string("generic_plan_actor_unverified"));
    auto payer = plan;
    payer.signing_requirements = {false};
    LOGOS_ASSERT_EQ(std::string(genericExecutionRefusal(payer, verified, future, true)),
                    std::string("generic_plan_payer_not_signer"));
    // No module path executes a program call.
    LOGOS_ASSERT_TRUE(kModuleSource.find("genericExecutionRefusal(") == std::string::npos ||
                      kModuleSource.find("kGenericProgramExecutionCapability &&") != std::string::npos);
    LOGOS_ASSERT_TRUE(kModuleSource.find("send_generic") == std::string::npos);
}

LOGOS_TEST(token_transfer_effect_preview_names_asset_amount_recipient_and_program)
{
    // 1000 raw units, little-endian u128.
    const auto p = tokenTransferEffectPreview("FIELD", std::string(64, '1'), std::string(64, '2'),
        std::string(64, '3'), "e8030000000000000000000000000000", std::string(64, '4'), true);
    LOGOS_ASSERT_EQ(p["amountRaw"].get<std::string>(), std::string("1000"));
    LOGOS_ASSERT_EQ(p["asset"]["name"].get<std::string>(), std::string("FIELD"));
    LOGOS_ASSERT_FALSE(p["writeAvailable"].get<bool>());
    const auto summary = p["summary"].get<std::string>();
    LOGOS_ASSERT_TRUE(summary.find("1000 raw units of FIELD") != std::string::npos);
    LOGOS_ASSERT_TRUE(summary.find("verified token program") != std::string::npos);
    LOGOS_ASSERT_TRUE(summary.find("cannot be sent") != std::string::npos);
    // Unsafe names are dropped, never shown; an unverified program is named so.
    const auto q = tokenTransferEffectPreview("FI\xe2\x80\xaeLD", std::string(64, '1'),
        std::string(64, '2'), std::string(64, '3'), "01000000000000000000000000000000",
        std::string(64, '4'), false);
    LOGOS_ASSERT_EQ(q["asset"]["name"].get<std::string>(), std::string());
    LOGOS_ASSERT_TRUE(q["summary"].get<std::string>().find("UNVERIFIED") != std::string::npos);
    LOGOS_ASSERT_TRUE(kModuleSource.find("{\"effectPreview\", field::tokenTransferEffectPreview(") !=
                      std::string::npos);
}

// LP-0021 asks that testimonials identify the submission. Every record
// carries SHA-256("LP-0021:github.com/0xterricola/field-wallet"); the
// deployed program is not changed.
LOGOS_TEST(testimonial_submission_identifier_is_the_documented_digest)
{
    const QByteArray digest = QCryptographicHash::hash(
        QByteArrayLiteral("LP-0021:github.com/0xterricola/field-wallet"), QCryptographicHash::Sha256);
    LOGOS_ASSERT_EQ(static_cast<std::size_t>(digest.size()), testimonial_effect_detail::submission_id.size());
    for (std::size_t i = 0; i < testimonial_effect_detail::submission_id.size(); ++i)
        LOGOS_ASSERT_EQ(static_cast<int>(static_cast<unsigned char>(digest[static_cast<int>(i)])),
                        static_cast<int>(testimonial_effect_detail::submission_id[i]));
}

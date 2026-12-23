#include <logos_test.h>

#include "program_call_review.h"
#include "program_review_adapters.h"
#include "execution_eligibility.h"
#include "transaction_request_store.h"

#include <string>

// The general review path names no application: any canonical program and
// any well-formed instruction within the bound can be reviewed, nothing else.
LOGOS_TEST(program_call_validation_is_app_neutral_and_bounded)
{
    const std::string program(64, '9');
    LOGOS_ASSERT_TRUE(field::programCallRefusal(program, "01") == nullptr);
    LOGOS_ASSERT_TRUE(field::programCallRefusal(program, std::string(2 * field::kProgramInstructionMaxBytes, 'f')) == nullptr);
    const auto code = [&](const std::string& p, const std::string& i) {
        const char* c = field::programCallRefusal(p, i);
        return std::string(c ? c : "");
    };
    LOGOS_ASSERT_EQ(code(std::string(64, '0'), "01"), std::string("program_id_invalid"));
    LOGOS_ASSERT_EQ(code(std::string(63, '9'), "01"), std::string("program_id_invalid"));
    LOGOS_ASSERT_EQ(code(std::string(64, 'A'), "01"), std::string("program_id_invalid"));
    LOGOS_ASSERT_EQ(code(program, ""), std::string("program_instruction_empty"));
    LOGOS_ASSERT_EQ(code(program, "1"), std::string("program_instruction_invalid"));
    LOGOS_ASSERT_EQ(code(program, "0G"), std::string("program_instruction_invalid"));
    LOGOS_ASSERT_EQ(code(program, "AB"), std::string("program_instruction_invalid"));
    LOGOS_ASSERT_EQ(code(program, std::string(2 * field::kProgramInstructionMaxBytes + 2, 'a')),
                    std::string("program_instruction_too_long"));
    LOGOS_ASSERT_FALSE(field::isProgramCallId(std::string(64, '0')));
    LOGOS_ASSERT_TRUE(field::isProgramCallId(program));
}

// Review only: no program call reaches execution, whatever the program.
LOGOS_TEST(program_call_review_is_never_an_execution_route)
{
    LOGOS_ASSERT_FALSE(field::supportedExecutionRoute(field::TransactionRequestKind::PublicProgramCallReview));
    field::TransactionRequest request;
    request.kind = field::TransactionRequestKind::PublicProgramCallReview;
    request.origin = field::TransactionOrigin::Wallet;
    request.signing_source = field::SigningSource::Software;
    LOGOS_ASSERT_TRUE(field::executionEligibilityError(request, field::TransactionOrigin::Wallet, false) != nullptr);
    request.origin = field::TransactionOrigin::Provider;
    LOGOS_ASSERT_TRUE(field::executionEligibilityError(request, field::TransactionOrigin::Wallet, false) != nullptr);
}

// The preview always carries the exact bytes. Without an adapter there is no
// decoding; an adapter is bound to one zone and program.
LOGOS_TEST(effect_preview_shows_exact_bytes_and_decodes_only_with_a_bound_adapter)
{
    const std::string zone(field::kTestimonialTestnetV1.zone);
    const auto raw = field::programEffectPreview(zone, std::string(64, '9'), "01aa02");
    LOGOS_ASSERT_EQ(raw["kind"].get<std::string>(), std::string("raw_instruction"));
    LOGOS_ASSERT_EQ(raw["instructionHex"].get<std::string>(), std::string("01aa02"));
    LOGOS_ASSERT_EQ(raw["instructionBytes"].get<std::size_t>(), std::size_t(3));
    LOGOS_ASSERT_TRUE(raw["adapter"].is_null() && raw["decoded"].is_null());
    LOGOS_ASSERT_EQ(raw["decodeStatus"].get<std::string>(), std::string("no_adapter"));
    LOGOS_ASSERT_EQ(std::string(field::programReviewAdapterName(zone, std::string(field::kTestimonialTestnetV1.program))),
                    std::string("testimonial_v1_reference"));
    LOGOS_ASSERT_TRUE(field::programReviewAdapterName(std::string(64, '6'),
                                                      std::string(field::kTestimonialTestnetV1.program)) == nullptr);
    const auto undecodable = field::programEffectPreview(zone, std::string(field::kTestimonialTestnetV1.program), "ff");
    LOGOS_ASSERT_EQ(undecodable["decodeStatus"].get<std::string>(), std::string("undecodable"));
    LOGOS_ASSERT_EQ(undecodable["instructionHex"].get<std::string>(), std::string("ff"));
}

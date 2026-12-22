// Source-tree conformance: the Testimonial reference app owns its encoder
// (examples/testimonial-demo/src/testimonial_encoding.hpp); Field ships an
// independent reference decoder as an evidence adapter
// (modules/field_wallet/src/program_review_adapters.h). The two must agree,
// and Field's review must still show the exact bytes. Not an SDK dependency.

#include "../examples/testimonial-demo/src/testimonial_encoding.hpp"

#include "builtin_program_artifacts.h"
#include "program_call_review.h"
#include "program_review_adapters.h"

#include <iostream>

namespace {
int failures = 0;
int passed = 0;
void check(bool condition, const char* label)
{
    if (condition) { ++passed; return; }
    ++failures;
    std::cout << "FAIL: " << label << '\n';
}
} // namespace

int main()
{
    namespace t = field::testimonial;
    check(t::kTestnetZoneId == field::kTestimonialTestnetV1.zone &&
              t::kProgramId == field::kTestimonialTestnetV1.program,
          "the app and Field's pin name the same deployed program");

    const std::string zone(t::kTestnetZoneId), program(t::kProgramId);
    for (const auto& [text, username] : {std::pair<std::string, std::string>{"Field works", ""},
                                         {"Field works", "terricola"},
                                         {"\xc3\xa9t\xc3\xa9 \xe2\x9c\x93", "t"},
                                         {std::string(512, 'x'), std::string(64, 'u')}}) {
        const auto hex = t::encodeInstruction(text, username, 1766400000000);
        check(hex && !field::programCallRefusal(program, *hex), "encoded instruction is reviewable");
        const auto preview = field::programEffectPreview(zone, program, *hex);
        check(preview["kind"] == "raw_instruction" && preview["instructionHex"] == *hex &&
                  preview["instructionBytes"] == hex->size() / 2,
              "the review always shows the exact bytes");
        check(preview["adapter"] == "testimonial_v1_reference" && preview["decodeStatus"] == "decoded" &&
                  preview["decoded"]["text"] == text &&
                  (username.empty() ? preview["decoded"]["username"].is_null()
                                    : preview["decoded"]["username"] == username) &&
                  preview["decoded"]["timestampMs"] == 1766400000000ull,
              "Field's reference adapter decodes what the app encoded");
    }

    // The same bytes for another program are not decoded: adapters are bound
    // to one (zone, program) pair.
    const auto hex = *t::encodeInstruction("Field works", "", 1766400000000);
    const auto other = field::programEffectPreview(zone, std::string(64, '7'), hex);
    check(other["adapter"].is_null() && other["decodeStatus"] == "no_adapter" &&
              other["decoded"].is_null() && other["instructionHex"] == hex,
          "no adapter for another program: raw bytes only");
    const auto otherZone = field::programEffectPreview(std::string(64, '6'), program, hex);
    check(otherZone["adapter"].is_null(), "no adapter for the same program in another zone");

    // Bytes the adapter cannot decode are shown as undecodable, never refused.
    const auto garbage = field::programEffectPreview(zone, program, "02ff");
    check(garbage["adapter"] == "testimonial_v1_reference" && garbage["decodeStatus"] == "undecodable" &&
              garbage["decoded"].is_null() && garbage["instructionHex"] == "02ff",
          "undecodable bytes for a known program are shown raw and marked");

    // The app refuses what the program would refuse.
    check(!t::encodeInstruction("", "", 1) && !t::encodeInstruction("x", "", 0) &&
              !t::encodeInstruction(std::string(513, 'x'), "", 1) &&
              !t::encodeInstruction("x", std::string(65, 'u'), 1) &&
              !t::encodeInstruction("\xe2\x80\xae" "x", "", 1) && !t::encodeInstruction("   ", "", 1),
          "the app's encoder refuses inputs the program refuses");

    std::cout << (failures ? "FAILED " : "PASSED ") << passed << " checks, " << failures
              << " failures\n";
    return failures ? 1 : 0;
}

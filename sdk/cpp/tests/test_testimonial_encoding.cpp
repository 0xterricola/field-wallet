// Source-tree conformance for the Testimonial app (examples/testimonial-demo):
// its V2 encoder writes exactly the registry codec's bytes, its attached IDL is
// the registered one, and Field's app-neutral registry-IDL review decodes what
// it proposes. Not an SDK dependency: Field Core names no program, and the SDK
// knows nothing about Testimonial.
//
// Vectors: lezreg 0.2.1 `idl encode --idl programs/testimonial-v2/idl.json
// --kind message --name publish` (the registry's own codec); the full,
// interactive cross-check against lezreg and the guest parser is
// programs/testimonial-v2/check-registry-codec.py.

#include "../examples/testimonial-demo/src/testimonial_encoding.hpp"
#include "../examples/testimonial-demo/src/testimonial_idl.hpp"

#include "program_call_review.h"
#include "program_idl_review.h"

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

// A fresh registry deployer entry naming the app's IDL bytes (as Field's
// lookup reports it for the registered V2 program).
field::ProgramRegistryLookup registered()
{
    field::ProgramRegistryLookup l;
    l.status = "fresh";
    l.entry = field::RegistryEntry{};
    l.entry->idl.sha256 = std::string(field::testimonial::kRegisteredIdlSha256);
    l.entry->idl.size = static_cast<std::uint32_t>(field::testimonial::kRegisteredIdlBytes);
    return l;
}
} // namespace

int main()
{
    namespace t = field::testimonial;
    const std::string idl(t::kRegisteredIdl);
    check(field::sha256Hex(idl) == t::kRegisteredIdlSha256 && idl.size() == 808,
          "the app's IDL copy is the registered 808-byte canonical IDL");
    check(t::kProgramId == "57543e368ce8040ed1f93a10ab6f66e852b8cf8529e252f83d96ffe1e257d0ec" &&
              t::kTestnetZoneId == "52a0e23142834d7fd34215a14622015982d3c0b2e5c0252a74addf9bb6671bcb",
          "the app names the deployed V2 program (6styXkgQ...) on the LEZ testnet zone");

    // Byte for byte the registry codec's encoding.
    const struct { std::uint64_t ts; const char* text; const char* user; const char* hex; } vectors[] = {
        {1798066655964, "I use Field Wallet", "tester",
         "02f0b52a488ca929b0f4af04f29ba87ba2eea4e4390a2d3d8852f20008dfd8c0fcdcd21fa5a2010000"
         "120000004920757365204669656c642057616c6c65740106000000746573746572"},
        {100, "Field Wallet", "",
         "02f0b52a488ca929b0f4af04f29ba87ba2eea4e4390a2d3d8852f20008dfd8c0fc6400000000000000"
         "0c0000004669656c642057616c6c657400"},
    };
    for (const auto& v : vectors) {
        const auto hex = t::encodeInstruction(v.text, v.user, v.ts);
        check(hex && *hex == v.hex, "app bytes equal the registry codec's bytes");
    }

    // Field's generic review decodes the app's bytes with the registered IDL.
    const std::string program(t::kProgramId);
    for (const auto& [text, username] : {std::pair<std::string, std::string>{"Field works", ""},
                                         {"Field works", "terricola"},
                                         {"\xc3\xa9t\xc3\xa9 \xe2\x9c\x93", "t"},
                                         {std::string(512, 'x'), std::string(64, 'u')}}) {
        const auto hex = t::encodeInstruction(text, username, 1766400000000);
        check(hex && !field::programCallRefusal(program, *hex), "encoded instruction is reviewable");
        const auto preview = field::programIdlPreview(registered(), idl, *hex);
        const auto& f = preview["decoded"]["fields"];
        check(preview["decodeStatus"] == "decoded" && preview["idlVerified"] == true &&
                  preview["instructionHex"] == *hex && preview["executionAuthorized"] == false &&
                  preview["decoded"]["message"] == "publish" && f.size() == 4 &&
                  f[0]["value"] == "f0b52a488ca929b0f4af04f29ba87ba2eea4e4390a2d3d8852f20008dfd8c0fc" &&
                  f[1]["value"] == "1766400000000" && f[2]["value"] == text &&
                  f[3]["value"] == (username.empty() ? std::string("none") : username),
              "Field's registry-IDL review decodes what the app encoded");
    }
    // Without the registered bytes, or against a stale entry, Field shows raw bytes only.
    const auto hex = *t::encodeInstruction("Field works", "", 1766400000000);
    auto stale = registered();
    stale.status = "stale";
    check(field::programIdlPreview(stale, idl, hex)["decoded"].is_null() &&
              field::programIdlPreview(registered(), std::nullopt, hex)["decodeStatus"] == "idl_not_attached" &&
              field::programIdlPreview(registered(), idl + " ", hex)["decodeStatus"] == "idl_size_mismatch",
          "no decoding without a fresh entry and the exact registered bytes");

    // The app refuses what the program would refuse (protocol.rs).
    check(!t::encodeInstruction("", "", 1) && !t::encodeInstruction("x", "", 0) &&
              !t::encodeInstruction(std::string(513, 'x'), "", 1) &&
              !t::encodeInstruction("x", std::string(65, 'u'), 1) &&
              !t::encodeInstruction("\xe2\x80\xae" "x", "", 1) && !t::encodeInstruction("   ", "", 1) &&
              !t::encodeInstruction("x", "", ~std::uint64_t{0}),
          "the app's encoder refuses inputs the program refuses");

    std::cout << (failures ? "FAILED " : "PASSED ") << passed << " checks, " << failures
              << " failures\n";
    return failures ? 1 : 0;
}

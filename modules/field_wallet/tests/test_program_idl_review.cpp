// Registry-verified IDL review (program_idl_review.h): app-neutral decoding of
// an app's exact instruction bytes, only with IDL bytes that hash to a fresh
// registry deployer entry. Offline. The instruction vectors were encoded by the
// registry's own lezreg 0.2.1 (`lezreg idl encode`); the IDL is the canonical
// (RFC 8785) Testimonial V2 IDL registered on the LEZ testnet.
#include <logos_test.h>

#include "program_idl_review.h"

#include <string>

namespace {

// The module's own source, embedded at configure time (see CMakeLists.txt).
const std::string kModuleSource =
#include "fw_module_source.inc"
    ;

std::string body(const std::string& name)
{
    const auto at = kModuleSource.find("\nstd::string FieldWalletModule::" + name + "(");
    if (at == std::string::npos) return {};
    const auto end = kModuleSource.find("\n}\n", at);
    return kModuleSource.substr(at, end - at);
}

// programs/testimonial-v2/idl.json, canonical: 808 bytes, sha256 5900a0d8...71eb,
// the IDL reference of the registered V2 deployer entry.
const std::string kV2Idl =
    R"({"description":"Field Testimonial v2. Standard Borsh-compatible message. Program requires an authorized root call, one immutable record per receiver; validates submission identifier, timestamp and text. IDL does not authorize execution.","messages":[{"fields":[{"name":"submission_id","type":{"array":["u8",32]}},{"name":"timestamp_ms","type":"u64"},{"name":"text","type":"string"},{"name":"username","type":{"option":"string"}}],"name":"publish","tag":2}],"name":"field_testimonial","state":{"defined":"TestimonialRecord"},"types":[{"name":"TestimonialRecord","type":{"fields":[{"name":"tag","type":"u8"},{"name":"submission_id","type":{"array":["u8",32]}},{"name":"timestamp_ms","type":"u64"},{"name":"text","type":"string"},{"name":"username","type":{"option":"string"}}],"kind":"struct"}}],"version":"2"})";
constexpr std::string_view kV2IdlSha = "5900a0d8d26da5fa0df757cbcef70489dc273fe8e70de3fed5236d2ab8d271eb";
constexpr std::string_view kSubmission = "f0b52a488ca929b0f4af04f29ba87ba2eea4e4390a2d3d8852f20008dfd8c0fc";
// publish{submission_id, timestamp_ms: 1798066655964, text: "I use Field Wallet", username: "tester"}
const std::string kPublish =
    "02f0b52a488ca929b0f4af04f29ba87ba2eea4e4390a2d3d8852f20008dfd8c0fcdcd21fa5a2010000"
    "120000004920757365204669656c642057616c6c65740106000000746573746572";
// publish{..., timestamp_ms: 100, text: "a\u202eb", username: null}
const std::string kPublishBidi =
    "02f0b52a488ca929b0f4af04f29ba87ba2eea4e4390a2d3d8852f20008dfd8c0fc64000000000000000500000061e280ae6200";

// A generic IDL with every supported type (no program behind it).
const std::string kGenericIdl =
    R"({"version":"2","name":"generic_fixture","messages":[{"name":"all_primitives","tag":7,"fields":[{"name":"a","type":"u8"},{"name":"b","type":"u16"},{"name":"c","type":"u32"},{"name":"d","type":"u64"},{"name":"e","type":"u128"},{"name":"f","type":"i8"},{"name":"g","type":"i16"},{"name":"h","type":"i32"},{"name":"i","type":"i64"},{"name":"j","type":"i128"},{"name":"k","type":"bool"},{"name":"l","type":"string"},{"name":"m","type":"account_id"}]},{"name":"containers","fields":[{"name":"o","type":{"option":"u32"}},{"name":"v","type":{"vec":"u16"}},{"name":"bytes","type":{"vec":"u8"}},{"name":"arr","type":{"array":["u16",3]}},{"name":"s","type":{"defined":"Pair"}},{"name":"e","type":{"defined":"Choice"}}]}],"types":[{"name":"Pair","kind":"struct","fields":[{"name":"x","type":"u8"},{"name":"y","type":{"option":"string"}}]},{"name":"Choice","kind":"enum","variants":[{"name":"Off"},{"name":"On","fields":[{"name":"level","type":"u8"}]}]}]})";
const std::string kAllPrimitivesAtBounds =
    "07ffffffffffffffffffffffffffffffffffffffffffffffffffffffffffffff8000800000008000000000000000"
    "800000000000000000000000000000008001020000006f6b0101010101010101010101010101010101010101010101"
    "010101010101010101";
const std::string kContainers = "0100020000000100020002000000beef01000200030007010200000079790109";

field::ProgramRegistryLookup freshFor(const std::string& idl, const char* status = "fresh")
{
    field::ProgramRegistryLookup l;
    l.status = status;
    l.entry = field::RegistryEntry{};
    l.entry->idl.sha256 = field::sha256Hex(idl);
    l.entry->idl.size = static_cast<std::uint32_t>(idl.size());
    return l;
}

std::string status(const nlohmann::json& p) { return p["decodeStatus"].get<std::string>(); }

const nlohmann::json& row(const nlohmann::json& p, std::size_t i) { return p["decoded"]["fields"][i]; }

// Every preview shows the exact bytes and never authorizes execution.
void assertSafe(const nlohmann::json& p, const std::string& hex)
{
    LOGOS_ASSERT_EQ(p["kind"].get<std::string>(), std::string("raw_instruction"));
    LOGOS_ASSERT_EQ(p["instructionHex"].get<std::string>(), hex);
    LOGOS_ASSERT_EQ(p["instructionBytes"].get<std::size_t>(), hex.size() / 2);
    LOGOS_ASSERT_TRUE(p["executionAuthorized"] == false);
    LOGOS_ASSERT_TRUE(p["adapter"].is_null());
    if (status(p) != "decoded") LOGOS_ASSERT_TRUE(p["decoded"].is_null());
}

} // namespace

LOGOS_TEST(registered_v2_idl_decodes_the_exact_publish_instruction)
{
    LOGOS_ASSERT_EQ(kV2Idl.size(), 808u);
    LOGOS_ASSERT_EQ(field::sha256Hex(kV2Idl), std::string(kV2IdlSha));
    const auto p = field::programIdlPreview(freshFor(kV2Idl), kV2Idl, kPublish);
    assertSafe(p, kPublish);
    LOGOS_ASSERT_EQ(status(p), std::string("decoded"));
    LOGOS_ASSERT_TRUE(p["idlVerified"] == true);
    LOGOS_ASSERT_EQ(p["idl"]["sha256"].get<std::string>(), std::string(kV2IdlSha));
    LOGOS_ASSERT_EQ(p["idl"]["format"].get<std::string>(), std::string("spel-v2"));
    LOGOS_ASSERT_EQ(p["decoded"]["message"].get<std::string>(), std::string("publish"));
    LOGOS_ASSERT_EQ(p["decoded"]["tag"].get<int>(), 2);
    LOGOS_ASSERT_EQ(p["decoded"]["fields"].size(), 4u);
    LOGOS_ASSERT_EQ(row(p, 0)["path"].get<std::string>(), std::string("submission_id"));
    LOGOS_ASSERT_EQ(row(p, 0)["type"].get<std::string>(), std::string("[u8; 32]"));
    LOGOS_ASSERT_EQ(row(p, 0)["value"].get<std::string>(), std::string(kSubmission));
    LOGOS_ASSERT_EQ(row(p, 1)["value"].get<std::string>(), std::string("1798066655964"));
    LOGOS_ASSERT_EQ(row(p, 2)["value"].get<std::string>(), std::string("I use Field Wallet"));
    LOGOS_ASSERT_EQ(row(p, 3)["type"].get<std::string>(), std::string("option<string>"));
    LOGOS_ASSERT_EQ(row(p, 3)["value"].get<std::string>(), std::string("tester"));
    LOGOS_ASSERT_TRUE(row(p, 2)["escaped"] == false);
}

LOGOS_TEST(invisible_and_reordering_characters_are_shown_escaped)
{
    const auto p = field::programIdlPreview(freshFor(kV2Idl), kV2Idl, kPublishBidi);
    LOGOS_ASSERT_EQ(status(p), std::string("decoded"));
    LOGOS_ASSERT_EQ(row(p, 2)["value"].get<std::string>(), std::string("a\\u{202e}b"));
    LOGOS_ASSERT_TRUE(row(p, 2)["escaped"] == true);
    LOGOS_ASSERT_EQ(row(p, 3)["value"].get<std::string>(), std::string("none"));
}

LOGOS_TEST(no_decoding_without_a_fresh_entry_and_the_registered_bytes)
{
    // Stale, unregistered or unavailable registry evidence: raw bytes only.
    for (const char* s : {"stale", "not_registered", "unavailable"}) {
        const auto p = field::programIdlPreview(freshFor(kV2Idl, s), kV2Idl, kPublish);
        assertSafe(p, kPublish);
        LOGOS_ASSERT_EQ(status(p), std::string("registry_not_fresh"));
        LOGOS_ASSERT_TRUE(p["idlVerified"] == false);
    }
    field::ProgramRegistryLookup no_entry;
    no_entry.status = "fresh";
    LOGOS_ASSERT_EQ(status(field::programIdlPreview(no_entry, kV2Idl, kPublish)),
                    std::string("registry_not_fresh"));
    // Fresh, but no IDL attached.
    auto p = field::programIdlPreview(freshFor(kV2Idl), std::nullopt, kPublish);
    assertSafe(p, kPublish);
    LOGOS_ASSERT_EQ(status(p), std::string("idl_not_attached"));
    // One changed byte, a truncated copy, a longer copy.
    auto tampered = kV2Idl;
    tampered[20] = 'X';
    p = field::programIdlPreview(freshFor(kV2Idl), tampered, kPublish);
    assertSafe(p, kPublish);
    LOGOS_ASSERT_EQ(status(p), std::string("idl_hash_mismatch"));
    LOGOS_ASSERT_TRUE(p["idlVerified"] == false);
    p = field::programIdlPreview(freshFor(kV2Idl), kV2Idl.substr(0, 807), kPublish);
    LOGOS_ASSERT_EQ(status(p), std::string("idl_size_mismatch"));
    p = field::programIdlPreview(freshFor(kV2Idl), kV2Idl + " ", kPublish);
    LOGOS_ASSERT_EQ(status(p), std::string("idl_size_mismatch"));
    // Another (valid) IDL in place of the registered one.
    p = field::programIdlPreview(freshFor(kV2Idl), kGenericIdl, kPublish);
    LOGOS_ASSERT_TRUE(status(p) == "idl_size_mismatch" || status(p) == "idl_hash_mismatch");
    // Oversized, by the on-chain size or the bytes.
    auto big = freshFor(kV2Idl);
    big.entry->idl.size = field::kProgramIdlMaxBytes + 1;
    LOGOS_ASSERT_EQ(status(field::programIdlPreview(big, kV2Idl, kPublish)), std::string("idl_too_large"));
    const std::string huge(field::kProgramIdlMaxBytes + 1, ' ');
    LOGOS_ASSERT_EQ(status(field::programIdlPreview(freshFor(huge), huge, kPublish)),
                    std::string("idl_too_large"));
    LOGOS_ASSERT_TRUE(field::registeredIdlRefusal(freshFor(kV2Idl).entry->idl, kV2Idl) == nullptr);
}

LOGOS_TEST(malformed_truncated_unknown_and_trailing_instructions_are_not_decoded)
{
    const auto fresh = freshFor(kV2Idl);
    for (std::size_t n = 2; n < kPublish.size(); n += 2) {
        const auto cut = kPublish.substr(0, n);
        const auto p = field::programIdlPreview(fresh, kV2Idl, cut);
        assertSafe(p, cut);
        LOGOS_ASSERT_EQ(status(p), std::string("instruction_malformed"));
        LOGOS_ASSERT_TRUE(p["idlVerified"] == true); // the IDL itself is the registered one
    }
    auto p = field::programIdlPreview(fresh, kV2Idl, kPublish + "00");
    LOGOS_ASSERT_EQ(status(p), std::string("instruction_malformed"));
    p = field::programIdlPreview(fresh, kV2Idl, "01" + kPublish.substr(2));
    LOGOS_ASSERT_EQ(status(p), std::string("instruction_unknown_message"));
    auto badOption = kPublish;
    badOption[kPublish.find("0106000000") + 1] = '2';   // option tag 2
    LOGOS_ASSERT_EQ(status(field::programIdlPreview(fresh, kV2Idl, badOption)),
                    std::string("instruction_malformed"));
    auto badUtf8 = kPublish;
    badUtf8.replace(kPublish.find("49207573"), 2, "ff");  // 0xff in the text
    LOGOS_ASSERT_EQ(status(field::programIdlPreview(fresh, kV2Idl, badUtf8)),
                    std::string("instruction_malformed"));
    // A string length far past the data.
    auto longLen = kPublish;
    longLen.replace(kPublish.find("12000000"), 8, "ffffffff");
    LOGOS_ASSERT_EQ(status(field::programIdlPreview(fresh, kV2Idl, longLen)),
                    std::string("instruction_malformed"));
}

LOGOS_TEST(generic_idl_types_decode_like_the_registry_codec)
{
    const auto fresh = freshFor(kGenericIdl);
    auto p = field::programIdlPreview(fresh, kGenericIdl, kAllPrimitivesAtBounds);
    LOGOS_ASSERT_EQ(status(p), std::string("decoded"));
    LOGOS_ASSERT_EQ(p["decoded"]["message"].get<std::string>(), std::string("all_primitives"));
    const char* expected[] = {"255", "65535", "4294967295", "18446744073709551615",
        "340282366920938463463374607431768211455", "-128", "-32768", "-2147483648",
        "-9223372036854775808", "-170141183460469231731687303715884105728", "true", "ok",
        "4vJ9JU1bJJE96FWSJKvHsmmFADCg4gpZQff4P3bkLKi"};
    LOGOS_ASSERT_EQ(p["decoded"]["fields"].size(), 13u);
    for (std::size_t i = 0; i < 13; ++i)
        LOGOS_ASSERT_EQ(row(p, i)["value"].get<std::string>(), std::string(expected[i]));
    LOGOS_ASSERT_EQ(row(p, 12)["type"].get<std::string>(), std::string("account_id"));

    p = field::programIdlPreview(fresh, kGenericIdl, kContainers);
    LOGOS_ASSERT_EQ(status(p), std::string("decoded"));
    std::vector<std::pair<std::string, std::string>> rows;
    for (const auto& r : p["decoded"]["fields"])
        rows.emplace_back(r["path"].get<std::string>(), r["value"].get<std::string>());
    const std::vector<std::pair<std::string, std::string>> want{
        {"o", "none"}, {"v[0]", "1"}, {"v[1]", "2"}, {"bytes", "beef"}, {"arr[0]", "1"},
        {"arr[1]", "2"}, {"arr[2]", "3"}, {"s.x", "7"}, {"s.y", "yy"}, {"e", "On"},
        {"e.On.level", "9"}};
    LOGOS_ASSERT_TRUE(rows == want);
    // A bool byte other than 0 or 1 is refused (Borsh), and an enum index past the variants.
    auto badBool = kAllPrimitivesAtBounds;
    badBool.replace(badBool.find("01020000006f6b"), 2, "02");
    LOGOS_ASSERT_EQ(status(field::programIdlPreview(fresh, kGenericIdl, badBool)),
                    std::string("instruction_malformed"));
    auto badVariant = kContainers.substr(0, kContainers.size() - 4) + "0509";
    LOGOS_ASSERT_EQ(status(field::programIdlPreview(fresh, kGenericIdl, badVariant)),
                    std::string("instruction_malformed"));
}

LOGOS_TEST(hostile_or_unsupported_idls_fail_safely)
{
    const auto check = [](const std::string& idl, const std::string& hex, const char* want) {
        const auto p = field::programIdlPreview(freshFor(idl), idl, hex);
        assertSafe(p, hex);
        LOGOS_ASSERT_EQ(status(p), std::string(want));
    };
    check("not json", "00", "idl_malformed");
    check("[1,2,3]", "00", "idl_malformed");
    check(R"({"version":"3","messages":[]})", "00", "idl_format_unsupported");
    check(R"({"something":"else"})", "00", "idl_format_unsupported");
    check(R"({"version":"2","messages":[{"name":"m","tag":300}]})", "00", "idl_malformed");
    check(R"({"version":"2","messages":[{"name":"m","tag":0,"fields":[{"name":"x","type":"f64"}]}]})",
          "000000000000000000", "idl_type_unsupported");
    check(R"({"version":"2","messages":[{"name":"m","tag":0,"fields":[{"name":"x","type":{"defined":"Nope"}}]}]})",
          "00", "idl_malformed");
    // A type that contains itself, and JSON nested past the limit.
    check(R"({"version":"2","messages":[{"name":"m","tag":0,"fields":[{"name":"x","type":{"defined":"Loop"}}]}],"types":[{"name":"Loop","kind":"struct","fields":[{"name":"again","type":{"defined":"Loop"}}]}]})",
          "000102", "idl_malformed");
    std::string deep = R"({"version":"2","messages":[]})";
    deep.insert(deep.size() - 1, R"(,"x":)" + std::string(70, '[') + std::string(70, ']'));
    check(deep, "00", "idl_malformed");
    // Items that consume no bytes, and more rows than the review shows.
    check(R"({"version":"2","messages":[{"name":"m","tag":0,"fields":[{"name":"x","type":{"vec":{"defined":"E"}}}]}],"types":[{"name":"E","kind":"struct","fields":[]}]})",
          "00ffffffff", "instruction_malformed");
    check(R"({"version":"2","messages":[{"name":"m","tag":0,"fields":[{"name":"x","type":{"vec":"u16"}}]}]})",
          "00" + std::string("81000000") + std::string(129 * 4, '0'), "instruction_too_complex");
    // A one-byte v1 discriminator decodes; an 8-byte one is refused.
    check(R"({"instructions":[{"name":"go","discriminator":[9],"args":[{"name":"n","type":"u8"}]}]})",
          "0905", "decoded");
    check(R"({"instructions":[{"name":"go","discriminator":[1,2,3,4,5,6,7,8],"args":[]}]})",
          "01", "idl_format_unsupported");
}

// The module wiring: an app attaches IDL bytes only for its own pending,
// still-authorized review; they are kept only when they hash to the fresh
// registry entry; the review decodes from the stored copy and never
// authorizes execution. Field Core names no program and ships no IDL.
LOGOS_TEST(module_attaches_only_registered_idls_and_reviews_without_execution)
{
    const auto attach = body("provider_attach_program_idl");
    LOGOS_ASSERT_FALSE(attach.empty());
    for (const char* needle : {
             "field::isDappCallerEligible(caller)", "field::isTrustedApprovalCaller(caller)",
             "request->caller_key != *key", "TransactionRequestStatus::Pending",
             "request->wallet_storage_path != scope", "request->program_zone_id != zone",
             "Capability::PublicProgramPropose", "programRegistryLookup(*request)",
             "\"registry_not_fresh\"", "field::registeredIdlRefusal(lookup.entry->idl, bytes)",
             "storeProgramIdl(lookup.entry->idl, bytes)", "kProgramIdlMaxBytes"})
        LOGOS_ASSERT_TRUE(attach.find(needle) != std::string::npos);
    // The registry lookup happens before anything is stored.
    LOGOS_ASSERT_TRUE(attach.find("programRegistryLookup(*request)") <
                      attach.find("storeProgramIdl("));

    const auto review = body("approval_verify_program_source");
    for (const char* needle : {"field::isTrustedApprovalCaller(logos::currentCaller())",
             "field::programIdlPreview(lookup, idl,", "storedProgramIdl(lookup.entry->idl)",
             "{\"executionAuthorized\", false}", "{\"publicationAvailable\", available}",
             "publicAdapterBlocker", "const bool available = blocker.empty()", "programApprovalContext(*request)",
             "account_or_grant_unavailable", "check_fee_required"})
        LOGOS_ASSERT_TRUE(review.find(needle) != std::string::npos);
    // The stored copy is re-hashed on every read.
    const auto stored = kModuleSource.substr(kModuleSource.find("FieldWalletModule::storedProgramIdl("), 1400);
    LOGOS_ASSERT_TRUE(stored.find("field::registeredIdlRefusal(ref, bytes)") != std::string::npos);
    LOGOS_ASSERT_TRUE(stored.find("symlink_status") != std::string::npos);

    // No program, IDL or decoder is special-cased in Field Core.
    for (const char* name : {"57543e368ce8040ed1f93a10ab6f66e852b8cf8529e252f83d96ffe1e257d0ec",
             "6styXkgQQfpLAMsdXUheLntaMGvmbMRSjVv7SmLB5d23", "5900a0d8d26da5fa0df757cbcef70489",
             "field_testimonial", "testimonial"})
        LOGOS_ASSERT_TRUE(kModuleSource.find(name) == std::string::npos);
}

#include "reference_token_idl.h"
LOGOS_TEST(reference_token_registry_decodes_both_reviewed_calls)
{
    const std::string idl=field::token_review::kReferenceIdl;
    const auto lookup=freshFor(idl);
    const auto actor=std::string(64,'d');
    for (const auto& bytes : {"01"+actor,"02"+actor+"01"+std::string(30,'0')}) {
        const auto preview=field::programIdlPreview(lookup,idl,bytes);
        assertSafe(preview,bytes);
        LOGOS_ASSERT_EQ(status(preview),std::string("decoded"));
    }
}

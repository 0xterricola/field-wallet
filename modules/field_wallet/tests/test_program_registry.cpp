// Program registry (LEZ Program Registry schema 1, lez-program-registry 094d1f2): the bounded
// decoder and the read-only lookup. Offline: every chain answer here is a fixture.
#include <logos_test.h>

#include "program_registry_evidence.h"

#include <map>
#include <string>
#include <vector>

namespace {

// max_bounds, minimal and the upstream vector: generated with the registry's own lezreg-types
// at 094d1f2 (borsh::to_vec, then validate::entry_fields and a decode round trip).
// max_bounds_nested_options: 2400 bytes
constexpr std::string_view kFixtureMaxBounds =
    "010003111111111111111111111111111111111111111111111111111111111111111112121212121212121212121212"
    "121212121212121212121212121212121212121313131313131313131313131313131313131313131313131313131313"
    "131313200000006161616161616161616161616161616161616161616161616161616161616161200000007676767676"
    "76767676767676767676767676767676767676767676767676767640000000c3a9c3a9c3a9c3a9c3a9c3a9c3a9c3a9c3"
    "a9c3a9c3a9c3a9c3a9c3a9c3a9c3a9c3a9c3a9c3a9c3a9c3a9c3a9c3a9c3a9c3a9c3a9c3a9c3a9c3a9c3a9c3a9c3a900"
    "020000646464646464646464646464646464646464646464646464646464646464646464646464646464646464646464"
    "646464646464646464646464646464646464646464646464646464646464646464646464646464646464646464646464"
    "646464646464646464646464646464646464646464646464646464646464646464646464646464646464646464646464"
    "646464646464646464646464646464646464646464646464646464646464646464646464646464646464646464646464"
    "646464646464646464646464646464646464646464646464646464646464646464646464646464646464646464646464"
    "646464646464646464646464646464646464646464646464646464646464646464646464646464646464646464646464"
    "646464646464646464646464646464646464646464646464646464646464646464646464646464646464646464646464"
    "646464646464646464646464646464646464646464646464646464646464646464646464646464646464646464646464"
    "646464646464646464646464646464646464646464646464646464646464646464646464646464646464646464646464"
    "646464646464646464646464646464646464646464646464646464646464646464646464646464646464646464646464"
    "646464646464646464646464646464646464646464646464646464646464646464646408000000180000007474747474"
    "747474747474747474747474747474747474741800000074747474747474747474747474747474747474747474747418"
    "000000747474747474747474747474747474747474747474747474180000007474747474747474747474747474747474"
    "747474747474741800000074747474747474747474747474747474747474747474747418000000747474747474747474"
    "747474747474747474747474747474180000007474747474747474747474747474747474747474747474741800000074"
    "747474747474747474747474747474747474747474747440000000070707070707070707070707070707070707070707"
    "070707070707070707070707070707070707070707070707070707070707070707070707070707070707070707070707"
    "070707070707070707070707070707070707070707070707070707ffffffff0130000000080808080808080808080808"
    "080808080808080808080808080808080808080808080808080808080808080808080808a000000068747470733a2f2f"
    "727272727272727272727272727272727272727272727272727272727272727272727272727272727272727272727272"
    "727272727272727272727272727272727272727272727272727272727272727272727272727272727272727272727272"
    "727272727272727272727272727272727272727272727272727272727272727272727272727272727272727272727272"
    "727272727272727220000000090909090909090909090909090909090909090909090909090909090909090960000000"
    "787878787878787878787878787878787878787878787878787878787878787878787878787878787878787878787878"
    "787878787878787878787878787878787878787878787878787878787878787878787878787878787878787878787878"
    "01400000000a0a0a0a0a0a0a0a0a0a0a0a0a0a0a0a0a0a0a0a0a0a0a0a0a0a0a0a0a0a0a0a0a0a0a0a0a0a0a0a0a0a0a"
    "0a0a0a0a0a0a0a0a0a0a0a0a0a0a0a0a0a0a0a0a0a0a0a0a0a0a0a0a0a0a0a0a0a0a0a0a0a0a0a0a0a0a0a0a0a0a0a0a"
    "0a0a0a0a0a0700000001300000000b0b0b0b0b0b0b0b0b0b0b0b0b0b0b0b0b0b0b0b0b0b0b0b0b0b0b0b0b0b0b0b0b0b"
    "0b0b0b0b0b0b0b0b0b0b0b0b0b0b01010c0c0c0c0c0c0c0c0c0c0c0c0c0c0c0c0c0c0c0c0c0c0c0c0c0c0c0c0c0c0c0c"
    "300000006969696969696969696969696969696969696969696969696969696969696969696969696969696969696969"
    "696969691000000062626262626262626262626262626262100000006868686868686868686868686868686860000000"
    "6d6d6d6d6d6d6d6d6d6d6d6d6d6d6d6d6d6d6d6d6d6d6d6d6d6d6d6d6d6d6d6d6d6d6d6d6d6d6d6d6d6d6d6d6d6d6d6d"
    "6d6d6d6d6d6d6d6d6d6d6d6d6d6d6d6d6d6d6d6d6d6d6d6d6d6d6d6d6d6d6d6d6d6d6d6d6d6d6d6d6d6d6d6d6d6d6d6d"
    "300000006e6e6e6e6e6e6e6e6e6e6e6e6e6e6e6e6e6e6e6e6e6e6e6e6e6e6e6e6e6e6e6e6e6e6e6e6e6e6e6e6e6e6e6e"
    "6e6e6e6e0400000020000000666666666666666666666666666666666666666666666666666666666666666620000000"
    "666666666666666666666666666666666666666666666666666666666666666620000000666666666666666666666666"
    "666666666666666666666666666666666666666620000000666666666666666666666666666666666666666666666666"
    "66666666666666660d0d0d0d0d0d0d0d0d0d0d0d0d0d0d0d0d0d0d0d0d0d0d0d0d0d0d0d0d0d0d0d0400000001000000"
    "4b3f00000076767676767676767676767676767676767676767676767676767676767676767676767676767676767676"
    "7676767676767676767676767676767676767676010000004b3f00000076767676767676767676767676767676767676"
    "767676767676767676767676767676767676767676767676767676767676767676767676767676767676767601000000"
    "4b3f00000076767676767676767676767676767676767676767676767676767676767676767676767676767676767676"
    "7676767676767676767676767676767676767676010000004b3f00000076767676767676767676767676767676767676"
    "76767676767676767676767676767676767676767676767676767676767676767676767676767676767676760e0e0e0e"
    "0e0e0e0e0e0e0e0e0e0e0e0e0e0e0e0e0e0e0e0e0e0e0e0e0e0e0e0effffffffffffffffffffffffffffffffffffffff";
// minimal_archive_only: 508 bytes
constexpr std::string_view kFixtureMinimal =
    "010000212121212121212121212121212121212121212121212121212121212121212122222222222222222222222222"
    "222222222222222222222222222222222222222222222222222222222222222222222222222222222222222222222222"
    "222222010000003001000000310000000000000000000000002400000001010101010101010101010101010101010101"
    "010101010101010101010101010101010101010101010101010101010101010101010101010101010101010101010101"
    "01d2040000000000000000000000010000002e0124000000020202020202020202020202020202020202020202020202"
    "0202020202020202020202020202020202020202020202020202020202020202020202020202020202020202d2040000"
    "0001017ae0a27f000000000000000000000000000000000000000000000000000000010900000072302e312e39372e30"
    "05000000332e302e3506000000312e39372e30340000006578616d706c65732f70726f6772616d5f6465706c6f796d65"
    "6e742f6d6574686f64732f67756573742f436172676f2e746f6d6c0100000078000000009433401bed159cb0b273156b"
    "0d0effdd8b33853a26c87c02439b4363ebfd498600000000000000000000000000000000000000000000000000000000"
    "00000000000000000100000000000000010000000000000001000000";
// third_party_kind: 521 bytes. lezreg 0.2.1 `idl encode --kind state --name Entry`
// (the registry's own lez_program_registry.v2.json): a third-party "example-mirror"
// entry naming the Testimonial V2 program.
constexpr std::string_view kFixtureThirdParty =
    "01010057543e368ce8040ed1f93a10ab6f66e852b8cf8529e252f83d96ffe1e257d0ec31313131313131313131313131"
    "313131313131313131313131313131313131313131313131313131313131313131313131313131313131313131313131"
    "3131310e0000006578616d706c652d6d6972726f72010000003100000000000000000000000024000000010101010101"
    "010101010101010101010101010101010101010101010101010101010101010101010101010101010101010101010101"
    "0101010101010101010101010101d2040000000000000000000000010000002e01240000000202020202020202020202"
    "020202020202020202020202020202020202020202020202020202020202020202020202020202020202020202020202"
    "020202020202020202d20400000001017ae0a27f00000000000000000000000000000000000000000000000000000001"
    "0900000072302e312e39372e3005000000332e302e3506000000312e39372e30340000006578616d706c65732f70726f"
    "6772616d5f6465706c6f796d656e742f6d6574686f64732f67756573742f436172676f2e746f6d6c0100000078000000"
    "009433401bed159cb0b273156b0d0effdd8b33853a26c87c02439b4363ebfd4986000000000000000000000000000000"
    "0000000000000000000000000000000000000000000100000000000000010000000000000001000000";
// v2_deployer_entry: 611 bytes. The Testimonial V2 deployer entry as registered on the
// LEZ testnet (program 6styXkgQ..., revision 1; see
// programs/testimonial-v2/deployments/lez-testnet/RECEIPT.json), encoded by lezreg 0.2.1
// `idl encode --kind state --name Entry`. Author and registrant are a neutral fixture
// account (32 x 0x11), not the deployer.
constexpr std::string_view kFixtureBaseline =
    "01000257543e368ce8040ed1f93a10ab6f66e852b8cf8529e252f83d96ffe1e257d0ec11111111111111111111111111"
    "111111111111111111111111111111111111111111111111111111111111111111111111111111111111111111111111"
    "111111110000006669656c645f74657374696d6f6e69616c05000000322e302e300b00000030787465727269636f6c61"
    "3c0000004669656c642057616c6c6574204c502d3030323120696d6d757461626c652074657374696d6f6e69616c2072"
    "65666572656e63652070726f6772616d020000000b00000074657374696d6f6e69616c0600000077616c6c6574260000"
    "0001819a0312209a32b9b194677fe5bb36d7d4f2e2badf65452f653654e36aef5e8a28d1e8093e5900a0d8d26da5fa0d"
    "f757cbcef70489dc273fe8e70de3fed5236d2ab8d271eb28030000002b00000068747470733a2f2f6769746875622e63"
    "6f6d2f30787465727269636f6c612f6669656c642d77616c6c65741400000055c1042514e3f89b76aebdd8a760368fd2"
    "4259d31700000070726f6772616d732f74657374696d6f6e69616c2d76320001017ae0a27fa72b10fb5c1066005bd949"
    "ae43dc4ead8a284f2d6572b99c82ab44680900000072302e312e39372e3005000000332e302e3706000000312e39372e"
    "300a000000436172676f2e746f6d6c140000006669656c645f74657374696d6f6e69616c5f7632000000007b17071623"
    "5b00142aa488d852ca987d1aa23f00016b6b9b4bb488c403c9a5750000000031d20c271b8328c6b22b59932c7ef2a1e1"
    "157e273a71d834e8764b0e2a2ad6c5dcd21fa5a2010000dcd21fa5a201000001000000";
// sdk/js/vectors.json "entry": a decode-only upstream vector whose name "token-é"
// breaks the registry's own write rule, so a strict schema-1 reader refuses it.
constexpr std::string_view kUpstreamDecodeOnlyVector =
    "010002070707070707070707070707070707070707070707070707070707070707070708080808080808080808080808"
    "080808080808080808080808080808080808080909090909090909090909090909090909090909090909090909090909"
    "09090908000000746f6b656e2dc3a905000000312e322e300900000041636d65204c6162731f000000412066756e6769"
    "626c6520746f6b656e0a776974682074776f206c696e65730200000005000000746f6b656e0400000064656669060000"
    "0001551220030411111111111111111111111111111111111111111111111111111111111111116a4700000104000000"
    "002408021d00000068747470733a2f2f6769746875622e636f6d2f61636d652f746f6b656e14000000ababababababab"
    "ababababababababababababab010000002e010200000001552222222222222222222222222222222222222222222222"
    "22222222222222222209000000000101fafafafafafafafafafafafafafafafafafafafafafafafafafafafafafafafa"
    "0900000072302e312e39312e3105000000332e302e3506000000312e39312e31180000006d6574686f64732f67756573"
    "742f436172676f2e746f6d6c05000000746f6b656e010000000100000078333333333333333333333333333333333333"
    "333333333333333333333333333301000000010000004b01000000764444444444444444444444444444444444444444"
    "4444444444444444444444447bca2077a1010000200a3077a101000003000000";

std::vector<std::uint8_t> bytesOf(std::string_view hex)
{
    return *field::decodeProgramActorHex(hex);
}

std::string hexOf(const std::vector<std::uint8_t>& b)
{
    return field::loaderBytesHex(b);
}

field::RegistryDecodeError decodeError(const std::vector<std::uint8_t>& b)
{
    return field::decodeRegistryEntryV1(b).error;
}

// A minimal Borsh writer for schema-1 entries, checked byte for byte against the
// registry-generated baseline fixture before any mutation is built with it.
struct Writer {
    std::vector<std::uint8_t> b;
    void u8(std::uint8_t v) { b.push_back(v); }
    void u32(std::uint32_t v) { for (int i = 0; i < 4; ++i) b.push_back(std::uint8_t(v >> (8 * i))); }
    void u64(std::uint64_t v) { for (int i = 0; i < 8; ++i) b.push_back(std::uint8_t(v >> (8 * i))); }
    void raw(const std::vector<std::uint8_t>& v) { b.insert(b.end(), v.begin(), v.end()); }
    void id(std::string_view hex) { raw(bytesOf(hex)); }
    void vec(const std::vector<std::uint8_t>& v) { u32(std::uint32_t(v.size())); raw(v); }
    void str(std::string_view s) { vec(std::vector<std::uint8_t>(s.begin(), s.end())); }
};

struct Content {
    std::vector<std::uint8_t> cid;
    std::uint8_t sha = 0;          // 32 copies, unless sha_hex is set
    std::uint32_t size = 0;
    std::optional<std::vector<std::uint8_t>> hint;
    std::uint8_t hint_tag = 1; // written when hint is set
    std::string sha_hex;
};

struct Fields {
    std::uint8_t schema = 1, kind = 0, flags = 2;
    std::string program = std::string("57543e368ce8040ed1f93a10ab6f66e852b8cf8529e252f83d96ffe1e257d0ec");
    std::string author = std::string(64, '0');
    std::string name = "field_testimonial", version = "2.0.0", label = "0xterricola",
        description = "Field Wallet LP-0021 immutable testimonial reference program";
    std::vector<std::string> tags{"testimonial", "wallet"};
    Content idl{bytesOf("01819a0312209a32b9b194677fe5bb36d7d4f2e2badf65452f653654e36aef5e8a28d1e8093e"),
        0, 808, std::nullopt, 1, "5900a0d8d26da5fa0df757cbcef70489dc273fe8e70de3fed5236d2ab8d271eb"};
    std::string repo = "https://github.com/0xterricola/field-wallet";
    std::vector<std::uint8_t> commit = bytesOf("55c1042514e3f89b76aebdd8a760368fd24259d3");
    std::string root = "programs/testimonial-v2";
    std::optional<Content> archive;
    std::uint8_t archive_tag = 1;
    std::uint8_t build_schema = 1, builder = 1;
    std::string digest = "7ae0a27fa72b10fb5c1066005bd949ae43dc4ead8a284f2d6572b99c82ab4468";
    std::string tag = "r0.1.97.0", risc0 = "3.0.7", host = "1.97.0",
        manifest = "Cargo.toml", binary = "field_testimonial_v2";
    std::vector<std::string> features;
    std::string lock = "7b170716235b00142aa488d852ca987d1aa23f00016b6b9b4bb488c403c9a575";
    std::vector<std::pair<std::string, std::string>> env;
    std::string image = std::string("31d20c271b8328c6b22b59932c7ef2a1e1157e273a71d834e8764b0e2a2ad6c5");
    std::uint64_t registered = 1798066655964ull, updated = 1798066655964ull;
    std::uint32_t revision = 1;
};

void content(Writer& w, const Content& c)
{
    w.vec(c.cid);
    if (c.sha_hex.empty()) w.raw(std::vector<std::uint8_t>(32, c.sha)); else w.id(c.sha_hex);
    w.u32(c.size);
    if (c.hint) { w.u8(c.hint_tag); w.vec(*c.hint); } else w.u8(0);
}

std::vector<std::uint8_t> encode(const Fields& f)
{
    Writer w;
    w.u8(f.schema); w.u8(f.kind); w.u8(f.flags);
    w.id(f.program);
    w.raw(std::vector<std::uint8_t>(32, 0x11)); // author (neutral fixture account)
    w.raw(std::vector<std::uint8_t>(32, 0x11)); // registrant
    w.str(f.name); w.str(f.version); w.str(f.label); w.str(f.description);
    w.u32(std::uint32_t(f.tags.size()));
    for (const auto& t : f.tags) w.str(t);
    content(w, f.idl);
    w.str(f.repo); w.vec(f.commit); w.str(f.root);
    if (f.archive) { w.u8(f.archive_tag); content(w, *f.archive); } else w.u8(0);
    w.u8(f.build_schema); w.u8(f.builder); w.id(f.digest);
    w.str(f.tag); w.str(f.risc0); w.str(f.host); w.str(f.manifest); w.str(f.binary);
    w.u32(std::uint32_t(f.features.size()));
    for (const auto& x : f.features) w.str(x);
    w.id(f.lock);
    w.u32(std::uint32_t(f.env.size()));
    for (const auto& [k, v] : f.env) { w.str(k); w.str(v); }
    w.id(f.image); w.u64(f.registered); w.u64(f.updated); w.u32(f.revision);
    return w.b;
}

field::RegistryDecodeError errorOf(Fields f) { return decodeError(encode(f)); }

// --- chain fixtures ---------------------------------------------------------

const auto& kPin = field::kLezProgramRegistryTestnet;
const std::string kProgram("57543e368ce8040ed1f93a10ab6f66e852b8cf8529e252f83d96ffe1e257d0ec");
const std::string kZone(field::kLezProgramRegistryTestnet.zone);

std::string header(std::string_view image, bool immutable = true)
{
    return "00" + std::string(image) + std::string(64, 'a') + (immutable ? "01" : "00");
}

std::string account(std::vector<std::pair<std::string, std::string>> actors)
{
    auto states = nlohmann::json::array();
    for (auto& [program, data] : actors)
        states.push_back({{"program", program}, {"data", data}});
    return nlohmann::json{{"nonce", "0"}, {"actor_states", states}}.dump();
}

std::string registryAccount(std::string_view image = kPin.image)
{
    return account({{std::string(kPin.loader), header(image, false)}});
}

struct Chain {
    std::map<std::string, std::vector<std::optional<std::string>>> answers; // per read, last repeats
    std::vector<std::string> reads;
    std::function<void(std::size_t)> after_read; // called with the read index
    std::optional<std::string> operator()(std::string_view account)
    {
        const std::string key(account);
        const auto index = reads.size();
        reads.push_back(key);
        std::optional<std::string> out;
        if (auto it = answers.find(key); it != answers.end() && !it->second.empty()) {
            std::size_t n = 0;
            for (const auto& r : reads) n += r == key;
            out = it->second[std::min(n, it->second.size()) - 1];
        }
        if (after_read) after_read(index);
        return out;
    }
};

Chain chainWith(std::optional<std::string> target)
{
    Chain c;
    c.answers[std::string(kPin.program)] = {registryAccount()};
    c.answers[kProgram] = {std::move(target)};
    return c;
}

field::ProgramRegistryLookup lookup(Chain& chain, bool* context = nullptr)
{
    bool always = true;
    bool* ctx = context ? context : &always;
    return field::lookupProgramRegistry(kPin, kZone, kProgram,
        [&](std::string_view a) { return chain(a); }, [&] { return *ctx; });
}

std::string targetWith(std::string_view entry_hex, std::string_view live_image = "31d20c271b8328c6b22b59932c7ef2a1e1157e273a71d834e8764b0e2a2ad6c5")
{
    return account({{std::string(kPin.loader), header(live_image)},
        {std::string(kPin.program), std::string(entry_hex)}});
}

// Evaluates `result` once (it may be a lookup with side effects on the chain).
#define ASSERT_STATUS(result, status_, reason_)                                   \
    do {                                                                          \
        const auto checked_ = (result);                                           \
        LOGOS_ASSERT_EQ(std::string(checked_.status), std::string(status_));      \
        LOGOS_ASSERT_EQ(std::string(checked_.reason), std::string(reason_));      \
    } while (0)

} // namespace

// --- decoder ----------------------------------------------------------------

LOGOS_TEST(registry_fixtures_decode_with_exact_fields_and_the_2400_byte_bound)
{
    using E = field::RegistryDecodeError;
    for (auto fixture : {kFixtureBaseline, kFixtureMaxBounds, kFixtureMinimal, kFixtureThirdParty})
        LOGOS_ASSERT_TRUE(decodeError(bytesOf(fixture)) == E::None);
    LOGOS_ASSERT_EQ(bytesOf(kFixtureMaxBounds).size(), field::kRegistryEntryMaxBytes);

    const auto e = *field::decodeRegistryEntryV1(bytesOf(kFixtureBaseline)).entry;
    LOGOS_ASSERT_EQ(e.kind, 0);
    LOGOS_ASSERT_EQ(e.flags, 2);
    LOGOS_ASSERT_EQ(e.program, kProgram);
    LOGOS_ASSERT_EQ(e.name, std::string("field_testimonial"));
    LOGOS_ASSERT_EQ(e.version, std::string("2.0.0"));
    LOGOS_ASSERT_EQ(e.idl.sha256, std::string("5900a0d8d26da5fa0df757cbcef70489dc273fe8e70de3fed5236d2ab8d271eb"));
    LOGOS_ASSERT_EQ(e.idl.size, 808u);
    LOGOS_ASSERT_EQ(e.source.repo, std::string("https://github.com/0xterricola/field-wallet"));
    LOGOS_ASSERT_EQ(e.source.commit, std::string("55c1042514e3f89b76aebdd8a760368fd24259d3"));
    LOGOS_ASSERT_EQ(e.source.docker_root, std::string("programs/testimonial-v2"));
    LOGOS_ASSERT_TRUE(!e.source.archive.has_value());
    LOGOS_ASSERT_EQ(e.build.binary, std::string("field_testimonial_v2"));
    LOGOS_ASSERT_EQ(e.build.lock_sha256,
        std::string("7b170716235b00142aa488d852ca987d1aa23f00016b6b9b4bb488c403c9a575"));
    LOGOS_ASSERT_EQ(e.image_id, std::string("31d20c271b8328c6b22b59932c7ef2a1e1157e273a71d834e8764b0e2a2ad6c5"));
    LOGOS_ASSERT_EQ(e.revision, 1u);
    LOGOS_ASSERT_TRUE(!e.idl.peer_hint_hex.has_value());

    const auto m = *field::decodeRegistryEntryV1(bytesOf(kFixtureMaxBounds)).entry;
    LOGOS_ASSERT_TRUE(m.source.archive && m.source.archive->peer_hint_hex); // nested Option
    LOGOS_ASSERT_EQ(m.source.commit.size(), 64u);
    LOGOS_ASSERT_EQ(m.build.features.size(), 4u);
    LOGOS_ASSERT_EQ(m.build.docker_env.size(), 4u);
    LOGOS_ASSERT_EQ(m.revision, 0xffffffffu);

    // The test writer reproduces the registry-generated baseline byte for byte.
    LOGOS_ASSERT_EQ(hexOf(encode(Fields{})), std::string(kFixtureBaseline));
}

LOGOS_TEST(registry_decoder_refuses_truncation_trailing_bytes_and_oversize)
{
    using E = field::RegistryDecodeError;
    for (auto fixture : {kFixtureBaseline, kFixtureMaxBounds, kFixtureMinimal}) {
        const auto b = bytesOf(fixture);
        for (std::size_t n = 0; n < b.size(); ++n) {
            const std::vector<std::uint8_t> prefix(b.begin(), b.begin() + long(n));
            LOGOS_ASSERT_TRUE(decodeError(prefix) != E::None);
        }
        auto trailing = b;
        trailing.push_back(0);
        LOGOS_ASSERT_TRUE(decodeError(trailing) ==
            (trailing.size() > field::kRegistryEntryMaxBytes ? E::TooLarge : E::TrailingBytes));
    }
    auto baseline = bytesOf(kFixtureBaseline);
    baseline.push_back(0);
    LOGOS_ASSERT_TRUE(decodeError(baseline) == E::TrailingBytes);
    LOGOS_ASSERT_TRUE(decodeError(std::vector<std::uint8_t>(field::kRegistryEntryMaxBytes + 1, 1)) == E::TooLarge);
    LOGOS_ASSERT_TRUE(decodeError({}) == E::Truncated);
}

LOGOS_TEST(registry_decoder_refuses_unknown_schemas_and_hostile_lengths)
{
    using E = field::RegistryDecodeError;
    Fields f;
    f.schema = 2;
    LOGOS_ASSERT_TRUE(errorOf(f) == E::UnknownSchema);
    f = Fields{};
    f.build_schema = 0;
    LOGOS_ASSERT_TRUE(errorOf(f) == E::UnknownSchema);

    // Hostile u32 lengths: the name, a Vec<u8> and a Vec count, each 0xffffffff.
    auto b = bytesOf(kFixtureBaseline);
    const std::size_t name_len = 3 + 96;
    for (std::size_t i = 0; i < 4; ++i) b[name_len + i] = 0xff;
    LOGOS_ASSERT_TRUE(decodeError(b) == E::BadLength);
    b = bytesOf(kFixtureBaseline);
    b[name_len] = 33; // one over the 32-byte bound, with the bytes present
    LOGOS_ASSERT_TRUE(decodeError(b) != E::None);
    f = Fields{};
    auto e = encode(f);
    // The tags count follows name, version, label and description.
    std::size_t tags_at = name_len;
    for (auto s : {f.name, f.version, f.label, f.description}) tags_at += 4 + s.size();
    for (std::size_t i = 0; i < 4; ++i) e[tags_at + i] = 0xff;
    LOGOS_ASSERT_TRUE(decodeError(e) == E::BadLength);
}

LOGOS_TEST(registry_decoder_refuses_malformed_utf8_and_control_characters)
{
    using E = field::RegistryDecodeError;
    const char* bad_utf8[] = {"\xc0\x80", "\xed\xa0\x80", "\xf4\x90\x80\x80", "\xe2\x82", "\x80", "\xff"};
    for (const char* s : bad_utf8) {
        Fields f;
        f.description = s;
        LOGOS_ASSERT_TRUE(errorOf(f) == E::BadText);
        f = Fields{};
        f.label = s;
        LOGOS_ASSERT_TRUE(errorOf(f) == E::BadText);
        f = Fields{};
        f.repo = std::string("https://x/") + s;
        LOGOS_ASSERT_TRUE(errorOf(f) == E::BadText);
    }
    for (const char* s : {"a\nb", "a\x07", "\x7f", "\xc2\x85" /* U+0085 NEL */}) {
        Fields f;
        f.description = s;
        LOGOS_ASSERT_TRUE(errorOf(f) == E::BadText);
    }
    Fields ok;
    ok.label = std::string(32, '\0');
    ok.label.clear();
    for (int i = 0; i < 32; ++i) ok.label += "\xc3\xa9"; // 64 bytes of é: the bound
    LOGOS_ASSERT_TRUE(errorOf(ok) == E::None);
    ok.label += "\xc3\xa9";
    LOGOS_ASSERT_TRUE(errorOf(ok) == E::BadLength);
    // A non-ASCII token field is not printable ASCII.
    Fields tok;
    tok.version = "1.0\xc3\xa9";
    LOGOS_ASSERT_TRUE(errorOf(tok) == E::BadField);
}

LOGOS_TEST(registry_decoder_requires_exact_option_tags_including_nested_options)
{
    using E = field::RegistryDecodeError;
    Fields f;
    f.idl.hint = std::vector<std::uint8_t>(38, 4);
    LOGOS_ASSERT_TRUE(errorOf(f) == E::None);
    f.idl.hint_tag = 2;
    LOGOS_ASSERT_TRUE(errorOf(f) == E::BadTag);
    f = Fields{};
    f.archive = Content{std::vector<std::uint8_t>(36, 5), 5, 9, std::vector<std::uint8_t>(10, 6)};
    LOGOS_ASSERT_TRUE(errorOf(f) == E::None);
    f.archive_tag = 2;
    LOGOS_ASSERT_TRUE(errorOf(f) == E::BadTag);
    f.archive_tag = 1;
    f.archive->hint_tag = 0xff; // Option inside the archive Option
    LOGOS_ASSERT_TRUE(errorOf(f) == E::BadTag);
    f.archive->hint_tag = 1;
    f.archive->hint = std::vector<std::uint8_t>{};
    LOGOS_ASSERT_TRUE(errorOf(f) == E::BadLength);
    f.archive->hint = std::vector<std::uint8_t>(49, 6);
    LOGOS_ASSERT_TRUE(errorOf(f) == E::BadLength);
    f.archive->hint = std::nullopt;
    f.archive->cid = {};
    LOGOS_ASSERT_TRUE(errorOf(f) == E::BadLength);
}

LOGOS_TEST(registry_decoder_applies_the_upstream_write_rules)
{
    using E = field::RegistryDecodeError;
    const auto refused = [](auto mutate) {
        Fields f;
        mutate(f);
        return errorOf(f) != E::None;
    };
    LOGOS_ASSERT_TRUE(refused([](Fields& f) { f.kind = 2; }));
    LOGOS_ASSERT_TRUE(refused([](Fields& f) { f.flags = 4; }));
    LOGOS_ASSERT_TRUE(refused([](Fields& f) { f.builder = 2; }));
    LOGOS_ASSERT_TRUE(refused([](Fields& f) { f.name = ""; }));
    LOGOS_ASSERT_TRUE(refused([](Fields& f) { f.name = std::string(33, 'a'); }));
    LOGOS_ASSERT_TRUE(refused([](Fields& f) { f.name = "-a"; }));
    LOGOS_ASSERT_TRUE(refused([](Fields& f) { f.name = "Upper"; }));
    LOGOS_ASSERT_TRUE(refused([](Fields& f) { f.version = "1 0"; }));
    LOGOS_ASSERT_TRUE(refused([](Fields& f) { f.version = std::string(33, '1'); }));
    LOGOS_ASSERT_TRUE(refused([](Fields& f) { f.description = std::string(513, 'd'); }));
    LOGOS_ASSERT_TRUE(refused([](Fields& f) { f.tags = std::vector<std::string>(9, "t"); }));
    LOGOS_ASSERT_TRUE(refused([](Fields& f) { f.tags = {std::string(25, 't')}; }));
    LOGOS_ASSERT_TRUE(refused([](Fields& f) { f.tags = {"Tag"}; }));
    LOGOS_ASSERT_TRUE(refused([](Fields& f) { f.tags = {""}; }));
    LOGOS_ASSERT_TRUE(refused([](Fields& f) { f.idl.cid = std::vector<std::uint8_t>(65, 1); }));
    LOGOS_ASSERT_TRUE(refused([](Fields& f) { f.repo = "https://" + std::string(153, 'r'); }));
    LOGOS_ASSERT_TRUE(refused([](Fields& f) { f.repo = "https://a b"; }));
    LOGOS_ASSERT_TRUE(refused([](Fields& f) { f.commit = std::vector<std::uint8_t>(21, 1); }));
    LOGOS_ASSERT_TRUE(refused([](Fields& f) { f.commit = std::vector<std::uint8_t>(33, 1); }));
    LOGOS_ASSERT_TRUE(refused([](Fields& f) { f.commit = {}; }));                 // repo without commit
    LOGOS_ASSERT_TRUE(refused([](Fields& f) { f.repo = ""; f.commit = {}; }));    // neither repo nor archive
    LOGOS_ASSERT_TRUE(refused([](Fields& f) { f.root = std::string(97, 'x'); }));
    LOGOS_ASSERT_TRUE(refused([](Fields& f) { f.tag = std::string(49, 'i'); }));
    LOGOS_ASSERT_TRUE(refused([](Fields& f) { f.risc0 = std::string(17, '3'); }));
    LOGOS_ASSERT_TRUE(refused([](Fields& f) { f.host = std::string(17, '1'); }));
    LOGOS_ASSERT_TRUE(refused([](Fields& f) { f.manifest = ""; }));
    LOGOS_ASSERT_TRUE(refused([](Fields& f) { f.binary = std::string(49, 'n'); }));
    LOGOS_ASSERT_TRUE(refused([](Fields& f) { f.features = std::vector<std::string>(5, "f"); }));
    LOGOS_ASSERT_TRUE(refused([](Fields& f) { f.features = {""}; }));
    LOGOS_ASSERT_TRUE(refused([](Fields& f) { f.env = std::vector<std::pair<std::string, std::string>>(5, {"K", "v"}); }));
    LOGOS_ASSERT_TRUE(refused([](Fields& f) { f.env = {{"K", std::string(64, 'v')}}; }));
    LOGOS_ASSERT_TRUE(refused([](Fields& f) { f.env = {{"", "v"}}; }));
    LOGOS_ASSERT_TRUE(refused([](Fields& f) { f.env = {{"K", "a\nb"}}; }));
    // The same limits, exactly at the bound, are accepted.
    LOGOS_ASSERT_TRUE(!refused([](Fields& f) {
        f.name = std::string(32, 'a'); f.commit = std::vector<std::uint8_t>(32, 1);
        f.env = {{"K", std::string(63, 'v')}}; f.features = std::vector<std::string>(4, "f");
    }));
    // The upstream JS decode vector breaks the name rule ("token-é").
    LOGOS_ASSERT_TRUE(decodeError(bytesOf(kUpstreamDecodeOnlyVector)) == E::BadText ||
        decodeError(bytesOf(kUpstreamDecodeOnlyVector)) == E::BadField);
}

// --- lookup -----------------------------------------------------------------

LOGOS_TEST(registry_lookup_reports_fresh_stale_and_not_registered)
{
    auto chain = chainWith(targetWith(kFixtureBaseline));
    auto r = lookup(chain);
    ASSERT_STATUS(r, "fresh", "");
    LOGOS_ASSERT_TRUE(r.entry.has_value());
    LOGOS_ASSERT_EQ(r.live_image, std::string("31d20c271b8328c6b22b59932c7ef2a1e1157e273a71d834e8764b0e2a2ad6c5"));
    // Registry, target (header and entry from that one answer), registry again.
    LOGOS_ASSERT_TRUE((chain.reads == std::vector<std::string>{
        std::string(kPin.program), kProgram, std::string(kPin.program)}));

    const std::string other(64, '7');
    chain = chainWith(targetWith(kFixtureBaseline, other));
    r = lookup(chain);
    ASSERT_STATUS(r, "stale", "");
    LOGOS_ASSERT_EQ(r.live_image, other);
    LOGOS_ASSERT_EQ(r.entry->image_id, std::string("31d20c271b8328c6b22b59932c7ef2a1e1157e273a71d834e8764b0e2a2ad6c5"));

    // No registry actor, or an empty one, on the program account.
    chain = chainWith(account({{std::string(kPin.loader), header("31d20c271b8328c6b22b59932c7ef2a1e1157e273a71d834e8764b0e2a2ad6c5")}}));
    ASSERT_STATUS(lookup(chain), "not_registered", "");
    chain = chainWith(targetWith(""));
    ASSERT_STATUS(lookup(chain), "not_registered", "");
}

LOGOS_TEST(registry_image_and_registration_do_not_establish_immutability_or_source)
{
    auto baseline = chainWith(targetWith(kFixtureBaseline));
    const auto live = lookup(baseline);
    LOGOS_ASSERT_TRUE(live.immutable);
    for (bool registered : {false, true}) {
        auto chain = chainWith(account({{std::string(kPin.loader), header(live.live_image, false)},
            {std::string(kPin.program), registered ? std::string(kFixtureBaseline) : ""}}));
        const auto result = lookup(chain);
        LOGOS_ASSERT_EQ(std::string(result.status), std::string(registered ? "fresh" : "not_registered"));
        const auto evidence = field::programRegistryJson(kPin, result);
        LOGOS_ASSERT_EQ(evidence.at("liveImage"), live.live_image);
        LOGOS_ASSERT_FALSE(evidence.at("loaderImmutable").get<bool>());
        LOGOS_ASSERT_FALSE(evidence.at("claimVerified").get<bool>());
    }
    LOGOS_ASSERT_TRUE(field::programRegistryJson(kPin, {}).at("loaderImmutable").is_null());
}

LOGOS_TEST(registry_lookup_distinguishes_malformed_records_from_missing_entries)
{
    auto trailing = std::string(kFixtureBaseline) + "00";
    auto chain = chainWith(targetWith(trailing));
    ASSERT_STATUS(lookup(chain), "unavailable", "record_trailing_bytes");
    chain = chainWith(targetWith(std::string(kFixtureBaseline).substr(0, 200)));
    ASSERT_STATUS(lookup(chain), "unavailable", "record_truncated");
    auto schema2 = "02" + std::string(kFixtureBaseline).substr(2);
    chain = chainWith(targetWith(schema2));
    ASSERT_STATUS(lookup(chain), "unavailable", "record_unknown_schema");
    chain = chainWith(targetWith(std::string((field::kRegistryEntryMaxBytes + 1) * 2, 'a')));
    ASSERT_STATUS(lookup(chain), "unavailable", "record_too_large");
    chain = chainWith(targetWith(kUpstreamDecodeOnlyVector));
    LOGOS_ASSERT_EQ(std::string(lookup(chain).status), std::string("unavailable"));
}

LOGOS_TEST(registry_lookup_refuses_wrong_program_kind_zone_and_registry_image)
{
    // A third-party entry, or another program's deployer entry, at this program account.
    auto chain = chainWith(targetWith(kFixtureThirdParty));
    ASSERT_STATUS(lookup(chain), "unavailable", "record_wrong_program");
    chain = chainWith(targetWith(kFixtureMinimal)); // deployer entry for another program
    ASSERT_STATUS(lookup(chain), "unavailable", "record_wrong_program");

    // Another zone: no registry lookup at all.
    chain = chainWith(targetWith(kFixtureBaseline));
    const auto r = field::lookupProgramRegistry(kPin, std::string(64, '5'), kProgram,
        [&](std::string_view a) { return chain(a); }, [] { return true; });
    ASSERT_STATUS(r, "unavailable", "registry_zone_unsupported");
    LOGOS_ASSERT_TRUE(chain.reads.empty());

    // The registry program now runs another image: nothing it holds is read.
    chain = chainWith(targetWith(kFixtureBaseline));
    chain.answers[std::string(kPin.program)] = {registryAccount(std::string(64, '9'))};
    ASSERT_STATUS(lookup(chain), "unavailable", "registry_identity_mismatch");
    LOGOS_ASSERT_EQ(chain.reads.size(), 1u);
    // No loader header on the registry account.
    chain.answers[std::string(kPin.program)] = {account({})};
    ASSERT_STATUS(lookup(chain), "unavailable", "registry_identity_mismatch");
}

LOGOS_TEST(registry_lookup_fails_closed_on_mutable_registry_drift_and_context_changes)
{
    // The mutable registry is redeployed between the first and the last read.
    auto chain = chainWith(targetWith(kFixtureBaseline));
    chain.answers[std::string(kPin.program)] = {registryAccount(), registryAccount(std::string(64, '9'))};
    ASSERT_STATUS(lookup(chain), "unavailable", "registry_identity_mismatch");
    // Same image, different header (another first segment): still a change.
    chain = chainWith(targetWith(kFixtureBaseline));
    chain.answers[std::string(kPin.program)] = {registryAccount(),
        account({{std::string(kPin.loader), "00" + std::string(kPin.image) + std::string(64, 'b') + "00"}})};
    ASSERT_STATUS(lookup(chain), "unavailable", "registry_changed");

    // The wallet or zone context changes after any one of the three reads.
    for (std::size_t at = 0; at < 3; ++at) {
        bool context = true;
        chain = chainWith(targetWith(kFixtureBaseline));
        chain.after_read = [&, at](std::size_t index) { if (index == at) context = false; };
        ASSERT_STATUS(lookup(chain, &context), "unavailable", "context_changed");
        LOGOS_ASSERT_EQ(chain.reads.size(), at + 1);
    }
}

LOGOS_TEST(registry_lookup_reports_unavailable_evidence)
{
    auto chain = chainWith(std::nullopt);
    ASSERT_STATUS(lookup(chain), "unavailable", "program_unavailable");
    chain = chainWith(std::string());
    ASSERT_STATUS(lookup(chain), "unavailable", "program_unavailable");
    chain = chainWith(std::string("{\"nonce\":\"0\""));
    ASSERT_STATUS(lookup(chain), "unavailable", "program_response_malformed");
    chain = chainWith(account({{std::string(kPin.program), std::string(kFixtureBaseline)}}));
    ASSERT_STATUS(lookup(chain), "unavailable", "program_header_missing");
    chain = chainWith(account({{std::string(kPin.loader), "01" + std::string(130, '0')},
        {std::string(kPin.program), std::string(kFixtureBaseline)}}));
    ASSERT_STATUS(lookup(chain), "unavailable", "program_header_malformed");
    chain = chainWith(targetWith(kFixtureBaseline));
    chain.answers[std::string(kPin.program)] = {std::nullopt};
    ASSERT_STATUS(lookup(chain), "unavailable", "registry_unavailable");
    chain.answers[std::string(kPin.program)] = {registryAccount(), std::nullopt};
    ASSERT_STATUS(lookup(chain), "unavailable", "registry_unavailable");
    chain.answers[std::string(kPin.program)] = {std::string("[]")};
    ASSERT_STATUS(lookup(chain), "unavailable", "registry_response_malformed");
}

LOGOS_TEST(registry_json_keeps_claims_apart_from_verification)
{
    auto chain = chainWith(targetWith(kFixtureBaseline));
    const auto j = field::programRegistryJson(kPin, lookup(chain));
    LOGOS_ASSERT_EQ(j["status"].get<std::string>(), std::string("fresh"));
    LOGOS_ASSERT_TRUE(j["claimVerified"] == false);
    LOGOS_ASSERT_EQ(j["registryImage"].get<std::string>(), std::string(kPin.image));
    LOGOS_ASSERT_EQ(j["claim"]["sourceRepo"].get<std::string>(),
        std::string("https://github.com/0xterricola/field-wallet"));
    LOGOS_ASSERT_EQ(j["claim"]["sourceCommit"].get<std::string>(),
        std::string("55c1042514e3f89b76aebdd8a760368fd24259d3"));
    LOGOS_ASSERT_EQ(j["claim"]["build"]["binary"].get<std::string>(), std::string("field_testimonial_v2"));
    LOGOS_ASSERT_TRUE(!j.contains("rebuild") && !j.contains("verified"));
    chain = chainWith(std::nullopt);
    const auto u = field::programRegistryJson(kPin, lookup(chain));
    LOGOS_ASSERT_TRUE(u["claim"].is_null() && u["liveImage"].is_null());
    LOGOS_ASSERT_EQ(u["reason"].get<std::string>(), std::string("program_unavailable"));
}

// A registry claim never asserts an independently verified rebuild.
LOGOS_TEST(registry_claim_does_not_attest_rebuild)
{
    auto chain = chainWith(targetWith(kFixtureBaseline));
    const auto registry = field::programRegistryJson(kPin, lookup(chain));
    LOGOS_ASSERT_TRUE(!registry.contains("localRebuild") && !registry.contains("receiptSha256"));
    LOGOS_ASSERT_TRUE(registry["claimVerified"] == false);
    LOGOS_ASSERT_TRUE(registry["claim"]["idl"].contains("sha256"));
}

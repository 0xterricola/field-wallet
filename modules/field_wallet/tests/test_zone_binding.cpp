#include <logos_test.h>

#include <string>

#include <nlohmann/json.hpp>

#include "submission_gate.h"
#include "zone_binding.h"

namespace {

using nlohmann::json;

// Python: sha256(b"/LEZ/v0.4/GenesisZone" + bytes([4]*32) + bytes([0x11]*32))
const char* kVectorChannel = "0404040404040404040404040404040404040404040404040404040404040404";
const char* kVectorGenesis = "1111111111111111111111111111111111111111111111111111111111111111";
const char* kVectorZone = "481fcc9776b4b09b310aaa22911b37d6aea094c4aa8ffa083ef22aa2c1250acd";

constexpr field::ZonePin testPin()
{
    return {"lez-test", "https://seq.example",
            "0404040404040404040404040404040404040404040404040404040404040404",
            "1111111111111111111111111111111111111111111111111111111111111111",
            "481fcc9776b4b09b310aaa22911b37d6aea094c4aa8ffa083ef22aa2c1250acd",
            "test vector"};
}

} // namespace

LOGOS_TEST(sha256_matches_reference_vectors)
{
    LOGOS_ASSERT_EQ(field::sha256Hex("abc"),
        std::string("ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad"));
    LOGOS_ASSERT_EQ(field::sha256Hex(""),
        std::string("e3b0c44298fc1c149afbf4c8996fb92427ae41e4649b934ca495991b7852b855"));
    LOGOS_ASSERT_EQ(field::sha256Hex(std::string(1000, 'a')),
        std::string("41edece42d63e8d9bf515a9ba6932e1c20cbc9f5a5d134645adb5db1b9737ea3"));
}

LOGOS_TEST(genesis_zone_derivation_matches_upstream_formula)
{
    LOGOS_ASSERT_EQ(*field::deriveGenesisZone(kVectorChannel, kVectorGenesis), std::string(kVectorZone));
    LOGOS_ASSERT_FALSE(field::deriveGenesisZone("04", kVectorGenesis).has_value());
    LOGOS_ASSERT_FALSE(field::deriveGenesisZone(std::string(64, 'G'), kVectorGenesis).has_value());
    // Uppercase is refused: LEZ serializes lowercase hex.
    LOGOS_ASSERT_FALSE(field::deriveGenesisZone(std::string(64, 'A'), kVectorGenesis).has_value());
}

LOGOS_TEST(shipped_testnet_pin_is_the_independently_verified_zone)
{
    const auto pin = field::zonePinForSequencer("https://testnet.lez.logos.co");
    LOGOS_ASSERT_TRUE(pin.has_value());
    LOGOS_ASSERT_EQ(std::string(pin->zone_id),
                    std::string("52a0e23142834d7fd34215a14622015982d3c0b2e5c0252a74addf9bb6671bcb"));
    LOGOS_ASSERT_EQ(std::string(pin->genesis_hash),
                    std::string("ecf7242b99f61c56286c0007d13189dca873f142f46487a3c45f7dfeff37096e"));
    // Exact endpoint match only.
    LOGOS_ASSERT_FALSE(field::zonePinForSequencer("").has_value());
    LOGOS_ASSERT_FALSE(field::zonePinForSequencer("https://testnet.lez.logos.co/").has_value());
    LOGOS_ASSERT_FALSE(field::zonePinForSequencer("http://testnet.lez.logos.co").has_value());
    for (const field::ZonePin& shipped : field::kZonePins)
        LOGOS_ASSERT_TRUE(field::isValidZonePin(shipped));
}

LOGOS_TEST(pins_must_derive_their_zone)
{
    LOGOS_ASSERT_TRUE(field::isValidZonePin(testPin()));

    field::ZonePin wrongZone = testPin();
    wrongZone.zone_id = "52a0e23142834d7fd34215a14622015982d3c0b2e5c0252a74addf9bb6671bcb";
    LOGOS_ASSERT_FALSE(field::isValidZonePin(wrongZone));

    field::ZonePin noSource = testPin();
    noSource.source = "";
    LOGOS_ASSERT_FALSE(field::isValidZonePin(noSource));

    field::ZonePin noGenesis = testPin();
    noGenesis.genesis_hash = "";
    LOGOS_ASSERT_FALSE(field::isValidZonePin(noGenesis));
}

LOGOS_TEST(zone_binding_fails_closed)
{
    const json pinnedConfig = {{"sequencer", {{"sequencer_addr", "https://seq.example"}}},
                               {"zone_id", kVectorZone}};

    auto r = field::evaluateZoneBinding(std::nullopt, pinnedConfig, std::string(kVectorZone));
    LOGOS_ASSERT_TRUE(r.binding == field::ZoneBinding::PinMissing);
    LOGOS_ASSERT_TRUE(r.verified_zone_id.empty());

    field::ZonePin bad = testPin();
    bad.zone_id = "52a0e23142834d7fd34215a14622015982d3c0b2e5c0252a74addf9bb6671bcb";
    r = field::evaluateZoneBinding(bad, pinnedConfig, std::nullopt);
    LOGOS_ASSERT_TRUE(r.binding == field::ZoneBinding::PinInvalid);

    json unpinned = pinnedConfig;
    unpinned.erase("zone_id");
    LOGOS_ASSERT_TRUE(field::evaluateZoneBinding(testPin(), unpinned, std::nullopt).binding ==
                      field::ZoneBinding::WalletZoneUnpinned);
    unpinned["zone_id"] = nullptr;
    LOGOS_ASSERT_TRUE(field::evaluateZoneBinding(testPin(), unpinned, std::nullopt).binding ==
                      field::ZoneBinding::WalletZoneUnpinned);

    json other = pinnedConfig;
    other["zone_id"] = std::string(64, '0');
    LOGOS_ASSERT_TRUE(field::evaluateZoneBinding(testPin(), other, std::nullopt).binding ==
                      field::ZoneBinding::WalletZoneMismatch);

    // The sequencer can only refuse.
    r = field::evaluateZoneBinding(testPin(), pinnedConfig, std::string(64, '9'));
    LOGOS_ASSERT_TRUE(r.binding == field::ZoneBinding::SequencerZoneMismatch);
    LOGOS_ASSERT_TRUE(r.verified_zone_id.empty());

    r = field::evaluateZoneBinding(testPin(), pinnedConfig, std::string(kVectorZone));
    LOGOS_ASSERT_TRUE(r.binding == field::ZoneBinding::Verified);
    LOGOS_ASSERT_EQ(r.verified_zone_id, std::string(kVectorZone));
    LOGOS_ASSERT_TRUE(field::evaluateZoneBinding(testPin(), pinnedConfig, std::nullopt).binding ==
                      field::ZoneBinding::Verified);
}

LOGOS_TEST(wallet_config_pinning_never_overwrites_a_different_zone)
{
    const json fresh = {{"sequencer", {{"sequencer_addr", "https://seq.example"}}}};
    const auto pinned = field::walletConfigWithZonePin(fresh, testPin());
    LOGOS_ASSERT_TRUE(pinned.has_value());
    LOGOS_ASSERT_EQ((*pinned)["zone_id"].get<std::string>(), std::string(kVectorZone));
    LOGOS_ASSERT_TRUE(field::walletConfigWithZonePin(*pinned, testPin()).has_value());

    json bound = fresh;
    bound["zone_id"] = std::string(64, '0');
    LOGOS_ASSERT_FALSE(field::walletConfigWithZonePin(bound, testPin()).has_value());

    field::ZonePin invalid = testPin();
    invalid.source = "";
    LOGOS_ASSERT_FALSE(field::walletConfigWithZonePin(fresh, invalid).has_value());
    LOGOS_ASSERT_FALSE(field::walletConfigWithZonePin(json::array(), testPin()).has_value());
}

LOGOS_TEST(transaction_submission_master_switch_stays_closed)
{
    // A verified zone pin must not open submission on its own. Changing this
    // assertion is part of the reviewed change that enables submission.
    LOGOS_ASSERT_FALSE(field::kTransactionSubmissionEnabled);
}

#include <logos_test.h>

#include <string>

#include "receive_details.h"

namespace {

using field::ReceiveAccountState;
using field::ReceiveReads;
using field::classifyReceiveDetails;

// AccountId::for_initial_key(Schnorr, [7; 32]) (see test_public_initial_key.cpp).
const std::string kAccount = "05632aee65b44d0049d2bdef740a5528d4174a379147586752b5a3943a7bf809";
const std::string kOtherAccount(64, 'a');
const std::string kCommitment = [] {
    std::string out;
    for (int i = 0; i < 32; ++i) out += "07";
    return out;
}();

std::string accountObject(const std::string& nonce = "0")
{
    return R"({"nonce":")" + nonce + R"(","actor_states":[]})";
}

ReceiveReads reads(bool account_ok, const std::string& account,
                   bool balance_ok, const std::string& balance)
{
    ReceiveReads r;
    r.zone_verified = true;
    r.account_call_ok = account_ok;
    r.account_raw = account;
    r.balance_call_ok = balance_ok;
    r.balance_raw = balance;
    r.key_call_ok = true;
    r.key_commitment = kCommitment;
    return r;
}

} // namespace

LOGOS_TEST(zero_balance_is_known_only_when_the_account_object_proves_existence)
{
    const auto known = classifyReceiveDetails(reads(true, accountObject(), true, "0"), kAccount);
    LOGOS_ASSERT_TRUE(known.state == ReceiveAccountState::KnownZero);
    LOGOS_ASSERT_TRUE(known.exists);
    LOGOS_ASSERT_EQ(*known.balance, std::string("0"));
    LOGOS_ASSERT_EQ(known.code, std::string());
}

LOGOS_TEST(zero_without_an_account_object_is_unknown_never_absent)
{
    // The sequencer answers 0 for an absent account, and LEZ Core returns ""
    // both for absence and for a failed query: neither proves absence.
    for (const auto& r : {reads(true, "", true, "0"),          // absent or failed
                          reads(false, "", true, "0"),         // call failed
                          reads(true, "{}", true, "0")}) {     // malformed object
        const auto d = classifyReceiveDetails(r, kAccount);
        LOGOS_ASSERT_TRUE(d.state == ReceiveAccountState::Unknown);
        LOGOS_ASSERT_FALSE(d.exists);
        LOGOS_ASSERT_FALSE(d.code.empty());
        const auto json = field::receiveDetailsToJson(d, kAccount, "zone");
        LOGOS_ASSERT_EQ(json["state"].get<std::string>(), std::string("unknown"));
        LOGOS_ASSERT_FALSE(json.dump().find("absent") != std::string::npos);
    }
    LOGOS_ASSERT_EQ(classifyReceiveDetails(reads(true, "", true, "0"), kAccount).code,
                    std::string("existence_ambiguous"));
}

LOGOS_TEST(positive_balance_proves_existence)
{
    const auto d = classifyReceiveDetails(reads(true, "", true, "1200"), kAccount);
    LOGOS_ASSERT_TRUE(d.state == ReceiveAccountState::Funded);
    LOGOS_ASSERT_TRUE(d.exists);
    LOGOS_ASSERT_EQ(*d.balance, std::string("1200"));
}

LOGOS_TEST(unreadable_balance_is_unknown_even_for_an_existing_account)
{
    for (const auto& raw : {std::string(), std::string("-1"), std::string("01"),
                            std::string("1.0"), std::string(40, '9'), std::string("abc")}) {
        const auto d = classifyReceiveDetails(reads(true, accountObject("4"), true, raw), kAccount);
        LOGOS_ASSERT_TRUE(d.state == ReceiveAccountState::Unknown);
        LOGOS_ASSERT_TRUE(d.exists);   // existence is still proven by the object
        LOGOS_ASSERT_FALSE(d.balance.has_value());
        LOGOS_ASSERT_EQ(d.code, std::string("balance_unavailable"));
    }
    const auto failed = classifyReceiveDetails(reads(true, accountObject(), false, "0"), kAccount);
    LOGOS_ASSERT_TRUE(failed.state == ReceiveAccountState::Unknown);
    LOGOS_ASSERT_FALSE(failed.balance.has_value());
}

LOGOS_TEST(verified_initial_key_is_reported_only_when_it_derives_the_account)
{
    const auto ok = classifyReceiveDetails(reads(true, accountObject(), true, "0"), kAccount);
    LOGOS_ASSERT_TRUE(ok.initial_key.has_value());
    LOGOS_ASSERT_EQ(ok.initial_key->text, "00" + kCommitment);

    const auto other = classifyReceiveDetails(reads(true, accountObject(), true, "0"), kOtherAccount);
    LOGOS_ASSERT_FALSE(other.initial_key.has_value());
    LOGOS_ASSERT_EQ(other.key_code, std::string("initial_key_unverified"));
    const auto json = field::receiveDetailsToJson(other, kOtherAccount, "zone");
    LOGOS_ASSERT_FALSE(json.contains("initialKey"));

    auto failed = reads(true, accountObject(), true, "0");
    failed.key_call_ok = false;
    LOGOS_ASSERT_EQ(classifyReceiveDetails(failed, kAccount).key_code,
                    std::string("initial_key_unavailable"));
    auto empty = reads(true, accountObject(), true, "0");
    empty.key_commitment.clear();
    LOGOS_ASSERT_FALSE(classifyReceiveDetails(empty, kAccount).initial_key.has_value());
}

LOGOS_TEST(nothing_is_reported_without_the_same_verified_zone)
{
    auto r = reads(true, accountObject(), true, "1200");
    r.zone_verified = false;
    const auto d = classifyReceiveDetails(r, kAccount);
    LOGOS_ASSERT_TRUE(d.state == ReceiveAccountState::Unknown);
    LOGOS_ASSERT_FALSE(d.exists);
    LOGOS_ASSERT_FALSE(d.balance.has_value());
    LOGOS_ASSERT_FALSE(d.initial_key.has_value());
    const auto json = field::receiveDetailsToJson(d, kAccount, "zone-1");
    LOGOS_ASSERT_EQ(json["zoneId"].get<std::string>(), std::string());
    LOGOS_ASSERT_EQ(json["code"].get<std::string>(), std::string("zone_unverified"));
    LOGOS_ASSERT_FALSE(json.contains("balance"));
    LOGOS_ASSERT_FALSE(json.contains("initialKey"));
}

LOGOS_TEST(receive_details_json_names_account_zone_and_state)
{
    const auto d = classifyReceiveDetails(reads(true, accountObject(), true, "0"), kAccount);
    const auto json = field::receiveDetailsToJson(d, kAccount, "zone-1");
    LOGOS_ASSERT_EQ(json["accountId"].get<std::string>(), kAccount);
    LOGOS_ASSERT_EQ(json["zoneId"].get<std::string>(), std::string("zone-1"));
    LOGOS_ASSERT_EQ(json["state"].get<std::string>(), std::string("known_zero"));
    LOGOS_ASSERT_EQ(json["balance"].get<std::string>(), std::string("0"));
    LOGOS_ASSERT_EQ(json["initialKey"].get<std::string>(), "00" + kCommitment);
    LOGOS_ASSERT_EQ(json["keyType"].get<std::string>(), std::string("schnorr"));
    LOGOS_ASSERT_FALSE(json.contains("keyCode"));
}

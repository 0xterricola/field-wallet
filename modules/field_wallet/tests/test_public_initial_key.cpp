#include <logos_test.h>

#include <string>

#include "public_initial_key.h"

namespace {

std::string repeat(const char* pair, int count)
{
    std::string out;
    for (int i = 0; i < count; ++i)
        out += pair;
    return out;
}

// LEZ v0.4.1 lee/state_machine/core/src/account.rs
// an_initial_key_gives_its_account_id: Schnorr commitment [7; 32] gives
// AccountId "N2k68narJVM21VGmt8V6nM5o9E38ASXxAwvLZzt7XjE" (Base58), whose
// 32 bytes are:
const char* kSevensAccount = "05632aee65b44d0049d2bdef740a5528d4174a379147586752b5a3943a7bf809";
// Python: sha256(P + sha256(S + c)) with P/S the upstream prefixes.
const char* kZerosAccount = "e666cd3bcd05908ab5672ea9bfb3a9d9a8c6d9ddcee1df08911e85f97741a25d";
const char* kAbAccount = "a3198bc9f3e6056445f0585bae8136da7c49911b28193783e6666759c8792853";

} // namespace

LOGOS_TEST(initial_key_derives_the_upstream_account_id)
{
    const auto sevens = field::detail::hex32(repeat("07", 32));
    LOGOS_ASSERT_TRUE(sevens.has_value());
    LOGOS_ASSERT_EQ(field::accountIdForInitialKey(field::kInitialKeyTypes[0], *sevens),
                    std::string(kSevensAccount));
    LOGOS_ASSERT_EQ(field::accountIdForInitialKey(field::kInitialKeyTypes[0],
                                                  *field::detail::hex32(repeat("00", 32))),
                    std::string(kZerosAccount));
    LOGOS_ASSERT_EQ(field::accountIdForInitialKey(field::kInitialKeyTypes[0],
                                                  *field::detail::hex32(repeat("ab", 32))),
                    std::string(kAbAccount));
}

LOGOS_TEST(initial_key_text_is_the_upstream_33_byte_encoding)
{
    // signing_key.rs: Display = hex of borsh(key_type, commitment); Schnorr = 0.
    const auto key = field::canonicalInitialKey(repeat("07", 32), kSevensAccount);
    LOGOS_ASSERT_TRUE(key.has_value());
    LOGOS_ASSERT_EQ(key->text, "00" + repeat("07", 32));
    LOGOS_ASSERT_EQ(key->text.size(), std::size_t(66));
    LOGOS_ASSERT_EQ(key->key_type, std::string("schnorr"));

    const auto zeros = field::canonicalInitialKey(repeat("00", 32), kZerosAccount);
    LOGOS_ASSERT_TRUE(zeros.has_value());
    LOGOS_ASSERT_EQ(zeros->text, std::string(66, '0'));

    // Account ids from the inventory may be either case.
    std::string upper(kAbAccount);
    for (char& c : upper)
        if (c >= 'a' && c <= 'f') c = static_cast<char>(c - 'a' + 'A');
    const auto ab = field::canonicalInitialKey(repeat("ab", 32), upper);
    LOGOS_ASSERT_TRUE(ab.has_value());
    LOGOS_ASSERT_EQ(ab->text, "00" + repeat("ab", 32));
}

LOGOS_TEST(initial_key_for_another_account_is_refused)
{
    // A valid commitment that does not derive the selected account (a stale
    // or misattributed answer) is never shown for it.
    LOGOS_ASSERT_FALSE(field::canonicalInitialKey(repeat("07", 32), kZerosAccount).has_value());
    LOGOS_ASSERT_FALSE(field::canonicalInitialKey(repeat("00", 32), kSevensAccount).has_value());
    // The commitment is not the account id.
    LOGOS_ASSERT_FALSE(field::canonicalInitialKey(kSevensAccount, kSevensAccount).has_value());
}

LOGOS_TEST(malformed_initial_key_inputs_are_refused)
{
    for (const std::string& commitment : {
             std::string(),
             repeat("07", 31),
             repeat("07", 33),
             "00" + repeat("07", 32),          // already typed: LEZ Core returns 32 bytes
             repeat("07", 31) + "0g",
             repeat("AB", 32),                  // LEZ serializes lowercase only
             repeat("07", 31) + " 7"}) {
        LOGOS_ASSERT_FALSE(field::canonicalInitialKey(commitment, kSevensAccount).has_value());
    }
    for (const std::string& account : {
             std::string(),
             std::string(kSevensAccount).substr(2),
             std::string(kSevensAccount) + "00",
             std::string(kSevensAccount).substr(1) + "z"}) {
        LOGOS_ASSERT_FALSE(field::canonicalInitialKey(repeat("07", 32), account).has_value());
    }
}

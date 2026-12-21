#include <logos_test.h>

#include "activity_native_transfer.h"

namespace {

using namespace field;
using D = NativeTransferDisposition;
using nlohmann::json;

const std::string sender = std::string(62, '0') + "01";
const std::string recipient = std::string(62, '0') + "02";
const std::string payer = std::string(62, '0') + "03";
const std::string prefix(31, '1');
const std::string amount = "01000000000020000000000000000000";

json transfer()
{
    return {
        {"type", "Public"},
        {"role", "user"},
        {"hash", std::string(64, 'a')},
        {"program_account_id", std::string(32, '1')},
        {"root_account_id", prefix + "2"},
        {"message", "00" + recipient + amount},
        {"fee", {{"payer", prefix + "4"}}},
        {"accounts", json::array({
            {{"account_id", prefix + "4"}, {"signer", true}},
            {{"account_id", prefix + "2"}, {"signer", true}}
        })}
    };
}

OwnedAccount owned(const std::string& id)
{
    return {id, AccountKind::Public};
}

} // namespace

LOGOS_TEST(activity_native_incoming_exact_intent)
{
    const auto decoded =
        decodeNativeTransfer(transfer(), {owned(recipient)});

    LOGOS_ASSERT_TRUE(decoded.disposition == D::Incoming);
    LOGOS_ASSERT_TRUE(decoded.intent.has_value());

    LOGOS_ASSERT_EQ(decoded.intent->sender, sender);
    LOGOS_ASSERT_EQ(decoded.intent->recipient, recipient);
    LOGOS_ASSERT_EQ(decoded.intent->amount_le16_hex, amount);
}

LOGOS_TEST(activity_native_outgoing_and_self_transfer)
{
    LOGOS_ASSERT_TRUE(
        decodeNativeTransfer(transfer(), {owned(sender)})
            .disposition == D::Outgoing);

    LOGOS_ASSERT_TRUE(
        decodeNativeTransfer(
            transfer(), {owned(sender), owned(recipient)})
            .disposition == D::SelfTransfer);
}

LOGOS_TEST(activity_native_fee_payer_is_not_sender)
{
    const auto result =
        decodeNativeTransfer(transfer(), {owned(payer)});

    LOGOS_ASSERT_TRUE(result.disposition == D::Unrelated);
    LOGOS_ASSERT_FALSE(result.intent.has_value());
}

LOGOS_TEST(activity_native_requires_root_actor)
{
    auto tx = transfer();
    tx.erase("root_account_id");

    LOGOS_ASSERT_TRUE(
        decodeNativeTransfer(tx, {owned(recipient)})
            .disposition == D::Malformed);
}

LOGOS_TEST(activity_native_excludes_other_programs_and_roles)
{
    auto tx = transfer();
    tx["program_account_id"] = prefix + "2";

    LOGOS_ASSERT_TRUE(
        decodeNativeTransfer(tx, {owned(recipient)})
            .disposition == D::Unsupported);

    tx = transfer();
    tx["role"] = "fee";

    LOGOS_ASSERT_TRUE(
        decodeNativeTransfer(tx, {owned(recipient)})
            .disposition == D::Unsupported);

    tx = transfer();
    tx["type"] = "PrivacyPreserving";

    LOGOS_ASSERT_TRUE(
        decodeNativeTransfer(tx, {owned(recipient)})
            .disposition == D::Unsupported);
}

LOGOS_TEST(activity_native_rejects_malformed_instruction)
{
    for (const auto& message : {
            std::string("00"),
            std::string("00") + recipient + amount + "00",
            std::string("00") + recipient + std::string(32, 'z'),
            std::string("ff") + recipient + amount}) {
        auto tx = transfer();
        tx["message"] = message;

        LOGOS_ASSERT_TRUE(
            decodeNativeTransfer(tx, {owned(recipient)})
                .disposition == D::Malformed);
    }

    auto tx = transfer();
    tx["message"] = "01" + amount;

    LOGOS_ASSERT_TRUE(
        decodeNativeTransfer(tx, {owned(recipient)})
            .disposition == D::Unsupported);

    tx["message"] = "02";

    LOGOS_ASSERT_TRUE(
        decodeNativeTransfer(tx, {owned(recipient)})
            .disposition == D::Unsupported);
}

LOGOS_TEST(activity_native_strict_account_identifiers)
{
    LOGOS_ASSERT_TRUE(
        activityAccountHex(prefix + "2").has_value());

    LOGOS_ASSERT_EQ(
        *activityAccountHex(prefix + "2"), sender);

    for (const auto& invalid : {
            std::string("2"),
            std::string(33, '1'),
            std::string(44, 'z'),
            prefix + "0",
            prefix + "2 "}) {
        LOGOS_ASSERT_FALSE(
            activityAccountHex(invalid).has_value());
    }
}

LOGOS_TEST(activity_native_preserves_full_u128)
{
    auto tx = transfer();
    tx["message"] =
        "00" + recipient + std::string(32, 'f');

    const auto result =
        decodeNativeTransfer(tx, {owned(recipient)});

    LOGOS_ASSERT_TRUE(result.intent.has_value());

    LOGOS_ASSERT_EQ(
        result.intent->amount_le16_hex,
        std::string(32, 'f'));

    // Decoding an instruction is not a claim of successful execution.
    tx["receipt"] = {{"success", false}};

    const auto reverted =
        decodeNativeTransfer(tx, {owned(recipient)});

    LOGOS_ASSERT_TRUE(reverted.disposition == D::Incoming);
    LOGOS_ASSERT_TRUE(reverted.intent.has_value());
}

LOGOS_TEST(activity_native_rejects_ambiguous_inventory)
{
    const OwnedAccount private_account{
        recipient, AccountKind::Private
    };

    LOGOS_ASSERT_TRUE(
        decodeNativeTransfer(transfer(), {private_account})
            .disposition == D::Unrelated);

    LOGOS_ASSERT_TRUE(
        decodeNativeTransfer(
            transfer(), {private_account, owned(recipient)})
            .disposition == D::Malformed);

    LOGOS_ASSERT_TRUE(
        decodeNativeTransfer(
            transfer(), {owned("invalid")})
            .disposition == D::Malformed);
}

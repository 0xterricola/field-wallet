// The installable Native Routes probe module (examples/native-routes-probe)
// compiled against a recording stand-in for Field's generated bindings:
// method names, argument checks, one Field call per proposal, private
// access only by its own request, no resend after an unclear reply. Mock
// evidence; the real module is exercised in a disposable Basecamp sandbox.

#include "../examples/native-routes-probe/src/native_routes_probe.cpp"

#include <iostream>

#include <nlohmann/json.hpp>

namespace {
int failures = 0, passed = 0;
void check(bool c, const char* label)
{
    if (c) { ++passed; return; }
    ++failures;
    std::cout << "FAIL: " << label << '\n';
}
nlohmann::json parse(const std::string& s) { return nlohmann::json::parse(s); }

const std::string kPublic(64, 'a'), kPrivate(64, 'b'), kPrivate2(64, 'c'), kOther(64, 'd'), kZone(64, 'e');
const std::string kConn = "0123456789abcdef0123456789abcdef";
} // namespace

int main()
{
    auto& f = probe_test::modules().field_wallet;
    NativeRoutesProbe probe;
    check(probe.name() == "native_routes_probe", "module name");
    check(parse(probe.connect("not-a-zone"))["error"] == "zone_invalid", "zone validated before any call");
    check(f.calls.empty(), "nothing sent for an invalid zone");
    check(parse(probe.propose("public_to_public", kPublic, kOther, "", "", "1"))["error"] == "not_connected",
          "no proposal before connecting");

    f.replies["connection"] = R"({"ok":true,"requestId":")" + kConn +
        R"(","capabilities":["account.identity.read","transaction.propose"],"status":"pending"})";
    f.replies["connection_status"] = R"({"ok":true,"requestId":")" + kConn + R"(","status":"approved"})";
    f.replies["accounts"] = R"({"ok":true,"accounts":[{"accountId":")" + kPublic + R"(","accountKind":"public"}]})";
    auto s = parse(probe.connect(kZone));
    check(s["ok"] == true && s["stage"] == "awaiting_connection", "public connection requested");
    check(f.lastArgs[0].find("account.private.access") == std::string::npos, "no private scope in the public request");
    s = parse(probe.refresh());
    check(s["stage"] == "connected" && s["publicAccounts"].size() == 1, "approved public account listed");

    check(parse(probe.propose("bogus", kPublic, kOther, "", "", "1"))["error"] == "route_invalid", "unknown route refused");
    check(parse(probe.propose("public_to_public", kPublic, kOther, "x", "", "1"))["error"] ==
          "keys_only_for_foreign_private", "keys refused on account routes");
    check(parse(probe.propose("public_to_foreign_private", kPublic, kOther, "x", "y", "1"))["error"] ==
          "recipient_must_be_empty_for_keys", "recipient refused on key routes");
    check(parse(probe.propose("private_to_public", kPrivate, kOther, "", "", "1"))["error"] ==
          "private_access_required", "private sender needs private access");

    f.replies["provider_propose_public_transfer"] = R"({"ok":true,"requestId":11})";
    const auto before = f.calls.size();
    s = parse(probe.propose("public_to_public", kPublic, kOther, "", "", "1000"));
    check(s["ok"] == true && s["lastRequestId"] == "11" && f.calls.size() == before + 1 &&
          f.calls.back() == "provider_propose_public_transfer", "one Field call per proposal");

    f.replies["connection"] = R"({"ok":true,"requestId":")" + kConn +
        R"(","capabilities":["account.identity.read","account.private.access","account.balance.read","transaction.propose"],"status":"pending"})";
    s = parse(probe.request_private_access());
    check(s["stage"] == "awaiting_private_access" &&
          f.lastArgs[0].find("account.private.access") != std::string::npos, "separate private-access request");
    f.replies["accounts"] = R"({"ok":true,"accounts":[{"accountId":")" + kPublic +
        R"(","accountKind":"public"},{"accountId":")" + kPrivate + R"(","accountKind":"private"},{"accountId":")" +
        kPrivate2 + R"(","accountKind":"private"}]})";
    s = parse(probe.refresh());
    check(s["privateAccounts"].size() == 2, "approved private accounts listed");

    f.replies["provider_propose_private_to_private_transfer"] = R"({"ok":true,"requestId":12})";
    s = parse(probe.propose("private_to_private", kPrivate, kPrivate2, "", "", "5"));
    check(s["lastRequestId"] == "12" && f.calls.back() == "provider_propose_private_to_private_transfer",
          "private route reaches its endpoint");

    std::string vpk;
    for (int i = 0; i < 384; ++i) vpk += "011000";
    vpk += std::string(64, 'a');
    f.replies["provider_propose_foreign_private_transfer"] = R"({"ok":true,"requestId":13})";
    s = parse(probe.propose("private_to_foreign_private", kPrivate, "", std::string(64, '4'), vpk, "7"));
    check(s["lastRequestId"] == "13" && f.lastArgs[2] == std::string(64, '4') + "\n" + vpk + "\n",
          "foreign private by public receive keys");
    f.replies["status"] = R"({"ok":true,"requestId":13,"status":"included","adopted":true,"txHash":")" +
        std::string(64, 'f') + R"("})";
    s = parse(probe.refresh_status());
    check(s["lastStatus"] == "included" &&
          s["recipientNote"].get<std::string>().find("must still receive") != std::string::npos,
          "included is never the recipient's receipt");

    f.replies["provider_propose_public_transfer"] = "garbled";
    const auto n = f.calls.size();
    s = parse(probe.propose("public_to_public", kPublic, kOther, "", "", "1"));
    check(s["ok"] == false && s["locked"] == true && f.calls.size() == n + 1, "unclear reply locks");
    s = parse(probe.propose("public_to_public", kPublic, kOther, "", "", "1"));
    check(s["error"] == "outcome_unknown_do_not_resend" && f.calls.size() == n + 1, "never resent");

    std::cout << (failures ? "FAILED: " : "PASS: ") << passed << " passed, " << failures << " failed\n";
    return failures == 0 ? 0 : 1;
}

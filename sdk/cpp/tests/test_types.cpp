#include <field/provider/types.hpp>

#include <cstdlib>
#include <iostream>
#include <limits>

using namespace field::provider;

static unsigned passed = 0;

static void check(bool result, const char* name)
{
    if (!result) {
        std::cerr << "FAIL: " << name << '\n';
        std::exit(1);
    }

    ++passed;
    std::cout << "PASS: " << name << '\n';
}

int main()
{
    check(api_version == 1, "API version");

    check(encodeAmountLe16Hex("0") == std::string(32, '0'),
          "zero amount");

    check(encodeAmountLe16Hex("1") ==
          "01000000000000000000000000000000",
          "one base unit");

    check(encodeAmountLe16Hex("256") ==
          "00010000000000000000000000000000",
          "little endian");

    check(encodeAmountLe16Hex("18446744073709551616") ==
          "00000000000000000100000000000000",
          "u64 overflow preserved as u128");

    check(encodeAmountLe16Hex(
              "340282366920938463463374607431768211455") ==
          std::string(32, 'f'),
          "maximum u128");

    check(!encodeAmountLe16Hex(
              "340282366920938463463374607431768211456"),
          "reject u128 overflow");

    check(!encodeTransferAmount("0"),
          "reject zero transfer");

    check(encodeTransferAmount("1").has_value(),
          "accept positive transfer");

    check(parseRequestId("9007199254740993") ==
          UINT64_C(9007199254740993),
          "identifier above JavaScript safe integer");

    check(parseRequestId("18446744073709551615") ==
          std::numeric_limits<std::uint64_t>::max(),
          "maximum u64 request identifier");

    check(!parseRequestId("18446744073709551616"),
          "reject request identifier overflow");

    for (const auto invalid :
         {"", "00", "01", "-1", "+1", "1.0", "1e3",
          " 1", "1 ", "0x10", "NaN"}) {
        check(!encodeAmountLe16Hex(invalid),
              "reject malformed amount");

        check(!parseRequestId(invalid),
              "reject malformed identifier");
    }

    std::cout << "PASS: " << passed << '/'
              << passed << " assertions\n";
}

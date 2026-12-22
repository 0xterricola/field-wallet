#include <field/provider/contract.hpp>

#include <cstdlib>
#include <iostream>

using namespace field::provider;

static unsigned passed = 0;

static void check(bool condition, const char* name)
{
    if (!condition) {
        std::cerr << "FAIL: " << name << '\n';
        std::exit(1);
    }

    ++passed;
    std::cout << "PASS: " << name << '\n';
}

int main()
{
    check(capabilityName(Capability::AccountIdentityRead) ==
          "account.identity.read", "identity capability");

    check(capabilityName(Capability::AccountBalanceRead) ==
          "account.balance.read", "balance capability");

    check(capabilityName(Capability::TransactionPropose) ==
          "transaction.propose", "proposal capability");

    check(capabilityName(Capability::PublicProgramPropose) ==
          "public_program.propose", "Field's own program capability name");
    check(canonicalCapabilities({Capability::PublicProgramPropose, Capability::TransactionPropose,
          Capability::AccountIdentityRead, Capability::AccountBalanceRead}).has_value(),
          "all four distinct capabilities accepted");

    check(!capabilityName(static_cast<Capability>(999)),
          "unknown capability refused");

    const std::string sender(64, 'a');
    const std::string recipient(64, 'b');

    check(canonicalAccountId(sender),
          "canonical account accepted");

    for (const auto& invalid : {
             std::string(),
             std::string(63, 'a'),
             std::string(65, 'a'),
             std::string(64, 'g'),
             std::string(64, 'A'),
             std::string(64, ' ')}) {
        check(!canonicalAccountId(invalid),
              "noncanonical account refused");
    }

    const std::pair<TransferRoute, std::string_view> routes[] = {
        {TransferRoute::PublicToPublic,
         "provider_propose_public_transfer"},
        {TransferRoute::PublicToPrivate,
         "provider_propose_public_to_private_transfer"},
        {TransferRoute::PrivateToPublic,
         "provider_propose_private_to_public_transfer"},
        {TransferRoute::PrivateToPrivate,
         "provider_propose_private_to_private_transfer"}
    };

    for (const auto& [route, method] : routes) {
        const auto result = encodeNativeTransfer({
            route, sender, recipient,
            "340282366920938463463374607431768211455",
            std::string(64, 'e')
        });

        const auto* wire =
            std::get_if<WireNativeTransfer>(&result);

        check(wire != nullptr, "valid transfer intent");
        check(wire->method == method, "correct route mapping");
        check(wire->sender == sender, "sender preserved");
        check(wire->recipient == recipient, "recipient preserved");
        check(wire->amountLe16Hex == std::string(32, 'f'),
              "full-width amount preserved");
        check(wire->zoneId == std::string(64, 'e'), "zone preserved");
    }

    for (const auto invalid : {
             "", "0", "-1", "01", "1.5", "1e18",
             "340282366920938463463374607431768211456"}) {
        const auto result = encodeNativeTransfer({
            TransferRoute::PublicToPublic,
            sender, recipient, invalid, std::string(64, 'e')
        });

        const auto* error = std::get_if<Error>(&result);

        check(error && error->kind == ErrorKind::InvalidInput,
              "invalid transfer amount refused");
    }

    check(std::holds_alternative<Error>(
              encodeNativeTransfer({
                  static_cast<TransferRoute>(999),
                  sender, recipient, "1", std::string(64, 'e')
              })),
          "unknown transfer route refused");

    check(std::holds_alternative<Error>(
              encodeNativeTransfer({
                  TransferRoute::PublicToPublic,
                  "invalid", recipient, "1", std::string(64, 'e')
              })),
          "invalid sender refused");

    check(std::holds_alternative<Error>(
              encodeNativeTransfer({
                  TransferRoute::PublicToPublic,
                  sender, "invalid", "1", std::string(64, 'e')
              })),
          "invalid recipient refused");

    for (const auto& zone : {std::string(), std::string(64, 'E'), std::string(63, 'e'),
                            std::string(64, 'g')})
        check(std::holds_alternative<Error>(
                  encodeNativeTransfer({TransferRoute::PublicToPublic,
                                        sender, recipient, "1", zone})),
              "missing or noncanonical zone refused");

    check(TransactionStatus::Included !=
          TransactionStatus::Succeeded,
          "inclusion distinct from success");

    check(TransactionStatus::Indeterminate !=
          TransactionStatus::ExecutionFailed,
          "uncertainty distinct from failure");

    std::cout << "PASS: " << passed << '/'
              << passed << " assertions\n";
}

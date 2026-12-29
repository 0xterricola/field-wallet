#pragma once

#include "contract.hpp"

namespace field::provider {

// Instantiate with generated LogosModules and logos::CallError.
// The application owns the authenticated module context.
// Synchronous calls must not run on the application's UI thread.
//
// Every member calls a provider_* method that Field's module declares
// (modules/field_wallet/src/field_wallet_module.h), with the same arguments.
// Two checks keep it that way, neither of them a hand-written mock:
//   - sdk/cpp/tests/test_field_interface.cpp instantiates every member
//     against a mirror generated from Field's header at configure time;
//   - the example modules instantiate every member against the bindings the
//     Logos module builder generates from Field.
template<typename Modules, typename CallError>
class LogosTransport {
public:
    explicit LogosTransport(Modules& modules)
        : modules_(modules) {}

    std::optional<std::string>
    requestCapability(std::string_view capability)
    {
        return call([&](auto* error) {
            return modules_.field_wallet.provider_request_capability(
                std::string(capability), error);
        });
    }

    std::optional<std::string>
    requestConnection(std::string_view capabilities)
    {
        return call([&](auto* error) {
            return modules_.field_wallet.provider_request_connection(
                std::string(capabilities), error);
        });
    }

    std::optional<std::string>
    getConnectionStatus(std::string_view id)
    {
        return call([&](auto* error) {
            return modules_.field_wallet.provider_get_connection_status(
                std::string(id), error);
        });
    }

    std::optional<std::string> getAccounts()
    {
        return call([&](auto* error) {
            return modules_.field_wallet.provider_get_accounts(error);
        });
    }


    std::optional<std::string>
    getBalance(std::string_view accountId)
    {
        return call([&](auto* error) {
            return modules_.field_wallet.provider_get_balance(
                std::string(accountId), error);
        });
    }

    std::optional<std::string> getPublicTokenBalance(const PublicToken& asset)
    {
        if constexpr (requires { modules_.field_wallet.provider_get_public_token_balance(
                asset.accountId,asset.zoneId,asset.programId,asset.definitionId,nullptr); }) {
            return call([&](auto* error) {
                return modules_.field_wallet.provider_get_public_token_balance(
                    asset.accountId,asset.zoneId,asset.programId,asset.definitionId,error);
            });
        }
        return std::nullopt;
    }

    std::optional<std::string> getPublicTokenHoldings(const PublicToken& asset)
    {
        if constexpr (requires { modules_.field_wallet.provider_get_public_token_holdings(
                asset.accountId,asset.zoneId,asset.programId,asset.definitionId,nullptr); }) {
            return call([&](auto* error){return modules_.field_wallet.provider_get_public_token_holdings(
                asset.accountId,asset.zoneId,asset.programId,asset.definitionId,error);});
        }
        return std::nullopt;
    }

    std::optional<std::string> proposeProgramCall(const ProgramIntent& intent)
    {
        return call([&](auto* error) {
            return modules_.field_wallet.provider_propose_program_call(
                intent.selectedAccount, intent.zoneId, intent.programId,
                intent.instructionHex, error);
        });
    }

    std::optional<std::string>
    getTransactionStatus(std::uint64_t id)
    {
        return call([&](auto* error) {
            return modules_.field_wallet.provider_get_transaction_status(
                id, error);
        });
    }

    std::optional<std::string>
    attachProgramIdl(std::uint64_t id, std::string_view idlHex)
    {
        return call([&](auto* error) {
            return modules_.field_wallet.provider_attach_program_idl(
                id, std::string(idlHex), error);
        });
    }

    std::optional<std::string> getPendingProgramCall(std::string_view programId)
    {
        return call([&](auto* error) {
            return modules_.field_wallet.provider_get_my_pending_program_call(
                std::string(programId), error);
        });
    }

    std::optional<std::string>
    propose(const WireNativeTransfer& transfer)
    {
        return call([&](auto* error) -> std::string {
            auto& wallet = modules_.field_wallet;

            const auto& from = transfer.sender;
            const auto& to = transfer.recipient;
            const auto& amount = transfer.amountLe16Hex;

            if (transfer.method == "provider_propose_public_transfer")
                return wallet.provider_propose_public_transfer(
                    from, transfer.zoneId, to, amount, error);

            if (transfer.method == "provider_propose_public_to_private_transfer")
                return wallet.provider_propose_public_to_private_transfer(
                    from, transfer.zoneId, to, amount, error);

            if (transfer.method == "provider_propose_private_to_public_transfer")
                return wallet.provider_propose_private_to_public_transfer(
                    from, transfer.zoneId, to, amount, error);

            if (transfer.method == "provider_propose_private_to_private_transfer")
                return wallet.provider_propose_private_to_private_transfer(
                    from, transfer.zoneId, to, amount, error);

            // `to` is the recipient's public receive keys (share text).
            if (transfer.method == "provider_propose_foreign_private_transfer")
                return wallet.provider_propose_foreign_private_transfer(
                    from, transfer.zoneId, to, amount, error);

            return {};
        });
    }

private:
    template<typename Operation>
    static std::optional<std::string> call(Operation operation)
    {
        try {
            CallError error;
            auto result = operation(&error);

            if (!error.ok() || result.empty())
                return std::nullopt;

            return result;
        } catch (...) {
            // Never return unfiltered transport diagnostics.
            return std::nullopt;
        }
    }

    Modules& modules_;
};

} // namespace field::provider

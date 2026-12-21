#pragma once

#include "contract.hpp"

namespace field::provider {

// Instantiate with generated LogosModules and logos::CallError.
// The application owns the authenticated module context.
// Synchronous calls must not run on the application's UI thread.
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

    std::optional<std::string> disconnect()
    {
        return call([&](auto* error) {
            return modules_.field_wallet.provider_disconnect(error);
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

    std::optional<std::string>
    getPublicActorState(const PublicActorQuery& query)
    {
        return call([&](auto* error) {
            return modules_.field_wallet.provider_get_public_actor_state(
                query.connectionAccountId, query.accountId,
                query.programId, query.zoneId, error);
        });
    }

    std::optional<std::string>
    verifyProgramSource(const ProgramSourceQuery& query)
    {
        return call([&](auto* error) {
            return modules_.field_wallet.provider_verify_program_source(
                query.connectionAccountId,
                query.programId,
                query.zoneId,
                error);
        });
    }

    std::optional<std::string> proposePublicProgram(const PublicProgramIntent& intent,
                                                    const std::string& accountsJson)
    {
        return call([&](auto* error) {
            return modules_.field_wallet.provider_propose_public_program(
                intent.selectedAccount, intent.programId, intent.zoneId,
                accountsJson, intent.instructionHex, error);
        });
    }

    std::optional<std::string> proposeTestimonial(const TestimonialIntent& intent)
    {
        return call([&](auto* error) {
            return modules_.field_wallet.provider_propose_testimonial(
                intent.selectedAccount, intent.zoneId, intent.text,
                intent.username, error);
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

    std::optional<std::string> getPendingTestimonial()
    {
        return call([&](auto* error) {
            return modules_.field_wallet.provider_get_my_pending_testimonial(error);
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
                    from, to, amount, error);

            if (transfer.method == "provider_propose_public_to_private_transfer")
                return wallet.provider_propose_public_to_private_transfer(
                    from, to, amount, error);

            if (transfer.method == "provider_propose_private_to_public_transfer")
                return wallet.provider_propose_private_to_public_transfer(
                    from, to, amount, error);

            if (transfer.method == "provider_propose_private_to_private_transfer")
                return wallet.provider_propose_private_to_private_transfer(
                    from, to, amount, error);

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

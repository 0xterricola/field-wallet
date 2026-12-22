#pragma once

// Balance reader: a minimal third-party app flow on the Field Provider SDK.
// It needs no Testimonial or program access and asks for the least it uses:
//
//   connect (identity + balance) -> the user approves in Field's Connected
//   apps and picks one public account -> list it -> read its balance.
//
// It never asks for program proposals or transfers, never signs, never
// retries an unclear reply, and drops its state when Field reports that the
// grant is gone (revoked, disconnected, or another wallet or zone).
// Independent of Qt and the Logos runtime; a Basecamp module drives it with
// field::provider::Client<LogosTransport<...>>.

#include <string>
#include <variant>
#include <vector>

#if __has_include("../../include/field/provider/client.hpp")
#include "../../include/field/provider/client.hpp"
#else
#include <field/provider/client.hpp>
#endif

namespace field::balance_reader {

using provider::Account;
using provider::AccountKind;
using provider::Capability;
using provider::ConnectionStatus;
using provider::Error;
using provider::ErrorKind;
using provider::NativeBalance;

enum class Stage { Idle, AwaitingConnection, Connected };

template<typename Client>
class BalanceReaderFlow {
public:
    // Least privilege: identity and balance only.
    static std::vector<Capability> scopes()
    {
        return {Capability::AccountIdentityRead, Capability::AccountBalanceRead};
    }

    explicit BalanceReaderFlow(Client& client) : client_(client) {}

    Stage stage() const { return stage_; }
    const std::string& lastError() const { return error_; }
    const std::vector<std::string>& accounts() const { return accounts_; }
    const std::string& balance() const { return balance_; }

    bool connect()
    {
        if (stage_ != Stage::Idle)
            return fail("already_connecting");
        const auto ack = client_.requestConnection(scopes());
        if (const auto* e = std::get_if<Error>(&ack))
            return fail(e->code);   // UnknownOutcome: do not resend; refresh later
        connection_id_ = std::get<1>(ack).requestId;
        stage_ = Stage::AwaitingConnection;
        return ok();
    }

    // Read-only; call when the user says they approved (or on a timer).
    bool refreshConnection()
    {
        if (stage_ != Stage::AwaitingConnection)
            return fail("not_awaiting_connection");
        const auto outcome = client_.getConnectionStatus(connection_id_);
        if (const auto* e = std::get_if<Error>(&outcome))
            return fail(e->code);
        switch (std::get<1>(outcome).status) {
        case ConnectionStatus::Pending:
            return ok();
        case ConnectionStatus::Approved:
            stage_ = Stage::Connected;
            return loadAccounts();
        case ConnectionStatus::Rejected:
        case ConnectionStatus::Expired:
            reset();
            return fail("connection_not_approved");
        }
        return fail("connection_not_approved");
    }

    // The one public account the user granted (empty once revoked).
    bool loadAccounts()
    {
        if (stage_ != Stage::Connected)
            return fail("not_connected");
        const auto listed = client_.getAccounts();
        if (const auto* e = std::get_if<Error>(&listed))
            return fail(e->code);
        accounts_.clear();
        for (const Account& account : std::get<1>(listed))
            if (account.kind == AccountKind::Public)
                accounts_.push_back(account.accountId);
        if (accounts_.empty()) {
            reset();
            return fail("no_granted_account");
        }
        return ok();
    }

    bool readBalance(const std::string& account)
    {
        balance_.clear();
        if (stage_ != Stage::Connected)
            return fail("not_connected");
        bool granted = false;
        for (const auto& id : accounts_)
            granted = granted || id == account;
        if (!granted)
            return fail("account_not_granted");
        const auto read = client_.getBalance(account);
        if (const auto* e = std::get_if<Error>(&read)) {
            if (e->code == "permission_denied")
                reset();            // revoked or out of scope: reconnect explicitly
            return fail(e->code);
        }
        balance_ = std::get<NativeBalance>(read).amountBaseUnits;
        return ok();
    }

private:
    void reset()
    {
        stage_ = Stage::Idle;
        connection_id_.clear();
        accounts_.clear();
        balance_.clear();
    }
    bool ok() { error_.clear(); return true; }
    bool fail(std::string code) { error_ = std::move(code); return false; }

    Client& client_;
    Stage stage_ = Stage::Idle;
    std::string connection_id_, error_, balance_;
    std::vector<std::string> accounts_;
};

} // namespace field::balance_reader

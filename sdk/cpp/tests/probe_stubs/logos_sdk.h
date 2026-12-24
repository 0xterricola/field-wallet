#pragma once
// Test stand-in for the generated Logos bindings of Field (field_wallet):
// the same method shapes the transport calls, recording each call.
#include <cstdint>
#include <map>
#include <string>
#include <vector>

namespace logos {
struct CallError {
    bool failed = false;
    bool ok() const { return !failed; }
};
} // namespace logos

struct ProbeField {
    std::map<std::string, std::string> replies;
    std::vector<std::string> calls;
    std::vector<std::string> lastArgs;
    std::string reply(const std::string& method, std::vector<std::string> args, logos::CallError* e)
    {
        calls.push_back(method);
        lastArgs = std::move(args);
        if (!replies.contains(method)) { e->failed = true; return {}; }
        return replies[method];
    }
    std::string provider_request_capability(const std::string& c, logos::CallError* e) { return reply("capability", {c}, e); }
    std::string provider_request_connection(const std::string& c, logos::CallError* e) { return reply("connection", {c}, e); }
    std::string provider_get_connection_status(const std::string& id, logos::CallError* e) { return reply("connection_status", {id}, e); }
    std::string provider_get_accounts(logos::CallError* e) { return reply("accounts", {}, e); }
    std::string provider_get_balance(const std::string& a, logos::CallError* e) { return reply("balance", {a}, e); }
    std::string provider_propose_program_call(const std::string& a, const std::string& z, const std::string& p,
                                              const std::string& i, logos::CallError* e) { return reply("program_call", {a, z, p, i}, e); }
    std::string provider_get_my_pending_program_call(const std::string& p, logos::CallError* e) { return reply("pending", {p}, e); }
    std::string provider_attach_program_idl(std::uint64_t id, const std::string& h, logos::CallError* e) { return reply("attach_idl", {std::to_string(id), h}, e); }
    std::string provider_get_transaction_status(std::uint64_t id, logos::CallError* e) { return reply("status", {std::to_string(id)}, e); }
#define T(name) std::string name(const std::string& a, const std::string& z, const std::string& r, \
                                 const std::string& m, logos::CallError* e) { return reply(#name, {a, z, r, m}, e); }
    T(provider_propose_public_transfer)
    T(provider_propose_public_to_private_transfer)
    T(provider_propose_private_to_public_transfer)
    T(provider_propose_private_to_private_transfer)
    T(provider_propose_foreign_private_transfer)
#undef T
};

struct LogosModules { ProbeField field_wallet; };

namespace probe_test {
inline LogosModules& modules() { static LogosModules m; return m; }
} // namespace probe_test

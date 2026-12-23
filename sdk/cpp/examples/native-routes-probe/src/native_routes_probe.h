#pragma once

#include <memory>
#include <mutex>
#include <string>

#include "logos_module_context.h"

// Native Routes acceptance probe (disposable sandboxes only, never
// catalogued). A thin module over the Native Routes worked flow
// (sdk/cpp/examples/native-routes): it asks Field for a public connection,
// then separately for private-account access, and proposes one transfer per
// call on any native route. Every proposal is reviewed, fee-checked and
// approved in Field (Requests -> Review in Send); the probe never signs,
// never submits and never resends an unclear reply. Every method returns
// compact JSON: {ok, stage, zone, publicAccounts, privateAccounts,
// lastRequestId, lastStatus, recipientNote, locked[, error]}.
class NativeRoutesProbe : public LogosModuleContext {
public:
    NativeRoutesProbe();
    ~NativeRoutesProbe();
    std::string name() const;
    std::string version() const;

    // zone_id: the open wallet's verified zone (64 lowercase hex).
    std::string connect(const std::string& zone_id);
    std::string request_private_access();
    std::string refresh();
    // route: public_to_public, public_to_private, public_to_foreign_private,
    // private_to_private, private_to_public or private_to_foreign_private.
    // Foreign private routes take the two public receive keys and an empty
    // recipient; the others take the recipient account and empty keys.
    std::string propose(const std::string& route, const std::string& sender,
                        const std::string& recipient, const std::string& nullifier_public_key,
                        const std::string& viewing_public_key, const std::string& amount_base_units);
    std::string refresh_status();
    std::string state();

private:
    struct Impl;
    template<typename Step> std::string run(Step step);
    std::unique_ptr<Impl> impl_;
    std::mutex mutex_;
};

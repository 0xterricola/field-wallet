#pragma once

// TEST-ONLY Logos core module for the B6 native regression (B1). Never part of
// a release package, catalog or Field dependency. See README.md.

#include <atomic>
#include <string>
#include <thread>

#include "logos_module_context.h"
#include "probe_gate.h"

class FieldB1Probe : public LogosModuleContext {
public:
    FieldB1Probe();
    ~FieldB1Probe();

    std::string name() const;
    std::string version() const;

    /// The probe's recorded outcome codes (JSON), or {"active":false,...}.
    std::string probe_result();

protected:
    void onContextReady() override;

private:
    void run(field_b1_probe::GateResult gate, std::string password);
    void publish();

    std::string result_ = "{\"active\":false,\"reason\":\"not_started\"}";
    std::string result_file_;
    std::thread worker_;
};

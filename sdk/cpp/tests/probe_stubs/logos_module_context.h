#pragma once
// Test stand-in for the Logos module context: hands the probe the
// recording Field below instead of the generated runtime bindings.
#include "logos_sdk.h"
class LogosModuleContext {
public:
    virtual ~LogosModuleContext() = default;
    LogosModules& modules() { return probe_test::modules(); }
};

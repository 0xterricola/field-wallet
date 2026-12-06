#include "field_b1_probe.h"

#include <chrono>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <mutex>

#include <nlohmann/json.hpp>

#include "logos_sdk.h"
#include "probe_gate.h"

namespace {

std::mutex g_mutex;

// Only the outcome code of a Field answer is kept; a path or any other value
// is never recorded (discloses_path says whether one was present).
nlohmann::json fieldOutcome(const std::string& raw, const logos::CallError& err)
{
    nlohmann::json o;
    o["call_ok"] = err.ok();
    if (!err.ok())
        o["call_error"] = err.code;
    const auto parsed = nlohmann::json::parse(raw, nullptr, false);
    if (parsed.is_object()) {
        o["ok"] = parsed.value("ok", false);
        o["code"] = parsed.value("code", std::string());
        o["discloses_path"] = parsed.contains("path") || parsed.contains("file") ||
            raw.find("display-metadata") != std::string::npos ||
            raw.find("storage.json") != std::string::npos;
    } else {
        o["ok"] = false;
        o["code"] = "unparsed_response";
        o["discloses_path"] = raw.find('/') != std::string::npos;
    }
    return o;
}

} // namespace

FieldB1Probe::FieldB1Probe() = default;

FieldB1Probe::~FieldB1Probe()
{
    if (worker_.joinable())
        worker_.join();
}

std::string FieldB1Probe::name() const { return "field_b1_probe"; }
std::string FieldB1Probe::version() const { return "0.0.1-test"; }

std::string FieldB1Probe::probe_result()
{
    std::lock_guard<std::mutex> lock(g_mutex);
    return result_;
}

void FieldB1Probe::publish()
{
    if (result_file_.empty())
        return;
    const std::string tmp = result_file_ + ".tmp";
    {
        std::ofstream out(tmp, std::ios::trunc);
        out << result_ << "\n";
        if (!out)
            return;
    }
    std::error_code ec;
    std::filesystem::rename(tmp, result_file_, ec);
}

void FieldB1Probe::onContextReady()
{
    field_b1_probe::GateInput in;
    in.enable = std::getenv("FIELD_B1_PROBE");
    in.fixture = std::getenv("FIELD_B1_PROBE_FIXTURE");
    in.password = std::getenv("FIELD_B1_PROBE_PASSWORD");
    in.instance_path = instancePersistencePath();
    const auto gate = field_b1_probe::evaluateGate(in);

    nlohmann::json r;
    r["probe"] = "field_b1_probe";
    r["active"] = gate.active;
    r["reason"] = gate.reason;
    {
        std::lock_guard<std::mutex> lock(g_mutex);
        result_ = r.dump();
        // Write the result only inside a confirmed sandbox profile.
        if (!gate.sandbox.empty() && !instancePersistencePath().empty()) {
            std::error_code ec;
            std::filesystem::create_directories(instancePersistencePath(), ec);
            if (!ec)
                result_file_ = (std::filesystem::path(instancePersistencePath()) / "b1-probe-result.json").string();
            publish();
        }
    }
    std::cerr << "field_b1_probe: active=" << (gate.active ? "true" : "false")
              << " reason=" << gate.reason << std::endl;
    if (!gate.active)
        return;
    // The worker gets the canonical fixture path the gate accepted, never the
    // raw environment value.
    worker_ = std::thread([this, gate, password = std::string(in.password)] { run(gate, password); });
}

void FieldB1Probe::run(field_b1_probe::GateResult gate, std::string password)
{
    using namespace std::chrono_literals;
    const std::string config = (gate.fixture / "config.json").string();
    const std::string storage = (gate.fixture / "storage.json").string();

    nlohmann::json r = nlohmann::json::parse(probe_result());
    auto record = [&](const char* step, nlohmann::json value) {
        std::lock_guard<std::mutex> lock(g_mutex);
        r["steps"][step] = std::move(value);
        result_ = r.dump();
        publish();
        std::cerr << "field_b1_probe: step=" << step << " " << r["steps"][step].dump() << std::endl;
    };

    // 1. LEZ Core reachable, with no wallet open (a fresh LEZ session).
    std::string sequencer;
    logos::CallError err;
    for (int i = 0; i < 30; ++i) {
        err.clear();
        sequencer = modules().lez_core.get_sequencer_addr(&err, 5000);
        if (err.ok())
            break;
        std::this_thread::sleep_for(1s);
    }
    record("lez_before", {{"call_ok", err.ok()}, {"wallet_open", err.ok() && !sequencer.empty()}});
    if (!err.ok() || !sequencer.empty()) {
        record("done", {{"completed", false}, {"why", err.ok() ? "lez_session_not_fresh" : "lez_unreachable"}});
        return;
    }

    // 2. Hold the disposable fixture copy open in LEZ Core, as another app
    //    would. Never saved, never written: open only. Re-check the accepted
    //    fixture immediately before handing its paths to LEZ Core.
    if (const std::string why = field_b1_probe::revalidateFixture(gate); !why.empty()) {
        record("fixture_recheck", {{"ok", false}, {"reason", why}});
        record("done", {{"completed", false}, {"why", "fixture_recheck_failed"}});
        return;
    }
    record("fixture_recheck", {{"ok", true}});
    err.clear();
    const int64_t rc = modules().lez_core.open(config, storage, password, true, &err, 60000);
    nlohmann::json open_step{{"call_ok", err.ok()}, {"rc", rc}};
    if (!err.ok())
        open_step["call_error"] = err.code;
    record("lez_open", open_step);
    err.clear();
    sequencer = modules().lez_core.get_sequencer_addr(&err, 5000);
    record("lez_after", {{"call_ok", err.ok()}, {"wallet_open", err.ok() && !sequencer.empty()}});
    if (!err.ok() || rc != 0 || sequencer.empty()) {
        record("done", {{"completed", false}, {"why", "fixture_not_held"}});
        return;
    }

    // 3. Unauthorized native-module requests to Field (this module is not
    //    field_wallet_ui). Field must refuse both; nothing may be created.
    err.clear();
    const std::string location = modules().field_wallet.wallet_display_metadata_location(&err, 10000);
    record("field_metadata_location", fieldOutcome(location, err));
    err.clear();
    const std::string created = modules().field_wallet.wallet_create_named("b1-probe", password, "", &err, 30000);
    record("field_create_named", fieldOutcome(created, err));
    err.clear();
    const std::string status = modules().field_wallet.wallet_status(&err, 10000);
    record("field_status", fieldOutcome(status, err));

    record("done", {{"completed", true}, {"holding_fixture", true}});
}

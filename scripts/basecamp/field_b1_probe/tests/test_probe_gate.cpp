// Plain C++17 unit test for the probe's confinement gate (no Logos SDK).
//   c++ -std=c++17 -I../src test_probe_gate.cpp -o t && ./t
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <string>
#include <unistd.h>
#include "probe_gate.h"

namespace fs = std::filesystem;
using field_b1_probe::evaluateGate;
using field_b1_probe::GateInput;

static int failures = 0;
#define EXPECT(cond, what) do { if (!(cond)) { std::printf("FAIL %s\n", what); ++failures; } else std::printf("ok   %s\n", what); } while (0)

static void touch(const fs::path& p, const std::string& text = "x") { std::ofstream(p) << text << "\n"; }

int main()
{
    const fs::path root = fs::temp_directory_path() / ("b1gate-" + std::to_string(::getpid()));
    fs::remove_all(root);
    const fs::path sbx = root / "sbx";
    const fs::path inst = sbx / "profile/module_data/field_b1_probe/i1";
    const fs::path fix = sbx / "b1-fixture";
    fs::create_directories(inst); fs::create_directories(fix);
    touch(sbx / ".field-basecamp-sandbox", "field-basecamp-sandbox");
    touch(fix / ".field-b1-disposable"); touch(fix / "config.json"); touch(fix / "storage.json");
    const std::string fixs = fix.string();

    GateInput in{"1", fixs.c_str(), "pw", inst.string()};
    EXPECT(evaluateGate(in).active, "enabled inside a marked sandbox with a marked fixture copy");

    {   // Revalidation just before open: the worker uses the accepted canonical path.
        using field_b1_probe::revalidateFixture;
        const auto gate = evaluateGate(in);
        EXPECT(gate.fixture == fs::canonical(fix), "worker receives the canonical fixture path");
        EXPECT(revalidateFixture(gate).empty(), "revalidation passes when nothing changed");

        fs::remove(fix / ".field-b1-disposable");
        EXPECT(revalidateFixture(gate) == "fixture_not_disposable_copy", "revalidation catches a removed marker");
        touch(fix / ".field-b1-disposable");

        const fs::path moved = sbx / "moved-fixture";
        fs::rename(fix, moved);
        fs::create_directory_symlink(moved, fix);
        EXPECT(revalidateFixture(gate) == "fixture_path_not_plain", "revalidation catches a fixture swapped for a symlink");
        fs::remove(fix);
        fs::rename(moved, fix);
        EXPECT(revalidateFixture(gate).empty(), "revalidation passes again once restored");

        touch(sbx / ".field-basecamp-sandbox", "gone");
        EXPECT(revalidateFixture(gate) == "sandbox_marker_gone", "revalidation catches a removed sandbox marker");
        touch(sbx / ".field-basecamp-sandbox", "field-basecamp-sandbox");

        auto inactive = gate; inactive.active = false;
        EXPECT(revalidateFixture(inactive) == "gate_not_active", "nothing to revalidate for an inactive gate");
    }

    GateInput off = in; off.enable = nullptr;
    EXPECT(evaluateGate(off).reason == "not_enabled", "inert without FIELD_B1_PROBE=1");
    off.enable = "true";
    EXPECT(!evaluateGate(off).active, "only the exact value 1 enables it");

    GateInput np = in; np.password = "";
    EXPECT(evaluateGate(np).reason == "no_password", "needs the disposable password");

    const fs::path real = root / "home/profile/module_data/field_b1_probe/i1";
    fs::create_directories(real);
    GateInput outside = in; outside.instance_path = real.string();
    EXPECT(evaluateGate(outside).reason == "not_in_validation_sandbox", "inert in an unmarked (real) profile");

    touch(sbx / ".field-basecamp-sandbox", "something-else");
    EXPECT(evaluateGate(in).reason == "not_in_validation_sandbox", "marker text must match");
    touch(sbx / ".field-basecamp-sandbox", "field-basecamp-sandbox");

    const fs::path elsewhere = root / "wallet";
    fs::create_directories(elsewhere);
    touch(elsewhere / ".field-b1-disposable"); touch(elsewhere / "config.json"); touch(elsewhere / "storage.json");
    const std::string es = elsewhere.string();
    GateInput ext = in; ext.fixture = es.c_str();
    EXPECT(evaluateGate(ext).reason == "fixture_outside_sandbox", "refuses a wallet outside the sandbox");

    const fs::path inprofile = sbx / "profile/module_data/lez_core/x/wallet";
    fs::create_directories(inprofile);
    touch(inprofile / ".field-b1-disposable"); touch(inprofile / "config.json"); touch(inprofile / "storage.json");
    const std::string ips = inprofile.string();
    GateInput prof = in; prof.fixture = ips.c_str();
    EXPECT(evaluateGate(prof).reason == "fixture_outside_sandbox", "refuses a wallet inside the profile (not a copy)");

    fs::remove(fix / ".field-b1-disposable");
    EXPECT(evaluateGate(in).reason == "fixture_not_disposable_copy", "needs the disposable-copy marker");
    touch(fix / ".field-b1-disposable");

    const fs::path link = sbx / "link-fixture";
    fs::create_directory_symlink(elsewhere, link);
    const std::string ls = link.string();
    GateInput sym = in; sym.fixture = ls.c_str();
    EXPECT(evaluateGate(sym).reason == "fixture_path_not_plain", "refuses a symlinked fixture path");

    fs::remove(fix / "storage.json");
    fs::create_symlink(elsewhere / "storage.json", fix / "storage.json");
    EXPECT(evaluateGate(in).reason == "fixture_not_disposable_copy", "refuses a symlinked storage.json");

    GateInput rel = in; rel.fixture = "b1-fixture";
    EXPECT(evaluateGate(rel).reason == "fixture_path_not_plain", "refuses a relative fixture path");

    fs::remove_all(root);
    std::printf("%s (%d failures)\n", failures ? "FAILED" : "PASSED", failures);
    return failures ? 1 : 0;
}

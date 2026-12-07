#!/usr/bin/env python3
"""The testnet activation session and package stay narrowly scoped (static checks)."""
import os, re, unittest

WT = os.path.abspath(os.path.join(os.path.dirname(__file__), "..", "..", ".."))


def read(rel):
    with open(os.path.join(WT, rel)) as f:
        return f.read()


class TestnetSession(unittest.TestCase):
    def setUp(self):
        self.sandbox = read("scripts/basecamp/sandbox.sh")

    def test_zone_matches_the_reviewed_testnet_pin(self):
        pins = read("modules/field_wallet/src/zone_binding.h")
        m = re.search(r'\{"lez-testnet",\s*"[^"]+",\s*"([0-9a-f]{64})",\s*"([0-9a-f]{64})",\s*"([0-9a-f]{64})"', pins)
        self.assertIsNotNone(m)
        zone = re.search(r"^TESTNET_ZONE=([0-9a-f]{64})$", self.sandbox, re.M)
        self.assertIsNotNone(zone)
        self.assertEqual(zone.group(1), m.group(3))

    def test_ordinary_sessions_strip_the_activation_environment(self):
        launch = self.sandbox[self.sandbox.index('env -u LOGOS_ACCOUNTS_LEZ_PAYER'):]
        launch = launch[:launch.index('"$EXE" "${BCARGS[@]}"')]
        for var in ("FIELD_WALLET_TESTNET_SUBMISSION_ZONE", "FIELD_WALLET_V04_DISPOSABLE_ROOT",
                    "LOGOS_ACCESS_POLICY"):
            self.assertIn("-u " + var, launch)
        # Only the testnet session adds them back, after the removals.
        self.assertIn('${TESTNET_ENV[@]+"${TESTNET_ENV[@]}"}', launch)
        self.assertIn("TESTNET_ENV=()", self.sandbox)
        self.assertEqual(self.sandbox.count("TESTNET_ENV=(FIELD_WALLET_V04_DISPOSABLE_ROOT="), 1)

    def test_activation_requires_the_field_only_policy_and_no_operator(self):
        block = self.sandbox[self.sandbox.index('if [ "${SANDBOX_TESTNET_SUBMISSION:-0}" = 1 ]; then'):]
        block = block[:block.index("\nfi\n")]
        self.assertIn('same-policy "$SANDBOX_ACCESS_POLICY" "$FIELD_ONLY_POLICY"', block)
        self.assertIn("pgrep -fl logosctl", block)
        self.assertLess(block.index("same-policy"), block.index("TESTNET_ENV=(FIELD"))
        self.assertIn("policies/lez-core-field-only.json", self.sandbox)

    def test_activation_session_fails_on_isolation_evidence(self):
        for needle in ("Installing inter-module access policy:", "policy-denials",
                       "lez-competitors", "operators-seen.txt",
                       'fail "testnet: TCP listeners'):
            self.assertIn(needle, self.sandbox)


class TestnetLiveCheckpoint(unittest.TestCase):
    def setUp(self):
        self.sandbox = read("scripts/basecamp/sandbox.sh")

    def test_each_launch_gets_a_new_session_and_drops_old_checkpoints(self):
        block = self.sandbox[self.sandbox.index('if [ "${SANDBOX_TESTNET_SUBMISSION:-0}" = 1 ]; then'):]
        block = block[:block.index("\nfi\n")]
        self.assertIn("secrets.token_hex(16)", block)
        self.assertIn('rm -f "$AUTH"', block)
        self.assertLess(block.index('rm -f "$AUTH"'), block.index("TESTNET_ENV=("))
        self.assertIn('FIELD_WALLET_TESTNET_SESSION="$TESTNET_SESSION"', block)
        launch = self.sandbox[self.sandbox.index('env -u LOGOS_ACCOUNTS_LEZ_PAYER'):]
        self.assertIn("-u FIELD_WALLET_TESTNET_SESSION", launch[:launch.index('"$EXE"')])

    def test_authorization_follows_live_evidence_and_is_revoked_for_good(self):
        loop = self.sandbox[self.sandbox.index("while kill -0 $BC 2>/dev/null; do"):]
        loop = loop[:loop.index("wait $BC 2>/dev/null")]
        for needle in ("it_operators", "it_listeners", "it_insp", "policy-denials",
                       "lez-competitors", "foreign-holders", "+D \"$PROFILE\"",
                       "Installing inter-module access policy:"):
            self.assertIn(needle, loop)
        self.assertIn('auth_write authorized "$checks"', loop)
        self.assertIn("[ $AUTH_REVOKED = 0 ]", loop)
        # Revoked when Basecamp ends, and when the monitor exits for any reason.
        self.assertIn('auth_revoke "Basecamp ended"', loop)
        self.assertIn("trap 'auth_revoke \"monitor exited\"' EXIT", self.sandbox)
        # The heartbeat interval stays well inside the core's freshness limit.
        self.assertIn("sleep 5", loop)
        core = read("modules/field_wallet/src/testnet_activation.h")
        self.assertIn("kTestnetAuthorizationMaxAgeSeconds = 15", core)


class TestnetPackage(unittest.TestCase):
    def test_only_the_named_testnet_outputs_carry_the_flag(self):
        flake = read("modules/field_wallet/flake.nix")
        self.assertEqual(flake.count('"-DFIELD_WALLET_TESTNET_SUBMISSION=ON"'), 1)
        self.assertIn("testnet-submission-lib", flake)
        self.assertIn("testnet-submission-lgx-portable", flake)
        self.assertIn("assert !(carriesFlag pkgs.lib);", flake)
        cmake = read("modules/field_wallet/CMakeLists.txt")
        self.assertRegex(cmake, r'option\(FIELD_WALLET_TESTNET_SUBMISSION\s+"[^"]*"\s+OFF\)')

    def test_release_and_packaging_never_name_the_testnet_outputs(self):
        for rel in ("modules/field_wallet_ui/flake.nix", "modules/field_wallet_ui/nix/release.nix",
                    "scripts/basecamp/package.sh"):
            self.assertNotIn("testnet-submission", read(rel), rel)
        workflows = os.path.join(WT, ".github", "workflows")
        for name in os.listdir(workflows) if os.path.isdir(workflows) else []:
            self.assertNotIn("testnet-submission", read(os.path.join(".github", "workflows", name)), name)
            self.assertNotIn("FIELD_WALLET_TESTNET_SUBMISSION", read(os.path.join(".github", "workflows", name)), name)


if __name__ == "__main__":
    unittest.main()

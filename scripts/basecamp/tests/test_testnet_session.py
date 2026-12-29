#!/usr/bin/env python3
"""The testnet activation session and package stay narrowly scoped (static checks)."""
import json, os, re, signal, subprocess, tempfile, time, unittest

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


class TestnetInstallationIsSeparate(unittest.TestCase):
    def setUp(self):
        self.sandbox = read("scripts/basecamp/sandbox.sh")
        block = self.sandbox[self.sandbox.index('if [ "${SANDBOX_TESTNET_SUBMISSION:-0}" = 1 ]; then'):]
        self.block = block[:block.index("\nfi\n")]

    def test_activation_requires_field_installed_beforehand(self):
        self.assertIn('"$PROFILE/modules/field_wallet/manifest.json"', self.block)
        self.assertIn('"$PROFILE/plugins/field_wallet_ui/manifest.json"', self.block)
        self.assertIn("install it first in a separate session without SANDBOX_TESTNET_SUBMISSION", self.block)
        # Checked before the session nonce and activation variables exist.
        self.assertLess(self.block.index("field_wallet/manifest.json"), self.block.index("TESTNET_SESSION="))

    def test_activation_requires_the_storage_node_off(self):
        self.assertIn('checked_find_paths "$PROFILE/module_data/package_downloader"', self.block)
        self.assertLess(self.block.index("checked_find_paths"), self.block.index("download-source"))
        self.assertLess(self.block.index("download-source"), self.block.index("TESTNET_ENV=("))
        # The policy stays the unmodified Field-only policy: no allowlist for
        # Basecamp's installer, and no listener is ever tolerated.
        policy = read("scripts/basecamp/policies/lez-core-field-only.json")
        self.assertNotIn("intents_module", policy)
        self.assertNotIn("storage_module", self.sandbox[self.sandbox.index("while kill -0 $BC"):])

    def test_no_manifest_glob_reaches_the_competitor_check(self):
        for line in self.sandbox.splitlines():
            if "lez-competitors" in line and "python3" in line:
                self.assertNotIn("/*/manifest.json", line, line)


class TestnetDisposableRoot(unittest.TestCase):
    """Field's create_named puts wallets in LEZ Core's wallet directory."""

    def setUp(self):
        self.sandbox = read("scripts/basecamp/sandbox.sh")
        block = self.sandbox[self.sandbox.index('if [ "${SANDBOX_TESTNET_SUBMISSION:-0}" = 1 ]; then'):]
        self.block = block[:block.index("\nfi\n")]

    def test_root_is_lez_cores_wallet_directory_and_nothing_wider(self):
        self.assertIn('checked_find_paths "$PROFILE/module_data/$WALLET_MODULE"', self.block)
        self.assertIn('WALLET_MODULE=lez_core', self.sandbox)
        self.assertIn('WALLET_MODULE=field_wallet', self.sandbox)
        self.assertIn('COMPETITOR_CHECK=adapter-competitors', self.sandbox)
        self.assertIn('competing LEZ Core wallet module present', self.sandbox)
        self.assertIn('DROOT="$LEZ_INSTANCES/wallet"', self.block)
        self.assertNotIn('$SBX/disposable', self.sandbox)
        self.assertNotIn('DROOT="$SBX"', self.sandbox)
        self.assertNotIn('DROOT="$PROFILE"', self.sandbox)
        # Exactly one instance, no symlink on the way, and the root resolves
        # to itself before the marker or any authorization is written.
        self.assertIn('= 1 ]', self.block)
        self.assertIn('[ -L "$d" ] && die', self.block)
        self.assertLess(self.block.index('canon "$DROOT"'), self.block.index(".field-wallet-v04-disposable"))
        self.assertLess(self.block.index('DROOT="$LEZ_INSTANCES/wallet"'), self.block.index('AUTH="$DROOT/'))

    def test_field_paths_for_named_wallets_land_inside_that_root(self):
        core = read("modules/field_wallet/src/field_wallet_module.cpp")
        # defaultWalletPaths: lez_core.wallet_dir(); managedWalletsRoot: its
        # parent of config.json / "wallets"; namedWalletPaths: .../<name>.
        self.assertIn("logos_modules.lez_core.wallet_dir(&error)", core)
        self.assertIn(').parent_path() / "wallets";', core)
        root = tempfile.mkdtemp()
        wallet_dir = os.path.join(root, "profile", "module_data", "lez_core", "0c99b10a6ba3", "wallet")
        os.makedirs(wallet_dir)
        named = os.path.join(wallet_dir, "wallets", "testnet1")
        for path in (os.path.join(named, "config.json"), os.path.join(named, "storage.json"),
                     os.path.join(wallet_dir, "config.json")):
            rel = os.path.relpath(os.path.realpath(path), os.path.realpath(wallet_dir))
            self.assertFalse(rel.startswith(".."), path)

    def test_session_evidence_files_exist_and_start_empty(self):
        loop_start = self.sandbox.index("while kill -0 $BC 2>/dev/null; do")
        before = self.sandbox[:loop_start]
        self.assertIn(': > "$SBX/listeners-seen.txt"; : > "$SBX/operators-seen.txt"', before[-400:])
        self.assertIn("listeners-seen.txt operators-seen.txt", self.sandbox)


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
        self.assertIn("sleep 5 >/dev/null 2>&1 & wait $!", loop)
        core = read("modules/field_wallet/src/testnet_activation.h")
        self.assertIn("kTestnetAuthorizationMaxAgeSeconds = 15", core)



class TestnetIsolationProbeFailures(unittest.TestCase):
    """Exercise actual monitor decisions with deterministic probe results."""

    def setUp(self):
        sandbox = read("scripts/basecamp/sandbox.sh")
        start = sandbox.index("# --- isolation probe capture (begin) ---")
        end = sandbox.index("# --- isolation probe capture (end) ---")
        self.helper = sandbox[start:end]
        start = sandbox.index("# --- checked enumeration (begin) ---")
        end = sandbox.index("# --- checked enumeration (end) ---")
        self.helper += "\n" + sandbox[start:end]

        start = sandbox.index("  if ! collect_isolation_processes; then")
        end = sandbox.index("  it_visible=0;", start)
        self.process_collection = sandbox[start:end]
        start = sandbox.index("# --- monitor file access (begin) ---")
        end = sandbox.index("# --- monitor file access (end) ---")
        self.helper += "\n" + sandbox[start:end]

        start = sandbox.index("ifaddrs() {")
        self.helper += "\n" + sandbox[start:sandbox.index("\n", start)]

        start = sandbox.index('  if it_addrs="$(ifaddrs)"; then')
        end = sandbox.index("  it_listener_probe_ok=0\n", start)
        self.interface_check = sandbox[start:end]

        start = sandbox.index("  it_listener_probe_ok=0\n")
        end = sandbox.index("  # Interruptible wait:", start)
        self.decision = sandbox[start:end]

    def run_checkpoint(self, listener, holder, issued,
                       process="clean", operator="clean",
                       manifests="clean", interfaces="clean",
                       holder_platform="Linux"):
        with tempfile.TemporaryDirectory() as tmp:
            env = dict(os.environ)
            env.update(
                SBX=os.path.realpath(tmp),
                CHECKS=os.path.join(WT, "scripts/basecamp/checks.py"),
                LISTENER_MODE=listener,
                HOLDER_MODE=holder,
                HOLDER_PLATFORM=holder_platform,
                AUTH_ISSUED=str(issued),
                PROCESS_MODE=process,
                OPERATOR_MODE=operator,
                MANIFEST_MODE=manifests,
                INTERFACE_MODE=interfaces,
            )

            script = r"""
set -uo pipefail
SANDBOX_TESTNET_SUBMISSION=1
AUTH_REVOKED=0
AUTH_FIRST=0
AUTH_LAST=0
checks=4
BC=$$
pids=$$
it_visible=1
it_insp=0
PROFILE="$SBX/profile"
DROOT="$PROFILE/wallet"
LOG="$SBX/basecamp.log"

mkdir -p "$DROOT"
MONITOR_ID="$(python3 "$CHECKS" activation-files "$SBX" "$DROOT")" ||
  exit 77
printf '%s\n' 'Installing inter-module access policy:' > "$LOG"

ps() {
  if [ "$1" = "-axo" ]; then
    case "$PROCESS_MODE" in
      error) return 2 ;;
      partial) echo "$$ 1"; return 2 ;;
      malformed) echo "invalid process table"; return 0 ;;
      missing_root) echo "99999999 1"; return 0 ;;
      warning) echo "inspection warning" >&2 ;;
    esac
    printf '%s 1\n99999998 %s\n' "$$" "$$"
  fi
  return 0
}

pgrep() {
  case "$OPERATOR_MODE" in
    clean) return 1 ;;
    error) return 2 ;;
    diagnostic) echo "inspection failed" >&2; return 1 ;;
    found) echo "99999999 logosctl"; return 0 ;;
    *) return 99 ;;
  esac
}

find() {
  case "$MANIFEST_MODE" in
    error) return 2 ;;
    partial)
      printf '%s\0' "$PROFILE/modules/field_wallet/manifest.json"
      return 1 ;;
    diagnostic) echo "unreadable directory" >&2 ;;
    empty) return 0 ;;
  esac
  printf '%s\0' \
    "$PROFILE/modules/lez_core/manifest.json" \
    "$PROFILE/modules/field_wallet/manifest.json" \
    "$PROFILE/plugins/field_wallet_ui/manifest.json"
  return 0
}

ifconfig() {
  case "$INTERFACE_MODE" in
    error) return 2 ;;
    diagnostic) echo "inspection failed" >&2; return 0 ;;
    clean) return 0 ;;
  esac
}
probe() { echo refused; }

python3() {
  case "$2" in
    policy-denials|lez-competitors) return 0 ;;
    *) command python3 "$@" ;;
  esac
}

auth_write() {
  echo "AUTH_WRITE $*"
  return 0
}

auth_revoke() {
  AUTH_REVOKED=1
  echo "AUTH_REVOKE $*"
}

mock_probe() {
  case "$1" in
    clean) return 1 ;;
    error) return 2 ;;
    diagnostic) echo "inspection error" >&2; return 1 ;;
    warning) echo "incomplete inspection" >&2; return 0 ;;
    partial) echo "p$$"; return 2 ;;
    empty_success) return 0 ;;
    allowed) echo "p$$"; return 0 ;;
    malformed) echo "invalid evidence"; return 0 ;;
    foreign) echo "p99999999"; return 0 ;;
    listener)
      printf 'COMMAND PID USER FD TYPE DEVICE SIZE/OFF NODE NAME\n'
      printf 'host 123 user 4u IPv4 device 0t0 TCP localhost:9999\n'
      return 0 ;;
    *) return 99 ;;
  esac
}

lsof() {
  case " $* " in
    *" -iTCP "*)
      if [ "$LISTENER_MODE" = child_listener ]; then
        case " $* " in
          *99999998*) mock_probe listener ;;
          *) return 1 ;;
        esac
      else
        mock_probe "$LISTENER_MODE"
      fi
      ;;
    *" +D "*) mock_probe "$HOLDER_MODE" ;;
    *) return 1 ;;
  esac
}
"""
            result = subprocess.run(
                ["bash", "-c", script + "\n" + self.helper +
                 r"""
uname() {
  printf '%s\n' "$HOLDER_PLATFORM"
}

run_modern_holder_lsof() {
  [ "$1" = "-Q" ] || return 99
  shift
  case "$HOLDER_MODE" in
    clean) return 0 ;;
    unavailable) return 127 ;;
    no_match_failure) return 1 ;;
    partial_failure) echo "p$$"; return 1 ;;
    descriptor) printf 'p%s\nf9\n' "$$"; return 0 ;;
    *) mock_probe "$HOLDER_MODE" ;;
  esac
}
""" +
                 "\nfor iteration in 1; do\n" +
                 self.process_collection + "\n" +
                 self.interface_check + "\n" + self.decision +
                 '\ndone\necho "REVOKED=$AUTH_REVOKED"\n'],
                env=env, capture_output=True, text=True, timeout=10,
            )
            self.assertEqual(result.returncode, 0, result.stderr)
            return result.stdout

    def test_probe_errors_prevent_initial_and_renewed_authorization(self):
        errors = (
            "error", "diagnostic", "warning",
            "partial", "empty_success",
        )
        for issued in (0, 1):
            for mode in errors:
                for listener, holder in (
                    (mode, "clean"), ("clean", mode)
                ):
                    with self.subTest(
                        issued=issued, listener=listener, holder=holder
                    ):
                        out = self.run_checkpoint(listener, holder, issued)
                        self.assertNotIn("AUTH_WRITE", out)
                        self.assertIn("AUTH_REVOKE", out)
                        self.assertIn("inspection failed", out)
                        self.assertIn("REVOKED=1", out)

    def test_unsafe_or_malformed_evidence_revokes(self):
        for issued in (0, 1):
            for listener, holder in (
                ("listener", "clean"),
                ("clean", "foreign"),
                ("clean", "malformed"),
            ):
                with self.subTest(
                    issued=issued, listener=listener, holder=holder
                ):
                    out = self.run_checkpoint(listener, holder, issued)
                    self.assertNotIn("AUTH_WRITE", out)
                    self.assertIn("AUTH_REVOKE", out)

    def test_clean_evidence_still_authorizes(self):
        for issued in (0, 1):
            for holder in ("clean", "allowed"):
                with self.subTest(issued=issued, holder=holder):
                    out = self.run_checkpoint("clean", holder, issued)
                    self.assertIn("AUTH_WRITE authorized 5", out)
                    self.assertNotIn("AUTH_REVOKE", out)
                    self.assertIn("REVOKED=0", out)



    def test_modern_holder_probe_failures_revoke(self):
        for issued in (0, 1):
            for holder in (
                "error", "diagnostic", "warning", "partial",
                "foreign", "malformed", "unavailable",
                "no_match_failure", "partial_failure", "descriptor",
            ):
                with self.subTest(issued=issued, holder=holder):
                    out = self.run_checkpoint(
                        "clean", holder, issued,
                        holder_platform="Darwin"
                    )
                    self.assertNotIn("AUTH_WRITE", out)
                    self.assertIn("AUTH_REVOKE", out)
                    self.assertIn("REVOKED=1", out)

    def test_modern_holder_probe_clean_evidence_authorizes(self):
        for issued in (0, 1):
            for holder in ("clean", "empty_success", "allowed"):
                with self.subTest(issued=issued, holder=holder):
                    out = self.run_checkpoint(
                        "clean", holder, issued,
                        holder_platform="Darwin"
                    )
                    self.assertIn("AUTH_WRITE authorized 5", out)
                    self.assertNotIn("AUTH_REVOKE", out)
                    self.assertIn("REVOKED=0", out)

    def test_enumeration_failures_revoke_initial_and_renewed_authorization(self):
        scenarios = [
            {"process": mode}
            for mode in ("error", "partial", "malformed",
                         "missing_root", "warning")
        ] + [
            {"operator": mode}
            for mode in ("error", "diagnostic", "found")
        ] + [
            {"manifests": mode}
            for mode in ("error", "partial", "diagnostic", "empty")
        ] + [
            {"interfaces": mode}
            for mode in ("error", "diagnostic")
        ]

        for issued in (0, 1):
            for scenario in scenarios:
                with self.subTest(issued=issued, scenario=scenario):
                    out = self.run_checkpoint(
                        "clean", "clean", issued, **scenario
                    )
                    self.assertNotIn("AUTH_WRITE", out)
                    self.assertIn("AUTH_REVOKE", out)
                    self.assertIn("REVOKED=1", out)

    def test_child_listener_is_not_omitted(self):
        for issued in (0, 1):
            out = self.run_checkpoint(
                "child_listener", "clean", issued
            )
            self.assertNotIn("AUTH_WRITE", out)
            self.assertIn("TCP listener:", out)
            self.assertIn("REVOKED=1", out)

    def test_prelaunch_operator_inspection_fails_closed(self):
        sandbox = read("scripts/basecamp/sandbox.sh")
        start = sandbox.index('  operators_before="$(checked_output')
        end = sandbox.index("  # Installation is a separate", start)
        block = sandbox[start:end]

        with tempfile.TemporaryDirectory() as tmp:
            for mode in ("clean", "error", "diagnostic", "found"):
                with self.subTest(mode=mode):
                    env = dict(os.environ, SBX=tmp, MODE=mode)
                    script = r"""
set -uo pipefail
die() { echo "REFUSED $*"; exit 77; }
pgrep() {
  case "$MODE" in
    clean) return 1 ;;
    error) return 2 ;;
    diagnostic) echo "inspection error" >&2; return 1 ;;
    found) echo "99999999 logosctl"; return 0 ;;
  esac
}
"""
                    result = subprocess.run(
                        ["bash", "-c", script + "\n" +
                         self.helper + "\n" + block +
                         "\necho ACTIVATION_CONTINUES\n"],
                        env=env, capture_output=True,
                        text=True, timeout=10,
                    )
                    if mode == "clean":
                        self.assertEqual(result.returncode, 0)
                        self.assertIn("ACTIVATION_CONTINUES",
                                      result.stdout)
                    else:
                        self.assertEqual(result.returncode, 77)
                        self.assertNotIn("ACTIVATION_CONTINUES",
                                         result.stdout)



class TestnetActivationFileSafety(unittest.TestCase):
    """Exercise the actual prelaunch activation-file initialization."""

    def setUp(self):
        sandbox = read("scripts/basecamp/sandbox.sh")
        start = sandbox.index('  MONITOR_ID="$(python3 "$CHECKS" activation-files')
        end = sandbox.index("\n", sandbox.index(
            'die "could not safely initialize testnet activation files"',
            start
        ))
        self.block = sandbox[start:end]

    def activate(self, sandbox, disposable):
        script = (
            'set -uo pipefail\n'
            'die() { echo "REFUSED $*"; exit 77; }\n'
            + self.block +
            '\necho ACTIVATION_CONTINUES\n'
        )
        return subprocess.run(
            ["bash", "-c", script],
            env=dict(
                os.environ,
                SBX=str(sandbox),
                DROOT=str(disposable),
                CHECKS=os.path.join(WT, "scripts/basecamp/checks.py"),
            ),
            capture_output=True, text=True, timeout=10,
        )

    def fixture(self, tmp):
        from pathlib import Path

        root = Path(tmp).resolve()
        sandbox = root / "sandbox"
        disposable = sandbox / "profile" / "wallet"
        disposable.mkdir(parents=True)

        marker = disposable / ".field-wallet-v04-disposable"
        monitor = sandbox / "testnet-monitor.txt"
        return root, sandbox, disposable, marker, monitor

    def test_resumed_sandbox_refuses_linked_activation_files(self):
        for leaf in ("marker", "monitor"):
            for kind in ("symlink", "dangling", "hardlink"):
                with self.subTest(leaf=leaf, kind=kind):
                    with tempfile.TemporaryDirectory() as tmp:
                        root, sandbox, disposable, marker, monitor = (
                            self.fixture(tmp)
                        )
                        outside = root / "outside-sentinel"
                        if kind != "dangling":
                            outside.write_bytes(b"DO NOT MODIFY\n")

                        linked = marker if leaf == "marker" else monitor
                        other = monitor if leaf == "marker" else marker
                        other.write_bytes(b"previous evidence\n")

                        if kind == "hardlink":
                            os.link(outside, linked)
                        else:
                            linked.symlink_to(outside)

                        result = self.activate(sandbox, disposable)

                        self.assertEqual(
                            result.returncode, 77,
                            result.stdout + result.stderr
                        )
                        self.assertNotIn(
                            "ACTIVATION_CONTINUES", result.stdout
                        )
                        self.assertEqual(
                            other.read_bytes(), b"previous evidence\n"
                        )

                        if kind == "dangling":
                            self.assertFalse(outside.exists())
                        else:
                            self.assertEqual(
                                outside.read_bytes(), b"DO NOT MODIFY\n"
                            )

                        if kind != "hardlink":
                            self.assertTrue(linked.is_symlink())

    def test_fresh_and_resumed_regular_files_initialize(self):
        with tempfile.TemporaryDirectory() as tmp:
            root, sandbox, disposable, marker, monitor = (
                self.fixture(tmp)
            )

            for resumed in (False, True):
                with self.subTest(resumed=resumed):
                    if resumed:
                        marker.write_bytes(b"old marker")
                        monitor.write_bytes(b"old monitor")

                    result = self.activate(sandbox, disposable)

                    self.assertEqual(
                        result.returncode, 0,
                        result.stdout + result.stderr
                    )
                    self.assertIn(
                        "ACTIVATION_CONTINUES", result.stdout
                    )
                    self.assertEqual(
                        marker.read_bytes(),
                        b"field-wallet-v04-disposable\n"
                    )
                    self.assertEqual(monitor.read_bytes(), b"")

                    for path in (marker, monitor):
                        self.assertFalse(path.is_symlink())
                        self.assertEqual(
                            path.stat().st_mode & 0o777, 0o600
                        )


    def test_monitor_replacement_after_initialization_is_refused(self):
        source = read("scripts/basecamp/sandbox.sh")
        start = source.index("# --- monitor file access (begin) ---")
        end = source.index("# --- monitor file access (end) ---")
        helpers = source[start:end]

        for kind in ("symlink", "hardlink", "regular"):
            with self.subTest(kind=kind):
                with tempfile.TemporaryDirectory() as tmp:
                    root, sandbox, disposable, marker, monitor = (
                        self.fixture(tmp)
                    )

                    outside = root / "outside-sentinel"
                    outside.write_bytes(b"DO NOT MODIFY\n")

                    script = r"""
set -uo pipefail
die() { echo "REFUSED $*"; exit 77; }
""" + self.block + "\n" + helpers + r"""
monitor_access verify || exit 10
monitor_log "original evidence" || exit 11
monitor_access read || exit 12

mv "$SBX/testnet-monitor.txt" "$SBX/original-monitor"

case "$KIND" in
  symlink) ln -s "$OUTSIDE" "$SBX/testnet-monitor.txt" ;;
  hardlink) ln "$OUTSIDE" "$SBX/testnet-monitor.txt" ;;
  regular)
    printf 'substituted content\n' > "$SBX/testnet-monitor.txt"
    chmod 600 "$SBX/testnet-monitor.txt" ;;
esac

if monitor_access verify; then exit 20; fi
if monitor_log "UNSAFE WRITE"; then exit 21; fi
if monitor_access read; then exit 22; fi
echo REPLACEMENT_REFUSED
"""

                    result = subprocess.run(
                        ["bash", "-c", script],
                        env=dict(
                            os.environ,
                            SBX=str(sandbox),
                            DROOT=str(disposable),
                            OUTSIDE=str(outside),
                            KIND=kind,
                            CHECKS=os.path.join(
                                WT, "scripts/basecamp/checks.py"
                            ),
                        ),
                        capture_output=True, text=True, timeout=10,
                    )

                    self.assertEqual(
                        result.returncode, 0,
                        result.stdout + result.stderr
                    )
                    self.assertIn(
                        "REPLACEMENT_REFUSED", result.stdout
                    )
                    self.assertIn(
                        "original evidence", result.stdout
                    )
                    self.assertNotIn(
                        "substituted content", result.stdout
                    )
                    self.assertEqual(
                        outside.read_bytes(), b"DO NOT MODIFY\n"
                    )
                    self.assertEqual(
                        (sandbox / "original-monitor").read_bytes(),
                        b"original evidence\n"
                    )

    def test_disposable_root_outside_sandbox_is_refused(self):
        with tempfile.TemporaryDirectory() as tmp:
            root, sandbox, disposable, marker, monitor = (
                self.fixture(tmp)
            )

            outside = root / "outside-wallet"
            outside.mkdir()

            result = self.activate(sandbox, outside)

            self.assertEqual(result.returncode, 77)
            self.assertFalse(monitor.exists())
            self.assertEqual(list(outside.iterdir()), [])


SESSION = "0123456789abcdef0123456789abcdef"
AUTH_NAME = ".field-wallet-testnet-authorization"


def pid_alive(pid):
    """Field's core check (testnet_activation.h processAlive): kill(pid, 0) == 0."""
    if pid <= 1:
        return False
    try:
        os.kill(pid, 0)
        return True
    except ProcessLookupError:
        return False
    except PermissionError:
        return False


def wait_dead(pid, timeout=5.0):
    end = time.time() + timeout
    while time.time() < end:
        try:
            done, _ = os.waitpid(pid, os.WNOHANG)
            if done == pid:
                return True
        except ChildProcessError:
            pass
        if not pid_alive(pid):
            return True
        time.sleep(0.05)
    return not pid_alive(pid)


@unittest.skipIf(os.geteuid() == 0, "needs a non-root user: root ignores the read-only folder that injects the write failure")
class TestnetRevocationFailure(unittest.TestCase):
    """The monitor's real authorization code from sandbox.sh, sourced into a harness."""

    def setUp(self):
        sandbox = read("scripts/basecamp/sandbox.sh")
        begin = sandbox.index("# --- testnet authorization (begin")
        end = sandbox.index("# --- testnet authorization (end) ---")
        helper_begin = sandbox.index("# --- checked enumeration (begin) ---")
        helper_end = sandbox.index("# --- checked enumeration (end) ---")
        self.block = sandbox[helper_begin:helper_end] + "\n" + sandbox[begin:end]
        self.dir = os.path.realpath(tempfile.mkdtemp())
        self.droot = os.path.join(self.dir, "disposable")
        os.mkdir(self.droot, 0o700)
        self.auth = os.path.join(self.droot, AUTH_NAME)
        with open(os.path.join(self.dir, "auth-block.sh"), "w") as f:
            f.write(self.block)

    def tearDown(self):
        os.chmod(self.droot, 0o700)

    def harness(self, steps):
        """Run the monitor's authorization code with a stand-in Basecamp."""
        script = """set -uo pipefail
SANDBOX_TESTNET_SUBMISSION=1
CHECKS={checks}
SBX={sbx}
AUTH={auth}
TESTNET_SESSION={session}
checks=0
MONITOR_ID="$(python3 "$CHECKS" activation-files "$SBX" "$SBX/disposable")" ||
  exit 77
sleep 300 >/dev/null 2>&1 &
BC=$!
echo "$BC" > "$SBX/basecamp.pid"
. "$SBX/auth-block.sh"
{steps}
echo MONITOR_CONTINUES
""".format(checks=os.path.join(WT, "scripts", "basecamp", "checks.py"), sbx=self.dir,
           auth=self.auth, session=SESSION, steps=steps)
        path = os.path.join(self.dir, "harness.sh")
        with open(path, "w") as f:
            f.write(script)
        return subprocess.Popen(["bash", path], stdout=subprocess.PIPE, stderr=subprocess.PIPE,
                                text=True, start_new_session=True)

    def authorization(self):
        with open(self.auth) as f:
            return json.load(f)

    def basecamp_pid(self):
        with open(os.path.join(self.dir, "basecamp.pid")) as f:
            return int(f.read())

    def monitor_log(self):
        with open(os.path.join(self.dir, "testnet-monitor.txt")) as f:
            return f.read()

    def test_failed_revocation_after_authorization_ends_monitor_and_basecamp_at_once(self):
        # An authorized checkpoint exists; a violation then triggers a
        # revocation whose write fails (the folder became read-only).
        proc = self.harness("""
auth_write authorized 1 || exit 9
checks=2
chmod 500 "$SBX/disposable"
date +%s.%N > "$SBX/failure-start"
auth_revoke "check 2: injected violation"
""")
        out, err = proc.communicate(timeout=20)
        exited = time.time()
        with open(os.path.join(self.dir, "failure-start")) as f:
            started = float(f.read())
        # No grace period: from the failed revocation (including the write
        # attempt itself) to the monitor's exit takes well under a second,
        # not the old two-second TERM wait.
        self.assertLess(exited - started, 1.0)
        self.assertEqual(proc.returncode, 3, out + err)
        self.assertNotIn("MONITOR_CONTINUES", out)
        self.assertIn("revocation could not be written", err)
        # The write really failed: the file still says authorized, with a
        # heartbeat that would not yet be stale ...
        doc = self.authorization()
        self.assertEqual(doc["state"], "authorized")
        self.assertEqual(doc["session"], SESSION)
        self.assertLessEqual(time.time() - doc["heartbeat"], 15)
        # ... but the monitor it names is gone, so the core's liveness check
        # refuses it now (testnet_isolation_monitor_lost), and Basecamp is down.
        self.assertTrue(wait_dead(doc["monitorPid"], 1.0), "monitor still alive")
        self.assertFalse(pid_alive(doc["monitorPid"]))
        # SIGKILLed before the monitor exited: gone without a grace period.
        self.assertTrue(wait_dead(self.basecamp_pid(), 0.5), "Basecamp stand-in still running")
        print("\n    failed revocation to monitor exit: %.3f s" % (exited - started))
        log = self.monitor_log()
        self.assertIn("could not write authorization state revoked", log)
        self.assertIn("FAIL-CLOSED: revocation not persisted (check 2: injected violation); Basecamp killed", log)
        self.assertNotIn("REVOKED: check 2", log)


    def test_monitor_replacement_during_renewal_revokes_immediately(self):
        from pathlib import Path

        root = Path(self.dir)
        injector = root / "inject-renewal.py"

        injector.write_text("""
import importlib.util
import sys
from pathlib import Path

args = sys.argv[1:]
spec = importlib.util.spec_from_file_location("checks", args[0])
checks = importlib.util.module_from_spec(spec)
spec.loader.exec_module(checks)

original_write = checks.write_authorization

def replace_during_write(path, session, state, *rest):
    if state == "authorized":
        monitor = Path(args[8]) / "testnet-monitor.txt"
        monitor.rename(monitor.with_name("original-monitor"))
        monitor.write_text("substituted evidence")
        monitor.chmod(0o600)

    return original_write(path, session, state, *rest)

checks.write_authorization = replace_during_write
sys.exit(checks.main(args))
""")

        proc = self.harness("""
auth_write authorized 1 || exit 9
AUTH_ISSUED=1
checks=2

python3() {
  if [ "${2:-}" = authorization-write ] &&
     [ "${5:-}" = authorized ] &&
     [ "${8:-}" = 2 ]; then
    command python3 "$SBX/inject-renewal.py" "$@"
  else
    command python3 "$@"
  fi
}

if auth_write authorized "$checks"; then
  kill "$BC"
  exit 8
fi

# Capture the result before the shell performs its fallback
# revocation and before the EXIT trap can change the checkpoint.
cp "$AUTH" "$SBX/renewal-result.json" || exit 10

auth_revoke "check 2: authorization renewal not written"

[ "$AUTH_REVOKED" = 1 ] || exit 11

cp "$AUTH" "$SBX/revoked-result.json" || exit 12

kill "$BC"
""")

        out, err = proc.communicate(timeout=20)

        self.assertEqual(proc.returncode, 0, out + err)
        self.assertIn("MONITOR_CONTINUES", out)

        # The helper must already have revoked before returning.
        renewal = json.loads(
            (root / "renewal-result.json").read_text()
        )
        self.assertEqual(renewal["state"], "revoked")
        self.assertEqual(renewal["checks"], 2)
        self.assertEqual(renewal["session"], SESSION)

        # The shell records permanent revocation in the same iteration.
        revoked = json.loads(
            (root / "revoked-result.json").read_text()
        )
        self.assertEqual(revoked["state"], "revoked")
        self.assertEqual(revoked["checks"], 2)

        self.assertTrue((root / "original-monitor").exists())
        self.assertEqual(
            (root / "testnet-monitor.txt").read_text(),
            "substituted evidence"
        )
        self.assertEqual(self.authorization()["state"], "revoked")

    def test_failed_renewal_and_revocation_fail_closed(self):
        proc = self.harness("""
auth_write authorized 1 || exit 9
checks=2
chmod 500 "$SBX/disposable"
if auth_write authorized "$checks"; then exit 8; else auth_revoke "check 2: authorization renewal not written"; fi
""")
        out, err = proc.communicate(timeout=20)
        self.assertEqual(proc.returncode, 3, out + err)
        doc = self.authorization()
        self.assertEqual(doc["checks"], 1)
        self.assertFalse(pid_alive(doc["monitorPid"]))
        self.assertTrue(wait_dead(self.basecamp_pid(), 3.0))

    def test_failed_revocation_on_exit_cleanup_is_not_swallowed(self):
        # The EXIT handler's own revocation fails: the monitor still ends with
        # a failure status and ends Basecamp.
        proc = self.harness("""
auth_write authorized 1 || exit 9
chmod 500 "$SBX/disposable"
exit 0
""")
        out, err = proc.communicate(timeout=20)
        self.assertEqual(proc.returncode, 3, out + err)
        self.assertIn("FAIL-CLOSED: revocation not persisted (monitor exited)", self.monitor_log())
        self.assertTrue(wait_dead(self.basecamp_pid(), 3.0))
        self.assertFalse(pid_alive(self.authorization()["monitorPid"]))

    def test_terminating_the_monitor_revokes(self):
        proc = self.harness("""
auth_write authorized 1 || exit 9
echo READY
sleep 30 >/dev/null 2>&1 & wait $!
""")
        line = proc.stdout.readline()
        self.assertEqual(line.strip(), "READY")
        os.kill(proc.pid, signal.SIGTERM)
        out, err = proc.communicate(timeout=20)
        self.assertEqual(proc.returncode, 143, out + err)
        doc = self.authorization()
        self.assertEqual(doc["state"], "revoked")
        self.assertFalse(pid_alive(doc["monitorPid"]))
        try:
            os.kill(self.basecamp_pid(), signal.SIGKILL)
        except ProcessLookupError:
            pass

    def test_successful_revocation_keeps_the_monitor_and_session(self):
        proc = self.harness("""
auth_write authorized 1 || exit 9
checks=2
auth_revoke "check 2: injected violation"
auth_revoke "later"
kill "$BC"
""")
        out, err = proc.communicate(timeout=20)
        self.assertIn("MONITOR_CONTINUES", out)
        doc = self.authorization()
        self.assertEqual(doc["state"], "revoked")
        self.assertEqual(doc["checks"], 2)
        log = self.monitor_log()
        self.assertEqual(log.count("REVOKED:"), 1)
        self.assertNotIn("FAIL-CLOSED", log)

    def test_fail_closed_path_has_no_grace_period(self):
        fail_closed = self.block[self.block.index("auth_fail_closed() {"):]
        fail_closed = fail_closed[:fail_closed.index("\n}\n")]
        kill = self.block[self.block.index("session_kill_now() {"):]
        kill = kill[:kill.index("\n}\n")]
        # Basecamp is killed before anything else is done, with SIGKILL and
        # no wait, and the monitor then exits with status 3.
        self.assertLess(fail_closed.index("session_kill_now"), fail_closed.index("echo"))
        self.assertLess(fail_closed.index("session_kill_now"), fail_closed.index("exit 3"))
        self.assertIn("kill -KILL", kill)
        for slow in ("-TERM", "sleep", "wait"):
            self.assertNotIn(slow, kill)

    def test_monitor_code_propagates_write_failures(self):
        block = self.block
        self.assertIn("return $rc", block)
        self.assertIn('auth_write revoked "${checks:-0}" || auth_fail_closed "$1"', block)
        sandbox = read("scripts/basecamp/sandbox.sh")
        self.assertIn('if auth_write authorized "$checks"; then', sandbox)
        self.assertIn('auth_revoke "check $checks: authorization renewal not written"', sandbox)


class TestnetShutdownVisibility(unittest.TestCase):
    """Run the real visibility handler with deterministic teardown timing."""

    def setUp(self):
        sandbox = read("scripts/basecamp/sandbox.sh")
        start = sandbox.index("# --- inspector visibility handling (begin) ---")
        end = sandbox.index("# --- inspector visibility handling (end) ---")
        self.handler = sandbox[start:end]

    def probe(self, mode, *, marker=True, rc=0, output="p101", lsof_error="", marker_floor=0, revocation_failure=False):
        with tempfile.TemporaryDirectory() as tmp:
            with open(os.path.join(tmp, "processes-seen.txt"), "w") as f:
                f.write("101 Basecamp\n102 logos_host\n")
            with open(os.path.join(tmp, "lsof.err"), "w") as f:
                f.write(lsof_error)
            with open(os.path.join(tmp, "basecamp.log"), "w") as f:
                if marker:
                    f.write("MainContainer destroyed\n")

            script = r"""
set -uo pipefail
SANDBOX_TESTNET_SUBMISSION=1
AUTH_ISSUED=1; AUTH_REVOKED=0; AUTH_FAILED=0
visibility_marker_floor=$MARKER_FLOOR
checks=89; visible=1; insp_fail=0
BC=101; pids=101,102
LOG="$SBX/basecamp.log"
BC_RUNNING=1; CHILD_RUNNING=1
[ "$MODE" = already_dead ] && { BC_RUNNING=0; CHILD_RUNNING=0; }
kill() {
  [ "$1" = -0 ] || return 2
  case "$2" in
    101) [ "$BC_RUNNING" = 1 ] ;;
    102) [ "$CHILD_RUNNING" = 1 ] ;;
    *) return 1 ;;
  esac
}
sleep() {
  printf 'sleep auth=%s\n' "$AUTH_REVOKED" >> "$SBX/events"
  case "$MODE" in
    clean) BC_RUNNING=0; CHILD_RUNNING=0 ;;
    child_remains) BC_RUNNING=0 ;;
  esac
}
auth_revoke() {
  printf 'revoke: %s\n' "$1" >> "$SBX/events"
  if [ "$REVOCATION_FAILURE" = 1 ]; then
    AUTH_FAILED=1
  fi
  AUTH_REVOKED=1
}
wait() { [ "$BC_RUNNING" = 0 ]; }
""" + self.handler + r"""
if inspector_visibility_lost "$LSOF_RC" "$LSOF_OUTPUT"; then
  printf 'result=clean auth=%s\n' "$AUTH_REVOKED" >> "$SBX/events"
else
  insp_fail=1
  printf 'result=failed auth=%s insp=%s\n' "$AUTH_REVOKED" "$insp_fail" >> "$SBX/events"
fi
"""
            env = dict(os.environ, SBX=tmp, MODE=mode,
                       LSOF_RC=str(rc), LSOF_OUTPUT=output,
                       MARKER_FLOOR=str(marker_floor),
                       REVOCATION_FAILURE=str(int(revocation_failure)))
            run = subprocess.run(["bash", "-c", script], env=env,
                                 text=True, capture_output=True, timeout=5)
            self.assertEqual(run.returncode, 0, run.stdout + run.stderr)
            with open(os.path.join(tmp, "events")) as f:
                return f.read().splitlines()

    def test_partial_tree_during_clean_shutdown_is_not_counted(self):
        events = self.probe("clean")
        self.assertTrue(events[0].startswith("revoke:"), events)
        self.assertIn("sleep auth=1", events)
        self.assertEqual(events[-1], "result=clean auth=1")

    def test_genuine_visibility_loss_remains_failed_and_revoked(self):
        for mode, marker in (("stays_alive", True), ("clean", False),
                             ("child_remains", True)):
            with self.subTest(mode=mode, marker=marker):
                events = self.probe(mode, marker=marker)
                self.assertTrue(events[0].startswith("revoke:"), events)
                self.assertEqual(events[-1], "result=failed auth=1 insp=1")

    def test_probe_error_cannot_be_classified_as_shutdown(self):
        for kwargs in ({"rc": 2}, {"lsof_error": "permission denied\n"}):
            with self.subTest(kwargs=kwargs):
                events = self.probe("clean", **kwargs)
                self.assertTrue(events[0].startswith("revoke:"), events)
                self.assertEqual(events[-1], "result=failed auth=1 insp=1")

    def test_stale_shutdown_marker_cannot_qualify(self):
        events = self.probe("clean", marker_floor=1)
        self.assertTrue(events[0].startswith("revoke:"), events)
        self.assertEqual(events[-1], "result=failed auth=1 insp=1")

    def test_revocation_failure_cannot_qualify(self):
        events = self.probe("clean", revocation_failure=True)
        self.assertTrue(events[0].startswith("revoke:"), events)
        self.assertEqual(events[-1], "result=failed auth=1 insp=1")

    def test_existing_already_ended_case_still_passes(self):
        events = self.probe("already_dead", marker=False, rc=1, output="")
        self.assertEqual(events[-1], "result=clean auth=1")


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

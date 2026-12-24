#!/usr/bin/env bash
# Package-only UI checks on Alisher's isolated inspector Basecamp, never a user profile.
set -euo pipefail
umask 077
if [ "$#" -ne 6 ]; then
  echo 'usage: run-macos.sh KIT INSPECTOR_BIN FRAMEWORK_MJS OFFICIAL_LEZ_CORE_MODULE_DIR PACKAGES_DIR NEW_OUTPUT_DIR' >&2; exit 2
fi
KIT=$(cd "$1" && pwd -P); BIN=$2; FRAMEWORK=$3; CORE=$(cd "$4" && pwd -P); PACKAGES=$(cd "$5" && pwd -P); OUT=$6
HERE=$(cd "$(dirname "$0")" && pwd -P)
[ "$(uname -s)" = Darwin ] && [ "$(uname -m)" = arm64 ]
[ "$(git -C "$KIT" rev-parse HEAD)" = 78e593254146c81efcecd1a4f4b9fe7789a96d58 ]
[ -z "$(git -C "$KIT" status --porcelain --untracked-files=no)" ]
[ -x "$BIN" ] && [ -f "$FRAMEWORK" ] && [ ! -e "$OUT" ] && [ ! -L "$OUT" ]
mkdir -m 700 "$OUT"; OUT=$(cd "$OUT" && pwd -P)
export HEADLESS_ROOT="$OUT/headless" BASECAMP_HEADLESS_CONFIG="$OUT/empty-config"
# Strip external wallet/host configuration and kit runtime overrides; the kit sets
# its own isolated HOME and XDG paths for every launch.
while IFS= read -r name; do
  case "$name" in FIELD_WALLET_*|LEE_*|LEZ_*|LOGOS_*|QML_*|QT_*) unset "$name";; esac
done < <(compgen -e)
unset PROFILE SHELL_SO SHELL CONF ENV NOTIFY REAL_HOME ISOLATION_SNAP
export LOGOS_INSPECTOR_FRAMEWORK="$FRAMEWORK" BIN OFFSCREEN=1
: > "$BASECAMP_HEADLESS_CONFIG"
export PROFILE="$OUT/package-profile"
# No profile argument is accepted. Construct it from verified release archives and
# only the explicitly allowlisted official Core module files (not module_data).
python3 "$HERE/stage-profile.py" "$CORE" "$PACKAGES" "$PROFILE"
export PORT=${JOURNEY_PORT:-3941} QML_INSPECTOR_PORT=${JOURNEY_PORT:-3941}
case "$PORT" in ''|*[!0-9]*) exit 2;; esac
if lsof -nP -iTCP:"$PORT" -sTCP:LISTEN >/dev/null 2>&1; then echo 'Inspector port already in use' >&2; exit 2; fi
RUNNER="$KIT/scripts/mac/bc-run-mac.sh"; ISOLATION="$KIT/scripts/mac/check-isolation.sh"
cleanup() { [ -n "${RUN:-}" ] && /bin/bash "$RUNNER" stop >/dev/null 2>&1 || true; }
trap cleanup EXIT
trap 'exit 130' INT
trap 'exit 143' TERM
fails=0
for name in onboarding testimonial-disconnected; do
  # Fixed reviewed journeys; never execute an arbitrary old local journey.
  export RUN="field-journey-$$-$name"
  /bin/bash "$ISOLATION" snapshot > "$OUT/$name.isolation-before.log"
  if /bin/bash "$RUNNER" start > "$OUT/$name.start.log" 2>&1; then
    # The actual inspector must bind exclusively to loopback. No remote UI.
    if lsof -nP -iTCP:"$PORT" -sTCP:LISTEN -Fn | grep -q '^n127\.0\.0\.1:' && ! lsof -nP -iTCP:"$PORT" -sTCP:LISTEN -Fn | grep '^n' | grep -qv '^n127\.0\.0\.1:'; then
      if node "$KIT/scripts/journey.mjs" "$HERE/$name.journey" --out "$OUT" --run "$RUN" > "$OUT/$name.log" 2>&1; then
        echo "PASS $name"
      else echo "FAIL $name"; fails=$((fails+1)); fi
    else echo "FAIL $name: inspector is not exclusively localhost"; fails=$((fails+1)); fi
  else echo "FAIL $name: inspector failed to start"; fails=$((fails+1)); fi
  if grep -qE 'Failed to (compile|load)|\.qml:[0-9]+.*(Error|TypeError|ReferenceError)|is not a type' "$HEADLESS_ROOT/headless-ui-runs/$RUN/run.log" 2>/dev/null; then
    echo "FAIL $name: QML runtime errors"; fails=$((fails+1))
  fi
  cleanup
  # No wallet is created/opened by these journeys. Fail if the new run gained
  # a storage.json even if every UI assertion passed.
  if find "$HEADLESS_ROOT/headless-ui-runs/$RUN" -type f -name storage.json -print -quit | grep -q .; then
    echo "FAIL $name: unexpected wallet storage"; exit 1
  fi
  /bin/bash "$ISOLATION" check > "$OUT/$name.isolation-after.log" || { echo "FAIL $name: macOS isolation changed"; exit 1; }
  unset RUN
done
[ "$fails" = 0 ]

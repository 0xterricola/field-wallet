#!/bin/bash
# Explicit local synthetic fixture only. Never release or use a live wallet.
set -euo pipefail
umask 077
[ "$#" -eq 7 ] || { echo "usage: $0 MODE KIT BIN FRAMEWORK CORE_MODULE_DIR PACKAGES FIXTURE_RUN"; exit 2; }
MODE=$1; KIT=$2; BIN=$3; FRAMEWORK=$4; CORE=$5; PACKAGES=$6; F=$(cd "$7" && pwd -P)
[ "$MODE" = ordinary ] || [ "$MODE" = devnet ] || exit 2
[ "$(git -C "$KIT" rev-parse HEAD)" = 78e593254146c81efcecd1a4f4b9fe7789a96d58 ]
[ -z "$(git -C "$KIT" status --porcelain --untracked-files=no)" ]
HERE=$(cd "$(dirname "$0")" && pwd -P)
[[ "$F" != *[[:space:]]* ]]
[ ! -e "$F/headless" ] && [ ! -e "$F/package-profile" ] && [ ! -e "$F/evidence" ]
python3 "$HERE/render-loopback-journeys.py" --fixture-run "$F"
# Only a validated generated fixture; the renderer checks the live chain.
while IFS= read -r name; do case "$name" in FIELD_WALLET_*|LEE_*|LEZ_*|LOGOS_*|QML_*|QT_*) unset "$name";; esac; done < <(compgen -e)
unset PROFILE SHELL_SO SHELL CONF ENV NOTIFY REAL_HOME ISOLATION_SNAP
export HEADLESS_ROOT="$F/headless" BASECAMP_HEADLESS_CONFIG="$F/empty-config" LOGOS_INSPECTOR_FRAMEWORK="$FRAMEWORK" BIN OFFSCREEN=1
export PROFILE="$F/package-profile" PORT=${JOURNEY_PORT:-3943} QML_INSPECTOR_PORT=${JOURNEY_PORT:-3943} QML_INSPECTOR_HOST=127.0.0.1 RUN="field-journey-loopback-$$"
: > "$BASECAMP_HEADLESS_CONFIG"
runner="$KIT/scripts/mac/bc-run-mac.sh"; iso="$KIT/scripts/mac/check-isolation.sh"
python3 "$HERE/stage-profile.py" "$CORE" "$PACKAGES" "$PROFILE"
MARKER=FIELD_WALLET_LOCAL_DEVNET_BUILD_NOT_FOR_RELEASE
if [ "$MODE" = devnet ]; then
  grep -aq "$MARKER" "$PROFILE/modules/field_wallet/field_wallet_plugin.dylib"
  python3 - "$F/readiness.json" <<'PY'
import json,sys
assert json.load(open(sys.argv[1]))["privateBalance"] > 0, "funded devnet fixture required"
PY
else
  if grep -aq "$MARKER" "$PROFILE/modules/field_wallet/field_wallet_plugin.dylib"; then echo "devnet package refused in ordinary phase"; exit 1; fi
fi
mkdir "$F/evidence"
"$iso" snapshot > "$F/isolation-before.log"
cleanup() { "$runner" stop; "$iso" check > "$F/isolation-after.log"; }
trap cleanup EXIT
trap 'exit 130' INT
trap 'exit 143' TERM
verify_listener() {
  local listeners
  listeners=$(lsof -nP -iTCP:"$PORT" -sTCP:LISTEN -Fn)
  printf '%s\n' "$listeners" | grep -q '^n127\.0\.0\.1:'
  ! printf '%s\n' "$listeners" | grep '^n' | grep -qv '^n127\.0\.0\.1:'
}
journey() { node "$KIT/scripts/journey.mjs" "$1" --out "$F/evidence" --run "$RUN"; }
cat > "$F/open.journey" <<'J'
timeout 30000
step Open Field
click sidebar.app.field_wallet_ui
expectvisible onboardingRecommendation
J
"$runner" start
verify_listener
journey "$F/open.journey"
"$runner" stop
python3 "$HERE/stage-loopback-wallet.py" --fixture-run "$F" --run "$RUN" > "$F/staged-env.json"
export ENV="$(python3 -c 'import json,sys; print(" ".join(k+"="+v for k,v in json.load(open(sys.argv[1])).items()))' "$F/staged-env.json")"
"$runner" restart
verify_listener
journey "$F/open.journey"
cat > "$F/unlock-dialog.journey" <<'J'
timeout 30000
step Verified staged wallet discovered
expect recommendedWalletAction :: this.enabled === true && this.text === 'Unlock wallet'
wait 1500
click recommendedWalletAction
expectvisible unlockWalletDialog
expectvisible unlockPassword
J
journey "$F/unlock-dialog.journey"
node "$HERE/unlock-isolated-review.mjs" "$F"
node "$HERE/select-loopback-account.mjs" "$F" sender
journey "$HERE/dashboard-readonly.journey"
node "$HERE/select-loopback-account.mjs" "$F" ownedPrivate
journey "$F/private-dashboard.journey"
node "$HERE/select-loopback-account.mjs" "$F" ownedPublic
node "$HERE/select-loopback-account.mjs" "$F" sender
if [ "$MODE" = devnet ]; then
  # The native journey should be on the genesis-funded sender, not the newly
  # created one-unit admission account. Use explicit verified account selection.
  journey "$F/native-fee-review.journey"
  node "$HERE/open-existing-loopback-draft.mjs" "$F"
  journey "$HERE/resume-existing-native-draft.journey"
  journey "$HERE/close-drafts.journey"
  journey "$HERE/shield-owned-picker.journey"
  node "$HERE/select-loopback-recipient.mjs" "$F" ownedPrivate
  journey "$HERE/shield-owned-review.journey"
  node "$HERE/select-loopback-account.mjs" "$F" ownedPrivate
  journey "$F/deshield-review.journey"
  journey "$HERE/sync-private.journey"
  journey "$HERE/private-owned-picker.journey"
  node "$HERE/select-loopback-recipient.mjs" "$F" ownedPrivateOther
  journey "$HERE/private-unsigned-owned-review.journey"
  journey "$HERE/private-owned-public-picker.journey"
  node "$HERE/select-loopback-recipient.mjs" "$F" ownedPublic
  cp "$HERE/private-unsigned-owned-review.journey" "$F/private-owned-public-review.journey"
  journey "$F/private-owned-public-review.journey"
  journey "$F/foreign-private-compose.journey"
  journey "$HERE/private-foreign-private-review.journey"
  node "$HERE/select-loopback-account.mjs" "$F" ownedPublic
  node "$HERE/select-loopback-account.mjs" "$F" sender
  cp "$F/foreign-private-compose.journey" "$F/public-foreign-private-compose.journey"
  journey "$F/public-foreign-private-compose.journey"
  journey "$HERE/public-foreign-private-review.journey"
  journey "$HERE/public-receive-advanced.journey"
  journey "$HERE/refresh-activity.journey"
fi

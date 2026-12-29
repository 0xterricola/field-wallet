#!/usr/bin/env bash
# Offline Testimonial V2 review-path validation: Core, Field UI, SDK and the
# Testimonial app's tests, the V2 provenance checks, and the package builds.
# Does not launch Basecamp or wallets, and contacts no chain.
# Optional: LEZREG=/path/to/checksummed/lezreg-0.2.1 adds the three-way codec
# check (registry codec, app encoder, deployed guest parser; needs rustc).
set -Eeuo pipefail
root="$(cd "$(dirname "$0")/.." && pwd)"
log="$(mktemp /tmp/field-testimonial-review.XXXXXX)"
scratch="$(mktemp -d /tmp/field-testimonial-review-build.XXXXXX)"
finish() {
    result=$?
    set +e
    if command -v pbcopy >/dev/null 2>&1; then
        pbcopy < "$log"
    fi
    printf '\nValidation exit: %s\nLog: %s\n' "$result" "$log"
    rm -rf "$scratch"
    exit "$result"
}
trap finish EXIT
run() {
    printf '\n==>'
    printf ' %q' "$@"
    printf '\n'
    "$@" 2>&1 | tee -a "$log"
}
cd "$root"
run nix build "path:$root?dir=modules/field_wallet#unit-tests" \
    --no-write-lock-file --no-link --accept-flake-config -L
run nix develop "path:$root?dir=modules/field_wallet_ui" \
    --no-write-lock-file --accept-flake-config -c bash \
    modules/field_wallet_ui/tests/run-native-tests.sh backend amount qml
run nix develop "path:$root?dir=modules/field_wallet_ui" \
    --no-write-lock-file --accept-flake-config -c bash -c \
    'set -euo pipefail; cmake -S "$1/sdk/cpp" -B "$2/sdk"; cmake --build "$2/sdk" -j4; ctest --test-dir "$2/sdk" --output-on-failure; cmake -S "$1/sdk/cpp/examples/testimonial-demo/ui/tests/backend" -B "$2/demo-backend"; cmake --build "$2/demo-backend" -j4; ctest --test-dir "$2/demo-backend" --output-on-failure' \
    _ "$root" "$scratch"
run nix develop "path:$root?dir=modules/field_wallet_ui" \
    --no-write-lock-file --accept-flake-config -c bash -c \
    'set -euo pipefail; runner="$(command -v qmltestrunner)"; qt_decl="$(cd "$(dirname "$runner")/.." && pwd)"; qmldir="$(find "$qt_decl" -path "*/QtQuick/Controls/qmldir" -print -quit)"; test -n "$qmldir"; imports="$(dirname "$(dirname "$(dirname "$qmldir")")")"; QT_QPA_PLATFORM=offscreen QT_QUICK_BACKEND=software QT_QUICK_CONTROLS_STYLE=Basic qmltestrunner -import "$imports" -input "$1/sdk/cpp/examples/testimonial-demo/ui/tests/qml"' \
    _ "$root"
run nix build "path:$root?dir=modules/field_wallet_ui#lgx-portable" \
    --override-input field_wallet "path:$root?dir=modules/field_wallet" \
    --no-write-lock-file --no-link --print-out-paths --accept-flake-config -L
run bash sdk/cpp/examples/testimonial-demo/build.sh
run bash sdk/cpp/examples/testimonial-demo/ui/build.sh
run env PYTHONDONTWRITEBYTECODE=1 python3 scripts/release/tests/test_testimonial_provenance.py
run env PYTHONDONTWRITEBYTECODE=1 python3 scripts/release/tests/test_testimonial_flake_locks.py
if [ -n "${LEZREG:-}" ]; then
    run python3 programs/testimonial-v2/check-registry-codec.py "$LEZREG"
fi

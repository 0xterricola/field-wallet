#!/usr/bin/env bash
# Require Field's release notices in a packaged directory.
#
#   scripts/release/check-notices.sh DIR [LABEL]
#
# DIR must hold every file of scripts/release/release-notices.nix, byte-identical to the
# canonical copy at the repository root: THIRD_PARTY_NOTICES.md (the license
# inventory, upstream license texts and open items), LICENSE-MIT and
# LICENSE-APACHE. A missing directory, a missing, empty or edited file fails.
# Prints one PASS/FAIL line per file; exits 0 only when every file passed.
set -uo pipefail
[ "$#" -ge 1 ] && [ "$#" -le 2 ] || { echo "usage: $0 DIR [LABEL]" >&2; exit 2; }
DIR="$1" LABEL="${2:-notices}"
ROOT="${FIELD_NOTICES_ROOT:-$(cd "$(dirname "$0")/../.." && pwd)}"
# Keep in step with scripts/release/release-notices.nix (scripts/basecamp/tests/test_check_lgx.sh checks it).
NOTICES=(THIRD_PARTY_NOTICES.md LICENSE-MIT LICENSE-APACHE)
FAILED=0
[ -d "$DIR" ] || { printf 'FAIL  %s: notices directory missing (%s)\n' "$LABEL" "$(basename "$DIR")"; exit 1; }
for n in "${NOTICES[@]}"; do
  if [ ! -s "$ROOT/$n" ]; then
    printf 'FAIL  %s: canonical %s missing in the source tree\n' "$LABEL" "$n"; FAILED=1
  elif [ ! -s "$DIR/$n" ]; then
    printf 'FAIL  %s: %s missing or empty\n' "$LABEL" "$n"; FAILED=1
  elif ! cmp -s "$ROOT/$n" "$DIR/$n"; then
    printf 'FAIL  %s: %s differs from the canonical copy\n' "$LABEL" "$n"; FAILED=1
  else
    printf 'PASS  %s: %s present and canonical\n' "$LABEL" "$n"
  fi
done
exit "$FAILED"

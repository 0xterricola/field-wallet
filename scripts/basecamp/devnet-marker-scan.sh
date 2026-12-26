#!/usr/bin/env bash
# Refuse local-devnet Field builds anywhere a release or catalog package is
# checked (check-lgx.sh, scripts/release/verify-signed-lgx.sh).
#
#   scripts/basecamp/devnet-marker-scan.sh PATH [PATH...]
#
# Scans every regular file under each PATH (an extracted package) for the
# strings only the loopback demo Core is built with
# (modules/field_wallet/src/local_devnet.h). Whatever the package or file is
# called, a hit means the package came from the devnet build.
# Exit 0: no marker; 1: marker found (paths printed); 2: nothing to scan or
# a scan error. Never passes because it found nothing to inspect.
set -uo pipefail
MARKERS='lez-local-devnet|FIELD_WALLET_DEVNET_SEQUENCER|FIELD_WALLET_LOCAL_DEVNET_BUILD_NOT_FOR_RELEASE|FIELD_WALLET_ADAPTER_TESTNET_ACCEPTANCE_NOT_FOR_RELEASE|FIELD_TESTIMONIAL_LOCAL_FIXTURE_NOT_FOR_RELEASE'
[ "$#" -gt 0 ] || { echo "usage: $0 PATH [PATH...]" >&2; exit 2; }
files=0
for p in "$@"; do
  [ -e "$p" ] || { echo "devnet scan: $p missing" >&2; exit 2; }
  n="$(find "$p" -type f | wc -l | tr -d ' ')" || exit 2
  files=$((files + n))
done
[ "$files" -gt 0 ] || { echo "devnet scan: no files to scan" >&2; exit 2; }
hits="$(grep -a -r -l -E "$MARKERS" "$@" 2>/dev/null)"
case $? in
  0) printf '%s\n' "$hits"; exit 1 ;;
  1) exit 0 ;;
  *) echo "devnet scan failed" >&2; exit 2 ;;
esac

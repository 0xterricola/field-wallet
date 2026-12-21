#!/usr/bin/env bash
# Focused tests for scripts/release/verify-signed-lgx.sh: a package from the
# local-devnet demo build is never released or catalogued, whatever its name.
# A stub lgx stands in for the pinned tool; no network, no nix, no keys.
set -uo pipefail
HERE="$(cd "$(dirname "$0")" && pwd)"
VERIFY="$HERE/../verify-signed-lgx.sh"
T="$(mktemp -d)"; trap 'rm -rf "$T"' EXIT
FAILS=0
DID="did:jwk:test-release-signer"

cat > "$T/lgx" <<'SH'
#!/usr/bin/env bash
# Stub lgx: every package is valid and signed by the test DID.
case "$1" in
  keyring) exit 0 ;;
  verify) [ "${3:-}" = --keyring-dir ] && echo "Signer is trusted"; exit 0 ;;
  signature) echo '{"did":"did:jwk:test-release-signer"}' ;;
  manifest) tar -xzOf "$2" manifest.json ;;
  *) exit 2 ;;
esac
SH
chmod +x "$T/lgx"

pkg() {  # pkg OUT NAME [MARKER]
  local d="$T/src-$RANDOM"; mkdir -p "$d/variants/darwin-arm64"
  printf '{"name":"%s","version":"0.1.0","main":{"darwin-arm64":"%s_plugin.dylib"},"hashes":{"root":"r"}}\n' "$2" "$2" > "$d/manifest.json"
  printf 'binary %s' "${3:-}" > "$d/variants/darwin-arm64/${2}_plugin.dylib"
  tar -czf "$1" -C "$d" manifest.json variants
}
printf '{"name":"field_wallet","version":"0.1.0"}\n' > "$T/meta.json"
printf '{"name":"renamed_core","version":"0.1.0"}\n' > "$T/renamed-meta.json"

expect() {  # expect 0|nonzero LABEL -- command...
  local want="$1" label="$2"; shift 3
  "$@" > "$T/out.txt" 2>&1; local got=$?
  if { [ "$want" = 0 ] && [ "$got" = 0 ]; } || { [ "$want" = nonzero ] && [ "$got" != 0 ]; }; then
    printf 'ok    %s\n' "$label"
  else
    printf 'FAIL  %s (exit %s)\n' "$label" "$got"; sed 's/^/      /' "$T/out.txt"; FAILS=1
  fi
}

pkg "$T/field_wallet.lgx" field_wallet
expect 0 "ordinary signed package passes and is catalogued" -- \
  bash "$VERIFY" --lgx "$T/lgx" --did "$DID" --hashes-out "$T/hashes.json" "$T/field_wallet.lgx=$T/meta.json"
[ -s "$T/hashes.json" ] || { echo "FAIL  no catalog hashes for the ordinary package"; FAILS=1; }

for marker in lez-local-devnet FIELD_WALLET_DEVNET_SEQUENCER FIELD_WALLET_LOCAL_DEVNET_BUILD_NOT_FOR_RELEASE; do
  rm -f "$T/devnet-hashes.json"
  pkg "$T/devnet.lgx" field_wallet "$marker"
  expect nonzero "devnet package is refused ($marker)" -- \
    bash "$VERIFY" --lgx "$T/lgx" --did "$DID" --hashes-out "$T/devnet-hashes.json" "$T/devnet.lgx=$T/meta.json"
  grep -q "local-devnet build cannot be released" "$T/out.txt" || { echo "FAIL  wrong refusal for $marker"; FAILS=1; }
  [ ! -e "$T/devnet-hashes.json" ] || { echo "FAIL  catalog hashes written for a devnet package"; FAILS=1; }
  pkg "$T/renamed.lgx" renamed_core "$marker"
  expect nonzero "renamed devnet package is refused ($marker)" -- \
    bash "$VERIFY" --lgx "$T/lgx" --did "$DID" "$T/renamed.lgx=$T/renamed-meta.json"
done

# One devnet package among good ones: nothing is catalogued.
rm -f "$T/mixed.json"; pkg "$T/devnet.lgx" field_wallet lez-local-devnet
expect nonzero "a batch with a devnet package writes no catalog hashes" -- \
  bash "$VERIFY" --lgx "$T/lgx" --did "$DID" --hashes-out "$T/mixed.json" \
  "$T/field_wallet.lgx=$T/meta.json" "$T/devnet.lgx=$T/meta.json"
[ ! -e "$T/mixed.json" ] || { echo "FAIL  catalog hashes written for a mixed batch"; FAILS=1; }

[ "$FAILS" = 0 ] && echo "verify-signed-lgx tests: PASS" || echo "verify-signed-lgx tests: FAILED"
exit "$FAILS"

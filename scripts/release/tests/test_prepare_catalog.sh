#!/usr/bin/env bash
# No Nix, network, signing key or wallet. Exercises scripts/release/
# prepare-catalog.sh against fixture packages and a stub lgx: preflight
# refusals happen before Nix, and a wrong signer, an untrusted signer, a
# moved hash, a metadata mismatch or a local-devnet Core prepares nothing.
set -euo pipefail
ROOT="$(cd "$(dirname "$0")/../../.." && pwd)"
T="$(mktemp -d)"; trap 'rm -rf "$T"' EXIT
DID='did:jwk:fixture-release'
mkdir -p "$T/bin"
cat > "$T/bin/nix" <<'NIX'
#!/bin/sh
touch "$NIX_MARKER"
exit 97
NIX
cat > "$T/bin/gh" <<'GH'
#!/bin/sh
touch "$GH_MARKER"
exit 98
GH
# Stub lgx: reads manifest.json / signature.json from the fixture archive.
cat > "$T/bin/lgx" <<'LGX'
#!/bin/sh
cmd="$1"; shift
case "$cmd" in
  keyring) echo "$3" > "$5/trusted"; exit 0 ;;
  verify)
    pkg="$1"
    tar -xOzf "$pkg" manifest.json >/dev/null 2>&1 || exit 1
    if [ "${2:-}" = --keyring-dir ]; then
      did="$(tar -xOzf "$pkg" signature.json | sed -n 's/.*"did": *"\([^"]*\)".*/\1/p')"
      if [ "$did" = "$(cat "$3/trusted")" ] && [ "${STUB_UNTRUSTED:-0}" = 0 ]; then
        echo "Signer is trusted"
      else
        echo "Signer is not trusted"
      fi
    fi
    exit 0 ;;
  signature) tar -xOzf "$1" signature.json 2>/dev/null || true ;;
  manifest) tar -xOzf "$1" manifest.json ;;
  *) exit 2 ;;
esac
LGX
chmod +x "$T/bin/nix" "$T/bin/gh" "$T/bin/lgx"

sha256_of() { if command -v sha256sum >/dev/null; then sha256sum "$1" | cut -d' ' -f1; else shasum -a 256 "$1" | cut -d' ' -f1; fi; }
make_pkg() {  # make_pkg NAME VERSION SIGNER [PLUGIN_TEXT]
  local d="$T/build-$1"
  rm -rf "$d"; mkdir -p "$d/variants/darwin-arm64"
  printf '%s' "${4:-plugin}" > "$d/variants/darwin-arm64/${1}_plugin.dylib"
  printf '{"name":"%s","version":"%s","main":{"darwin-arm64":"%s_plugin.dylib"},"hashes":{"root":"root-%s"}}\n' \
    "$1" "$2" "$1" "$1" > "$d/manifest.json"
  printf '{"did": "%s", "name": "Field Wallet Release"}\n' "$3" > "$d/signature.json"
  tar -czf "$T/signed/$1.lgx" -C "$d" manifest.json signature.json variants
}
record_hashes() {
  LGX="$T/bin/lgx" bash "$ROOT/scripts/release/verify-signed-lgx.sh" --lgx "$T/bin/lgx" --did "$DID" \
    --hashes-out "$T/signed/catalog-hashes.json" \
    "$T/signed/field_wallet.lgx=$ROOT/modules/field_wallet/metadata.json" \
    "$T/signed/field_wallet_ui.lgx=$ROOT/modules/field_wallet_ui/metadata.json" >/dev/null
}
fresh() {
  rm -rf "$T/signed" "$T/out" "$T/nix-called" "$T/gh-called"; mkdir -p "$T/signed"
  make_pkg field_wallet "$(jq -r .version "$ROOT/modules/field_wallet/metadata.json")" "$DID"
  make_pkg field_wallet_ui "$(jq -r .version "$ROOT/modules/field_wallet_ui/metadata.json")" "$DID"
  record_hashes
}
run() {  # run [ENV=VALUE...]: prepare with the stub lgx unless LGX is unset
  env PATH="$T/bin:$PATH" NIX_MARKER="$T/nix-called" GH_MARKER="$T/gh-called" \
    FIELD_RELEASE_DID="$DID" FIELD_REPOSITORY=owner/repo LGX="$T/bin/lgx" "$@" \
    bash "$ROOT/scripts/release/prepare-catalog.sh" "$T/signed" "$T/out" > "$T/result" 2>&1
}
refuses() {  # refuses MESSAGE LABEL [ENV...]
  local message="$1" label="$2"; shift 2
  if run "$@"; then echo "catalog unexpectedly passed: $label" >&2; cat "$T/result" >&2; exit 1; fi
  grep -Fq "$message" "$T/result" || { echo "wrong refusal for $label" >&2; cat "$T/result" >&2; exit 1; }
  [ ! -e "$T/nix-called" ] && [ ! -e "$T/gh-called" ] || { echo "$label reached nix or gh" >&2; exit 1; }
  if [ -d "$T/out" ] && [ -n "$(ls -A "$T/out")" ]; then echo "$label left output behind" >&2; ls -A "$T/out" >&2; exit 1; fi
  printf 'ok    catalog refuses %s\n' "$label"
}

# Preflight, before Nix (LGX unset so the pinned build would be next).
fresh; rm "$T/signed/catalog-hashes.json"
refuses catalog-hashes.json "missing catalog-hashes.json" LGX=
fresh; rm "$T/signed/field_wallet_ui.lgx"
refuses field_wallet_ui.lgx "missing field_wallet_ui.lgx" LGX=
fresh; refuses "not a did:jwk" "a non-did:jwk signer" LGX= FIELD_RELEASE_DID=did:key:x
fresh; refuses "owner/repo" "a malformed repository" LGX= FIELD_REPOSITORY='owner/repo/extra'
fresh; refuses "owner/repo" "a repository with shell characters" LGX= FIELD_REPOSITORY="owner/re'po"
fresh; printf '{}' > "$T/signed/catalog-hashes.json"
refuses "not a JSON list" "non-list catalog hashes" LGX=
fresh; mkdir -p "$T/out"; touch "$T/out/stale"
if run LGX=; then echo "non-empty OUT accepted" >&2; exit 1; fi
grep -Fq "new or empty" "$T/result"; [ ! -e "$T/nix-called" ]; rm -rf "$T/out"
echo 'ok    catalog refuses a non-empty output directory'

# Verification, with the stub lgx.
fresh; make_pkg field_wallet_ui "$(jq -r .version "$ROOT/modules/field_wallet_ui/metadata.json")" did:jwk:other
refuses "failed verification" "a package signed by another DID"
fresh; refuses "failed verification" "an untrusted signer" STUB_UNTRUSTED=1
fresh; make_pkg field_wallet 9.9.9 "$DID"; record_hashes 2>/dev/null || true
refuses "failed verification" "a version that differs from metadata"
fresh; python3 - "$T/signed/catalog-hashes.json" <<'PY'
import json, sys
d = json.load(open(sys.argv[1])); d[1]["sha256"] = "0" * 64
json.dump(d, open(sys.argv[1], "w"))
PY
refuses "sha256 differs" "a moved catalog hash"
fresh; python3 - "$T/signed/catalog-hashes.json" <<'PY'
import json, sys
d = json.load(open(sys.argv[1])); d.append(dict(d[0]))
json.dump(d, open(sys.argv[1], "w"))
PY
refuses "expected one entry" "a duplicated catalog entry"
fresh; make_pkg field_wallet "$(jq -r .version "$ROOT/modules/field_wallet/metadata.json")" "$DID" 'x lez-local-devnet x'
# With #19, verify-signed-lgx.sh itself refuses devnet packages, so the
# signing job could not have recorded hashes; the catalog check is earlier.
record_hashes 2>/dev/null || printf '[]\n' > "$T/signed/catalog-hashes.json"
refuses "local-devnet" "a local-devnet Field Core"

# A fully checked set is prepared, and nothing is published.
fresh; run || { cat "$T/result" >&2; exit 1; }
[ ! -e "$T/nix-called" ] && [ ! -e "$T/gh-called" ]
jq -e '.homepage | endswith("owner/repo")' "$T/out/logos-repo.json" >/dev/null
# The signing job's own selector must find exactly this DID.
[ "$(jq -er '.trustedSigners[] | select(.name == "Field Wallet Release") | .did' "$T/out/logos-repo.json")" = "$DID" ]
grep -Fq 'select(.name == "Field Wallet Release") | .did' "$ROOT/.github/workflows/field-release-candidates.yml"
for name in field_wallet field_wallet_ui; do
  v="$(jq -r .version "$ROOT/modules/$name/metadata.json")"
  cmp "$T/signed/$name.lgx" "$T/out/$name-v$v/$name-$v.lgx"
  jq -e --arg s "$(sha256_of "$T/signed/$name.lgx")" --arg d "$DID" \
    '.sha256 == $s and .signature.did == $d and .builtVariants == ["darwin-arm64"]' \
    "$T/out/$name-v$v/sidecar.json" >/dev/null
  grep -Fq "gh release create '$name-v$v' --repo 'owner/repo'" "$T/out/PUBLISH.md"
done
[ -z "$(find "$T/out" -name '.prepare.*')" ]
echo 'ok    catalog prepares a verified set and publishes nothing'

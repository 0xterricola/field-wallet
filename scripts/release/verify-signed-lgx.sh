#!/usr/bin/env bash
# Verify signed Field Wallet packages and record their catalog hashes.
#
#   scripts/release/verify-signed-lgx.sh --did DID [--lgx PATH] [--variants V[,V...]]
#       [--hashes-out FILE] PACKAGE.lgx=METADATA.json [PACKAGE.lgx=METADATA.json ...]
#
# For every package, fails (exit 1) unless all of these hold:
#   - `lgx verify` accepts its structure and signature;
#   - it is signed, by exactly DID (`lgx verify` alone exits 0 for a valid
#     signature from an untrusted key, so the DID is checked explicitly and the
#     signer must be reported trusted by a keyring holding only DID);
#   - its manifest name and version match METADATA.json, and its `main` lists
#     every required portable variant (default darwin-arm64);
#   - no archive entry has a recognizable key-file name (*.jwk, *.pem, *.key,
#     or a keys/ directory). This is a filename check only: it cannot detect
#     private key material embedded inside other files;
#   - nothing in it comes from the local-devnet demo build
#     (scripts/basecamp/devnet-marker-scan.sh), whatever it is named.
# Hashes (sha256 and size of the final file, manifest root hash) are written as
# JSON to --hashes-out. Signing adds manifest.sig, which changes the file's
# sha256 but not the root hash, so catalog hashes must come from signed files.
#
# LGX: --lgx PATH, else $LGX, else the pinned logos-package build via nix.
set -euo pipefail

LGX_REV="4bdd9041ebfbd06c2b22134afdcd27fce8a43f3c"   # logos-co/logos-package
DID=""; LGX="${LGX:-}"; VARIANTS="darwin-arm64"; HASHES_OUT=""; PAIRS=()
die() { echo "FAIL: $*" >&2; exit 1; }
while [ $# -gt 0 ]; do
  case "$1" in
    --did) DID="${2:?--did DID}"; shift 2 ;;
    --lgx) LGX="${2:?--lgx PATH}"; shift 2 ;;
    --variants) VARIANTS="${2:?--variants LIST}"; shift 2 ;;
    --hashes-out) HASHES_OUT="${2:?--hashes-out FILE}"; shift 2 ;;
    -h|--help) sed -n '2,23p' "$0"; exit 0 ;;
    -*) die "unknown option $1" ;;
    *) PAIRS+=("$1"); shift ;;
  esac
done
[ ${#PAIRS[@]} -gt 0 ] || die "no packages given"
[[ "$DID" == did:jwk:* ]] || die "expected signer must be a did:jwk DID (got '${DID:-nothing}')"
command -v jq >/dev/null || die "jq is required"
if [ -z "$LGX" ]; then
  out="$(nix build --no-link --print-out-paths "github:logos-co/logos-package/$LGX_REV#lgx")" ||
    die "could not build lgx at $LGX_REV"
  LGX="$out/bin/lgx"
fi
[ -x "$LGX" ] || die "lgx not executable: $LGX"
sha256() { if command -v sha256sum >/dev/null; then sha256sum "$1" | cut -d' ' -f1; else shasum -a 256 "$1" | cut -d' ' -f1; fi; }

TRUST="$(mktemp -d)"; trap 'rm -rf "$TRUST"' EXIT
"$LGX" keyring add expected-signer "$DID" --dir "$TRUST" >/dev/null || die "could not create a keyring for $DID"

RESULTS="[]"
for pair in "${PAIRS[@]}"; do
  pkg="${pair%%=*}"; meta="${pair#*=}"
  [ "$pkg" != "$pair" ] || die "expected PACKAGE.lgx=METADATA.json, got $pair"
  [ -s "$pkg" ] || die "missing package $pkg"
  [ -s "$meta" ] || die "missing metadata $meta"
  label="$(basename "$pkg")"

  "$LGX" verify "$pkg" >/dev/null || die "$label: lgx verify rejected the package"

  # The pinned lgx prints nothing and exits 0 for an unsigned package and
  # exits 1 for an unreadable one; the assignment keeps the two apart.
  sig="$("$LGX" signature "$pkg")" || die "$label: cannot read the signature"
  [ -n "$sig" ] || die "$label: package is unsigned"
  actual="$(jq -er .did <<< "$sig")" || die "$label: signature has no DID"
  [ "$actual" = "$DID" ] || die "$label: signed by $actual, expected $DID"

  trust_out="$("$LGX" verify "$pkg" --keyring-dir "$TRUST" 2>&1)" || die "$label: verification with the expected keyring failed"
  grep -q "Signer is trusted" <<< "$trust_out" || die "$label: signer is not trusted by a keyring holding only the expected DID"

  manifest="$("$LGX" manifest "$pkg" --json)" || die "$label: cannot read the manifest"
  name="$(jq -er .name "$meta")"; version="$(jq -er .version "$meta")"
  jq -e --arg n "$name" --arg v "$version" '.name == $n and .version == $v' <<< "$manifest" >/dev/null ||
    die "$label: manifest name/version differ from $meta ($name $version)"
  # List once: `tar | grep -q` would fail under pipefail when grep stops early.
  listing="$(tar -tzf "$pkg")" || die "$label: cannot list the archive"
  IFS=',' read -r -a want <<< "$VARIANTS"
  for v in "${want[@]}"; do
    jq -e --arg v "$v" '.main | has($v)' <<< "$manifest" >/dev/null || die "$label: portable variant $v missing from manifest main"
    grep -q "^variants/$v/" <<< "$listing" || die "$label: variants/$v/ missing from the archive"
  done
  if grep -Eiq '\.(jwk|pem|key)$|(^|/)\.?keys?/' <<< "$listing"; then
    die "$label: archive contains an entry with a key-file name"
  fi
  scan="$TRUST/extract-$label"; mkdir -p "$scan"
  tar -xzf "$pkg" -C "$scan" || die "$label: cannot extract the archive for the devnet scan"
  scan_rc=0; bash "$(dirname "$0")/../basecamp/devnet-marker-scan.sh" "$scan" >/dev/null 2>&1 || scan_rc=$?
  [ "$scan_rc" != 1 ] || die "$label: local-devnet build cannot be released or catalogued"
  [ "$scan_rc" = 0 ] || die "$label: local-devnet scan failed"

  root="$(jq -r '.hashes.root // ""' <<< "$manifest")"
  [ -n "$root" ] || die "$label: manifest has no root hash"
  sha="$(sha256 "$pkg")"; size="$(wc -c < "$pkg" | tr -d ' ')"
  RESULTS="$(jq --arg file "$label" --arg name "$name" --arg version "$version" --arg sha256 "$sha" \
      --argjson size "$size" --arg rootHash "$root" --arg did "$DID" --argjson variants "$(jq -c '.main | keys' <<< "$manifest")" \
      '. + [{file: $file, name: $name, version: $version, sha256: $sha256, size: $size,
             rootHash: $rootHash, signerDid: $did, variants: $variants}]' <<< "$RESULTS")"
  echo "PASS: $label ($name $version) signed by the expected DID; variants $(jq -c '.main | keys' <<< "$manifest"); sha256 $sha"
done

if [ -n "$HASHES_OUT" ]; then
  printf '%s\n' "$RESULTS" > "$HASHES_OUT"
  echo "Catalog hashes written to $HASHES_OUT"
fi

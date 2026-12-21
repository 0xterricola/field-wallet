#!/usr/bin/env bash
# Prepare Field Wallet's catalog for human-approved publication. Publishes
# nothing, signs nothing, pushes nothing.
#
#   scripts/release/prepare-catalog.sh SIGNED_DIR OUT_DIR
#
# SIGNED_DIR is the `field-signed-candidates` artifact of the protected
# signing workflow (.github/workflows/field-release-candidates.yml):
# field_wallet.lgx, field_wallet_ui.lgx and catalog-hashes.json.
#
# Requires FIELD_RELEASE_DID (the release key's did:jwk) and
# FIELD_REPOSITORY (owner/repo of the catalog repository) in the
# environment. LGX may name a pinned lgx binary; otherwise it is built from
# the pinned logos-package revision. Writes to OUT_DIR:
#   logos-repo.json            catalog descriptor (commit at the repository root)
#   <name>-v<version>/         per release: the signed .lgx and sidecar.json
#   PUBLISH.md                 the exact publication commands, for a person to run
# Every package is re-verified with scripts/release/verify-signed-lgx.sh
# (signer, trust, name, version, variants, key-file names) and its fresh
# hashes must equal the signing job's catalog-hashes.json, or nothing is
# prepared. Field's packages resolve lez_core from the official Logos
# catalog, which must stay enabled.
set -euo pipefail

SIGNED="${1:?usage: $0 SIGNED_DIR OUT_DIR}"; OUT="${2:?usage: $0 SIGNED_DIR OUT_DIR}"
ROOT="$(git -C "$(dirname "$0")" rev-parse --show-toplevel)"
LGX_REF="github:logos-co/logos-package/4bdd9041ebfbd06c2b22134afdcd27fce8a43f3c"
: "${FIELD_RELEASE_DID:?set FIELD_RELEASE_DID to the did:jwk of the release key}"
: "${FIELD_REPOSITORY:?set FIELD_REPOSITORY to owner/repo of the catalog repository}"
case "$FIELD_RELEASE_DID" in did:jwk:*) ;; *) echo "FIELD_RELEASE_DID is not a did:jwk" >&2; exit 1 ;; esac
case "$FIELD_REPOSITORY" in
  */*/*|/*|*/|*[!A-Za-z0-9._/-]*) echo "FIELD_REPOSITORY must be owner/repo" >&2; exit 1 ;;
  */*) ;;
  *) echo "FIELD_REPOSITORY must be owner/repo" >&2; exit 1 ;;
esac
[ -s "$SIGNED/catalog-hashes.json" ] || { echo "missing or empty catalog-hashes.json" >&2; exit 1; }
for name in field_wallet field_wallet_ui; do
  [ -s "$SIGNED/$name.lgx" ] || { echo "missing or empty $name.lgx" >&2; exit 1; }
done
python3 -c 'import json,sys; d=json.load(open(sys.argv[1])); assert isinstance(d, list)' \
  "$SIGNED/catalog-hashes.json" 2>/dev/null || { echo "catalog-hashes.json is not a JSON list" >&2; exit 1; }
if [ -e "$OUT" ] && [ -n "$(ls -A "$OUT" 2>/dev/null)" ]; then
  echo "OUT_DIR must be new or empty" >&2; exit 1
fi
mkdir -p "$OUT"; OUT="$(cd "$OUT" && pwd)"
SIGNED="$(cd "$SIGNED" && pwd)"
if [ -z "${LGX:-}" ]; then
  LGX="$(nix build --no-link --print-out-paths --accept-flake-config "$LGX_REF#lgx")/bin/lgx"
fi
[ -x "$LGX" ] || { echo "lgx not executable: $LGX" >&2; exit 1; }
WORK="$(mktemp -d "$OUT/.prepare.XXXXXX")"; trap 'rm -rf "$WORK"' EXIT

# Defense in depth: even a renamed, signed local-devnet artifact is
# ineligible for the catalog.
tar -xOf "$SIGNED/field_wallet.lgx" variants/darwin-arm64/field_wallet_plugin.dylib > "$WORK/plugin"
if grep -a -q -E 'lez-local-devnet|FIELD_WALLET_DEVNET_SEQUENCER' "$WORK/plugin"; then
  echo 'local-devnet Field Core cannot enter the release catalog' >&2
  exit 1
fi

# Signer, trust, names, versions, variants and key-file names, from the signed
# files themselves; the fresh hashes must equal the signing job's record.
bash "$ROOT/scripts/release/verify-signed-lgx.sh" \
  --lgx "$LGX" --did "$FIELD_RELEASE_DID" --variants darwin-arm64 \
  --hashes-out "$WORK/fresh-hashes.json" \
  "$SIGNED/field_wallet.lgx=$ROOT/modules/field_wallet/metadata.json" \
  "$SIGNED/field_wallet_ui.lgx=$ROOT/modules/field_wallet_ui/metadata.json" > "$WORK/verify.log" 2>&1 \
  || { sed "s#$HOME#~#g" "$WORK/verify.log" >&2; echo "signed packages failed verification" >&2; exit 1; }
python3 - "$SIGNED/catalog-hashes.json" "$WORK/fresh-hashes.json" <<'PY'
import json, sys
recorded, fresh = json.load(open(sys.argv[1])), json.load(open(sys.argv[2]))
for name in ("field_wallet", "field_wallet_ui"):
    r = [e for e in recorded if isinstance(e, dict) and e.get("name") == name]
    f = [e for e in fresh if e.get("name") == name]
    if len(r) != 1 or len(f) != 1:
        sys.exit(f"{name}: expected one entry in catalog-hashes.json, found {len(r)}")
    for key in ("sha256", "size", "rootHash", "version", "signerDid"):
        if r[0].get(key) != f[0].get(key):
            sys.exit(f"{name}: {key} differs from catalog-hashes.json")
PY

python3 - "$ROOT/catalog/logos-repo.template.json" "$WORK/logos-repo.json" <<'PY'
import json, os, sys
text = open(sys.argv[1]).read()
text = text.replace("__FIELD_REPOSITORY__", os.environ["FIELD_REPOSITORY"])
text = text.replace("__FIELD_RELEASE_DID__", os.environ["FIELD_RELEASE_DID"])
doc = json.loads(text)
# Same entry shape the signing job checks (.github/workflows/
# field-release-candidates.yml, docs/RELEASE_SIGNING.md "3. Catalog").
assert doc["schemaVersion"] == 1
assert doc["trustedSigners"] == [{"name": "Field Wallet Release", "did": os.environ["FIELD_RELEASE_DID"]}]
assert "__" not in json.dumps(doc)
open(sys.argv[2], "w").write(json.dumps(doc, indent=2) + "\n")
PY

{
  echo "# Field Wallet catalog publication (run by a person, after approval)"
  echo
  echo "Repository: $FIELD_REPOSITORY. Signer: $FIELD_RELEASE_DID."
  echo
  echo "1. Commit logos-repo.json at the repository root (it must list the same DID)."
  echo "2. Create one release per package, then rebuild the index:"
  echo
  echo '```sh'
} > "$WORK/PUBLISH.md"

for name in field_wallet field_wallet_ui; do
  pkg="$SIGNED/$name.lgx"
  sig="$("$LGX" signature "$pkg")"
  manifest="$("$LGX" manifest "$pkg" --json)"
  version="$(python3 -c 'import json,sys; m=json.loads(sys.argv[1]); assert m["name"]==sys.argv[2]; print(m["version"])' "$manifest" "$name")"
  case "$version" in *[!0-9A-Za-z.+-]*|"") echo "$name: unexpected version" >&2; exit 1 ;; esac
  tag="$name-v$version"
  mkdir -p "$WORK/$tag"
  cp "$pkg" "$WORK/$tag/$name-$version.lgx"
  # sidecar.json in the official catalog's format (logos-modules-release
  # scripts/release-module.sh write_sidecar), from the signed file.
  python3 - "$WORK/$tag/$name-$version.lgx" "$manifest" "$sig" "$tag" > "$WORK/$tag/sidecar.json" <<'PY'
import datetime, hashlib, json, sys
path, manifest, sig, tag = sys.argv[1], json.loads(sys.argv[2]), sys.argv[3], sys.argv[4]
data = open(path, "rb").read()
side = {
    "publisherRef": tag,
    "releasedAt": datetime.datetime.now(datetime.timezone.utc).strftime("%Y-%m-%dT%H:%M:%SZ"),
    "sha256": hashlib.sha256(data).hexdigest(),
    "size": len(data),
    "rootHash": manifest.get("hashes", {}).get("root", ""),
    "builtVariants": sorted(manifest.get("main", {})),
    "missingVariants": [],
    "manifest": manifest,
    "signature": json.loads(sig),
}
print(json.dumps(side, indent=2))
PY
  python3 - "$SIGNED/catalog-hashes.json" "$WORK/$tag/sidecar.json" "$name" <<'PY'
import json, sys
hashes, side, name = json.load(open(sys.argv[1])), json.load(open(sys.argv[2])), sys.argv[3]
match = [e for e in hashes if e.get("name") == name][0]
if match.get("sha256") != side["sha256"] or match.get("rootHash") != side["rootHash"]:
    sys.exit(f"{name}: copied package differs from catalog-hashes.json")
PY
  echo "gh release create '$tag' --repo '$FIELD_REPOSITORY' --title '$tag' --notes 'Signed by Field Wallet Release ($FIELD_RELEASE_DID)' '$tag/$name-$version.lgx' '$tag/sidecar.json'" >> "$WORK/PUBLISH.md"
done
{
  echo "# then rebuild the catalog index (catalog/rebuild-index.workflow.yml, once enabled):"
  echo "gh workflow run rebuild-index.yml --repo '$FIELD_REPOSITORY'"
  echo '```'
  echo
  echo "3. Fresh-install check: a new Basecamp profile, Settings → Package Repositories →"
  echo "   add https://raw.githubusercontent.com/$FIELD_REPOSITORY/main/logos-repo.json,"
  echo "   trust \"Field Wallet Release\" when asked, install Field Wallet."
} >> "$WORK/PUBLISH.md"

# Only a fully checked set leaves the work directory.
rm -f "$WORK/plugin" "$WORK/fresh-hashes.json" "$WORK/verify.log"
for entry in "$WORK"/* ; do mv "$entry" "$OUT/"; done
echo "CATALOG PREPARED: $OUT (nothing published)" | sed "s#$HOME#~#g"

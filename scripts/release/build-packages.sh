#!/usr/bin/env bash
# Build Field Wallet's Basecamp packages, and optionally the separate
# Testimonial app and the CLI, from the committed revision.
#
#   scripts/release/build-packages.sh OUT_DIR [--with-testimonial] [--with-cli]
#
#   field_wallet.lgx, field_wallet_ui.lgx            the Basecamp release pair
#                                                    (scripts/basecamp/package.sh)
#   testimonial.lgx, testimonial_ui.lgx              --with-testimonial: the separate
#                                                    Testimonial app (SDK example;
#                                                    installed from files, never
#                                                    catalogued)
#   field-wallet-cli                                 --with-cli: Nix out path
#   native_routes_probe.lgx, native_routes_probe_ui.lgx
#                                                    --with-probe: the Native Routes
#                                                    acceptance probe (SDK example;
#                                                    disposable sandboxes only, never
#                                                    catalogued)
#
# Everything is built from HEAD: the release pair by package.sh (a pinned
# git revision), the Testimonial app and the CLI from a temporary worktree of
# the same commit. The checkout must be clean, and the official Core and LEZ
# pins and both icons must be the reviewed ones. Every package passes
# `lgx verify` (pinned tool) and scripts/basecamp/check-lgx.sh, which includes
# the local-devnet marker scan, and is listed in SHA256SUMS. Nothing is
# signed, uploaded, installed or published, and no lock file is written.
# Exit status: 0 only when every package was built and checked.
set -euo pipefail

usage() { echo "usage: $0 OUT_DIR [--with-testimonial] [--with-cli] [--with-probe]" >&2; exit 2; }
[ "$#" -ge 1 ] || usage
OUT="$1"; shift
case "$OUT" in -*|"") usage ;; esac
WITH_TESTIMONIAL=0; WITH_CLI=0; WITH_PROBE=0
for a in "$@"; do
  case "$a" in
    --with-testimonial) WITH_TESTIMONIAL=1 ;;
    --with-cli) WITH_CLI=1 ;;
    --with-probe) WITH_PROBE=1 ;;
    *) echo "unknown option $a" >&2; usage ;;
  esac
done

ROOT="$(git -C "$(dirname "$0")" rev-parse --show-toplevel)"
LGX_REF="github:logos-co/logos-package/4bdd9041ebfbd06c2b22134afdcd27fce8a43f3c"
CORE_REV=6f12c2528ac9c113fbc40853dcde10f4eb12dbb2
LEZ_REV=347821138182b9daf09b5a8472ef003d959f51b2
FIELD_ICON_SHA=f88924fdc77fd12c56c7fc39854b9437faf084b9a03f5ea3943cee8850a94e3f
TESTIMONIAL_ICON_SHA=aa4b7d3382adba8536855d6750da3d50306837ad9dc0f827f2b50382826e0b33
NIX=(nix --extra-experimental-features 'nix-command flakes')
BUILD_FLAGS=(--no-update-lock-file --no-write-lock-file --no-link --print-out-paths --accept-flake-config -L)

san() { sed "s#$HOME#~#g"; }
sanitize_file() { [ -f "$1" ] || return 0; san < "$1" > "$1.clean"; mv "$1.clean" "$1"; }
stop() {  # stop STATUS MESSAGE [LOG]
  [ -z "${3:-}" ] || sanitize_file "$3"
  printf 'STOP: %s (exit %s)\n' "$2" "$1" >&2
  exit "$1"
}
sha256() { if command -v shasum >/dev/null; then shasum -a 256 "$1"; else sha256sum "$1"; fi | cut -d' ' -f1; }

# --- preflight: nothing is built unless every check passes -----------------
[ -z "$(git -C "$ROOT" status --porcelain --untracked-files=no)" ] \
  || stop 1 'tracked files differ from HEAD; commit or discard them first'
[ -z "$(git -C "$ROOT" status --porcelain --untracked-files=all -- modules sdk scripts)" ] \
  || stop 1 'untracked files under modules/, sdk/ or scripts/; remove them first'
LOCKS=(modules/field_wallet/flake.lock modules/field_wallet_ui/flake.lock)
[ "$WITH_TESTIMONIAL" = 1 ] && LOCKS+=(sdk/cpp/examples/testimonial-demo/flake.lock sdk/cpp/examples/testimonial-demo/ui/flake.lock)
[ "$WITH_PROBE" = 1 ] && LOCKS+=(sdk/cpp/examples/native-routes-probe/flake.lock sdk/cpp/examples/native-routes-probe/ui/flake.lock)
for lock in "${LOCKS[@]}"; do
  grep -q "$CORE_REV" "$ROOT/$lock" || stop 1 "$lock does not pin official Core $CORE_REV"
  grep -q "$LEZ_REV" "$ROOT/$lock" || stop 1 "$lock does not pin LEZ $LEZ_REV"
done
[ "$(sha256 "$ROOT/modules/field_wallet_ui/src/icons/field_wallet.png")" = "$FIELD_ICON_SHA" ] \
  || stop 1 'the Field Wallet icon is not the reviewed one'
if [ "$WITH_TESTIMONIAL" = 1 ]; then
  [ "$(sha256 "$ROOT/sdk/cpp/examples/testimonial-demo/ui/icon.png")" = "$TESTIMONIAL_ICON_SHA" ] \
    || stop 1 'the Testimonial app icon is not the reviewed one'
fi
REV="$(git -C "$ROOT" rev-parse HEAD)"

mkdir -p "$OUT"; OUT="$(cd "$OUT" && pwd -P)"
[ -z "$(ls -A "$OUT")" ] || stop 1 "OUT_DIR must be new or empty"
echo "Source revision: $REV"

# A temporary worktree of exactly HEAD for the builds that read a directory.
WT=""
cleanup() { [ -z "$WT" ] || git -C "$ROOT" worktree remove --force "$WT" >/dev/null 2>&1 || true; }
trap cleanup EXIT
if [ "$WITH_TESTIMONIAL" = 1 ] || [ "$WITH_CLI" = 1 ] || [ "$WITH_PROBE" = 1 ]; then
  WT="$(mktemp -d "${TMPDIR:-/tmp}/field-release-wt.XXXXXX")"
  rmdir "$WT"
  git -C "$ROOT" worktree add --quiet --detach "$WT" "$REV" || stop 1 'could not create the release worktree'
  [ "$(git -C "$WT" rev-parse HEAD)" = "$REV" ] || stop 1 'release worktree is not at HEAD'
fi

if LGX_PATH="$("${NIX[@]}" build --no-link --print-out-paths --accept-flake-config "$LGX_REF#lgx" 2> "$OUT/lgx-build.log")"; then
  LGX="$LGX_PATH/bin/lgx"; sanitize_file "$OUT/lgx-build.log"
else
  stop "$?" 'verification tool build failed' "$OUT/lgx-build.log"
fi

# --- the Basecamp release pair ------------------------------------------------
if bash "$ROOT/scripts/basecamp/package.sh" "$OUT" > "$OUT/package-sh.log" 2>&1; then
  sanitize_file "$OUT/package-sh.log"
else
  stop "$?" 'scripts/basecamp/package.sh failed' "$OUT/package-sh.log"
fi
grep -q "^Source revision: $REV$" "$OUT/package-report.txt" \
  || stop 1 'package.sh did not build the committed revision'
PKGS=(field_wallet field_wallet_ui)

# --- the separate Testimonial app ---------------------------------------------
if [ "$WITH_TESTIMONIAL" = 1 ]; then
  for part in "" "ui/"; do
    name="testimonial"; [ -z "$part" ] || name="testimonial_ui"
    if bash "$WT/sdk/cpp/examples/testimonial-demo/${part}build.sh" --package "$OUT" > "$OUT/$name.build.log" 2>&1; then
      sanitize_file "$OUT/$name.build.log"
    else
      stop "$?" "$name build failed" "$OUT/$name.build.log"
    fi
    [ -f "$OUT/$name.lgx" ] || stop 1 "no $name.lgx"
    PKGS+=("$name")
  done
fi

# --- the Native Routes acceptance probe (never catalogued) ---------------------
if [ "$WITH_PROBE" = 1 ]; then
  for part in "" "ui/"; do
    name="native_routes_probe"; [ -z "$part" ] || name="native_routes_probe_ui"
    if bash "$WT/sdk/cpp/examples/native-routes-probe/${part}build.sh" --package "$OUT" > "$OUT/$name.build.log" 2>&1; then
      sanitize_file "$OUT/$name.build.log"
    else
      stop "$?" "$name build failed" "$OUT/$name.build.log"
    fi
    [ -f "$OUT/$name.lgx" ] || stop 1 "no $name.lgx"
    PKGS+=("$name")
  done
fi

# --- checks on every package --------------------------------------------------
: > "$OUT/REPORT.txt"
echo "revision $REV" >> "$OUT/REPORT.txt"
for p in "${PKGS[@]}"; do
  if "$LGX" verify "$OUT/$p.lgx" > "$OUT/$p.verify.txt" 2>&1; then
    sanitize_file "$OUT/$p.verify.txt"
  else
    stop "$?" "$p failed lgx verify" "$OUT/$p.verify.txt"
  fi
  if bash "$ROOT/scripts/basecamp/check-lgx.sh" "$p" "$OUT/$p.lgx" "${p}_plugin.dylib" \
      "${VARIANT:-darwin-arm64}" "$OUT" > "$OUT/$p.checks.txt" 2>&1; then
    sanitize_file "$OUT/$p.checks.txt"
  else
    rc=$?; sanitize_file "$OUT/$p.checks.txt"; cat "$OUT/$p.checks.txt" >&2
    stop "$rc" "$p failed package checks (portability, inspector, devnet exclusion or release notices)"
  fi
  manifest="$(tar -xOf "$OUT/$p.lgx" manifest.json)" || stop 1 "$p has no readable manifest"
  python3 - "$p" "$manifest" >> "$OUT/REPORT.txt" <<'PY'
import json, sys
name, m = sys.argv[1], json.loads(sys.argv[2])
assert m["name"] == name, (m["name"], name)
assert "darwin-arm64" in m.get("main", {}), name
print(f"{name} {m['version']} variants={','.join(sorted(m.get('main', {})))} root={m.get('hashes', {}).get('root', '')}")
PY
done
(cd "$OUT" && for p in "${PKGS[@]}"; do printf '%s  %s\n' "$(sha256 "$p.lgx")" "$p.lgx"; done > SHA256SUMS)

# --- the CLI (ordinary Core only) ----------------------------------------------
if [ "$WITH_CLI" = 1 ]; then
  # `?dir=` keeps the whole worktree as the flake source, so the modules can
  # read the root release notices (scripts/release/release-notices.nix).
  if CLI="$("${NIX[@]}" build "path:$WT?dir=modules/field_wallet_ui#cli" \
      --override-input field_wallet "path:$WT?dir=modules/field_wallet" \
      "${BUILD_FLAGS[@]}" 2> "$OUT/cli.build.log")"; then
    sanitize_file "$OUT/cli.build.log"
  else
    stop "$?" 'CLI build failed' "$OUT/cli.build.log"
  fi
  [ -x "$CLI/bin/field-wallet-cli" ] || stop 1 'CLI binary missing'
  [ ! -e "$CLI/share/FIELD_WALLET_LOCAL_DEVNET" ] || stop 1 'the ordinary CLI carries the devnet marker'
  if bash "$ROOT/scripts/basecamp/devnet-marker-scan.sh" "$CLI/share/modules/field_wallet" > "$OUT/cli.devnet-scan.txt" 2>&1; then
    sanitize_file "$OUT/cli.devnet-scan.txt"
  else
    stop "$?" 'the ordinary CLI contains a local-devnet Field Core' "$OUT/cli.devnet-scan.txt"
  fi
  # The CLI carries the release notices itself and in its bundled Core.
  if bash "$ROOT/scripts/release/check-notices.sh" "$CLI/share/doc/field-wallet-cli" field-wallet-cli \
        > "$OUT/cli.notices.txt" 2>&1 \
     && bash "$ROOT/scripts/release/check-notices.sh" "$CLI/share/modules/field_wallet/notices" \
        field-wallet-cli/field_wallet >> "$OUT/cli.notices.txt" 2>&1; then
    sanitize_file "$OUT/cli.notices.txt"
  else
    rc=$?; sanitize_file "$OUT/cli.notices.txt"; cat "$OUT/cli.notices.txt" >&2
    stop "$rc" 'the CLI does not carry the release notices' "$OUT/cli.notices.txt"
  fi
  echo "field-wallet-cli $CLI/bin/field-wallet-cli" >> "$OUT/REPORT.txt"
fi

san < "$OUT/REPORT.txt"
san < "$OUT/SHA256SUMS"
echo "PACKAGES OK: $OUT" | san

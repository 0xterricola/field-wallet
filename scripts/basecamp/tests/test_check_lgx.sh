#!/usr/bin/env bash
# Focused tests for scripts/basecamp/check-lgx.sh: a missing input, a
# missing tool or a failed check must fail; only a complete, clean package
# passes. Uses fake archives and a stub otool; no network, no nix.
set -uo pipefail
HERE="$(cd "$(dirname "$0")" && pwd)"
CHECK="$HERE/../check-lgx.sh"
ROOT="$(cd "$HERE/../../.." && pwd)"
T="$(mktemp -d)"; trap 'rm -rf "$T"' EXIT
FAILS=0
expect() {  # expect 0|nonzero LABEL -- command...
  local want="$1" label="$2"; shift 3
  "$@" > "$T/out.txt" 2>&1; local got=$?
  if { [ "$want" = 0 ] && [ "$got" = 0 ]; } || { [ "$want" = nonzero ] && [ "$got" != 0 ]; }; then
    printf 'ok    %s\n' "$label"
  else
    printf 'FAIL  %s (exit %s)\n' "$label" "$got"; sed 's/^/      /' "$T/out.txt"; FAILS=1
  fi
}
must_not_pass_all() {  # the output must not claim the checked property
  if grep -q "^PASS  .*$1" "$T/out.txt"; then printf 'FAIL  output claims PASS: %s\n' "$1"; FAILS=1; fi
}

# Stub inspectors: clean, reporting a store path, failing, and absent.
mkdir -p "$T/bin"
printf '#!/bin/sh\necho "$2:"; echo "  @rpath/libQt6Core.dylib"\n' > "$T/bin/otool-clean"
printf '#!/bin/sh\necho "$2:"; echo "  /nix/store/abc-qt/lib/libQt6Core.dylib"\n' > "$T/bin/otool-store"
printf '#!/bin/sh\necho "otool: cannot read" >&2; exit 1\n' > "$T/bin/otool-broken"
chmod +x "$T/bin/"*

make_pkg() {  # make_pkg NAME OUT [no-manifest] [no-lib] [inspector] [wrong-name]
  local name="$1" out="$2"; shift 2
  local d="$T/src-$name-$RANDOM"; mkdir -p "$d/variants/darwin-arm64"
  case " $* " in *" no-manifest "*) ;; *)
    local mname="$name"; case " $* " in *" wrong-name "*) mname="other";; esac
    local author=""
    case "$name" in field_wallet|field_wallet_ui|testimonial|testimonial_ui) author=',"author":"lns:terricola"';; esac
    case " $* " in *" wrong-author "*) author=',"author":"lns:someone-else"';; *" no-author "*) author='';; esac
    printf '{"name":"%s","version":"1.0.0","main":{"darwin-arm64":"variants/darwin-arm64/%s_plugin.dylib"}%s}\n' "$mname" "$name" "$author" > "$d/manifest.json";;
  esac
  case " $* " in *" no-lib "*) echo text > "$d/variants/darwin-arm64/readme.txt" ;; *)
    printf 'binary' > "$d/variants/darwin-arm64/${name}_plugin.dylib";;
  esac
  case " $* " in *" inspector "*) echo "QmlInspector" >> "$d/variants/darwin-arm64/${name}_plugin.dylib";; esac
  case " $* " in *" notices "*|*" edited-notice "*|*" missing-notice "*)
    local n="$d/variants/darwin-arm64/notices"; mkdir -p "$n"
    cp "$ROOT/THIRD_PARTY_NOTICES.md" "$ROOT/LICENSE-MIT" "$ROOT/LICENSE-APACHE" "$n/"
    case " $* " in *" edited-notice "*) echo "edited" >> "$n/THIRD_PARTY_NOTICES.md";; esac
    case " $* " in *" missing-notice "*) rm -f "$n/LICENSE-APACHE";; esac;;
  esac
  tar -czf "$out" -C "$d" .
}

run() { OTOOL="$1" bash "$CHECK" demo "$2" demo_plugin.dylib darwin-arm64 "$T/work"; }

make_pkg demo "$T/good.lgx"
expect 0 "clean package passes" -- run "$T/bin/otool-clean" "$T/good.lgx"

expect nonzero "missing package fails" -- run "$T/bin/otool-clean" "$T/absent.lgx"
: > "$T/empty.lgx"
expect nonzero "empty package fails" -- run "$T/bin/otool-clean" "$T/empty.lgx"
printf 'not a tarball' > "$T/corrupt.lgx"
expect nonzero "corrupt archive fails" -- run "$T/bin/otool-clean" "$T/corrupt.lgx"

make_pkg demo "$T/nomanifest.lgx" no-manifest
expect nonzero "missing manifest fails" -- run "$T/bin/otool-clean" "$T/nomanifest.lgx"
make_pkg demo "$T/wrongname.lgx" wrong-name
expect nonzero "manifest naming another package fails" -- run "$T/bin/otool-clean" "$T/wrongname.lgx"

make_pkg demo "$T/nolib.lgx" no-lib
expect nonzero "no libraries fails (plugin missing, portability unchecked)" -- run "$T/bin/otool-clean" "$T/nolib.lgx"
must_not_pass_all "portable"

expect nonzero "missing otool fails" -- run "$T/bin/does-not-exist" "$T/good.lgx"
must_not_pass_all "portable"
expect nonzero "otool error fails" -- run "$T/bin/otool-broken" "$T/good.lgx"
must_not_pass_all "portable"
expect nonzero "/nix/store reference fails" -- run "$T/bin/otool-store" "$T/good.lgx"

make_pkg demo "$T/inspector.lgx" inspector
expect nonzero "inspector marker fails" -- run "$T/bin/otool-clean" "$T/inspector.lgx"

expect nonzero "wrong argument count fails" -- bash "$CHECK" demo "$T/good.lgx"

# Release notices: the four catalog modules must carry the canonical license
# texts and third-party notices (scripts/release/release-notices.nix) in
# variants/<v>/notices/.
runrel() { OTOOL="$T/bin/otool-clean" bash "$CHECK" "$1" "$2" "$1_plugin.dylib" darwin-arm64 "$T/work"; }
for name in field_wallet field_wallet_ui testimonial testimonial_ui; do
  make_pkg "$name" "$T/$name-notices.lgx" notices
  expect 0 "$name with canonical notices passes" -- runrel "$name" "$T/$name-notices.lgx"
  grep -q "^PASS  $name: THIRD_PARTY_NOTICES.md present and canonical" "$T/out.txt" \
    || { echo "FAIL  $name: notices pass not reported"; FAILS=1; }
  make_pkg "$name" "$T/$name-other-author.lgx" notices wrong-author
  expect nonzero "$name with another publisher fails" -- runrel "$name" "$T/$name-other-author.lgx"
  make_pkg "$name" "$T/$name-no-author.lgx" notices no-author
  expect nonzero "$name without publisher fails" -- runrel "$name" "$T/$name-no-author.lgx"
  make_pkg "$name" "$T/$name-nonotices.lgx"
  expect nonzero "$name without notices fails" -- runrel "$name" "$T/$name-nonotices.lgx"
  must_not_pass_all "present and canonical"
  make_pkg "$name" "$T/$name-edited.lgx" edited-notice
  expect nonzero "$name with an edited THIRD_PARTY_NOTICES.md fails" -- runrel "$name" "$T/$name-edited.lgx"
  make_pkg "$name" "$T/$name-missing.lgx" missing-notice
  expect nonzero "$name missing LICENSE-APACHE fails" -- runrel "$name" "$T/$name-missing.lgx"
done
# Source author is the claim that the package build must carry into the manifest.
for f in modules/field_wallet/metadata.json modules/field_wallet_ui/metadata.json \
         sdk/cpp/examples/testimonial-demo/metadata.json sdk/cpp/examples/testimonial-demo/ui/metadata.json; do
  if python3 -c 'import json,sys; assert json.load(open(sys.argv[1]))["author"] == "lns:terricola"' "$ROOT/$f"; then
    echo "ok    $f declares lns:terricola"
  else echo "FAIL  $f does not declare lns:terricola"; FAILS=1; fi
done
# The Native Routes probe is not catalogued; notices are not required there.
make_pkg native_routes_probe "$T/probe.lgx"
expect 0 "the uncatalogued probe without notices still passes" -- runrel native_routes_probe "$T/probe.lgx"

# The checker's file list matches release-notices.nix, whose entries name the
# root files, and every catalog flake imports that helper and installs it. The
# CLI build uses the ?dir= flake form that lets the modules read the root notices.
RN="$ROOT/scripts/release/release-notices.nix"
[ ! -e "$ROOT/release-notices.nix" ] && echo "ok    no release-notices.nix at the repo root" \
  || { echo "FAIL  release-notices.nix is back at the repo root"; FAILS=1; }
nix_names="$(grep -oE '^ *"[A-Za-z_.-]+" = \.\./\.\./' "$RN" | grep -oE '"[^"]+"' | tr -d '"' | sort | tr '\n' ' ')"
for n in $nix_names; do
  grep -qE "^ *\"$n\" = \.\./\.\./$n;" "$RN" && [ -s "$ROOT/$n" ] \
    || { echo "FAIL  release-notices.nix entry $n does not name the root $n"; FAILS=1; }
done
sh_names="$(sed -n 's/^NOTICES=(\(.*\))$/\1/p' "$ROOT/scripts/release/check-notices.sh" | tr ' ' '\n' | sort | tr '\n' ' ')"
if [ -n "$nix_names" ] && [ "$nix_names" = "$sh_names" ]; then echo "ok    check-notices.sh lists exactly release-notices.nix ($nix_names)"
else echo "FAIL  notice lists differ: nix [$nix_names] sh [$sh_names]"; FAILS=1; fi
for f in modules/field_wallet/flake.nix modules/field_wallet_ui/flake.nix \
         sdk/cpp/examples/testimonial-demo/flake.nix sdk/cpp/examples/testimonial-demo/ui/flake.nix; do
  imp="$(sed -nE 's/.*notices = import ([./a-z_-]+release-notices\.nix);.*/\1/p' "$ROOT/$f")"
  if [ -n "$imp" ] && [ "$(cd "$(dirname "$ROOT/$f")/$(dirname "$imp")" 2>/dev/null && pwd)/$(basename "$imp")" = "$RN" ] \
     && grep -q 'postInstall = notices.installInto "$out/lib/notices";' "$ROOT/$f"; then
    echo "ok    $f installs the release notices"
  else echo "FAIL  $f does not install scripts/release/release-notices.nix"; FAILS=1; fi
done
grep -q 'notices.installInto "$out/share/doc/field-wallet-cli"' "$ROOT/modules/field_wallet_ui/flake.nix" \
  && echo "ok    the CLI installs the release notices" || { echo "FAIL  the CLI does not install the release notices"; FAILS=1; }
if grep -q '"path:$WT/modules/field_wallet' "$ROOT/scripts/release/build-packages.sh"; then
  echo "FAIL  build-packages builds a module as its own flake root (cannot read the root notices)"; FAILS=1
else echo "ok    build-packages builds the CLI from the whole worktree (?dir=)"; fi

# Listing can succeed even if extraction later fails.
real_tar="$(command -v tar)"
cat > "$T/bin/tar" <<'SH'
#!/bin/sh
case "$1" in --extract|-xzf) exit 23 ;; esac
exec "$REAL_TAR" "$@"
SH
chmod +x "$T/bin/tar"
expect nonzero "failed extraction does not pass" -- env REAL_TAR="$real_tar" PATH="$T/bin:$PATH" \
  OTOOL="$T/bin/otool-clean" bash "$CHECK" demo "$T/good.lgx" demo_plugin.dylib darwin-arm64 "$T/work"
must_not_pass_all "portable"

# Check the actual Field package name; a filename alone isn't evidence of
# whether a package is the local-devnet build.
rm -rf "$T"/src-field_wallet-*
make_pkg field_wallet "$T/field_wallet.lgx" notices
expect 0 "ordinary Field package passes" -- env OTOOL="$T/bin/otool-clean" \
  bash "$CHECK" field_wallet "$T/field_wallet.lgx" field_wallet_plugin.dylib darwin-arm64 "$T/work"
d="$(find "$T" -maxdepth 1 -type d -name 'src-field_wallet-*' -print -quit)"
printf '%s\n' FIELD_WALLET_DEVNET_SEQUENCER >> "$d/variants/darwin-arm64/field_wallet_plugin.dylib"
tar -czf "$T/field_wallet.lgx" -C "$d" .
expect nonzero "Field package with a devnet marker fails" -- env OTOOL="$T/bin/otool-clean" \
  bash "$CHECK" field_wallet "$T/field_wallet.lgx" field_wallet_plugin.dylib darwin-arm64 "$T/work"

# The devnet build is refused whatever it is called and wherever the marker
# sits: renamed packages and plugins, other libraries, and each marker.
devnet_pkg() {  # devnet_pkg OUT PKG_NAME FILE MARKER
  local d="$T/devnet-$RANDOM"; mkdir -p "$d/variants/darwin-arm64"
  printf '{"name":"%s","version":"1.0.0"}\n' "$2" > "$d/manifest.json"
  printf 'binary' > "$d/variants/darwin-arm64/${2}_plugin.dylib"
  printf 'binary %s binary' "$4" >> "$d/variants/darwin-arm64/$3"
  tar -czf "$1" -C "$d" .
}
for marker in lez-local-devnet FIELD_WALLET_DEVNET_SEQUENCER FIELD_WALLET_LOCAL_DEVNET_BUILD_NOT_FOR_RELEASE; do
  devnet_pkg "$T/renamed.lgx" field_wallet_custom field_wallet_custom_plugin.dylib "$marker"
  expect nonzero "renamed devnet package fails ($marker)" -- env OTOOL="$T/bin/otool-clean" \
    bash "$CHECK" field_wallet_custom "$T/renamed.lgx" field_wallet_custom_plugin.dylib darwin-arm64 "$T/work"
  must_not_pass_all "no local-devnet marker"
  devnet_pkg "$T/sidelib.lgx" field_wallet field_wallet_helper.dylib "$marker"
  expect nonzero "devnet marker in another library fails ($marker)" -- env OTOOL="$T/bin/otool-clean" \
    bash "$CHECK" field_wallet "$T/sidelib.lgx" field_wallet_plugin.dylib darwin-arm64 "$T/work"
done
devnet_pkg "$T/ui.lgx" field_wallet_ui field_wallet_ui_plugin.dylib lez-local-devnet
expect nonzero "devnet marker in any Field package fails" -- env OTOOL="$T/bin/otool-clean" \
  bash "$CHECK" field_wallet_ui "$T/ui.lgx" field_wallet_ui_plugin.dylib darwin-arm64 "$T/work"

# Acceptance/fixture markers are also rejected, including non-binary files.
for marker in FIELD_WALLET_ADAPTER_TESTNET_ACCEPTANCE_NOT_FOR_RELEASE FIELD_TESTIMONIAL_LOCAL_FIXTURE_NOT_FOR_RELEASE; do
  devnet_pkg "$T/renamed.lgx" field_wallet_custom marker.txt "$marker"
  expect nonzero "nonrelease marker in companion file fails ($marker)" -- env OTOOL="$T/bin/otool-clean" \
    bash "$CHECK" field_wallet_custom "$T/renamed.lgx" field_wallet_custom_plugin.dylib darwin-arm64 "$T/work"
done

# Adapter payload needs a manifest-covered executable; a regular file without
# execute permission must fail. This synthetic archive uses the stub inspector.
rm -rf "$T"/src-field_wallet-*
make_pkg field_wallet "$T/field_wallet.lgx" notices
d="$(find "$T" -maxdepth 1 -type d -name 'src-field_wallet-*' -print -quit)"
printf '%s\n' FIELD_WALLET_OFFICIAL_LEZ_ADAPTER_V1 >> "$d/variants/darwin-arm64/field_wallet_plugin.dylib"
tar -czf "$T/field_wallet.lgx" -C "$d" .
expect nonzero "adapter without packaged quote executable fails" -- env OTOOL="$T/bin/otool-clean" \
  bash "$CHECK" field_wallet "$T/field_wallet.lgx" field_wallet_plugin.dylib darwin-arm64 "$T/work"
printf 'binary' > "$d/variants/darwin-arm64/field-unsigned-quote"
chmod 0755 "$d/variants/darwin-arm64/field-unsigned-quote"
tar -czf "$T/field_wallet.lgx" -C "$d" .
expect nonzero "adapter without packaged receipt executable fails" -- env OTOOL="$T/bin/otool-clean" \
  bash "$CHECK" field_wallet "$T/field_wallet.lgx" field_wallet_plugin.dylib darwin-arm64 "$T/work"
printf 'binary' > "$d/variants/darwin-arm64/field-read-receipt"
chmod 0755 "$d/variants/darwin-arm64/field-read-receipt"
tar -czf "$T/field_wallet.lgx" -C "$d" .
expect 0 "adapter with packaged quote executable passes synthetic portability checks" -- env OTOOL="$T/bin/otool-clean" \
  bash "$CHECK" field_wallet "$T/field_wallet.lgx" field_wallet_plugin.dylib darwin-arm64 "$T/work"

# ELF portability must check the actual interpreter as well as NEEDED and
# RPATH, and a versioned .so companion cannot hide a store path.
mv "$d/variants/darwin-arm64" "$d/variants/linux-amd64"
mv "$d/variants/linux-amd64/field_wallet_plugin.dylib" "$d/variants/linux-amd64/field_wallet_plugin.so"
printf 'binary' > "$d/variants/linux-amd64/libexample.so.3"
cat > "$T/bin/readelf-clean" <<'SH'
#!/bin/sh
if [ "$2" = -l ] && [ "$(basename "$3")" = field-unsigned-quote ]; then
  echo '[Requesting program interpreter: /lib64/ld-linux-x86-64.so.2]'
else echo 'NEEDED libc.so.6'; fi
SH
cat > "$T/bin/readelf-store" <<'SH'
#!/bin/sh
if [ "$(basename "$3")" = libexample.so.3 ]; then echo 'RPATH /nix/store/unsafe/lib'; else echo 'NEEDED libc.so.6'; fi
SH
cat > "$T/bin/readelf-badinterp" <<'SH'
#!/bin/sh
if [ "$2" = -l ] && [ "$(basename "$3")" = field-unsigned-quote ]; then
  echo '[Requesting program interpreter: /tmp/loader.so]'
else echo 'NEEDED libc.so.6'; fi
SH
chmod +x "$T/bin/readelf-"*
tar -czf "$T/field_wallet.lgx" -C "$d" .
expect 0 "Linux adapter passes clean ELF inspector" -- env READELF="$T/bin/readelf-clean" \
  bash "$CHECK" field_wallet "$T/field_wallet.lgx" field_wallet_plugin.so linux-amd64 "$T/work"
expect nonzero "Linux versioned .so with store reference fails" -- env READELF="$T/bin/readelf-store" \
  bash "$CHECK" field_wallet "$T/field_wallet.lgx" field_wallet_plugin.so linux-amd64 "$T/work"
expect nonzero "Linux helper with arbitrary interpreter fails" -- env READELF="$T/bin/readelf-badinterp" \
  bash "$CHECK" field_wallet "$T/field_wallet.lgx" field_wallet_plugin.so linux-amd64 "$T/work"

[ "$FAILS" = 0 ] && echo "check-lgx tests: PASS" || echo "check-lgx tests: FAILED"
exit "$FAILS"

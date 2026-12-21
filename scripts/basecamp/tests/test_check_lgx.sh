#!/usr/bin/env bash
# Focused tests for scripts/basecamp/check-lgx.sh: a missing input, a
# missing tool or a failed check must fail; only a complete, clean package
# passes. Uses fake archives and a stub otool; no network, no nix.
set -uo pipefail
HERE="$(cd "$(dirname "$0")" && pwd)"
CHECK="$HERE/../check-lgx.sh"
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
    printf '{"name":"%s","version":"1.0.0","main":{"darwin-arm64":"variants/darwin-arm64/%s_plugin.dylib"}}\n' "$mname" "$name" > "$d/manifest.json";;
  esac
  case " $* " in *" no-lib "*) echo text > "$d/variants/darwin-arm64/readme.txt" ;; *)
    printf 'binary' > "$d/variants/darwin-arm64/${name}_plugin.dylib";;
  esac
  case " $* " in *" inspector "*) echo "QmlInspector" >> "$d/variants/darwin-arm64/${name}_plugin.dylib";; esac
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
make_pkg field_wallet "$T/field_wallet.lgx"
expect 0 "ordinary Field package passes" -- env OTOOL="$T/bin/otool-clean" \
  bash "$CHECK" field_wallet "$T/field_wallet.lgx" field_wallet_plugin.dylib darwin-arm64 "$T/work"
d="$(find "$T" -maxdepth 1 -type d -name 'src-field_wallet-*' -print -quit)"
printf '%s\n' FIELD_WALLET_DEVNET_SEQUENCER >> "$d/variants/darwin-arm64/field_wallet_plugin.dylib"
tar -czf "$T/field_wallet.lgx" -C "$d" .
expect nonzero "Field package with a devnet marker fails" -- env OTOOL="$T/bin/otool-clean" \
  bash "$CHECK" field_wallet "$T/field_wallet.lgx" field_wallet_plugin.dylib darwin-arm64 "$T/work"

[ "$FAILS" = 0 ] && echo "check-lgx tests: PASS" || echo "check-lgx tests: FAILED"
exit "$FAILS"

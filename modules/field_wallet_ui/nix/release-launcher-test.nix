# Packaged-launcher isolation test: runs the real launcher script against a
# stub standalone app that records the arguments and environment it receives
# (written under the HOME the launcher assigns).
{ pkgs, version }:

let
  stub = pkgs.writeShellScriptBin "run-logos-standalone-ui" ''
    printf '%s\n' "$@" > "$HOME/args"
    ${pkgs.coreutils}/bin/env > "$HOME/env"
    ${pkgs.coreutils}/bin/pwd > "$HOME/pwd"
  '';
  launcher = import ./release.nix {
    inherit pkgs version;
    uiRun = "${stub}/bin/run-logos-standalone-ui";
  };
  # On macOS dyld applies DYLD_INSERT_LIBRARIES to the launcher's own shell
  # before any line runs (a caller who sets it already runs code as the user),
  # and a missing library aborts it. The test checks that such variables never
  # reach the app; on macOS it uses DYLD_* values that dyld tolerates.
  insert =
    if pkgs.stdenv.isDarwin
    then "DYLD_FALLBACK_LIBRARY_PATH=/tmp/evil"
    else "DYLD_INSERT_LIBRARIES=/tmp/evil.dylib";
  insertName =
    if pkgs.stdenv.isDarwin then "DYLD_FALLBACK_LIBRARY_PATH" else "DYLD_INSERT_LIBRARIES";
in
pkgs.runCommand "field-wallet-release-launcher-test" { } ''
  set -u
  export HOME="$TMPDIR/home"; mkdir -p "$HOME"
  fail() { echo "FAIL: $*"; exit 1; }
  run() { "${launcher}/bin/field-wallet-testnet" "$@"; }

  # Arguments that could redirect data or load code are refused outright.
  for args in "--user-dir /tmp/x" "--modules-dir /tmp/m" "-u /tmp/x" "-m /tmp/m" \
              "--plugin /tmp/p" "--load other" "-plugin evil" \
              "-qmljsdebugger=port:1234" "--width 10" "positional"; do
    # shellcheck disable=SC2086
    if FIELD_WALLET_TESTNET_HOME="$TMPDIR/data" run $args >/dev/null 2>&1; then
      fail "accepted arguments: $args"
    fi
  done

  # Relative data folders are refused.
  if FIELD_WALLET_TESTNET_HOME="relative/data" run >/dev/null 2>&1; then
    fail "accepted a relative folder"
  fi

  # The standard Logos user directory is refused.
  mkdir -p "$TMPDIR/Library/Application Support/Logos"
  if FIELD_WALLET_TESTNET_HOME="$TMPDIR/Library/Application Support/Logos" run >/dev/null 2>&1; then
    fail "accepted the Logos user directory"
  fi

  # Hostile environment overrides are dropped; the isolation values win.
  mkdir -p "$TMPDIR/data/qml" "$TMPDIR/data/src/qml"
  echo 'decoy' > "$TMPDIR/data/qml/FieldWalletView.qml"
  echo 'decoy' > "$TMPDIR/data/src/qml/FieldWalletView.qml"
  data="$(cd "$TMPDIR/data" && pwd -P)"
  env FIELD_WALLET_TESTNET_HOME="$TMPDIR/data" \
      ${insert} DYLD_LIBRARY_PATH=/tmp/evil \
      LD_PRELOAD=/tmp/evil.so LD_LIBRARY_PATH=/tmp/evil \
      QT_PLUGIN_PATH=/tmp/evil QML2_IMPORT_PATH=/tmp/evil QML_IMPORT_PATH=/tmp/evil \
      DEV_QML_PATH=/tmp/evil LOGOS_USER_DIR=/tmp/evil LOGOS_QML_HOT_RELOAD=1 \
      FIELD_WALLET_V04_DISPOSABLE_ROOT=/tmp/evil LEE_WALLET_HOME_DIR=/tmp/evil \
      FIELD_WALLET_DIAGNOSTICS=basic \
      "${launcher}/bin/field-wallet-testnet" >/dev/null || fail "launcher failed"

  rec="$data/home"
  # Never started from the writable data folder, and no QML override set.
  case "$(cat "$rec/pwd")" in
    /nix/store/*) ;;
    *) fail "app started outside the immutable store directory: $(cat "$rec/pwd")" ;;
  esac
  if grep -q '^DEV_QML_PATH=' "$rec/env"; then fail "DEV_QML_PATH reached the app"; fi
  [ -f "$rec/env" ] || fail "stub app did not run"
  for leaked in ${insertName} DYLD_LIBRARY_PATH LD_PRELOAD LD_LIBRARY_PATH \
                QT_PLUGIN_PATH QML2_IMPORT_PATH QML_IMPORT_PATH DEV_QML_PATH \
                FIELD_WALLET_TESTNET_HOME; do
    if grep -q "^$leaked=" "$rec/env"; then fail "$leaked leaked into the app environment"; fi
  done
  grep -qx "LOGOS_USER_DIR=$data/session" "$rec/env" || fail "LOGOS_USER_DIR not forced"
  grep -qx "FIELD_WALLET_V04_DISPOSABLE_ROOT=$data" "$rec/env" || fail "disposable root not forced"
  grep -qx "LEE_WALLET_HOME_DIR=$data/lee-home" "$rec/env" || fail "LEE wallet home not forced"
  grep -qx "LOGOS_QML_HOT_RELOAD=0" "$rec/env" || fail "hot reload not disabled"
  grep -qx "HOME=$data/home" "$rec/env" || fail "HOME not forced"
  grep -qx "FIELD_WALLET_DIAGNOSTICS=basic" "$rec/env" || fail "allowlisted variable dropped"

  printf '%s\n' --title "Field Wallet (testnet, experimental)" --user-dir "$data/session" > "$TMPDIR/expected-args"
  cmp -s "$TMPDIR/expected-args" "$rec/args" || fail "unexpected app arguments: $(cat "$rec/args")"
  [ -f "$data/.field-wallet-v04-disposable" ] || fail "marker not written"

  echo "PASS: release launcher isolation"
  touch "$out"
''

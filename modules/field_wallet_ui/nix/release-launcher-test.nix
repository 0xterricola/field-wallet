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
  defaultData =
    if pkgs.stdenv.isDarwin
    then "$HOME/Library/Application Support/FieldWallet-testnet-v04"
    else "$HOME/.local/share/field-wallet-testnet-v04";
in
pkgs.runCommand "field-wallet-release-launcher-test" { } ''
  set -u
  export HOME="$TMPDIR/home"; mkdir -p "$HOME"
  fail() { echo "FAIL: $*"; exit 1; }
  run() { "${launcher}/bin/field-wallet-testnet" "$@"; }

  # Arguments that could redirect data or load code are refused outright.
  for args in "--user-dir /tmp/x" "--modules-dir /tmp/m" "-u /tmp/x" "-m /tmp/m" \
              "--plugin /tmp/p" "--load other" "-plugin evil" \
              "-qmljsdebugger=port:1234" "-qmljsdebugger=port:3768,block" \
              "--qmljsdebugger=port:3768" "-qmljsdebugger port:3768" \
              "--width 10" "positional"; do
    # shellcheck disable=SC2086
    if FIELD_WALLET_TESTNET_HOME="$TMPDIR/data" run $args >/dev/null 2>&1; then
      fail "accepted arguments: $args"
    fi
  done

  # Relative data folders are refused.
  if FIELD_WALLET_TESTNET_HOME="relative/data" run >/dev/null 2>&1; then
    fail "accepted a relative folder"
  fi

  # Rejected destinations must remain untouched. In particular, refusing a
  # Logos directory after mkdir/chmod would still damage an existing install.
  logos="$HOME/Library/Application Support/Logos"
  mkdir -p "$logos/existing-subdir"
  printf 'keep\n' > "$logos/sentinel"
  printf 'existing data\n' > "$logos/existing-subdir/data.bin"
  chmod 640 "$logos/existing-subdir/data.bin"
  chmod 750 "$logos/existing-subdir"
  chmod 755 "$logos"
  # A deterministic archive records the full tree, including file bytes,
  # names, symlinks, modes, and directory metadata. Compare it after every
  # rejected launch so an unexpected mutation cannot hide outside a few
  # specifically named runtime paths.
  snapshot_tree() {
    ${pkgs.gnutar}/bin/tar --sort=name -C "$1" -cf "$2" .
  }
  assert_tree_untouched() {
    snapshot_tree "$1" "$TMPDIR/current-tree.tar"
    ${pkgs.diffutils}/bin/cmp -s "$2" "$TMPDIR/current-tree.tar" ||
      fail "changed protected directory contents or permissions: $1"
  }
  logos_snapshot="$TMPDIR/logos-baseline.tar"
  snapshot_tree "$logos" "$logos_snapshot"
  assert_logos_untouched() {
    assert_tree_untouched "$logos" "$logos_snapshot"
  }
  if FIELD_WALLET_TESTNET_HOME="$logos" run >/dev/null 2>&1; then
    fail "accepted the Logos user directory"
  fi
  assert_logos_untouched

  # Canonicalization must catch symlink aliases, missing children under an
  # alias, and `..` path components before any directory is created.
  ln -s "$logos" "$TMPDIR/logos-alias"
  for rejected in "$TMPDIR/logos-alias" "$TMPDIR/logos-alias/nested" \
                  "$logos/../Logos"; do
    if FIELD_WALLET_TESTNET_HOME="$rejected" run >/dev/null 2>&1; then
      fail "accepted a Logos directory alias: $rejected"
    fi
    assert_logos_untouched
  done
  [ ! -e "$logos/nested" ] || fail "created a child through the alias"

  # A custom XDG data home also has a protected Logos directory.
  custom_xdg="$TMPDIR/custom-xdg"
  mkdir -p "$custom_xdg/Logos"
  printf 'keep\n' > "$custom_xdg/Logos/sentinel"
  chmod 751 "$custom_xdg/Logos"
  custom_snapshot="$TMPDIR/custom-xdg-baseline.tar"
  snapshot_tree "$custom_xdg/Logos" "$custom_snapshot"
  if XDG_DATA_HOME="$custom_xdg" FIELD_WALLET_TESTNET_HOME="$custom_xdg/Logos" \
      run >/dev/null 2>&1; then
    fail "accepted Logos in a custom XDG data home"
  fi
  assert_tree_untouched "$custom_xdg/Logos" "$custom_snapshot"
  xdg_snapshot="$TMPDIR/xdg-parent-baseline.tar"
  snapshot_tree "$custom_xdg" "$xdg_snapshot"
  if XDG_DATA_HOME="$custom_xdg" FIELD_WALLET_TESTNET_HOME="$custom_xdg" \
      run >/dev/null 2>&1; then
    fail "accepted XDG_DATA_HOME as the disposable data folder"
  fi
  assert_tree_untouched "$custom_xdg" "$xdg_snapshot"

  # Runtime subdirectories and the marker must not be symlinked elsewhere.
  isolated="$TMPDIR/isolated"
  mkdir -p "$isolated"
  chmod 755 "$isolated"
  ln -s "$logos" "$isolated/session"
  isolated_snapshot="$TMPDIR/isolated-baseline.tar"
  snapshot_tree "$isolated" "$isolated_snapshot"
  if FIELD_WALLET_TESTNET_HOME="$isolated" run >/dev/null 2>&1; then
    fail "accepted a symlinked session directory"
  fi
  assert_tree_untouched "$isolated" "$isolated_snapshot"
  assert_logos_untouched

  marker_data="$TMPDIR/marker-data"
  mkdir -p "$marker_data"
  ln -s "$TMPDIR/marker-outside" "$marker_data/.field-wallet-v04-disposable"
  marker_snapshot="$TMPDIR/marker-baseline.tar"
  snapshot_tree "$marker_data" "$marker_snapshot"
  if FIELD_WALLET_TESTNET_HOME="$marker_data" run >/dev/null 2>&1; then
    fail "accepted a symlinked marker"
  fi
  [ ! -e "$TMPDIR/marker-outside" ] || fail "wrote through the marker symlink"
  assert_tree_untouched "$marker_data" "$marker_snapshot"

  # Reject shared and populated folders before changing any file or mode.
  home_snapshot="$TMPDIR/home-baseline.tar"
  snapshot_tree "$HOME" "$home_snapshot"
  if FIELD_WALLET_TESTNET_HOME="$HOME" run >/dev/null 2>&1; then
    fail "accepted HOME as the disposable data folder"
  fi
  assert_tree_untouched "$HOME" "$home_snapshot"
  if FIELD_WALLET_TESTNET_HOME=/ run >/dev/null 2>"$TMPDIR/root-error"; then
    fail "accepted the filesystem root as the disposable data folder"
  fi
  grep -q 'Refusing to use a shared user directory: /' "$TMPDIR/root-error" ||
    fail "root path failed for a reason other than the pre-mutation guard"

  app_support="$HOME/Library/Application Support"
  support_snapshot="$TMPDIR/support-baseline.tar"
  snapshot_tree "$app_support" "$support_snapshot"
  if FIELD_WALLET_TESTNET_HOME="$app_support" run >/dev/null 2>&1; then
    fail "accepted the application support parent directory"
  fi
  assert_tree_untouched "$app_support" "$support_snapshot"

  populated="$TMPDIR/unrelated-populated"
  mkdir -p "$populated"
  printf 'keep\n' > "$populated/other-application-data"
  chmod 755 "$populated"
  populated_snapshot="$TMPDIR/populated-baseline.tar"
  snapshot_tree "$populated" "$populated_snapshot"
  if FIELD_WALLET_TESTNET_HOME="$populated" run >/dev/null 2>&1; then
    fail "accepted an unmarked populated folder"
  fi
  assert_tree_untouched "$populated" "$populated_snapshot"

  invalid="$TMPDIR/invalid-marker"
  mkdir -p "$invalid"
  printf 'wrong marker\n' > "$invalid/.field-wallet-v04-disposable"
  invalid_snapshot="$TMPDIR/invalid-baseline.tar"
  snapshot_tree "$invalid" "$invalid_snapshot"
  if FIELD_WALLET_TESTNET_HOME="$invalid" run >/dev/null 2>&1; then
    fail "accepted an invalid disposable marker"
  fi
  assert_tree_untouched "$invalid" "$invalid_snapshot"

  # realpath -m must allow a fresh, nested disposable destination on macOS
  # and Linux without requiring the caller to pre-create it.
  fresh="$TMPDIR/fresh-parent/fresh-data"
  [ ! -e "$fresh" ] || fail "fresh data folder unexpectedly exists"
  FIELD_WALLET_TESTNET_HOME="$fresh" run >/dev/null ||
    fail "rejected a fresh data folder"
  [ -f "$fresh/.field-wallet-v04-disposable" ] ||
    fail "fresh data folder has no disposable marker"
  FIELD_WALLET_TESTNET_HOME="$fresh" run >/dev/null ||
    fail "rejected a previously marked disposable data folder"

  empty="$TMPDIR/empty-data"
  mkdir -p "$empty"
  FIELD_WALLET_TESTNET_HOME="$empty" run >/dev/null ||
    fail "rejected an empty data folder"
  [ -f "$empty/.field-wallet-v04-disposable" ] ||
    fail "empty data folder has no disposable marker"

  run >/dev/null || fail "rejected the default data folder"
  [ -f "${defaultData}/.field-wallet-v04-disposable" ] ||
    fail "default data folder has no disposable marker"

  # Hostile environment overrides are dropped; the isolation values win.
  FIELD_WALLET_TESTNET_HOME="$TMPDIR/data" run >/dev/null ||
    fail "could not initialize the isolated data folder"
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
      QML_INSPECTOR_PORT=3768 QT_QML_DEBUG=1 QML_DEBUG_ARGS=port:3768,block \
      QT_QML_DEBUG_NO_WARNING=1 \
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
                QML_INSPECTOR_PORT QT_QML_DEBUG QML_DEBUG_ARGS QT_QML_DEBUG_NO_WARNING \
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

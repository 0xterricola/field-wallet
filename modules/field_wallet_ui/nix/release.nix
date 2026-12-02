# Release launcher for external testers.
#
# Wraps the standalone app built from this flake's pinned inputs. It always
# runs with a dedicated testnet data folder, never the developer hot-reload
# path, and never against an existing Logos user directory.
{ pkgs, uiDev, version }:

let
  dataDefault =
    if pkgs.stdenv.isDarwin
    then "$HOME/Library/Application Support/FieldWallet-testnet-v04"
    else "\${XDG_DATA_HOME:-$HOME/.local/share}/field-wallet-testnet-v04";
in
pkgs.writeShellApplication {
  name = "field-wallet-testnet";
  runtimeInputs = [ pkgs.coreutils ];
  text = ''
    DATA="''${FIELD_WALLET_TESTNET_HOME:-${dataDefault}}"
    mkdir -p "$DATA/session" "$DATA/home" "$DATA/lee-home"
    chmod 700 "$DATA"
    # Absolute and symlink-free, so the lifecycle path checks compare like with like.
    DATA="$(cd "$DATA" && pwd -P)"

    # Testnet-only data folder. The marker lets the v0.4 lifecycle gate
    # allow wallet creation and restore inside this folder only.
    marker="$DATA/.field-wallet-v04-disposable"
    [ -f "$marker" ] || printf 'field-wallet-v04-disposable\n' > "$marker"

    echo "Field Wallet ${version} - EXPERIMENTAL, LEZ testnet v0.4 only. Do not use real funds."
    echo "Data folder: $DATA"

    # Run from the data folder so the developer QML hot-reload never engages.
    cd "$DATA"
    export HOME="$DATA/home"
    export FIELD_WALLET_V04_DISPOSABLE_ROOT="$DATA"
    export LOGOS_USER_DIR="$DATA/session"
    export LEE_WALLET_HOME_DIR="$DATA/lee-home"
    export LOGOS_QML_HOT_RELOAD=0
    unset DEV_QML_PATH

    exec ${uiDev}/bin/run-logos-standalone-ui \
      --title "Field Wallet (testnet, experimental)" \
      --user-dir "$DATA/session" \
      "$@"
  '';
}

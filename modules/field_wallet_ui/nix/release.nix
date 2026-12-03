# Release launcher for external testers.
#
# Wraps the standalone app built from this flake's pinned inputs and keeps it
# isolated:
#   - no command-line arguments are accepted, so --user-dir, --modules-dir,
#     --plugin, --load or Qt flags (-plugin, -qmljsdebugger, ...) cannot
#     redirect data or load other code;
#   - the app starts with a minimal, allowlisted environment, so DYLD_*,
#     LD_*, QT_PLUGIN_PATH, QML import paths, DEV_QML_PATH and any LOGOS_*
#     override from the caller are dropped;
#   - data always goes to a dedicated testnet folder, never the standard
#     Logos user directory;
#   - the UI always comes from the immutable packaged QML. `uiRun` is the
#     non-developer app launcher (mkStandaloneApp without asPackage), which
#     has no DEV_QML_PATH auto-detection, and it runs from an empty,
#     read-only store directory, so no QML in the writable data folder (or
#     anywhere else) can be picked up.
{ pkgs, uiRun, version }:

let
  immutableCwd = pkgs.runCommand "field-wallet-empty-cwd" { } "mkdir $out";
  dataDefault =
    if pkgs.stdenv.isDarwin
    then "$HOME/Library/Application Support/FieldWallet-testnet-v04"
    else "\${XDG_DATA_HOME:-$HOME/.local/share}/field-wallet-testnet-v04";
in
pkgs.writeShellApplication {
  name = "field-wallet-testnet";
  runtimeInputs = [ pkgs.coreutils pkgs.findutils ];
  text = ''
    if [ "$#" -ne 0 ]; then
      echo "field-wallet-testnet takes no arguments (set FIELD_WALLET_TESTNET_HOME to choose the data folder)." >&2
      exit 64
    fi

    DATA="''${FIELD_WALLET_TESTNET_HOME:-${dataDefault}}"
    case "$DATA" in
      /*) ;;
      *) echo "FIELD_WALLET_TESTNET_HOME must be an absolute path." >&2; exit 64 ;;
    esac

    # Resolve existing symlinks and `..` before touching the destination.
    # `realpath -m` also handles a data folder that does not exist yet.
    DATA="$(realpath -m -- "$DATA")"
    for reserved in / "$HOME" "$HOME/Library/Application Support" \
                    "''${XDG_DATA_HOME:-$HOME/.local/share}"; do
      reserved="$(realpath -m -- "$reserved")"
      if [ "$DATA" = "$reserved" ]; then
        echo "Refusing to use a shared user directory: $DATA" >&2
        exit 64
      fi
    done
    for protected in "$HOME/Library/Application Support/Logos" \
                     "''${XDG_DATA_HOME:-$HOME/.local/share}/Logos"; do
      protected="$(realpath -m -- "$protected")"
      if [ "$DATA" = "$protected" ] || [[ "$DATA" == "$protected/"* ]]; then
        echo "Refusing to use a standard Logos user directory: $DATA" >&2
        exit 64
      fi
    done
    case "$DATA" in
      */Library/Application\ Support/Logos|*/Library/Application\ Support/Logos/*|*/.local/share/Logos|*/.local/share/Logos/*)
        echo "Refusing to use a standard Logos user directory: $DATA" >&2; exit 64 ;;
    esac

    # A preexisting child symlink could redirect the isolated runtime into an
    # unrelated installation. Reject it before mkdir or chmod changes anything.
    for child in session home lee-home .field-wallet-v04-disposable; do
      if [ -L "$DATA/$child" ]; then
        echo "Refusing a symlink in the Field Wallet data folder: $child" >&2
        exit 64
      fi
    done

    marker="$DATA/.field-wallet-v04-disposable"
    if [ -e "$DATA" ]; then
      if [ ! -d "$DATA" ]; then
        echo "Field Wallet data path is not a directory: $DATA" >&2
        exit 64
      fi
      if [ -e "$marker" ]; then
        if [ ! -f "$marker" ]; then
          echo "Refusing a non-file disposable marker: $DATA" >&2
          exit 64
        fi
        marker_line=""
        IFS= read -r marker_line < "$marker" || true
        if [ "$marker_line" != field-wallet-v04-disposable ]; then
          echo "Refusing a data folder with an invalid disposable marker: $DATA" >&2
          exit 64
        fi
      else
        first_entry="$(find "$DATA" -mindepth 1 -maxdepth 1 -print -quit)" || {
          echo "Cannot inspect Field Wallet data folder: $DATA" >&2
          exit 64
        }
        if [ -n "$first_entry" ]; then
          echo "Refusing a populated data folder without a disposable marker: $DATA" >&2
          exit 64
        fi
      fi
    fi

    mkdir -p "$DATA/session" "$DATA/home" "$DATA/lee-home"
    chmod 700 "$DATA"

    # Testnet-only data folder. The marker lets the v0.4 lifecycle gate
    # confine wallet operations to this folder.
    if [ ! -f "$marker" ]; then
      # Noclobber also rejects a marker planted between the check and write.
      (set -C; printf 'field-wallet-v04-disposable\n' > "$marker")
    fi

    echo "Field Wallet ${version} - EXPERIMENTAL, LEZ testnet v0.4 only. Do not use real funds."
    echo "Data folder: $DATA"

    # Never run from the writable data folder: start in an empty, read-only
    # store directory so no working-directory lookup can find QML.
    cd "${immutableCwd}"

    # Minimal allowlisted environment; everything else from the caller is dropped.
    keep=()
    for name in USER LOGNAME LANG LC_ALL LC_CTYPE LC_MESSAGES TMPDIR TZ \
                DISPLAY WAYLAND_DISPLAY XDG_RUNTIME_DIR __CF_USER_TEXT_ENCODING \
                FIELD_WALLET_DIAGNOSTICS QT_FORCE_STDERR_LOGGING; do
      if [ -n "''${!name:-}" ]; then keep+=("$name=''${!name}"); fi
    done

    exec env -i \
      PATH="/usr/bin:/bin" \
      HOME="$DATA/home" \
      FIELD_WALLET_V04_DISPOSABLE_ROOT="$DATA" \
      LOGOS_USER_DIR="$DATA/session" \
      LEE_WALLET_HOME_DIR="$DATA/lee-home" \
      LOGOS_QML_HOT_RELOAD=0 \
      "''${keep[@]}" \
      ${uiRun} \
        --title "Field Wallet (testnet, experimental)" \
        --user-dir "$DATA/session"
  '';
}

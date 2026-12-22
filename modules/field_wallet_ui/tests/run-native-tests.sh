#!/usr/bin/env bash
# Run Field UI test suites natively inside the UI flake's Nix dev shell.
#
#   tests/run-native-tests.sh [backend] [amount] [address] [qml]   (default: all)
#
# The dev shell's qmltestrunner is not Qt-wrapped: its only built-in import
# path is <qtdeclarative>/bin/qml, which does not exist, so QtQuick.Controls
# and QtQuick.Layouts fail to load. Pass the real QML import directories.
set -euo pipefail

UI_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"

if [ -z "${IN_NIX_SHELL:-}" ]; then
    exec nix develop "$UI_DIR" --accept-flake-config \
        -c bash "$UI_DIR/tests/run-native-tests.sh" "$@"
fi

suites=("$@")
[ ${#suites[@]} -eq 0 ] && suites=(backend amount address qml)

work="$(mktemp -d)"
trap 'rm -rf "$work"' EXIT

run_ctest_suite() {
    local name="$1" dir="$2"
    echo "=== $name"
    cmake -S "$UI_DIR/tests/$dir" -B "$work/$dir"
    cmake --build "$work/$dir" -j4
    ctest --test-dir "$work/$dir" --output-on-failure
}

qml_import_args() {
    local runner qt_decl candidate
    local -a candidates=()
    runner="$(command -v qmltestrunner)"
    qt_decl="$(cd "$(dirname "$runner")/.." && pwd)"
    candidates+=("$qt_decl/lib/qt-6/qml" "$qt_decl/qml")
    local IFS=':'
    for candidate in ${NIXPKGS_QT6_QML_IMPORT_PATH:-} ${QML2_IMPORT_PATH:-} ${QML_IMPORT_PATH:-}; do
        candidates+=("$candidate")
    done
    unset IFS
    local found=0
    for candidate in "${candidates[@]}"; do
        if [ -n "$candidate" ] && [ -d "$candidate" ]; then
            printf '%s\n' "-import" "$candidate"
            [ -f "$candidate/QtQuick/Controls/qmldir" ] && found=1
        fi
    done
    if [ "$found" -ne 1 ]; then
        candidate="$(find "$qt_decl" -path '*/QtQuick/Controls/qmldir' -print -quit 2>/dev/null || true)"
        if [ -z "$candidate" ]; then
            echo "QtQuick.Controls qmldir not found under $qt_decl" >&2
            return 1
        fi
        printf '%s\n' "-import" "$(dirname "$(dirname "$(dirname "$candidate")")")"
    fi
}

run_qml_suite() {
    echo "=== qml"
    local -a args=()
    local line
    while IFS= read -r line; do args+=("$line"); done < <(qml_import_args)
    if [ ${#args[@]} -eq 0 ]; then
        echo "no QML import directories found" >&2
        exit 1
    fi
    echo "qmltestrunner ${args[*]}"
    cd "$UI_DIR"
    QT_QPA_PLATFORM=offscreen QT_QUICK_BACKEND=software QT_QUICK_CONTROLS_STYLE=Basic \
        qmltestrunner "${args[@]}" -input tests/account_ui
}

for suite in "${suites[@]}"; do
    case "$suite" in
        backend) run_ctest_suite backend account_backend ;;
        amount) run_ctest_suite amount send_amount ;;
        address) run_ctest_suite address account_address ;;
        qml) run_qml_suite ;;
        *) echo "unknown suite: $suite" >&2; exit 2 ;;
    esac
done
echo "UI native suites passed: ${suites[*]}"

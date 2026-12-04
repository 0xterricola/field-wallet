# Release security check (nix build .#release-security-check).
#
# Fails if the packaged release can contain the logos-qt-mcp QML inspector
# or another QML debugging entry point:
#   - the release must launch exactly the inspector-free standalone host;
#   - no Logos store path in the release closure (host, launcher wrappers,
#     plugin and modules) may contain inspector code or its markers;
#   - logos-qt-mcp must not be part of the closure at all.
# Qt's own QML debugger needs QQmlDebuggingEnabler or QT_QML_DEBUG compiled
# into the application; the host binaries are checked for both.
{ pkgs, release, host }:

let
  closure = pkgs.closureInfo { rootPaths = [ release ]; };
in
pkgs.runCommand "field-wallet-release-security-check" { } ''
  set -u
  fail() { echo "FAIL: $*"; exit 1; }
  paths="${closure}/store-paths"

  # 1. The release launches the inspector-free host and no other.
  hosts=$(grep -E -- '-logos-standalone-app-[^/]*$' "$paths" || true)
  [ "$hosts" = "${host}" ] || fail "unexpected standalone hosts in the release closure: $hosts"
  echo "PASS release uses only ${host}"

  # 2. logos-qt-mcp is not shipped.
  if grep -E -- '-logos-qt-mcp' "$paths"; then fail "logos-qt-mcp is in the release closure"; fi
  echo "PASS logos-qt-mcp not in the release closure"

  # 3. No inspector code or markers in any Logos path of the closure.
  markers='QmlInspector|QML_INSPECTOR_PORT|InspectorServer|cmdEvaluate|qml-inspector'
  while IFS= read -r p; do
    case "$p" in
      *-logos-*|*-run-logos-*|*field-wallet*|*field_wallet*) ;;
      *) continue ;;
    esac
    if hits=$(grep -a -r -l -E "$markers" "$p" 2>/dev/null) && [ -n "$hits" ]; then
      fail "inspector markers found in: $hits"
    fi
  done < "$paths"
  echo "PASS no inspector markers in Logos or Field paths of the closure"

  # 4. Qt's QML debugger is not enabled in the host application.
  if grep -a -r -l -E 'QQmlDebuggingEnabler|qt_qml_debug' "${host}/bin" 2>/dev/null; then
    fail "QML debugging enabler compiled into the host"
  fi
  echo "PASS no QML debugging enabler in the host binaries"

  mkdir -p "$out"
  echo "release ${release}" > "$out/result"
  echo "host ${host}" >> "$out/result"
''

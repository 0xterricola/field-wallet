# field-wallet-cli binary, built like logos-standalone-app's nix/app.nix with
# the same pinned inputs (passed in by ../../flake.nix). Installs ui-host and
# the liblogos libraries beside it, as the standalone app does.
{ pkgs, src, logosSdk, logosProtocolPkg, logosQtHost, logosLiblogos, logosViewModuleRuntime }:

pkgs.stdenv.mkDerivation {
  pname = "field-wallet-cli-bin";
  version = (builtins.fromJSON (builtins.readFile "${src}/metadata.json")).version;
  inherit src;

  nativeBuildInputs = [ pkgs.cmake pkgs.ninja pkgs.pkg-config pkgs.qt6.wrapQtAppsHook logosSdk ];
  buildInputs = [
    pkgs.qt6.qtbase
    pkgs.qt6.qtdeclarative
    pkgs.qt6.qtremoteobjects
    pkgs.zstd
    pkgs.krb5
    pkgs.zlib
    logosProtocolPkg
    logosQtHost
  ];

  dontStrip = true;

  configurePhase = ''
    runHook preConfigure
    export MACOSX_DEPLOYMENT_TARGET=12.0
    cmake -S cli -B build -GNinja \
      -DCMAKE_BUILD_TYPE=Release \
      -DCMAKE_OSX_DEPLOYMENT_TARGET=12.0 \
      -DLOGOS_LIBLOGOS_ROOT=${logosLiblogos} \
      -DLOGOS_CPP_SDK_ROOT=${logosSdk} \
      -DLOGOS_QT_HOST_ROOT=${logosQtHost} \
      -DLOGOS_PROTOCOL_ROOT=${logosProtocolPkg} \
      -DLOGOS_VIEW_MODULE_RUNTIME_ROOT=${logosViewModuleRuntime}
    runHook postConfigure
  '';

  buildPhase = ''
    runHook preBuild
    cmake --build build
    runHook postBuild
  '';

  installPhase = ''
    runHook preInstall
    mkdir -p $out/bin $out/lib
    cp build/bin/field-wallet-cli $out/bin/field-wallet-cli
    cp -L "${logosLiblogos}/bin/logos_host" $out/bin/
    cp "${logosViewModuleRuntime}/bin/ui-host" $out/bin/
    ${pkgs.lib.optionalString pkgs.stdenv.hostPlatform.isDarwin ''
    # Child module hosts resolve the official Core plugins' Qt Remote Objects
    # dependency relative to this host's ../lib, not the CLI wrapper's env.
    ln -s "${pkgs.qt6.qtremoteobjects}/lib/QtRemoteObjects.framework" $out/lib/
    ln -s "${pkgs.gettext}/lib/libintl.8.dylib" $out/lib/
    ''}
    for f in "${logosLiblogos}"/lib/* "${logosSdk}"/lib/liblogos_sdk.*; do
      if [ -f "$f" ]; then cp -L "$f" $out/lib/; fi
    done
    test -x $out/bin/field-wallet-cli
    test -x $out/bin/ui-host
    test -x $out/bin/logos_host
    test -f $out/lib/liblogos_core${pkgs.stdenv.hostPlatform.extensions.sharedLibrary}
    runHook postInstall
  '';

  meta = {
    description = "Field Wallet command line (headless host for the field_wallet_ui backend)";
    platforms = [ "aarch64-darwin" "x86_64-linux" ];
  };
}

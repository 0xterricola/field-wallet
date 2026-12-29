# Field-owned executable built with the *unchanged* official LEZ source and
# dependency versions, not a fork of LEZ or Core. The build overlay only adds
# our workspace member and lock entry. This is independent of user files.
{ official, system, withSession ? false }:
let
  u = official.inputs;
  pkgs = import u.nixpkgs { inherit system; overlays = u.logos-nix.lib.nativeOverlays ++ [ u.rust-overlay.overlays.default ]; };
  lib = pkgs.lib;
  craneLib = (u.crane.mkLib pkgs).overrideToolchain (pkgs.rust-bin.fromRustupToolchainFile "${official}/rust-toolchain.toml");
  hasExactlyOne = import ./literal-marker.nix;
  baseLock = builtins.readFile "${official}/Cargo.lock";
  lockNext = ''[[package]]
name = "filetime"'';
  quoteEntry = ''[[package]]
name = "field-unsigned-quote"
version = "0.1.0"
dependencies = [
 "borsh",
 "common",
 "fee_core",
 "lee",
 "lee_core",
 "risc0-binfmt",
 "risc0-zkos-v1compat",
 "sequencer_service_rpc",
 "serde_json",
 "sha2 0.10.9",
 "tokio",
]

'';
  # The Field session is a separate workspace member; no official dependency
  # entry, source file, or pin changes. Cargo --locked independently checks
  # that these local member entries match the two actual manifests.
  sessionManifest = if withSession then builtins.fromTOML (builtins.readFile ../rust_session/Cargo.toml) else {};
  sessionDeps = if withSession then map (dep: if dep == "base64" then "base64 0.22.1" else if dep == "sha2" then "sha2 0.10.9" else dep) (builtins.attrNames ((sessionManifest.dependencies or {}) // (sessionManifest.dev-dependencies or {}))) else [];
  sessionEntry = if withSession then ''
[[package]]
name = "field-wallet-session"
version = "${sessionManifest.package.version}"
dependencies = [
${lib.concatMapStringsSep "\n" (dep: " \"${dep}\",") sessionDeps}
]

'' else "";
  locked = builtins.toFile "Cargo.lock" (builtins.replaceStrings [lockNext] [ (quoteEntry + sessionEntry + lockNext) ] baseLock);
  baseManifest = builtins.readFile "${official}/Cargo.toml";
  workspaceMembers = "members = [\n  \"field-unsigned-quote\",\n" + lib.optionalString withSession "  \"field-wallet-session\",\n";
  manifest = builtins.toFile "Cargo.toml" (builtins.replaceStrings ["members = [\n"] [workspaceMembers] baseManifest);
  source = pkgs.runCommand "field-quote-official-lez-workspace" {} ''
    mkdir -p "$out"
    cp -r ${official}/. "$out/"
    chmod -R u+w "$out"
    mkdir -p "$out/field-unsigned-quote"
    cp ${./Cargo.toml} "$out/field-unsigned-quote/Cargo.toml"
    cp -r ${./src} "$out/field-unsigned-quote/src"
    ${lib.optionalString withSession ''
      mkdir -p "$out/field-wallet-session"
      cp ${../rust_session/Cargo.toml} "$out/field-wallet-session/Cargo.toml"
      cp -r ${../rust_session/src} "$out/field-wallet-session/src"
      cp ${../rust_session/field_session.h} ${../rust_session/token_receive_abi.h} ${../rust_session/ata_abi.h} ${../rust_session/ata_private_abi.h} "$out/field-wallet-session/"
    ''}
    cp ${manifest} "$out/Cargo.toml"
    cp ${locked} "$out/Cargo.lock"
  '';
  # Reuse the official Core build's pinned toolchain and system libraries.
  metalStub = pkgs.writeShellScriptBin "xcrun" ''
    orig=("$@")
    sdk=; tool=; args=()
    while [ $# -gt 0 ]; do
      case "$1" in
        --sdk) sdk=$2; shift 2;;
        metal|metallib) if [ -z "$tool" ]; then tool=$1; else args+=("$1"); fi; shift;;
        *) args+=("$1"); shift;;
      esac
    done
    if [ -n "$tool" ]; then
      for cand in /var/run/com.apple.security.cryptexd/mnt/*/Metal.xctoolchain/usr/bin/"$tool"; do
        [ -x "$cand" ] || continue
        if [ "$tool" = metal ] && [ -n "$sdk" ]; then
          sysroot=$(/usr/bin/xcrun --sdk "$sdk" --show-sdk-path 2>/dev/null || true)
          if [ -n "$sysroot" ]; then exec "$cand" -isysroot "$sysroot" "''${args[@]}"; fi
        fi
        exec "$cand" "''${args[@]}"
      done
      unset DEVELOPER_DIR SDKROOT; export xcrun_nocache=1
    fi
    exec /usr/bin/xcrun "''${orig[@]}"
  '';
in
assert official.rev == "347821138182b9daf09b5a8472ef003d959f51b2";
assert hasExactlyOne lockNext baseLock;
assert hasExactlyOne "members = [\n" baseManifest;
craneLib.buildPackage {
  pname = if withSession then "field-pinned-runtime" else "field-unsigned-quote";
  version = "0.1.0";
  src = source;
  cargoToml = manifest;
  cargoLock = locked;
  # Explicit lock avoids depending on an arbitrary prebuilt helper or local
  # Cargo cache; the derivation uses the official workspace's vendored graph.
  cargoVendorDir = craneLib.vendorCargoDeps { cargoLock = locked; };
  cargoArtifacts = null;
  cargoExtraArgs = "-p field-unsigned-quote" + lib.optionalString withSession " -p field-wallet-session" + " --locked";
  postInstall = lib.optionalString withSession ''
    mkdir -p "$out/include"
    cp ${../rust_session/field_session.h} "$out/include/field_session.h"
    cp ${../rust_session/token_receive_abi.h} "$out/include/token_receive_abi.h"
    cp ${../rust_session/ata_abi.h} "$out/include/ata_abi.h"
    cp ${../rust_session/ata_private_abi.h} "$out/include/ata_private_abi.h"
    test -f "$out/lib/${if pkgs.stdenv.isDarwin then "libfield_wallet_session.dylib" else "libfield_wallet_session.so"}"
  '' + lib.optionalString (withSession && pkgs.stdenv.isDarwin) ''
    install_name_tool -id @rpath/libfield_wallet_session.dylib "$out/lib/libfield_wallet_session.dylib"
  '' + lib.optionalString (withSession && pkgs.stdenv.isLinux) ''
    ${pkgs.patchelf}/bin/patchelf --set-soname libfield_wallet_session.so "$out/lib/libfield_wallet_session.so"
  '';
  buildInputs = [ pkgs.openssl pkgs.pcsclite ];
  nativeBuildInputs = [ pkgs.pkg-config pkgs.clang pkgs.llvmPackages.libclang.lib pkgs.gnutar pkgs.python3 ];
  LIBCLANG_PATH = "${pkgs.llvmPackages.libclang.lib}/lib";
  LBC_ROOT_DIR = u.logos-blockchain-circuits.packages.${system}.default;
  RAPIDSNARK_LIB_DIR = u.rust-rapidsnark.packages.${system}.rapidsnark;
  preBuild = ''export HOME=$(mktemp -d)'' + lib.optionalString pkgs.stdenv.isDarwin ''
    export PATH="${metalStub}/bin:$PATH:/usr/bin"
  '';
}

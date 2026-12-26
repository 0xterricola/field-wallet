# Field-owned executable built with the *unchanged* official LEZ source and
# dependency versions, not a fork of LEZ or Core. The build overlay only adds
# our workspace member and lock entry. This is independent of user files.
{ official, system }:
let
  u = official.inputs;
  pkgs = import u.nixpkgs { inherit system; overlays = u.logos-nix.lib.nativeOverlays ++ [ u.rust-overlay.overlays.default ]; };
  lib = pkgs.lib;
  craneLib = (u.crane.mkLib pkgs).overrideToolchain (pkgs.rust-bin.fromRustupToolchainFile "${official}/rust-toolchain.toml");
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
 "tokio",
]

'';
  locked = builtins.toFile "Cargo.lock" (builtins.replaceStrings [lockNext] [ (quoteEntry + lockNext) ] baseLock);
  baseManifest = builtins.readFile "${official}/Cargo.toml";
  manifest = builtins.toFile "Cargo.toml" (builtins.replaceStrings ["members = [\n"] ["members = [\n  \"field-unsigned-quote\",\n"] baseManifest);
  source = pkgs.runCommand "field-quote-official-lez-workspace" {} ''
    mkdir -p "$out"
    cp -r ${official}/. "$out/"
    chmod -R u+w "$out"
    mkdir -p "$out/field-unsigned-quote"
    cp ${./Cargo.toml} "$out/field-unsigned-quote/Cargo.toml"
    cp -r ${./src} "$out/field-unsigned-quote/src"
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
assert lib.hasInfix lockNext baseLock;
craneLib.buildPackage {
  pname = "field-unsigned-quote";
  version = "0.1.0";
  src = source;
  cargoToml = manifest;
  cargoLock = locked;
  # Explicit lock avoids depending on an arbitrary prebuilt helper or local
  # Cargo cache; the derivation uses the official workspace's vendored graph.
  cargoVendorDir = craneLib.vendorCargoDeps { cargoLock = locked; };
  cargoArtifacts = null;
  cargoExtraArgs = "-p field-unsigned-quote --locked";
  buildInputs = [ pkgs.openssl pkgs.pcsclite ];
  nativeBuildInputs = [ pkgs.pkg-config pkgs.clang pkgs.llvmPackages.libclang.lib pkgs.gnutar pkgs.python3 ];
  LIBCLANG_PATH = "${pkgs.llvmPackages.libclang.lib}/lib";
  LBC_ROOT_DIR = u.logos-blockchain-circuits.packages.${system}.default;
  RAPIDSNARK_LIB_DIR = u.rust-rapidsnark.packages.${system}.rapidsnark;
  preBuild = ''export HOME=$(mktemp -d)'' + lib.optionalString pkgs.stdenv.isDarwin ''
    export PATH="${metalStub}/bin:$PATH:/usr/bin"
  '';
}

{
  description = "Field Wallet core module for Logos";

  nixConfig = {
    extra-substituters = [ "https://cache.nix.logos.co/public" ];
    extra-trusted-public-keys = [ "public:l4HrXgL4nw246+LBh2SOJyhz64BoGegOYLheT/iIAPU=" ];
  };

  inputs = {
    logos-module-builder.url = "github:logos-co/logos-module-builder";
    nix-bundle-lgx.url = "github:logos-co/nix-bundle-lgx";

    # Software-only LEZ v0.4.1 runtime. Keycard signing stays disabled until
    # its old wallet_ffi integration has been ported to core_ffi.
    lez_core.url = "github:logos-blockchain/logos-execution-zone-module?rev=6f12c2528ac9c113fbc40853dcde10f4eb12dbb2";
  };

  outputs = inputs@{ logos-module-builder, ... }:
    let
      # License texts and third-party notices (scripts/release/release-notices.nix): installed
      # into lib/notices/, which the bundler carries into
      # variants/<platform>/notices/ of every .lgx built from this plugin.
      notices = import ../../scripts/release/release-notices.nix;
      module = logos-module-builder.lib.mkLogosModule {
        src = ./.;
        configFile = ./metadata.json;
        flakeInputs = inputs;
        # The C++ compatibility layer uses only the pinned public POD header.
        # Field's single Rust-owned session links unchanged LEZ crates; no second
        # stock wallet handle or libcore_ffi runtime is shipped.
        postInstall = notices.installInto "$out/lib/notices";
      };

      # Ordinary packages use guarded public testnet release mode.
      # Isolated validation packages explicitly disable release mode and
      # require the live activation environment. Never catalog those packages.
      testnetSubmissionFlag = "-DFIELD_WALLET_TESTNET_SUBMISSION=ON";
      disableReleaseFlag = "-DFIELD_WALLET_TESTNET_RELEASE=OFF";
      withTestnetSubmission = drv:
        (drv.overrideAttrs (old: {
          cmakeFlags = (old.cmakeFlags or [ ]) ++ [
            testnetSubmissionFlag
            disableReleaseFlag
          ];
        }))
        # Keep the LGX asset map the builder attaches to the plugin.
        // { lgxAssets = drv.lgxAssets or { }; };

      # Loopback-only demo Core (src/local_devnet.h): both testnet modes off.
      # Consumed only by field_wallet_ui#cli-devnet. Never release or catalog
      # it; release checks refuse its plugin.
      localDevnetFlag = "-DFIELD_WALLET_LOCAL_DEVNET=ON";
      withLocalDevnet = drv:
        (drv.overrideAttrs (old: {
          cmakeFlags = (old.cmakeFlags or [ ]) ++ [
            localDevnetFlag
            disableReleaseFlag
          ];
        }))
        // { lgxAssets = drv.lgxAssets or { }; };

      # Loopback devnet acceptance Core: the devnet Core with every
      # wallet-owned native route, for disposable-sequencer end-to-end tests.
      # Never release or catalog it.
      localDevnetAllRoutesFlag = "-DFIELD_WALLET_LOCAL_DEVNET_ALL_ROUTES=ON";
      # Scratch validation only: import the locally built quote binary into the
      # immutable store, never into release output. Replace with the pinned
      # source derivation before lifting the release guard.
      experimentalQuote = builtins.getEnv "FIELD_EXPERIMENTAL_QUOTE";
      experimentalR0vm = builtins.getEnv "FIELD_EXPERIMENTAL_R0VM";
      fixtureRegistry = builtins.getEnv "FIELD_EXPERIMENTAL_REGISTRY";
      fixtureZone = builtins.getEnv "FIELD_EXPERIMENTAL_ZONE";
      registryFlags = if fixtureRegistry != "" && fixtureZone != "" then [
        "-DFIELD_GENERIC_LOCAL_REGISTRY=${fixtureRegistry}"
        "-DFIELD_GENERIC_LOCAL_ZONE=${fixtureZone}"
      ] else [];
      quoteFlags = if experimentalQuote != "" then [
        "-DFIELD_GENERIC_QUOTE_HELPER=${builtins.path { path = experimentalQuote; name = "field-experimental-quote"; }}"
        "-DFIELD_GENERIC_R0VM=${if experimentalR0vm == "" then "" else builtins.path { path = experimentalR0vm; name = "field-experimental-r0vm"; }}"
      ] else [];
      withLocalDevnetAllRoutes = useLocalQuote: drv:
        (drv.overrideAttrs (old: {
          cmakeFlags = (old.cmakeFlags or [ ]) ++ [
            localDevnetFlag
            localDevnetAllRoutesFlag
            disableReleaseFlag
          ] ++ (if useLocalQuote then quoteFlags else []) ++ registryFlags;
        }))
        // { lgxAssets = drv.lgxAssets or { }; };

      quoteEngine = system: import ./quote/pinned-engine.nix {
        official = inputs.lez_core.inputs.logos-execution-zone; inherit system;
        withSession = true;
      };
      pinnedHeader = "-DFIELD_PINNED_LEZ_INCLUDE=${inputs.lez_core.inputs.logos-execution-zone}/lez/core_ffi";
      sessionLibraryName = system: if builtins.match ".*-darwin" system != null then
        "libfield_wallet_session.dylib" else "libfield_wallet_session.so";
      withFieldSession = system: drv:
        (drv.overrideAttrs (old: {
          cmakeFlags = (old.cmakeFlags or []) ++ [
            pinnedHeader
            "-DFIELD_RUST_SESSION_INCLUDE=${quoteEngine system}/include"
            "-DFIELD_RUST_SESSION_LIBRARY=${quoteEngine system}/lib/${sessionLibraryName system}"
          ];
          postInstall = (old.postInstall or "") + ''
            cp ${quoteEngine system}/lib/${sessionLibraryName system} "$out/lib/${sessionLibraryName system}"
            chmod 0755 "$out/lib/${sessionLibraryName system}"
          '';
        })) // { lgxAssets = drv.lgxAssets or {}; };
      withPackagedQuote = system: drv:
        (drv.overrideAttrs (old: {
          cmakeFlags = (old.cmakeFlags or []) ++ [ "-DFIELD_GENERIC_PACKAGED_QUOTE=ON" ];
          postInstall = (old.postInstall or "") + ''
            cp ${quoteEngine system}/bin/field-unsigned-quote "$out/lib/field-unsigned-quote"
            chmod 0755 "$out/lib/field-unsigned-quote"
            cp ${quoteEngine system}/bin/field-read-receipt "$out/lib/field-read-receipt"
            chmod 0755 "$out/lib/field-read-receipt"
          '' + (if system == "aarch64-darwin" || system == "x86_64-darwin" then ''
            # macOS provides libiconv with this ABI; use its canonical system
            # install name rather than a Nix-specific reference. The portable
            # bundler already makes the same system-library treatment for libc++.
            iconv_dep=$(otool -L "$out/lib/field-unsigned-quote" | awk '$1 ~ /libiconv\.2\.dylib$/ {print $1}')
            test -n "$iconv_dep"
            install_name_tool -change "$iconv_dep" /usr/lib/libiconv.2.dylib "$out/lib/field-unsigned-quote"
            /usr/bin/codesign --force --sign - "$out/lib/field-unsigned-quote"
            receipt_iconv=$(otool -L "$out/lib/field-read-receipt" | awk '$1 ~ /libiconv\.2\.dylib$/ {print $1}')
            if [ -n "$receipt_iconv" ]; then install_name_tool -change "$receipt_iconv" /usr/lib/libiconv.2.dylib "$out/lib/field-read-receipt"; fi
            /usr/bin/codesign --force --sign - "$out/lib/field-read-receipt"
          '' else "") + ''
            chmod 0555 "$out/lib/field-unsigned-quote" "$out/lib/field-read-receipt"
          '';
        })) // { lgxAssets = drv.lgxAssets or {}; };

      # Same bundler the builder uses for lgx-portable.
      lgxBundlers = logos-module-builder.inputs.nix-bundle-lgx.bundlers;
      installBundlers = logos-module-builder.inputs.nix-bundle-logos-module-install.bundlers;
      # Preserve the builder's ordinary combined package shape (lib+headers)
      # while replacing the plugin with the pinned packaged quote build.
      combinedWithQuote = system: headers: drv:
        (logos-module-builder.inputs.nixpkgs.legacyPackages.${system}.runCommand
          "logos-field-wallet-module" {} ''
            mkdir -p "$out/lib" "$out/include"
            cp -rL ${drv}/lib/. "$out/lib/"
            if [ -d ${headers}/include ]; then cp -rL ${headers}/include/. "$out/include/"; fi
          '') // { src = ./.; version = drv.version; };
    in
    module // {
      packages = builtins.mapAttrs (system: pkgs:
        let
          sessionLib = withFieldSession system pkgs.lib;
          sessionPortable = withFieldSession system (pkgs.lib-portable or pkgs.lib);
          ordinaryLib = withPackagedQuote system sessionLib;
          ordinaryPortable = withPackagedQuote system sessionPortable;
          testnetLib = withTestnetSubmission sessionPortable;
          devnetLib = withLocalDevnet sessionPortable;
          devnetAllRoutesLib = withLocalDevnetAllRoutes true sessionPortable;
          packagedDevnetLib = withPackagedQuote system (withLocalDevnetAllRoutes false sessionPortable);
          acceptanceLib = withPackagedQuote system ((testnetLib.overrideAttrs (old: {
            cmakeFlags = (old.cmakeFlags or []) ++ [ "-DFIELD_WALLET_ADAPTER_TESTNET_ACCEPTANCE=ON" ];
          })) // { lgxAssets = testnetLib.lgxAssets or {}; });
          carriesAllRoutes = drv: builtins.elem localDevnetAllRoutesFlag (drv.cmakeFlags or [ ]);
          carriesFlag = drv: builtins.elem testnetSubmissionFlag (drv.cmakeFlags or [ ]);
          carriesDevnet = drv: builtins.elem localDevnetFlag (drv.cmakeFlags or [ ]);
          # The release action probes attribute names for all supported systems on
          # a Linux coordinator. Do not force native derivations during that probe:
          # every actual package value still evaluates the complete original guard.
          safetyChecks =
            # Evaluation fails if an ordinary plugin build ever carries the flag.
            assert !(carriesFlag pkgs.lib);
            assert !(pkgs ? lib-portable) || !(carriesFlag pkgs.lib-portable);
            assert carriesFlag testnetLib;
            assert builtins.elem disableReleaseFlag
              (testnetLib.cmakeFlags or [ ]);
            # Only the devnet Core carries the devnet flag, never with a testnet mode.
            assert !(carriesDevnet pkgs.lib);
            assert !(pkgs ? lib-portable) || !(carriesDevnet pkgs.lib-portable);
            assert !(carriesDevnet testnetLib);
            assert carriesDevnet devnetLib;
            assert !(carriesFlag devnetLib);
            assert builtins.elem disableReleaseFlag (devnetLib.cmakeFlags or [ ]);
            # The all-routes variant only on top of the devnet flag, never ordinary.
            assert !(carriesAllRoutes pkgs.lib);
            assert !(pkgs ? lib-portable) || !(carriesAllRoutes pkgs.lib-portable);
            assert !(carriesAllRoutes devnetLib);
            assert carriesDevnet devnetAllRoutesLib && carriesAllRoutes devnetAllRoutesLib;
            assert !(carriesFlag devnetAllRoutesLib);
            assert builtins.elem disableReleaseFlag (devnetAllRoutesLib.cmakeFlags or [ ]);
            assert inputs.lez_core.rev == "6f12c2528ac9c113fbc40853dcde10f4eb12dbb2";
            assert inputs.lez_core.inputs.logos-execution-zone.rev == "347821138182b9daf09b5a8472ef003d959f51b2";
            assert !(carriesDevnet ordinaryLib) && !(carriesFlag ordinaryLib);
            assert !(carriesDevnet ordinaryPortable) && !(carriesFlag ordinaryPortable);
            true;
          checkedPackages = pkgs // (if pkgs ? unit-tests then {
            unit-tests = pkgs.unit-tests.overrideAttrs (old: { cmakeFlags = (old.cmakeFlags or []) ++ [ pinnedHeader ]; });
          } else {}) // {
            # Ordinary variants only; no fixture or external activation flags.
            default = combinedWithQuote system pkgs.include ordinaryLib;
            lib = ordinaryLib;
            field_wallet-lib = ordinaryLib;
            lib-portable = ordinaryPortable;
            field_wallet-lib-portable = ordinaryPortable;
            lgx = lgxBundlers.${system}.default ordinaryLib;
            lgx-portable = lgxBundlers.${system}.portable ordinaryPortable;
            install = installBundlers.${system}.dev ordinaryLib;
            install-portable = installBundlers.${system}.portable ordinaryPortable;
            quote-engine = quoteEngine system;
            devnet-packaged-quote-lib = packagedDevnetLib;
            devnet-packaged-quote-lgx-portable = lgxBundlers.${system}.portable packagedDevnetLib;
            adapter-testnet-acceptance-lib = acceptanceLib;
            adapter-testnet-acceptance-lgx-portable = lgxBundlers.${system}.portable acceptanceLib;
            testnet-submission-lib = testnetLib;
            testnet-submission-lgx-portable = lgxBundlers.${system}.portable testnetLib;
            devnet-lib = devnetLib;
            devnet-lgx-portable = lgxBundlers.${system}.portable devnetLib;
            devnet-all-routes-lib = devnetAllRoutesLib;
            devnet-all-routes-lgx-portable = lgxBundlers.${system}.portable devnetAllRoutesLib;
          };
        in
        builtins.mapAttrs (_: value: assert safetyChecks; value) checkedPackages
      ) module.packages;
    };
}

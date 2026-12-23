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
      withLocalDevnetAllRoutes = drv:
        (drv.overrideAttrs (old: {
          cmakeFlags = (old.cmakeFlags or [ ]) ++ [
            localDevnetFlag
            localDevnetAllRoutesFlag
            disableReleaseFlag
          ];
        }))
        // { lgxAssets = drv.lgxAssets or { }; };

      # Same bundler the builder uses for lgx-portable.
      lgxBundlers = logos-module-builder.inputs.nix-bundle-lgx.bundlers;
    in
    module // {
      packages = builtins.mapAttrs (system: pkgs:
        let
          testnetLib = withTestnetSubmission (pkgs.lib-portable or pkgs.lib);
          devnetLib = withLocalDevnet (pkgs.lib-portable or pkgs.lib);
          devnetAllRoutesLib = withLocalDevnetAllRoutes (pkgs.lib-portable or pkgs.lib);
          carriesAllRoutes = drv: builtins.elem localDevnetAllRoutesFlag (drv.cmakeFlags or [ ]);
          carriesFlag = drv: builtins.elem testnetSubmissionFlag (drv.cmakeFlags or [ ]);
          carriesDevnet = drv: builtins.elem localDevnetFlag (drv.cmakeFlags or [ ]);
        in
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
        pkgs // {
          testnet-submission-lib = testnetLib;
          testnet-submission-lgx-portable = lgxBundlers.${system}.portable testnetLib;
          devnet-lib = devnetLib;
          devnet-lgx-portable = lgxBundlers.${system}.portable devnetLib;
          devnet-all-routes-lib = devnetAllRoutesLib;
          devnet-all-routes-lgx-portable = lgxBundlers.${system}.portable devnetAllRoutesLib;
        }) module.packages;
    };
}

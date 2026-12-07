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
    lez_core.url = "github:logos-blockchain/logos-execution-zone-module?rev=bffb7082b15a942055e7f0e0f4f847baa3d37396";
  };

  outputs = inputs@{ logos-module-builder, ... }:
    let
      module = logos-module-builder.lib.mkLogosModule {
        src = ./.;
        configFile = ./metadata.json;
        flakeInputs = inputs;

      };

      # TESTNET-ONLY submission build (src/testnet_activation.h). Every other
      # output, including lib, lgx, lgx-portable and the UI flake's release,
      # is built without this flag and keeps submission closed. Even this
      # build refuses submission outside the disposable testnet environment.
      # Never release, sign or catalog it.
      testnetSubmissionFlag = "-DFIELD_WALLET_TESTNET_SUBMISSION=ON";
      withTestnetSubmission = drv:
        (drv.overrideAttrs (old: {
          cmakeFlags = (old.cmakeFlags or [ ]) ++ [ testnetSubmissionFlag ];
        }))
        # Keep the LGX asset map the builder attaches to the plugin.
        // { lgxAssets = drv.lgxAssets or { }; };

      # Same bundler the builder uses for lgx-portable.
      lgxBundlers = logos-module-builder.inputs.nix-bundle-lgx.bundlers;
    in
    module // {
      packages = builtins.mapAttrs (system: pkgs:
        let
          testnetLib = withTestnetSubmission (pkgs.lib-portable or pkgs.lib);
          carriesFlag = drv: builtins.elem testnetSubmissionFlag (drv.cmakeFlags or [ ]);
        in
        # Evaluation fails if an ordinary plugin build ever carries the flag.
        assert !(carriesFlag pkgs.lib);
        assert !(pkgs ? lib-portable) || !(carriesFlag pkgs.lib-portable);
        assert carriesFlag testnetLib;
        pkgs // {
          testnet-submission-lib = testnetLib;
          testnet-submission-lgx-portable = lgxBundlers.${system}.portable testnetLib;
        }) module.packages;
    };
}

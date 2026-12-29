{
  description = "Testimonial app for the registered Testimonial V2 program (Field Wallet provider SDK)";

  nixConfig = {
    extra-substituters = [
      "https://cache.nix.logos.co/public"
    ];
    extra-trusted-public-keys = [
      "public:l4HrXgL4nw246+LBh2SOJyhz64BoGegOYLheT/iIAPU="
    ];
  };

  # Builds directly from a checkout (`nix build .#lgx-portable`, as the catalog
  # action does). Every input resolves inside the committed source: Field Core
  # from modules/field_wallet, the SDK headers from sdk/cpp/include. The
  # committed flake.lock carries the reviewed builder, bundler and official
  # lez_core (6f12c25) / LEZ (3478211) pins of modules/field_wallet_ui.
  inputs = {
    logos-module-builder.url = "github:logos-co/logos-module-builder";
    nix-bundle-lgx.url = "github:logos-co/nix-bundle-lgx";
    field_wallet.url = "path:../../../../modules/field_wallet";
  };

  # License texts and third-party notices (scripts/release/release-notices.nix):
  # installed into lib/notices/, which the bundler carries into
  # variants/<platform>/notices/ of the .lgx.
  outputs = inputs@{ logos-module-builder, ... }:
    let
      notices = import ../../../../scripts/release/release-notices.nix;
      fixtureZone = builtins.getEnv "FIELD_EXPERIMENTAL_ZONE";
      fixtureProgram = builtins.getEnv "FIELD_EXPERIMENTAL_TESTIMONIAL";
      fixtureInputs = inputs // { field_wallet = inputs.field_wallet // {
        packages = builtins.mapAttrs (system: p: p // {
          default = p.devnet-all-routes-lib;
          lib = p.devnet-all-routes-lib;
          lib-portable = p.devnet-all-routes-lib;
          lgx = p.devnet-all-routes-lgx-portable;
          lgx-portable = p.devnet-all-routes-lgx-portable;
        }) inputs.field_wallet.packages;
      }; };
      acceptanceInputs = inputs // { field_wallet = inputs.field_wallet // {
        packages = builtins.mapAttrs (system: p: p // {
          default = p.adapter-testnet-acceptance-lib;
          lib = p.adapter-testnet-acceptance-lib;
          lib-portable = p.adapter-testnet-acceptance-lib;
          lgx = p.adapter-testnet-acceptance-lgx-portable;
          lgx-portable = p.adapter-testnet-acceptance-lgx-portable;
        }) inputs.field_wallet.packages;
      }; };
      moduleArgs = {
        src = ./.;
        configFile = ./metadata.json;
        flakeInputs = inputs;
        preConfigure = ''
          export FIELD_PROVIDER_SDK_INCLUDE=${../../include}
        '';
        postInstall = notices.installInto "$out/lib/notices";
      };
      module = logos-module-builder.lib.mkLogosModule moduleArgs;
      fixtureModule = logos-module-builder.lib.mkLogosModule (moduleArgs // { flakeInputs = fixtureInputs; });
      acceptanceModule = logos-module-builder.lib.mkLogosModule (moduleArgs // {
        flakeInputs = acceptanceInputs;
        postInstall = moduleArgs.postInstall + ''
          printf '%s\n' FIELD_WALLET_ADAPTER_TESTNET_ACCEPTANCE_NOT_FOR_RELEASE > "$out/lib/testimonial-acceptance-marker"
        '';
      });
      bundlers = inputs.nix-bundle-lgx.bundlers;
    in module // {
      packages = builtins.mapAttrs (system: p: let
        fixturePackages = fixtureModule.packages.${system};
        fixtureLib = (fixturePackages.lib-portable or fixturePackages.lib).overrideAttrs (old: {
          cmakeFlags = (old.cmakeFlags or []) ++ [
            "-DFIELD_TESTIMONIAL_FIXTURE_ZONE=${fixtureZone}"
            "-DFIELD_TESTIMONIAL_FIXTURE_PROGRAM=${fixtureProgram}"
          ];
        });
        acceptance = acceptanceModule.packages.${system};
      in p // {
        fixture-lib = assert fixtureZone != "" && fixtureProgram != ""; fixtureLib;
        fixture-lgx = assert fixtureZone != "" && fixtureProgram != ""; bundlers.${system}.portable fixtureLib;
        adapter-testnet-acceptance-lib = acceptance.lib-portable or acceptance.lib;
        adapter-testnet-acceptance-lgx-portable = acceptance.lgx-portable;
      }) module.packages;
    };
}

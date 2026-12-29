{
  description = "Testimonial UI - QML view + C++ backend for the registered Testimonial V2 program";

  nixConfig = {
    extra-substituters = [ "https://cache.nix.logos.co/public" ];
    extra-trusted-public-keys = [ "public:l4HrXgL4nw246+LBh2SOJyhz64BoGegOYLheT/iIAPU=" ];
  };

  # Builds directly from a checkout (`nix build .#lgx-portable`). The Testimonial core
  # is the committed sibling flake (..); its own inputs resolve inside the
  # source as well. The committed flake.lock carries the reviewed pins of
  # modules/field_wallet_ui, shared by this flake and its testimonial input.
  inputs = {
    logos-module-builder.url = "github:logos-co/logos-module-builder";
    nix-bundle-lgx.url = "github:logos-co/nix-bundle-lgx";
    testimonial.url = "path:..";
  };

  # License texts and third-party notices (scripts/release/release-notices.nix):
  # installed into lib/notices/, carried into variants/<platform>/notices/.
  outputs = inputs@{ logos-module-builder, ... }:
    let
      notices = import ../../../../../scripts/release/release-notices.nix;
      fixtureInputs = inputs // { testimonial = inputs.testimonial // {
        packages = builtins.mapAttrs (system: p: p // {
          default = p.fixture-lib;
          lib = p.fixture-lib;
          lib-portable = p.fixture-lib;
          lgx = p.fixture-lgx;
          lgx-portable = p.fixture-lgx;
        }) inputs.testimonial.packages;
      }; };
      acceptanceInputs = inputs // { testimonial = inputs.testimonial // {
        packages = builtins.mapAttrs (system: p: p // {
          default = p.adapter-testnet-acceptance-lib;
          lib = p.adapter-testnet-acceptance-lib;
          lib-portable = p.adapter-testnet-acceptance-lib;
          lgx = p.adapter-testnet-acceptance-lgx-portable;
          lgx-portable = p.adapter-testnet-acceptance-lgx-portable;
        }) inputs.testimonial.packages;
      }; };
      moduleArgs = {
      src = ./.;
      configFile = ./metadata.json;
      flakeInputs = inputs;
      postInstall = notices.installInto "$out/lib/notices";
      };
      release = logos-module-builder.lib.mkLogosQmlModule moduleArgs;
      fixture = logos-module-builder.lib.mkLogosQmlModule (moduleArgs // {
        flakeInputs = fixtureInputs;
        postInstall = moduleArgs.postInstall + ''
          printf '%s\n' FIELD_TESTIMONIAL_LOCAL_FIXTURE_NOT_FOR_RELEASE > "$out/lib/testimonial-fixture-ui-marker"
        '';
      });
      acceptance = logos-module-builder.lib.mkLogosQmlModule (moduleArgs // {
        flakeInputs = acceptanceInputs;
        postInstall = moduleArgs.postInstall + ''
          printf '%s\n' FIELD_WALLET_ADAPTER_TESTNET_ACCEPTANCE_NOT_FOR_RELEASE > "$out/lib/testimonial-acceptance-ui-marker"
        '';
      });
    in release // {
      packages = builtins.mapAttrs (system: p: p // {
        fixture-lgx = fixture.packages.${system}.lgx-portable;
        adapter-testnet-acceptance-lgx-portable = acceptance.packages.${system}.lgx-portable;
      }) release.packages;
    };
}

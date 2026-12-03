{
  description = "Field Wallet UI - QML view + C++ backend module";

  nixConfig = {
    extra-substituters = [ "https://cache.nix.logos.co/public" ];
    extra-trusted-public-keys = [ "public:l4HrXgL4nw246+LBh2SOJyhz64BoGegOYLheT/iIAPU=" ];
  };

  inputs = {
    logos-module-builder.url = "github:logos-co/logos-module-builder";
    nix-bundle-lgx.url = "github:logos-co/nix-bundle-lgx";
    field_wallet.url = "path:../field_wallet";
  };

  outputs = inputs@{ logos-module-builder, ... }:
    let
      base = logos-module-builder.lib.mkLogosQmlModule {
        src = ./.;
        configFile = ./metadata.json;
        flakeInputs = inputs;
      };

      nixpkgs = logos-module-builder.inputs.nixpkgs;
      inherit (nixpkgs) lib;
      version = (builtins.fromJSON (builtins.readFile ./metadata.json)).version;

      # Tester release: the pinned standalone app plus a launcher that always
      # uses a dedicated testnet data folder (nix build .#release).
      releaseFor = system: (base.apps.${system} or { }).default or null;
      release = system:
        import ./nix/release.nix {
          pkgs = nixpkgs.legacyPackages.${system};
          # Non-developer launcher: no DEV_QML_PATH auto-detection.
          uiRun = base.apps.${system}.default.program;
          inherit version;
        };
      # Isolation test for the packaged launcher (nix build .#release-launcher-test).
      launcherTest = system:
        import ./nix/release-launcher-test.nix {
          pkgs = nixpkgs.legacyPackages.${system};
          inherit version;
        };
    in
    base // {
      packages = lib.mapAttrs
        (system: packages:
          packages // lib.optionalAttrs (releaseFor system != null && nixpkgs.legacyPackages ? ${system}) {
            release = release system;
            release-launcher-test = launcherTest system;
          })
        base.packages;

      apps = lib.mapAttrs
        (system: apps:
          apps // lib.optionalAttrs (releaseFor system != null && nixpkgs.legacyPackages ? ${system}) {
            release = {
              type = "app";
              program = "${release system}/bin/field-wallet-testnet";
            };
          })
        (base.apps or { });
    };
}

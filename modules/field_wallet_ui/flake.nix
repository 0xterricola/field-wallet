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
      moduleArgs = {
        src = ./.;
        configFile = ./metadata.json;
        flakeInputs = inputs;
      };
      # Development outputs (ui-dev, nix run): the standalone host as pinned,
      # including the logos-qt-mcp QML inspector for intentional debugging.
      base = logos-module-builder.lib.mkLogosQmlModule moduleArgs;

      # Release host: the same pinned logos-standalone-app source and inputs,
      # built with the inspector compiled out. Upstream's default package
      # builds it with ENABLE_QML_INSPECTOR=ON, and the inspector listens on
      # every interface without authentication (QHostAddress::Any, port 3768)
      # and can evaluate QML in the wallet UI. See
      # docs/SECURITY_ADVISORY_2026-12-QML_INSPECTOR.md.
      standalone = logos-module-builder.inputs.logos-standalone-app;
      standaloneNoInspector = system:
        import "${standalone}/nix/app.nix" {
          pkgs = import standalone.inputs.nixpkgs { inherit system; };
          src = standalone;
          logosSdk = standalone.inputs.logos-cpp-sdk.packages.${system}.default;
          logosProtocolPkg = standalone.inputs.logos-protocol.packages.${system}.default;
          logosQtHost = standalone.inputs.logos-plugin-qt.packages.${system}.logos-qt-host;
          logosLiblogos = standalone.inputs.logos-liblogos.packages.${system}.default;
          logosDesignSystem = standalone.inputs.logos-design-system.packages.${system}.default;
          logosViewModuleRuntime = standalone.inputs.logos-view-module-runtime.packages.${system}.default;
          logosQtMcp = null;
          enableInspector = false;
        };
      baseRelease = logos-module-builder.lib.mkLogosQmlModule (moduleArgs // {
        logosStandalone = {
          packages = lib.mapAttrs (system: _: { default = standaloneNoInspector system; }) base.packages;
        };
      });

      nixpkgs = logos-module-builder.inputs.nixpkgs;
      inherit (nixpkgs) lib;
      version = (builtins.fromJSON (builtins.readFile ./metadata.json)).version;

      # Tester release: the pinned standalone app plus a launcher that always
      # uses a dedicated testnet data folder (nix build .#release).
      releaseFor = system: (baseRelease.apps.${system} or { }).default or null;
      release = system:
        import ./nix/release.nix {
          pkgs = nixpkgs.legacyPackages.${system};
          # Non-developer launcher (no DEV_QML_PATH auto-detection) on the
          # inspector-free host.
          uiRun = baseRelease.apps.${system}.default.program;
          inherit version;
        };
      # Static release check: the packaged host must contain no QML inspector
      # or QML debugging entry points (nix build .#release-security-check).
      securityCheck = system:
        import ./nix/release-security-check.nix {
          pkgs = nixpkgs.legacyPackages.${system};
          release = release system;
          host = standaloneNoInspector system;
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
            release-security-check = securityCheck system;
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

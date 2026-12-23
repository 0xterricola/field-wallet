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
      # License texts and third-party notices (scripts/release/release-notices.nix): installed
      # into the plugin's lib/notices/, carried into variants/<platform>/notices/
      # of the .lgx, and into share/doc/field-wallet-cli/ of the CLI.
      notices = import ../../scripts/release/release-notices.nix;
      moduleArgs = {
        src = ./.;
        configFile = ./metadata.json;
        flakeInputs = inputs;
        postInstall = notices.installInto "$out/lib/notices";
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
      # field-wallet-cli (cli/): a headless host for this module's backend,
      # built with the same pinned standalone-app inputs as the release host.
      # It runs the backend in ui-host under field_wallet_ui's own credential,
      # so Field Core applies its usual caller and approval rules.
      cliBin = system:
        import ./cli/nix/cli.nix {
          pkgs = import standalone.inputs.nixpkgs { inherit system; };
          src = ./.;
          logosSdk = standalone.inputs.logos-cpp-sdk.packages.${system}.default;
          logosProtocolPkg = standalone.inputs.logos-protocol.packages.${system}.default;
          logosQtHost = standalone.inputs.logos-plugin-qt.packages.${system}.logos-qt-host;
          logosLiblogos = standalone.inputs.logos-liblogos.packages.${system}.portable;
          logosViewModuleRuntime = standalone.inputs.logos-view-module-runtime.packages.${system}.default;
        };
      # Reuse the no-inspector release UI module; Core dependencies use their
      # portable host variants. Foundation targets Apple silicon only.
      cliFor = system: cliWith system {
        name = "field-wallet-cli";
        portableField = inputs.field_wallet.packages.${system}.lgx-portable;
        extra = "";
      };
      # Loopback-only demo CLI: the same host and official LEZ Core, with the
      # devnet Field Core (devnet-lgx-portable). Never released or catalogued.
      # Marks itself and records the evaluated official pins, which must be
      # exactly the reviewed ones.
      reviewedCoreRev = "6f12c2528ac9c113fbc40853dcde10f4eb12dbb2";
      reviewedLezRev = "347821138182b9daf09b5a8472ef003d959f51b2";
      cliDevnetFor = system: cliDevnetVariant system {
        name = "field-wallet-cli-devnet";
        portableField = inputs.field_wallet.packages.${system}.devnet-lgx-portable;
        marker = "";
      };
      # Acceptance only (CK4): the same loopback-only CLI with the
      # devnet-all-routes Field Core, for the Field-level disposable
      # lifecycle of every supported native route
      # (scripts/e2e/field-devnet-all-routes.py). Never released or
      # catalogued; check-lgx refuses its plugin like every devnet plugin.
      cliDevnetAllRoutesFor = system: cliDevnetVariant system {
        name = "field-wallet-cli-devnet-all-routes";
        portableField = inputs.field_wallet.packages.${system}.devnet-all-routes-lgx-portable;
        marker = "\n" + ''
          printf 'all-routes\n' > $out/share/FIELD_WALLET_DEVNET_ALL_ROUTES
          chmod 0444 $out/share/FIELD_WALLET_DEVNET_ALL_ROUTES'';
      };
      cliDevnetVariant = system: { name, portableField, marker }:
        let
          pkgs = nixpkgs.legacyPackages.${system};
          coreRev = inputs.field_wallet.inputs.lez_core.rev;
          lezRev = inputs.field_wallet.inputs.lez_core.inputs.logos-execution-zone.rev;
          pins = pkgs.writeText "field-wallet-devnet-pins.json"
            (builtins.toJSON { inherit coreRev lezRev; });
        in
        assert coreRev == reviewedCoreRev;
        assert lezRev == reviewedLezRev;
        cliWith system {
          inherit name portableField;
          extra = "\n" + ''
          printf 'devnet\n' > $out/share/FIELD_WALLET_LOCAL_DEVNET
          cp ${pins} $out/share/FIELD_WALLET_DEVNET_PINS.json
          chmod 0444 $out/share/FIELD_WALLET_LOCAL_DEVNET $out/share/FIELD_WALLET_DEVNET_PINS.json'' + marker;
        };
      # Systems with a CLI package, and the .lgx variant each one installs.
      cliVariants = { aarch64-darwin = "darwin-arm64"; x86_64-linux = "linux-amd64"; };
      cliSystem = system: cliVariants ? ${system};
      cliWith = system: { name, portableField, extra }:
        let
          pkgs = nixpkgs.legacyPackages.${system};
          variant = cliVariants.${system};
          portableHost = standalone.inputs.logos-liblogos.packages.${system}.portable;
          portableLez = inputs.field_wallet.inputs.lez_core.packages.${system}.lgx-portable;
        in pkgs.runCommand name { nativeBuildInputs = [ pkgs.gnutar pkgs.gzip pkgs.python3 ]; } ''
          set -euo pipefail
          line=$(grep -o -- '--modules-dir "[^"]*" "[^"]*"' ${baseRelease.apps.${system}.default.program})
          ui=$(printf '%s' "$line" | cut -d'"' -f4)
          test -f "$ui/metadata.json"
          mkdir -p $out/bin $out/share/modules
          ${notices.installInto "$out/share/doc/field-wallet-cli"}
          for n in capability_module modules_state; do
            ln -s "${portableHost}/modules/$n" "$out/share/modules/$n"
          done
          install_portable() {
            local package="$1" name="$2" lgx x v
            lgx=$(find "$package" -name '*.lgx' -type f -print -quit)
            test -n "$lgx"
            x=$(mktemp -d)
            tar -xzf "$lgx" -C "$x"
            v="$x/variants/${variant}"
            test -d "$v"
            mkdir -p "$out/share/modules/$name"
            cp "$x/manifest.json" "$out/share/modules/$name/"
            cp -r "$v"/. "$out/share/modules/$name/"
          }
          install_portable ${portableLez} lez_core
          install_portable ${portableField} field_wallet
          ln -s "$ui" $out/share/field_wallet_ui
          cat > $out/bin/field-wallet-cli <<EOF
        #!/bin/sh
        exec ${cliBin system}/bin/field-wallet-cli --modules-dir "$out/share/modules" --ui-module "$out/share/field_wallet_ui" "\$@"
        EOF
          chmod +x $out/bin/field-wallet-cli${extra}
        '';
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
          } // lib.optionalAttrs (cliSystem system && releaseFor system != null) {
            cli = cliFor system;
            cli-devnet = cliDevnetFor system;
            cli-devnet-all-routes = cliDevnetAllRoutesFor system;
          })
        base.packages;

      apps = lib.mapAttrs
        (system: apps:
          apps // lib.optionalAttrs (releaseFor system != null && nixpkgs.legacyPackages ? ${system}) {
            release = {
              type = "app";
              program = "${release system}/bin/field-wallet-testnet";
            };
          } // lib.optionalAttrs (cliSystem system && releaseFor system != null) {
            cli = {
              type = "app";
              program = "${cliFor system}/bin/field-wallet-cli";
            };
          })
        (base.apps or { });
    };
}

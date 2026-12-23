{
  description = "Native Routes probe (Field Wallet provider SDK, disposable acceptance only)";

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

  outputs = inputs@{ logos-module-builder, ... }:
    logos-module-builder.lib.mkLogosModule {
      src = ./.;
      configFile = ./metadata.json;
      flakeInputs = inputs;
      # The provider SDK and the Native Routes flow are header-only;
      # CMakeLists.txt compiles against the committed copies named here.
      preConfigure = ''
        export FIELD_PROVIDER_SDK_INCLUDE=${../../include}
        export NATIVE_ROUTES_EXAMPLE=${../native-routes}
      '';
    };
}

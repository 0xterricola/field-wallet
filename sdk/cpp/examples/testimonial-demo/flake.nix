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
    let notices = import ../../../../scripts/release/release-notices.nix; in
    logos-module-builder.lib.mkLogosModule {
      src = ./.;
      configFile = ./metadata.json;
      flakeInputs = inputs;
      # The provider SDK is header-only; CMakeLists.txt compiles against the
      # committed sdk/cpp/include named here.
      preConfigure = ''
        export FIELD_PROVIDER_SDK_INCLUDE=${../../include}
      '';
      postInstall = notices.installInto "$out/lib/notices";
    };
}

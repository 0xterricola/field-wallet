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
    let notices = import ../../../../../scripts/release/release-notices.nix; in
    logos-module-builder.lib.mkLogosQmlModule {
      src = ./.;
      configFile = ./metadata.json;
      flakeInputs = inputs;
      postInstall = notices.installInto "$out/lib/notices";
    };
}

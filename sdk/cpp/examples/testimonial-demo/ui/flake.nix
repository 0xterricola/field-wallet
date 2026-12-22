{
  description = "Testimonial demo UI - QML view + C++ backend (sandbox reference mini-app)";

  nixConfig = {
    extra-substituters = [ "https://cache.nix.logos.co/public" ];
    extra-trusted-public-keys = [ "public:l4HrXgL4nw246+LBh2SOJyhz64BoGegOYLheT/iIAPU=" ];
  };

  # Builds directly from a checkout (`nix build .#lgx-portable`). The core demo
  # is the committed sibling flake (..); its own inputs resolve inside the
  # source as well. The committed flake.lock carries the reviewed pins of
  # modules/field_wallet_ui, shared by this flake and its testimonial_demo input.
  inputs = {
    logos-module-builder.url = "github:logos-co/logos-module-builder";
    nix-bundle-lgx.url = "github:logos-co/nix-bundle-lgx";
    testimonial_demo.url = "path:..";
  };

  outputs = inputs@{ logos-module-builder, ... }:
    logos-module-builder.lib.mkLogosQmlModule {
      src = ./.;
      configFile = ./metadata.json;
      flakeInputs = inputs;
    };
}

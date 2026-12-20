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
    lez_core.url = "github:logos-blockchain/logos-execution-zone-module?rev=6f12c2528ac9c113fbc40853dcde10f4eb12dbb2";
  };

  outputs = inputs@{ logos-module-builder, ... }:
    logos-module-builder.lib.mkLogosModule {
      src = ./.;
      configFile = ./metadata.json;
      flakeInputs = inputs;

    };
}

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
    lez_core.url = "github:logos-blockchain/logos-execution-zone-module?rev=bffb7082b15a942055e7f0e0f4f847baa3d37396";
  };

  outputs = inputs@{ logos-module-builder, ... }:
    logos-module-builder.lib.mkLogosModule {
      src = ./.;
      configFile = ./metadata.json;
      flakeInputs = inputs;

    };
}

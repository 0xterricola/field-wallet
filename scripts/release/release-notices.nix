# License texts and third-party notices that every Terricola catalog package
# (field_wallet, field_wallet_ui, testimonial, testimonial_ui) and the CLI carry.
#
# THIRD_PARTY_NOTICES.md is the canonical dependency and license inventory (it
# includes the upstream license texts and copyright notices, and the open
# items). LICENSE-MIT and LICENSE-APACHE are Field's own grant; LICENSE-APACHE
# is also the Apache-2.0 text that OpenSSL and the Logos libraries are
# distributed under (THIRD_PARTY_NOTICES.md §6g).
#
# Installed byte for byte, never edited:
#   - lib/notices/ of the four catalog plugin builds, which the bundler
#     carries into variants/<platform>/notices/ of each .lgx;
#   - share/doc/field-wallet-cli/ of the CLI.
# scripts/release/check-notices.sh (used by scripts/basecamp/check-lgx.sh and
# scripts/release/build-packages.sh) refuses a release package without them.
# Paths are relative to this file; flakes import it from the whole checkout
# (git, or path:<repo>?dir=...), never from a bare module directory.
let
  files = {
    "THIRD_PARTY_NOTICES.md" = ../../THIRD_PARTY_NOTICES.md;
    "LICENSE-MIT" = ../../LICENSE-MIT;
    "LICENSE-APACHE" = ../../LICENSE-APACHE;
  };
in
{
  inherit files;
  # Shell lines that install the set into DIR (read-only).
  installInto = dir:
    (builtins.concatStringsSep "\n"
      ([ ''mkdir -p "${dir}"'' ]
        ++ map (name: ''install -m 0444 "${files.${name}}" "${dir}/${name}"'')
          (builtins.attrNames files))) + "\n";
}

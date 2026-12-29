let
  hasExactlyOne = import ../literal-marker.nix;
  marker = "[[package]]\nname = \"filetime\"";
  padding = builtins.concatStringsSep "" (builtins.genList (_: "0123456789\n") 32000);
  input = padding + marker + padding;
in
assert hasExactlyOne marker input;
assert !(hasExactlyOne marker padding);
assert !(hasExactlyOne marker (input + marker));
assert !(hasExactlyOne "" input);
assert hasExactlyOne "[[a+b]]" "[[a+b]]";
assert !(hasExactlyOne "[[a+b]]" "[[ab]]");
true

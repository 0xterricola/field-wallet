# Count an exact literal marker without a regex over large lockfiles.
# The Linux std::regex implementation may exhaust its stack on such input.
needle: content:
  needle != "" &&
  builtins.stringLength content
    - builtins.stringLength (builtins.replaceStrings [ needle ] [ "" ] content)
    == builtins.stringLength needle

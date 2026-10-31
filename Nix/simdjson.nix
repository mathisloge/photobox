# SPDX-FileCopyrightText: 2026 Mathis Logemann <mathis.opensource@tuta.io>
#
# SPDX-License-Identifier: GPL-3.0-or-later

# The settings layer needs simdjson 5, and nixpkgs still ships 4.x. The 4.x
# derivation builds 5.1.0 unchanged.
{ simdjson, fetchFromGitHub }:
simdjson.overrideAttrs (finalAttrs: _: {
  version = "5.1.0";
  src = fetchFromGitHub {
    owner = "simdjson";
    repo = "simdjson";
    tag = "v${finalAttrs.version}";
    hash = "sha256-+G4RpvCQXxzh204zABKcCqcAt7K+YjVA97e54gbMTZM=";
  };
})

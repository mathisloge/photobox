# SPDX-FileCopyrightText: 2026 Mathis Logemann <mathis.opensource@tuta.io>
#
# SPDX-License-Identifier: GPL-3.0-or-later
final: prev: {
  stdexec = final.callPackage ./stdexec.nix { };
  libgphoto2-vcamera = final.callPackage ./libgphoto2-vcamera.nix { };
  # A separate name, so nixpkgs packages that use simdjson 4 are not rebuilt.
  simdjson_5 = final.callPackage ./simdjson.nix { };
}

# SPDX-FileCopyrightText: 2026 Mathis Logemann <mathis.opensource@tuta.io>
#
# SPDX-License-Identifier: GPL-3.0-or-later
{
  description = "Photobox";

  inputs.nixpkgs.url = "github:NixOS/nixpkgs/nixos-unstable";

  outputs =
    { self, nixpkgs }:
    let
      forAllSystems =
        f:
        nixpkgs.lib.genAttrs [ "x86_64-linux" "aarch64-linux" ] (
          system:
          f (
            import nixpkgs {
              inherit system;
              overlays = [ self.overlays.default ];
            }
          )
        );
    in
    {
      overlays.default = import ./Nix/overlay.nix;

      packages = forAllSystems (pkgs: {
        default = pkgs.callPackage ./Nix/photobox.nix { };
        inherit (pkgs) stdexec libgphoto2-vcamera;
      });

      apps = forAllSystems (pkgs: {
        default = {
          type = "app";
          meta.description = "Run PhotoboxApp";
          program = pkgs.lib.getExe self.packages.${pkgs.stdenv.hostPlatform.system}.default;
        };
      });

      devShells = forAllSystems (pkgs: {
        default = pkgs.callPackage ./Nix/devshell.nix {
          photobox = self.packages.${pkgs.stdenv.hostPlatform.system}.default;
        };
      });

      checks = forAllSystems (
        pkgs:
        let
          system = pkgs.stdenv.hostPlatform.system;
        in
        {
          # The check builds and tests only the rewrite. The old tree goes at parity, and building it here doubled the
          # time of every check. The package itself still ships the old app until then.
          photobox = self.packages.${system}.default.overrideAttrs (old: {
            cmakeFlags = old.cmakeFlags ++ [ (pkgs.lib.cmakeBool "PHOTOBOX_BUILD_LEGACY" false) ];
            # Only the old tree has install rules, and a check has nothing to ship anyway.
            installPhase = "mkdir -p $out";
          });
          devShell = self.devShells.${system}.default;
        }
      );
    };
}

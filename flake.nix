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
          meta.description = "Run Photobox";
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
          # The new app has no install rules yet.
          photobox = self.packages.${system}.default.overrideAttrs {
            installPhase = "mkdir -p $out";
          };
          devShell = self.devShells.${system}.default;
        }
      );
    };
}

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
        # Goes through the package's own configure, so there is one way to run Doxygen.
        apiDocs = (pkgs.callPackage ./Nix/photobox.nix { }).overrideAttrs (old: {
          pname = "photobox-api-docs";
          doCheck = false;
          doInstallCheck = false;
          nativeBuildInputs = old.nativeBuildInputs ++ [
            pkgs.doxygen
            pkgs.graphviz
          ];
          ninjaFlags = [ "photobox_docs" ];
          dontWrapQtApps = true;
          installPhase = "cp -r docs/html $out";
        });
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
          photobox = self.packages.${system}.default;
          apiDocs = self.packages.${system}.apiDocs;
          devShell = self.devShells.${system}.default;
        }
      );
    };
}

# SPDX-FileCopyrightText: 2026 Mathis Logemann <mathis.opensource@tuta.io>
#
# SPDX-License-Identifier: GPL-3.0-or-later
{
  lib,
  mkShell,
  qt6,
  llvmPackages_22,
  gdb,
  ccache,
  doxygen,
  graphviz,
  pre-commit,
  reuse,
  python3,
  nodejs_24,
  cups,
  photobox,
  libgphoto2-vcamera,
}:
let
  # Lets binaries built in build/ find Qt plugins and QML modules without
  # wrapQtAppsHook.
  qtModules = [
    qt6.qtbase
    qt6.qtdeclarative
    qt6.qtmultimedia
    qt6.qtsvg
    qt6.qtwayland
  ];
in
mkShell {
  inputsFrom = [ photobox ];

  # Fortify hardening makes the compiler wrapper add -O2, which would turn the
  # Debug preset into an optimized build.
  hardeningDisable = [
    "fortify"
    "fortify3"
  ];

  packages = [
    # LLVM 22 matches the repo's previous clang-format pin.
    llvmPackages_22.clang-tools
    gdb
    ccache
    doxygen
    graphviz
    pre-commit
    reuse
    python3
    # A Linux npx for the arc42-companion CLI. Without it, WSL interop finds the
    # Windows npx on PATH.
    nodejs_24
    # ippeveprinter, for the printer tests. It is the same build as in the
    # package's checks, so the tests also work without an Avahi daemon.
    (cups.override { avahi = null; })
  ];

  QT_PLUGIN_PATH = lib.makeSearchPath qt6.qtbase.qtPluginPrefix qtModules;
  QML_IMPORT_PATH = lib.makeSearchPath qt6.qtbase.qtQmlPrefix qtModules;

  # Picked up by the developer preset to run the gphoto2 tests against
  # libgphoto2's virtual camera.
  PHOTOBOX_VCAMERA_PREFIX = libgphoto2-vcamera;

  # pip treats packages on PYTHONPATH as installed, so pre-commit's hook
  # environments would miss dependencies. The tools above are wrapped and
  # don't need it. Add Python libraries as python3.withPackages, not as bare
  # python3Packages.
  shellHook = ''
    unset PYTHONPATH
  '';
}

# SPDX-FileCopyrightText: 2026 Mathis Logemann <mathis.opensource@tuta.io>
#
# SPDX-License-Identifier: GPL-3.0-or-later
{
  lib,
  stdenv,
  cmake,
  ninja,
  pkg-config,
  qt6,
  boost,
  fmt_12,
  nlohmann_json,
  simdjson_5,
  icu,
  cpptrace,
  stdexec,
  quill-log,
  lunasvg,
  plutovg,
  freetype,
  libgphoto2,
  libjpeg_turbo,
  cups,
  gnutls,
  openssl,
  libusb1,
  qrcodegen,
  catch2_3,
  libgphoto2-vcamera,
}:
let
  # ippeveprinter sets up DNS-SD even with "-r off" and gives up without an
  # Avahi daemon, which the build sandbox does not have.
  cupsWithoutDnsSd = cups.override { avahi = null; };
  qtModules = [
    qt6.qtbase
    qt6.qtdeclarative
    qt6.qtmultimedia
    qt6.qtsvg
  ];
in
stdenv.mkDerivation (finalAttrs: {
  pname = "photobox";
  version = "0.0.1";

  # Only what the build reads, so docs and CI edits don't trigger rebuilds.
  src = lib.fileset.toSource {
    root = ../.;
    fileset = lib.fileset.unions [
      ../CMakeLists.txt
      ../CMake
      ../Libs
      ../Apps
      ../Documentation/Doxyfile.in
      ../Photobox
    ];
  };

  nativeBuildInputs = [
    cmake
    ninja
    pkg-config
    qt6.qttools
    qt6.wrapQtAppsHook
  ];

  buildInputs = [
    qt6.qtbase
    qt6.qtdeclarative
    qt6.qtmultimedia
    qt6.qtsvg
    qt6.qtwayland
    boost
    fmt_12
    nlohmann_json
    simdjson_5
    icu
    cpptrace
    stdexec
    quill-log
    lunasvg
    plutovg
    freetype
    libgphoto2
    libjpeg_turbo
    libusb1
    cups
    # cups.pc names gnutls, so pkg-config needs it to answer for cups.
    gnutls
    openssl
    qrcodegen
  ];

  checkInputs = [ catch2_3 ];
  # The printer tests print to ippeveprinter, CUPS's own IPP printer simulator.
  nativeCheckInputs = [ cupsWithoutDnsSd ];

  # The package build sets its own flags instead of using CMakePresets.json.
  cmakeFlags = [
    # The cmake setup hook passes variables every package gets, such as the C
    # compiler of this C++ only project.
    "--no-warn-unused-cli"
    (lib.cmakeBool "BUILD_TESTING" finalAttrs.doCheck)
  ]
  # libgphoto2's virtual camera lets the gphoto2 layer be tested without hardware.
  # Qt's tools bring the usual CUPS along, whose ippeveprinter gives up in the build sandbox.
  ++ lib.optional finalAttrs.doCheck (
    lib.cmakeFeature "PHOTOBOX_IPPEVEPRINTER" "${lib.getBin cupsWithoutDnsSd}/bin/ippeveprinter"
  )
  ++ lib.optional finalAttrs.doCheck (lib.cmakeFeature "PHOTOBOX_VCAMERA_PREFIX" "${libgphoto2-vcamera}");

  # Tests run the built binaries, so they need a native build.
  doCheck = stdenv.buildPlatform.canExecute stdenv.hostPlatform;

  # Tests run the binaries before wrapQtAppsHook wraps them, so they need to be
  # told where Qt's plugins and QML modules live.
  preCheck = ''
    export QT_PLUGIN_PATH=${lib.makeSearchPath qt6.qtbase.qtPluginPrefix qtModules}
    export QML_IMPORT_PATH=${lib.makeSearchPath qt6.qtbase.qtQmlPrefix qtModules}
    export QT_QPA_PLATFORM=offscreen
    export HOME=$TMPDIR
    export CTEST_OUTPUT_ON_FAILURE=1
  '';

  meta = {
    description = "Photobox application";
    homepage = "https://github.com/mathisloge/photobox";
    license = lib.licenses.gpl3Plus;
    platforms = lib.platforms.linux;
    mainProgram = "PhotoboxApp";
  };
})

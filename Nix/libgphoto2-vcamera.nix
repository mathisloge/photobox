# SPDX-FileCopyrightText: 2026 Mathis Logemann <mathis.opensource@tuta.io>
#
# SPDX-License-Identifier: GPL-3.0-or-later
#
# libgphoto2 with its virtual PTP camera, for tests only. Everything but the
# virtual port driver and the ptp2 camera driver is removed, so tests that use
# it can never pick up a real camera. The app keeps using plain libgphoto2.
{ libgphoto2 }:
libgphoto2.overrideAttrs (old: {
  pname = "libgphoto2-vcamera";
  configureFlags = (old.configureFlags or [ ]) ++ [ "--enable-vusb" ];
  # The install check expects the full set of drivers, which this build removes.
  doInstallCheck = false;
  postInstall = ''
    find $out/lib/libgphoto2_port -name '*.so' ! -name 'vusb.so' -delete
    find $out/lib/libgphoto2_port -name '*.la' ! -name 'vusb.la' -delete
    find $out/lib/libgphoto2 -name '*.so' ! -name 'ptp2.so' -delete
    find $out/lib/libgphoto2 -name '*.la' ! -name 'ptp2.la' -delete
  '';
})

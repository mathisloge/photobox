// SPDX-FileCopyrightText: 2026 Mathis Logemann <mathis.opensource@tuta.io>
//
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once
#include <memory>
#include <gphoto2/gphoto2-abilities-list.h>
#include <gphoto2/gphoto2-camera.h>
#include <gphoto2/gphoto2-context.h>
#include <gphoto2/gphoto2-file.h>
#include <gphoto2/gphoto2-list.h>
#include <gphoto2/gphoto2-port-info-list.h>
#include <gphoto2/gphoto2-widget.h>

namespace Pbox::GPhoto2::Detail
{
// Every libgphoto2 object is owned by exactly one of these, so no error path
// can leak it.
template <auto Free>
struct Deleter
{
    template <class T>
    void operator()(T *object) const noexcept
    {
        Free(object);
    }
};

using ContextPtr = std::unique_ptr<GPContext, Deleter<gp_context_unref>>;
using CameraListPtr = std::unique_ptr<CameraList, Deleter<gp_list_free>>;
using AbilitiesListPtr = std::unique_ptr<CameraAbilitiesList, Deleter<gp_abilities_list_free>>;
using PortInfoListPtr = std::unique_ptr<GPPortInfoList, Deleter<gp_port_info_list_free>>;
using FilePtr = std::unique_ptr<CameraFile, Deleter<gp_file_free>>;
using WidgetPtr = std::unique_ptr<CameraWidget, Deleter<gp_widget_free>>;

/// Closes the connection before freeing the camera, so the camera is left in a clean state.
struct CameraDeleter
{
    GPContext *context;
    void operator()(Camera *camera) const noexcept
    {
        gp_camera_exit(camera, context);
        gp_camera_free(camera);
    }
};
using CameraPtr = std::unique_ptr<Camera, CameraDeleter>;
} // namespace Pbox::GPhoto2::Detail

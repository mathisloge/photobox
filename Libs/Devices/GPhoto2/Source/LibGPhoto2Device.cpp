// SPDX-FileCopyrightText: 2026 Mathis Logemann <mathis.opensource@tuta.io>
//
// SPDX-License-Identifier: GPL-3.0-or-later

#include <cstddef>
#include <format>
#include <string>
#include <utility>
#include <Pbox/Logging/Logger.hpp>
#include "Handles.hpp"
#include "Pbox/Devices/GPhoto2/Device.hpp"
#include "Widget.hpp"
#include <gphoto2/gphoto2-result.h>

DEFINE_LOGGER(gphoto2);

namespace Pbox::GPhoto2
{
Error::Error(std::string_view what, int code)
    : std::runtime_error{std::format("{}: {}", what, gp_result_as_string(code))}
    , code_{code}
{}

int Error::code() const noexcept
{
    return code_;
}

bool Error::busy() const noexcept
{
    return code_ == kBusy;
}

bool Error::deviceLost() const noexcept
{
    switch (code_)
    {
    case GP_ERROR_UNKNOWN_PORT:
    case GP_ERROR_IO:
    case GP_ERROR_TIMEOUT:
    case GP_ERROR_IO_INIT:
    case GP_ERROR_IO_READ:
    case GP_ERROR_IO_WRITE:
    case GP_ERROR_IO_UPDATE:
    case GP_ERROR_IO_USB_CLEAR_HALT:
    case GP_ERROR_IO_USB_FIND:
    case GP_ERROR_IO_USB_CLAIM:
    case GP_ERROR_IO_LOCK:
    case GP_ERROR_MODEL_NOT_FOUND:
        return true;
    default:
        return false;
    }
}

static_assert(Error::kBusy == GP_ERROR_CAMERA_BUSY);
static_assert(Error::kNotConnected == GP_ERROR_MODEL_NOT_FOUND);

namespace
{
void check(int result, std::string_view what)
{
    if (result < GP_OK)
    {
        throw Error{what, result};
    }
}

template <class Handle, class Create>
Handle create(Create create_fn, std::string_view what)
{
    typename Handle::pointer raw{nullptr};
    check(create_fn(&raw), what);
    return Handle{raw};
}

Detail::ContextPtr makeContext()
{
    Detail::ContextPtr context{gp_context_new()};
    if (context == nullptr)
    {
        throw Error{"Could not create a gphoto2 context", GP_ERROR_NO_MEMORY};
    }
    // gphoto2 reports its own problems through these callbacks. They land in
    // the log next to everything else.
    gp_context_set_error_func(
        context.get(), [](GPContext *, const char *text, void *) { LOG_ERROR(logger_gphoto2(), "{}", text); }, nullptr);
    gp_context_set_status_func(
        context.get(), [](GPContext *, const char *text, void *) { LOG_DEBUG(logger_gphoto2(), "{}", text); }, nullptr);
    return context;
}

EncodedImage copyOut(CameraFile *file)
{
    const char *data{nullptr};
    unsigned long size{0};
    check(gp_file_get_data_and_size(file, &data, &size), "Could not read the camera file");
    const auto *begin = reinterpret_cast<const std::byte *>(data);
    return EncodedImage{std::vector<std::byte>(begin, begin + size)};
}

class LibGPhoto2Device final : public Device
{
  public:
    LibGPhoto2Device(Detail::ContextPtr context, Detail::CameraPtr camera, std::string model)
        : context_{std::move(context)}
        , camera_{std::move(camera)}
        , model_{std::move(model)}
    {}

    ~LibGPhoto2Device() override
    {
        // The camera must be closed while its context still exists.
        camera_.reset();
    }

    std::string model() const override
    {
        return model_;
    }

    EncodedImage capturePreview() override
    {
        auto file = create<Detail::FilePtr>(gp_file_new, "Could not allocate a camera file");
        check(gp_camera_capture_preview(camera_.get(), file.get(), context_.get()), "Could not capture a preview");
        return copyOut(file.get());
    }

    CameraPhoto capturePhoto() override
    {
        CameraFilePath path{};
        check(gp_camera_capture(camera_.get(), GP_CAPTURE_IMAGE, &path, context_.get()), "Could not take a photo");
        auto file = create<Detail::FilePtr>(gp_file_new, "Could not allocate a camera file");
        check(
            gp_camera_file_get(camera_.get(), path.folder, path.name, GP_FILE_TYPE_NORMAL, file.get(), context_.get()),
            "Could not download the photo");
        auto photo = copyOut(file.get());
        // The photo is safe in memory by now, so a failed clean-up only gets logged.
        if (const int result = gp_camera_file_delete(camera_.get(), path.folder, path.name, context_.get());
            result < GP_OK)
        {
            LOG_WARNING(logger_gphoto2(),
                        "Could not remove {}{} from the camera: {}",
                        path.folder,
                        path.name,
                        gp_result_as_string(result));
        }
        return CameraPhoto{.jpeg = std::move(photo)};
    }

    std::optional<Widget> readWidget(std::string_view name) override
    {
        const std::string owned{name};
        CameraWidget *raw{nullptr};
        const int result = gp_camera_get_single_config(camera_.get(), owned.c_str(), &raw, context_.get());
        // libgphoto2 can hand out a widget even when it reports an error, so it
        // is owned before the result is looked at.
        const Detail::WidgetPtr widget{raw};
        if (result == GP_ERROR_BAD_PARAMETERS or result == GP_ERROR_NOT_SUPPORTED)
        {
            return std::nullopt;
        }
        check(result, "Could not read a camera setting");
        return Detail::toWidget(widget.get());
    }

    void writeWidget(std::string_view name, std::string_view value) override
    {
        const std::string owned{name};
        CameraWidget *raw{nullptr};
        const int result = gp_camera_get_single_config(camera_.get(), owned.c_str(), &raw, context_.get());
        const Detail::WidgetPtr widget{raw};
        check(result, "Could not read a camera setting");
        Detail::assignValue(widget.get(), value);
        check(gp_camera_set_single_config(camera_.get(), owned.c_str(), widget.get(), context_.get()),
              "Could not change a camera setting");
    }

  private:
    Detail::ContextPtr context_;
    Detail::CameraPtr camera_;
    std::string model_;
};

class LibGPhoto2Factory final : public DeviceFactory
{
  public:
    std::unique_ptr<Device> connect() override
    {
        auto context = makeContext();
        auto list = create<Detail::CameraListPtr>(gp_list_new, "Could not allocate a camera list");
        const int detected = gp_camera_autodetect(list.get(), context.get());
        // A broken driver setup must not look like an empty USB port, or the
        // reconnect loop would wait forever without saying why.
        check(detected, "Could not look for cameras");
        if (detected == 0)
        {
            return nullptr;
        }
        const char *model{nullptr};
        const char *port{nullptr};
        check(gp_list_get_name(list.get(), 0, &model), "Could not read the camera model");
        check(gp_list_get_value(list.get(), 0, &port), "Could not read the camera port");
        LOG_INFO(logger_gphoto2(), "Found {} on {}", model, port);

        auto abilities_list = create<Detail::AbilitiesListPtr>(gp_abilities_list_new, "Could not allocate abilities");
        check(gp_abilities_list_load(abilities_list.get(), context.get()), "Could not load camera drivers");
        const int model_index = gp_abilities_list_lookup_model(abilities_list.get(), model);
        check(model_index, "Unknown camera model");
        CameraAbilities abilities{};
        check(gp_abilities_list_get_abilities(abilities_list.get(), model_index, &abilities),
              "Could not read camera abilities");

        auto ports = create<Detail::PortInfoListPtr>(gp_port_info_list_new, "Could not allocate the port list");
        check(gp_port_info_list_load(ports.get()), "Could not load the port list");
        const int port_index = gp_port_info_list_lookup_path(ports.get(), port);
        check(port_index, "Unknown camera port");
        GPPortInfo port_info{};
        check(gp_port_info_list_get_info(ports.get(), port_index, &port_info), "Could not read the port info");

        Camera *raw{nullptr};
        check(gp_camera_new(&raw), "Could not allocate the camera");
        Detail::CameraPtr camera{raw, Detail::CameraDeleter{context.get()}};
        check(gp_camera_set_abilities(camera.get(), abilities), "Could not set camera abilities");
        check(gp_camera_set_port_info(camera.get(), port_info), "Could not set the camera port");
        check(gp_camera_init(camera.get(), context.get()), "Could not open the camera");
        return std::make_unique<LibGPhoto2Device>(std::move(context), std::move(camera), std::string{model});
    }
};
} // namespace

std::unique_ptr<DeviceFactory> makeLibGPhoto2Factory()
{
    return std::make_unique<LibGPhoto2Factory>();
}
} // namespace Pbox::GPhoto2

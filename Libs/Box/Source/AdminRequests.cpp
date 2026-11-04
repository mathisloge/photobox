// SPDX-FileCopyrightText: 2026 Mathis Logemann <mathis.opensource@tuta.io>
//
// SPDX-License-Identifier: GPL-3.0-or-later

#include "Pbox/Box/AdminRequests.hpp"
#include <algorithm>
#include <cstdint>
#include <system_error>
#include <utility>
#include <Pbox/Collage/CollageTemplate.hpp>
#include <Pbox/Collage/Render.hpp>
#include <Pbox/Imaging/Jpeg.hpp>
#include <Pbox/Imaging/TestPattern.hpp>
#include <Pbox/Logging/Logger.hpp>
#include "Pbox/Box/FileImport.hpp"

DEFINE_LOGGER(box);

namespace Pbox
{
namespace
{
constexpr int kPreviewLongestSide{800};

// What belongs to the event travels with its folder, and what belongs to the box stays with the box.
std::pair<std::filesystem::path, std::filesystem::path> importTarget(ImportPlace place,
                                                                     const std::filesystem::path &event_folder,
                                                                     const std::filesystem::path &data_folder)
{
    switch (place)
    {
    case ImportPlace::Templates:
        return {"templates", event_folder};
    case ImportPlace::Certificates:
        return {"certificates", data_folder};
    case ImportPlace::Fonts:
        return {"fonts", event_folder};
    }
    return {"templates", event_folder};
}

std::expected<EncodedImage, std::string> previewOf(const CollageSettings &collage,
                                                   const std::filesystem::path &event_folder)
{
    auto loaded = CollageTemplate::load(event_folder / collage.template_file);
    if (not loaded.has_value())
    {
        return std::unexpected(std::move(loaded.error()));
    }
    auto slots = loaded->slots(collage.slots);
    if (not slots.has_value())
    {
        return std::unexpected(std::move(slots.error()));
    }
    try
    {
        const auto print_size = loaded->printSize();
        const auto size = previewSize(print_size, kPreviewLongestSide);
        const double scale = static_cast<double>(size.width) / print_size.width;
        std::vector<SlotPhoto> photos;
        for (std::uint32_t i = 0; i < slots->size(); ++i)
        {
            const auto &slot = (*slots)[i];
            // At the size it shows at, so a preview takes no longer than it has to.
            const Size pattern{std::max(1, static_cast<int>(slot.size.width * scale)),
                               std::max(1, static_cast<int>(slot.size.height * scale))};
            photos.push_back({.slot_id = slot.id, .jpeg = encodeJpeg(makeTestPattern(pattern, i + 1).view())});
        }
        return renderCollagePreview(*loaded, photos, size);
    }
    catch (const std::exception &error)
    {
        return std::unexpected(std::string{error.what()});
    }
}
} // namespace

AdminRequests::AdminRequests(AdminRequestsOptions options, EventFonts &fonts)
    : options_{std::move(options)}
    , fonts_{fonts}
{}

QueuesSender AdminRequests::printerQueues()
{
    return scope_.nest(stdexec::schedule(options_.settings_thread) |
                       stdexec::then([this] { return options_.list_printers(listing_stop_.get_token()); }));
}

PaperSender AdminRequests::paperSizes(std::string destination)
{
    return scope_.nest(stdexec::schedule(options_.settings_thread) |
                       stdexec::then([this, destination = std::move(destination)] {
                           return options_.list_paper(destination, listing_stop_.get_token());
                       }));
}

ImportSender AdminRequests::importFile(std::filesystem::path source, ImportPlace place)
{
    return scope_.nest(
        stdexec::schedule(options_.settings_thread) |
        stdexec::then([this, source = std::move(source), place]() -> std::expected<std::filesystem::path, std::string> {
            const auto [folder_name, base] = importTarget(place, options_.event_folder(), options_.data_folder);
            auto imported = Pbox::importFile(source, base / folder_name);
            if (not imported)
            {
                LOG_WARNING(logger_box(), "A picked file could not be copied: {}", imported.error());
                return std::unexpected(std::move(imported.error()));
            }
            LOG_INFO(logger_box(), "Copied {} to {}", source.string(), (folder_name / *imported).string());
            if (place == ImportPlace::Fonts)
            {
                // Refused here, so the admin never reports a font that would draw nothing.
                const auto copy = base / folder_name / *imported;
                if (const auto family = fonts_.add(copy); not family)
                {
                    LOG_WARNING(logger_box(), "A picked font was refused: {}", family.error());
                    std::error_code error;
                    std::filesystem::remove(copy, error);
                    return std::unexpected(family.error());
                }
            }
            return folder_name / *imported;
        }));
}

SlotsSender AdminRequests::templateSlots(std::filesystem::path relative)
{
    return scope_.nest(
        stdexec::schedule(options_.settings_thread) |
        stdexec::then([this, relative = std::move(relative)]() -> std::expected<std::vector<std::string>, std::string> {
            const auto loaded = CollageTemplate::load(options_.event_folder() / relative);
            if (not loaded.has_value())
            {
                return std::unexpected(loaded.error());
            }
            return loaded->slotIds();
        }));
}

PreviewSender AdminRequests::previewCollage(CollageSettings collage)
{
    return scope_.nest(
        stdexec::schedule(options_.settings_thread) |
        stdexec::then([this, collage = std::move(collage)] { return previewOf(collage, options_.event_folder()); }));
}

ShutdownSender AdminRequests::shutdown()
{
    listing_stop_.request_stop();
    scope_.request_stop();
    return scope_.on_empty();
}
} // namespace Pbox

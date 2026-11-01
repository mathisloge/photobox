// SPDX-FileCopyrightText: 2026 Mathis Logemann <mathis.opensource@tuta.io>
//
// SPDX-License-Identifier: GPL-3.0-or-later

#include "Pbox/Devices/Cups/Queues.hpp"
#include <array>
#include <cmath>
#include <format>
#include <Pbox/Logging/Logger.hpp>
#include "Connect.hpp"
#include "PaperSize.hpp"

DEFINE_LOGGER(cups_queues);

namespace Pbox
{
namespace Cups
{
PaperSize paperSizeFrom(const cups_size_t &size, bool borderless)
{
    // CUPS counts in hundredths of a millimetre.
    const auto millimetres = [](int hundredths) { return static_cast<int>(std::lround(hundredths / 100.0)); };
    auto label = std::format("{} × {} mm", millimetres(size.width), millimetres(size.length));
    if (borderless)
    {
        label += ", randlos";
    }
    return {.media = size.media, .label = std::move(label), .borderless = borderless, .options = {}};
}
} // namespace Cups

namespace
{
int collectQueue(void *data, unsigned /*flags*/, cups_dest_t *dest)
{
    auto &queues = *static_cast<std::vector<PrinterQueue> *>(data);
    const char *info = cupsGetOption("printer-info", dest->num_options, dest->options);
    queues.push_back(
        {.name = dest->name, .description = info != nullptr ? info : dest->name, .is_default = dest->is_default != 0});
    return 1;
}
} // namespace

std::vector<PrinterQueue> listCupsQueues(std::chrono::milliseconds timeout)
{
    std::vector<PrinterQueue> queues;
    // Only queues set up in CUPS, not the printers it merely found on the network.
    const int done = cupsEnumDests(CUPS_DEST_FLAGS_NONE,
                                   static_cast<int>(timeout.count()),
                                   nullptr,
                                   0,
                                   CUPS_PRINTER_DISCOVERED,
                                   &collectQueue,
                                   &queues);
    if (done == 0)
    {
        LOG_INFO(logger_cups_queues(), "CUPS listed no printers: {}", Cups::lastCupsError());
    }
    std::ranges::stable_partition(queues, &PrinterQueue::is_default);
    return queues;
}

std::expected<std::vector<PaperSize>, std::string> listPaperSizes(const std::string &destination,
                                                                  std::chrono::milliseconds timeout)
{
    auto opened = Cups::Connection::open(destination, timeout);
    if (not opened)
    {
        return std::unexpected(std::move(opened.error()));
    }
    const auto &connection = *opened;
    const Cups::DestInfo info{cupsCopyDestInfo(connection.http(), connection.dest())};
    if (not info)
    {
        return std::unexpected(Cups::reasonFor(destination, "did not say what it can print"));
    }
    std::vector<PaperSize> sizes;
    // Without the flag the sizes with margins, with it the borderless ones the printer offers too.
    for (const unsigned flags : {unsigned{CUPS_MEDIA_FLAGS_DEFAULT}, unsigned{CUPS_MEDIA_FLAGS_BORDERLESS}})
    {
        const bool borderless = flags == CUPS_MEDIA_FLAGS_BORDERLESS;
        const int count = cupsGetDestMediaCount(connection.http(), connection.dest(), info.get(), flags);
        for (int i = 0; i < count; ++i)
        {
            cups_size_t size{};
            if (cupsGetDestMediaByIndex(connection.http(), connection.dest(), info.get(), i, flags, &size) == 0)
            {
                continue;
            }
            // A size with margins after all is the one already listed without the flag.
            const bool no_margins = size.left == 0 and size.right == 0 and size.top == 0 and size.bottom == 0;
            if (borderless and not no_margins)
            {
                continue;
            }
            auto paper = Cups::paperSizeFrom(size, borderless);
            cups_option_t *added = nullptr;
            const int count_added =
                cupsAddDestMediaOptions(connection.http(), connection.dest(), info.get(), flags, &size, 0, &added);
            for (int option = 0; option < count_added; ++option)
            {
                paper.options.emplace(added[option].name, added[option].value);
            }
            cupsFreeOptions(count_added, added);
            sizes.push_back(std::move(paper));
        }
    }
    return sizes;
}
} // namespace Pbox

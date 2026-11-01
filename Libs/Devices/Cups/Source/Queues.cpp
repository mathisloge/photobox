// SPDX-FileCopyrightText: 2026 Mathis Logemann <mathis.opensource@tuta.io>
//
// SPDX-License-Identifier: GPL-3.0-or-later

#include "Pbox/Devices/Cups/Queues.hpp"
#include <array>
#include <cmath>
#include <format>
#include <set>
#include <stop_token>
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
// libcups calls this from C, so nothing may throw through it. A list that cannot grow ends the listing.
int collectQueue(void *data, unsigned /*flags*/, cups_dest_t *dest) noexcept
{
    try
    {
        auto &queues = *static_cast<std::vector<PrinterQueue> *>(data);
        const char *info = cupsGetOption("printer-info", dest->num_options, dest->options);
        queues.push_back({.name = dest->name,
                          .description = info != nullptr ? info : dest->name,
                          .is_default = dest->is_default != 0});
        return 1;
    }
    catch (...)
    {
        return 0;
    }
}
} // namespace

std::vector<PrinterQueue> listCupsQueues(std::chrono::milliseconds timeout, std::stop_token stop)
{
    std::vector<PrinterQueue> queues;
    int cancel{0};
    const std::stop_callback on_stop{stop, Cups::CancelOnStop{&cancel}};
    // Only queues set up in CUPS, not the printers it merely found on the network.
    const int done = cupsEnumDests(CUPS_DEST_FLAGS_NONE,
                                   static_cast<int>(timeout.count()),
                                   &cancel,
                                   0,
                                   CUPS_PRINTER_DISCOVERED,
                                   &collectQueue,
                                   &queues);
    // Half a list would look like all the printers CUPS has.
    if (stop.stop_requested())
    {
        return {};
    }
    if (done == 0)
    {
        LOG_INFO(logger_cups_queues(), "CUPS listed no printers: {}", Cups::lastCupsError());
    }
    std::ranges::stable_partition(queues, &PrinterQueue::is_default);
    return queues;
}

std::expected<std::vector<PaperSize>, std::string> listPaperSizes(const std::string &destination,
                                                                  std::chrono::milliseconds timeout,
                                                                  std::stop_token stop)
{
    auto opened = Cups::Connection::open(destination, timeout, std::move(stop));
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
    std::set<std::string> seen;
    // One pass gives every size, the borderless ones too. They are told apart by their margins.
    const int count = cupsGetDestMediaCount(connection.http(), connection.dest(), info.get(), CUPS_MEDIA_FLAGS_DEFAULT);
    for (int i = 0; i < count and not connection.stopped(); ++i)
    {
        cups_size_t size{};
        if (cupsGetDestMediaByIndex(
                connection.http(), connection.dest(), info.get(), i, CUPS_MEDIA_FLAGS_DEFAULT, &size) == 0)
        {
            continue;
        }
        // A printer may list one media twice. The admin picks by media, so only the first counts.
        if (not seen.insert(size.media).second)
        {
            continue;
        }
        const bool borderless = size.left == 0 and size.right == 0 and size.top == 0 and size.bottom == 0;
        auto paper = Cups::paperSizeFrom(size, borderless);
        // libcups writes media-col for the size, with the margins that make it borderless or not.
        Cups::Options options;
        *options.countSlot() = cupsAddDestMediaOptions(
            connection.http(), connection.dest(), info.get(), CUPS_MEDIA_FLAGS_DEFAULT, &size, 0, options.listSlot());
        for (int option = 0; option < options.count(); ++option)
        {
            paper.options.emplace(options.get()[option].name, options.get()[option].value);
        }
        sizes.push_back(std::move(paper));
    }
    // Half a list would look like all the printer has.
    if (connection.stopped())
    {
        return std::unexpected(std::string{"The listing was stopped"});
    }
    return sizes;
}
} // namespace Pbox

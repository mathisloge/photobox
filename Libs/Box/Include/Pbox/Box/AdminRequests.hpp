// SPDX-FileCopyrightText: 2026 Mathis Logemann <mathis.opensource@tuta.io>
//
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once
#include <cstdint>
#include <exception>
#include <expected>
#include <filesystem>
#include <functional>
#include <stop_token>
#include <string>
#include <vector>
#include <Pbox/Core/DeviceSenders.hpp>
#include <Pbox/Core/Printer.hpp>
#include <Pbox/Core/Scheduler.hpp>
#include <Pbox/Imaging/Image.hpp>
#include <Pbox/Settings/Settings.hpp>
#include <exec/any_sender_of.hpp>
#include <exec/async_scope.hpp>
#include "EventFonts.hpp"

namespace Pbox
{
/// Completes with the answer to a request. It completes stopped when the box shuts down first.
template <class Value>
using RequestSender =
    exec::any_sender<exec::any_receiver<stdexec::completion_signatures<stdexec::set_value_t(Value),
                                                                       stdexec::set_error_t(std::exception_ptr),
                                                                       stdexec::set_stopped_t()>,
                                        StopQuery>>;

/// Completes with the printers the admin can choose from.
using QueuesSender = RequestSender<std::vector<PrinterQueue>>;
/// Completes with a printer's paper sizes, or with why it could not be asked.
using PaperSender = RequestSender<std::expected<std::vector<PaperSize>, std::string>>;
/// Completes with the copy's path relative to the event folder or the data folder, or with why it failed.
using ImportSender = RequestSender<std::expected<std::filesystem::path, std::string>>;
/// Completes with the ids of a template's photo slots in document order, or with why it cannot be read.
using SlotsSender = RequestSender<std::expected<std::vector<std::string>, std::string>>;
/// Completes with a collage filled with test patterns, or with why it cannot be made.
using PreviewSender = RequestSender<std::expected<EncodedImage, std::string>>;

/// Where a file the admin picked is copied to, so the settings that name it stay self-contained.
enum class ImportPlace : std::uint8_t
{
    /// Collage templates, into the event's "templates" folder.
    Templates,
    /// Certificates for storage targets, into the data folder's "certificates" folder, because they belong to the box.
    Certificates,
    /// Fonts for the event's look, into the event's "fonts" folder.
    Fonts,
};

/// What the requests work with.
struct AdminRequestsOptions
{
    /// Every request runs here, where the settings files and the fonts are touched too.
    ExecutorScheduler settings_thread;
    std::filesystem::path data_folder;
    /// Called on the settings thread each time, because the event may change between a request and its turn.
    std::function<std::filesystem::path()> event_folder;
    /// May wait on a slow answer, so it ends early when its token is stopped.
    std::function<std::vector<PrinterQueue>(std::stop_token)> list_printers;
    /// May wait on a slow answer, so it ends early when its token is stopped.
    std::function<std::expected<std::vector<PaperSize>, std::string>(const std::string &destination, std::stop_token)>
        list_paper;
};

/**
 * What the admin's pages ask of the box.
 *
 * Each request blocks while it runs, so it runs on the settings thread. Its
 * sender completes there. Everything here may be called from any thread.
 */
class AdminRequests
{
  public:
    /**
     * @param options What the requests work with.
     * @param fonts Learns the fonts the admin picks. It must outlive this object.
     */
    AdminRequests(AdminRequestsOptions options, EventFonts &fonts);
    AdminRequests(const AdminRequests &) = delete;
    AdminRequests &operator=(const AdminRequests &) = delete;
    AdminRequests(AdminRequests &&) = delete;
    AdminRequests &operator=(AdminRequests &&) = delete;

    /// The printers the admin can choose from.
    QueuesSender printerQueues();
    /// One printer's paper sizes.
    PaperSender paperSizes(std::string destination);
    /// Copies a picked file to its place, so the settings that name it stay self-contained.
    ImportSender importFile(std::filesystem::path source, ImportPlace place);
    /// Reads a template's slots. The path is relative to the event folder.
    SlotsSender templateSlots(std::filesystem::path relative);

    /**
     * Fills each chosen slot of a collage with a test pattern and renders it.
     *
     * The result is at most 800 pixels on its longer side, because it only has to show on the admin's screen.
     */
    PreviewSender previewCollage(CollageSettings collage);

    /**
     * Stops at the call, so a listing that waits on a slow answer ends at once.
     *
     * Listings already queued on the settings thread would run before a stop that waits its turn there. The sender
     * completes once nothing is left running. It may be called again, and requests made afterwards complete stopped.
     * An instance that was never asked for anything needs no shutdown.
     */
    ShutdownSender shutdown();

  private:
    AdminRequestsOptions options_;
    EventFonts &fonts_;
    // Ends a listing that waits on a slow answer, as soon as a shutdown is asked for.
    std::stop_source listing_stop_;
    exec::async_scope scope_;
};
} // namespace Pbox

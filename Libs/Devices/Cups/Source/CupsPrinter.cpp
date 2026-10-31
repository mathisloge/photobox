// SPDX-FileCopyrightText: 2026 Mathis Logemann <mathis.opensource@tuta.io>
//
// SPDX-License-Identifier: GPL-3.0-or-later

#include "Pbox/Devices/Cups/CupsPrinter.hpp"
#include <algorithm>
#include <array>
#include <atomic>
#include <cerrno>
#include <chrono>
#include <cstdint>
#include <cstdio>
#include <exception>
#include <format>
#include <optional>
#include <stdexcept>
#include <string_view>
#include <utility>
#include <vector>
#include <Pbox/Logging/Logger.hpp>
#include "Handles.hpp"

DEFINE_LOGGER(cups_printer);

namespace Pbox
{
namespace Detail
{
/// How a print operation hears the outcome of its job.
struct PrintOutcome
{
    PrintOutcome() = default;
    PrintOutcome(const PrintOutcome &) = delete;
    PrintOutcome &operator=(const PrintOutcome &) = delete;
    PrintOutcome(PrintOutcome &&) = delete;
    PrintOutcome &operator=(PrintOutcome &&) = delete;
    virtual void succeeded() noexcept = 0;
    virtual void failed(std::exception_ptr error) noexcept = 0;
    virtual void stopped() noexcept = 0;

  protected:
    ~PrintOutcome() = default;
};

/**
 * One job on its way to the printer.
 *
 * A stopped operation completes at once and may be gone before CUPS returns,
 * so the operation and the printer thread share the request. Whoever claims it
 * first completes the operation. The other side only drops its reference.
 */
struct PrintRequest
{
    enum class Phase : std::uint8_t
    {
        Starting,
        Started,
        /// A stop came in before start() finished, so start() completes the operation.
        StoppedWhileStarting,
    };

    explicit PrintRequest(PrintJob print_job)
        : job{std::move(print_job)}
    {}

    /// True for whoever completes the operation. Only that side may touch outcome.
    bool claim() noexcept
    {
        return not claimed.exchange(true);
    }

    PrintJob job;
    std::atomic_bool claimed{false};
    // A stop may come from any thread, so start() and the stop callback agree on who finishes through this.
    std::atomic<Phase> phase{Phase::Starting};
    PrintOutcome *outcome{nullptr};
};

template <class Receiver>
struct CupsPrintOperation final : PrintOutcome
{
    using operation_state_concept = stdexec::operation_state_t;
    using StopToken = stdexec::stop_token_of_t<stdexec::env_of_t<Receiver>>;

    struct OnStop
    {
        CupsPrintOperation *self;
        void operator()() const noexcept
        {
            self->requestStop();
        }
    };

    CupsPrintOperation(CupsPrinter &printer, PrintJob job, Receiver receiver)
        : printer{&printer}
        , request{std::make_shared<PrintRequest>(std::move(job))}
        , receiver{std::move(receiver)}
    {}

    using Phase = PrintRequest::Phase;

    CupsPrinter *printer;
    std::shared_ptr<PrintRequest> request;
    Receiver receiver;
    std::optional<stdexec::stop_callback_for_t<StopToken, OnStop>> on_stop;

    void start() & noexcept
    {
        request->outcome = this;
        on_stop.emplace(stdexec::get_stop_token(stdexec::get_env(receiver)), OnStop{this});
        // The work is in the printer's scope before anything can complete the
        // operation, so the caller cannot shut the printer down under it.
        // From here on the operation may already be complete, so start() only
        // touches the shared request until it knows it must finish itself.
        auto shared = request;
        printer->submit(shared);
        auto expected = Phase::Starting;
        if (not shared->phase.compare_exchange_strong(expected, Phase::Started))
        {
            on_stop.reset();
            stdexec::set_stopped(std::move(receiver));
        }
    }

    void requestStop() noexcept
    {
        if (not request->claim())
        {
            return;
        }
        auto expected = Phase::Starting;
        if (request->phase.compare_exchange_strong(expected, Phase::StoppedWhileStarting))
        {
            return;
        }
        stdexec::set_stopped(std::move(receiver));
    }

    void succeeded() noexcept override
    {
        on_stop.reset();
        stdexec::set_value(std::move(receiver));
    }

    void failed(std::exception_ptr error) noexcept override
    {
        on_stop.reset();
        stdexec::set_error(std::move(receiver), std::move(error));
    }

    void stopped() noexcept override
    {
        on_stop.reset();
        stdexec::set_stopped(std::move(receiver));
    }
};
} // namespace Detail

namespace
{
constexpr std::size_t kChunkSize = 64 * 1024;

struct CupsPrintSender
{
    using sender_concept = stdexec::sender_t;
    using completion_signatures = PrintCompletions;

    CupsPrinter *printer;
    PrintJob job;

    template <stdexec::receiver Receiver>
    Detail::CupsPrintOperation<Receiver> connect(Receiver receiver) &&
    {
        return Detail::CupsPrintOperation<Receiver>{*printer, std::move(job), std::move(receiver)};
    }
};

bool isAddress(std::string_view destination)
{
    return destination.contains("://");
}

// Printers also say "ok" when they replaced an option with one they support, and the job still prints.
bool accepted(ipp_status_t status)
{
    return status >= IPP_STATUS_OK and status <= IPP_STATUS_OK_EVENTS_COMPLETE;
}

/// A destination with an open connection to it.
struct Connection
{
    Cups::Dest dest;
    Cups::Http http;
    std::string resource;
};

// libcups gives no text at all when a call was cancelled, for example by a shutdown.
std::string lastCupsError()
{
    const char *reason = cupsLastErrorString();
    return reason != nullptr ? reason : "no reason given";
}

[[noreturn]] void fail(std::string_view destination, std::string_view step)
{
    throw std::runtime_error{std::format("The printer '{}' {}: {}", destination, step, lastCupsError())};
}

/**
 * How long libcups keeps waiting on a printer that does not answer.
 *
 * libcups asks again after every tick, so a shutdown or a stopped job ends
 * the wait within a second instead of after the whole timeout.
 */
struct Patience
{
    static constexpr std::chrono::milliseconds kTick{1000};

    Patience(std::chrono::milliseconds timeout, const std::atomic_bool &stopping, const std::atomic_bool *job_stopped)
        : tick{std::clamp(timeout, std::chrono::milliseconds{1}, kTick)}
        , ticks_left{static_cast<int>((timeout + tick - std::chrono::milliseconds{1}) / tick)}
        , stopping{&stopping}
        , job_stopped{job_stopped}
    {}

    bool givenUp() const noexcept
    {
        return *stopping or (job_stopped != nullptr and *job_stopped);
    }

    static int keepWaiting(http_t * /*http*/, void *data)
    {
        auto &patience = *static_cast<Patience *>(data);
        return not patience.givenUp() and --patience.ticks_left > 0 ? 1 : 0;
    }

    std::chrono::milliseconds tick;
    int ticks_left;
    const std::atomic_bool *stopping;
    const std::atomic_bool *job_stopped;
};

/// The patience must outlive the connection, because libcups calls back into it.
Connection connectTo(const std::string &destination, std::chrono::milliseconds timeout, Patience &patience, int *cancel)
{
    const bool address = isAddress(destination);
    Cups::Dest dest{address ? cupsGetDestWithURI(nullptr, destination.c_str())
                            : cupsGetNamedDest(CUPS_HTTP_DEFAULT, destination.c_str(), nullptr)};
    if (not dest)
    {
        fail(destination, address ? "is not a valid address" : "is not set up in CUPS");
    }
    // An address is reached directly. A queue is reached through the CUPS scheduler.
    const auto flags = address ? CUPS_DEST_FLAGS_DEVICE : CUPS_DEST_FLAGS_NONE;
    std::array<char, 1024> resource{};
    Cups::Http http{cupsConnectDest(dest.get(),
                                    flags,
                                    static_cast<int>(timeout.count()),
                                    cancel,
                                    resource.data(),
                                    resource.size(),
                                    nullptr,
                                    nullptr)};
    // libcups hands back a connection even when connecting failed, and would
    // then reconnect on its own for up to 30 s without the cancel flag.
    if (not http or httpGetFd(http.get()) < 0)
    {
        fail(destination, "cannot be reached");
    }
    // A printer that stops answering would otherwise hold the printer thread, and with it the shutdown.
    httpSetTimeout(http.get(), std::chrono::duration<double>{patience.tick}.count(), &Patience::keepWaiting, &patience);
    return {.dest = std::move(dest), .http = std::move(http), .resource = resource.data()};
}

std::vector<std::string> keywords(ipp_t *response, const char *name)
{
    std::vector<std::string> values;
    if (auto *attribute = ippFindAttribute(response, name, IPP_TAG_KEYWORD))
    {
        for (int i = 0; i < ippGetCount(attribute); ++i)
        {
            values.emplace_back(ippGetString(attribute, i, nullptr));
        }
    }
    return values;
}
} // namespace

CupsPrinter::CupsPrinter(ExecutorScheduler printer_thread, CupsPrinterOptions options)
    : printer_thread_{printer_thread}
    , options_{std::move(options)}
{
    scope_.spawn(stdexec::starts_on(printer_thread_, watchHealth()) |
                 stdexec::upon_error([](std::exception_ptr) noexcept {
                     LOG_ERROR(logger_cups_printer(), "The printer health check stopped unexpectedly");
                 }));
}

CupsPrinter::~CupsPrinter()
{
    if (not shut_down_)
    {
        std::fputs("CupsPrinter destroyed before shutdown() completed.\n", stderr);
        std::terminate();
    }
}

PrintSender CupsPrinter::print(PrintJob job)
{
    return CupsPrintSender{this, std::move(job)};
}

void CupsPrinter::setHealthObserver(HealthObserver observer)
{
    const std::scoped_lock lock{health_mutex_};
    observer_ = std::move(observer);
    if (observer_)
    {
        observer_(health_.health);
    }
}

ShutdownSender CupsPrinter::shutdown()
{
    stopping_ = true;
    // libcups reads this plain int while it connects, so it is written atomically from here.
    std::atomic_ref<int>{cancel_}.store(1);
    scope_.request_stop();
    // A shutdown must always finish, so it ignores the caller's stop.
    return stdexec::write_env(scope_.on_empty() | stdexec::then([this]() noexcept { shut_down_ = true; }),
                              stdexec::prop{stdexec::get_stop_token, stdexec::never_stop_token{}});
}

void CupsPrinter::submit(std::shared_ptr<Detail::PrintRequest> request)
{
    // The printer thread runs one job at a time, so jobs reach the printer in order.
    scope_.spawn(stdexec::schedule(printer_thread_) | stdexec::then([this, request]() noexcept {
                     if (request->claimed)
                     {
                         return;
                     }
                     std::exception_ptr error;
                     try
                     {
                         send(*request);
                     }
                     catch (...)
                     {
                         error = std::current_exception();
                     }
                     if (request->claim())
                     {
                         error ? request->outcome->failed(error) : request->outcome->succeeded();
                     }
                 }) |
                 stdexec::upon_stopped([request]() noexcept {
                     if (request->claim())
                     {
                         request->outcome->stopped();
                     }
                 }));
}

void CupsPrinter::send(const Detail::PrintRequest &request) const
{
    const auto &job = request.job;
    const auto &destination = options_.destination;
    Patience patience{options_.timeout, stopping_, &request.claimed};
    auto connection = connectTo(destination, options_.timeout, patience, &cancel_);
    const Cups::DestInfo info{cupsCopyDestInfo(connection.http.get(), connection.dest.get())};
    if (not info)
    {
        fail(destination, "did not say what it can print");
    }
    if (patience.givenUp())
    {
        throw std::runtime_error{"The job was stopped before it reached the printer"};
    }
    Cups::Options options;
    for (const auto &[name, value] : options_.options)
    {
        options.add(name, value);
    }
    options.add("copies", std::to_string(job.copies));

    int job_id{0};
    const auto created = cupsCreateDestJob(
        connection.http.get(), connection.dest.get(), info.get(), &job_id, "Photobox", options.count(), options.get());
    if (not accepted(created))
    {
        fail(destination, "did not take the job");
    }
    if (created == IPP_STATUS_OK_IGNORED_OR_SUBSTITUTED)
    {
        // For example a printer that only prints one copy at a time. Guests may get fewer prints than they asked for.
        LOG_WARNING(logger_cups_printer(),
                    "The printer '{}' changed some options of the job: {}",
                    destination,
                    lastCupsError());
    }
    // A job that failed halfway is cancelled, so the printer does not wait for the rest of it.
    // A printer that stopped answering would not answer the cancel either, so it is skipped then.
    const auto fail_job = [&](std::string_view step) {
        const std::string reason = lastCupsError();
        // During a shutdown the printer may be gone, and libcups would reconnect for the cancel.
        if (not stopping_ and httpError(connection.http.get()) != ETIMEDOUT)
        {
            cupsCancelDestJob(connection.http.get(), connection.dest.get(), job_id);
        }
        throw std::runtime_error{std::format("The printer '{}' {}: {}", destination, step, reason)};
    };
    if (cupsStartDestDocument(connection.http.get(),
                              connection.dest.get(),
                              info.get(),
                              job_id,
                              "photo.jpg",
                              CUPS_FORMAT_JPEG,
                              0,
                              nullptr,
                              1) != HTTP_STATUS_CONTINUE)
    {
        fail_job("did not take the photo");
    }
    const auto bytes = job.image.bytes();
    for (std::size_t sent = 0; sent < bytes.size(); sent += kChunkSize)
    {
        // A stopped job or a shutdown does not wait for the rest of a large photo.
        if (patience.givenUp())
        {
            fail_job("was stopped while it took the photo");
        }
        const auto chunk = bytes.subspan(sent, std::min(kChunkSize, bytes.size() - sent));
        if (cupsWriteRequestData(connection.http.get(), reinterpret_cast<const char *>(chunk.data()), chunk.size()) !=
            HTTP_STATUS_CONTINUE)
        {
            fail_job("stopped taking the photo");
        }
    }
    if (not accepted(cupsFinishDestDocument(connection.http.get(), connection.dest.get(), info.get())))
    {
        fail_job("did not accept the photo");
    }
}

PrinterState CupsPrinter::check() const
{
    try
    {
        Patience patience{options_.timeout, stopping_, nullptr};
        auto connection = connectTo(options_.destination, options_.timeout, patience, &cancel_);
        const auto *dest = connection.dest.get();
        const char *uri = cupsGetOption("printer-uri-supported", dest->num_options, dest->options);
        if (uri == nullptr)
        {
            uri = cupsGetOption("device-uri", dest->num_options, dest->options);
        }
        if (uri == nullptr)
        {
            uri = options_.destination.c_str();
        }
        auto *request = ippNewRequest(IPP_OP_GET_PRINTER_ATTRIBUTES);
        ippAddString(request, IPP_TAG_OPERATION, IPP_TAG_URI, "printer-uri", nullptr, uri);
        const std::array<const char *, 2> wanted{"printer-state", "printer-state-reasons"};
        ippAddStrings(request,
                      IPP_TAG_OPERATION,
                      IPP_TAG_KEYWORD,
                      "requested-attributes",
                      static_cast<int>(wanted.size()),
                      nullptr,
                      wanted.data());
        // cupsDoRequest frees the request.
        const Cups::Ipp response{cupsDoRequest(connection.http.get(), request, connection.resource.c_str())};
        if (not response or not accepted(ippGetStatusCode(response.get())))
        {
            return {.health = DeviceHealth::Error, .problem = lastCupsError()};
        }
        auto *state = ippFindAttribute(response.get(), "printer-state", IPP_TAG_ENUM);
        return printerState(state != nullptr ? ippGetInteger(state, 0) : 0,
                            keywords(response.get(), "printer-state-reasons"));
    }
    catch (const std::exception &error)
    {
        return {.health = DeviceHealth::Error, .problem = error.what()};
    }
}

exec::task<void> CupsPrinter::watchHealth()
{
    while (true)
    {
        report(check());
        co_await printer_thread_.schedule_after(options_.health_interval);
    }
}

void CupsPrinter::report(PrinterState state)
{
    const std::scoped_lock lock{health_mutex_};
    if (state == health_)
    {
        return;
    }
    const bool changed = state.health != health_.health;
    health_ = std::move(state);
    if (health_.health == DeviceHealth::Ok)
    {
        LOG_INFO(logger_cups_printer(), "The printer '{}' is ready", options_.destination);
    }
    else
    {
        LOG_WARNING(logger_cups_printer(), "The printer '{}' has a problem: {}", options_.destination, health_.problem);
    }
    if (changed and observer_)
    {
        observer_(health_.health);
    }
}
} // namespace Pbox

// SPDX-FileCopyrightText: 2026 Mathis Logemann <mathis.opensource@tuta.io>
//
// SPDX-License-Identifier: GPL-3.0-or-later

#include "Pbox/CrashHandler/CrashHandler.hpp"
#include <array>
#include <atomic>
#include <cerrno>
#include <csignal>
#include <cstddef>
#include <cstdlib>
#include <cstring>
#include <span>
#include <string_view>
#include <cpptrace/basic.hpp>
#include <cpptrace/utils.hpp>
#include <fcntl.h>
#include <limits.h>
#include <sys/wait.h>
#include <unistd.h>

namespace Pbox
{
namespace
{
#if not(defined(__SANITIZE_ADDRESS__) or defined(__SANITIZE_THREAD__))
constexpr std::array kCrashSignals{SIGSEGV, SIGBUS, SIGFPE, SIGILL, SIGABRT};
constexpr std::size_t kMaxFrames = 100;
// Long enough to read debug info on a slow box, and short enough that a stuck tracer does not keep it from restarting.
constexpr unsigned int kTraceSeconds = 20;

// The handler must not allocate, so the path is kept here from the start.
std::array<char, PATH_MAX> tracer_path{};
// Always lock-free, so the handler may use it.
std::atomic_flag crashing;

void writeToStderr(std::string_view text) noexcept
{
    // Nothing is left to do about a failed write while crashing.
    [[maybe_unused]] const auto written = ::write(STDERR_FILENO, text.data(), text.size());
}

bool writeAll(int output, const std::byte *data, std::size_t size) noexcept
{
    while (size > 0)
    {
        const auto written = ::write(output, data, size);
        if (written < 0 and errno != EINTR)
        {
            return false;
        }
        if (written > 0)
        {
            data += written;
            size -= static_cast<std::size_t>(written);
        }
    }
    return true;
}

[[noreturn]] void becomeTracer(int input) noexcept
{
    // Both pipe ends close themselves on exec. Only the tracer's standard input must stay.
    if (input == STDIN_FILENO)
    {
        ::fcntl(STDIN_FILENO, F_SETFD, 0);
    }
    else
    {
        ::dup2(input, STDIN_FILENO);
    }
    std::array<char *, 2> arguments{tracer_path.data(), nullptr};
    ::execv(tracer_path.data(), arguments.data());
    writeToStderr("The stack trace is missing, because this tracer could not start: ");
    writeToStderr(tracer_path.data());
    writeToStderr("\n");
    ::_exit(EXIT_FAILURE);
}

void sendFrames(int output, std::span<const cpptrace::frame_ptr> frames) noexcept
{
    for (const auto frame : frames)
    {
        cpptrace::safe_object_frame object_frame{};
        cpptrace::get_safe_object_frame(frame, &object_frame);
        if (not writeAll(output, reinterpret_cast<const std::byte *>(&object_frame), sizeof(object_frame)))
        {
            return;
        }
    }
}

void waitFor(pid_t process) noexcept
{
    while (::waitpid(process, nullptr, 0) < 0 and errno == EINTR)
    {
    }
}

void printTrace() noexcept
{
    std::array<cpptrace::frame_ptr, kMaxFrames> frames{};
    const auto count = cpptrace::safe_generate_raw_trace(frames.data(), frames.size());

    // The ends close on exec, so a tracer never keeps another one waiting for the end of its input.
    std::array<int, 2> pipe_ends{};
    if (::pipe2(pipe_ends.data(), O_CLOEXEC) != 0)
    {
        writeToStderr("The stack trace is missing, because there is no pipe for the tracer.\n");
        return;
    }
    // fork() would take the heap's lock first, and a crash may have left that lock taken for good.
    const pid_t tracer = ::_Fork();
    if (tracer == 0)
    {
        becomeTracer(pipe_ends[0]);
    }
    ::close(pipe_ends[0]);
    if (tracer < 0)
    {
        writeToStderr("The stack trace is missing, because the tracer could not start.\n");
    }
    else
    {
        sendFrames(pipe_ends[1], std::span{frames.data(), count});
    }
    ::close(pipe_ends[1]);
    if (tracer > 0)
    {
        waitFor(tracer);
    }
}

// Only calls that are safe in a signal handler are allowed here.
void onCrash(int signal_number, siginfo_t * /*info*/, void * /*context*/) noexcept
{
    // A second crash, here or on another thread, must not wait for the first, because that could be waiting for itself.
    if (not crashing.test_and_set())
    {
        // Whatever hangs from here on, even this write to a full pipe, the box still dies.
        ::alarm(kTraceSeconds);
        writeToStderr("The photobox crashed.\n");
        // A tracer that is gone must not end this before the signal below names the real reason.
        ::signal(SIGPIPE, SIG_IGN);
        printTrace();
    }
    // SA_RESETHAND put the default back, so the exit status names the signal.
    ::raise(signal_number);
}

// The first trace loads what tracing needs, and that is not safe inside the handler.
void warmUpTracing() noexcept
{
    std::array<cpptrace::frame_ptr, 10> frames{};
    const auto count = cpptrace::safe_generate_raw_trace(frames.data(), frames.size());
    if (count > 0)
    {
        cpptrace::safe_object_frame frame{};
        cpptrace::get_safe_object_frame(frames[0], &frame);
    }
}
#endif
} // namespace

std::expected<void, std::error_code> installCrashHandler([[maybe_unused]] const std::filesystem::path &tracer)
{
#if not(defined(__SANITIZE_ADDRESS__) or defined(__SANITIZE_THREAD__))
    if (not cpptrace::can_signal_safe_unwind() or not cpptrace::can_get_safe_object_frame())
    {
        return std::unexpected(std::make_error_code(std::errc::not_supported));
    }
    const std::string_view path{tracer.c_str()};
    if (path.size() >= tracer_path.size())
    {
        return std::unexpected(std::make_error_code(std::errc::filename_too_long));
    }
    std::memcpy(tracer_path.data(), path.data(), path.size());
    tracer_path[path.size()] = '\0';
    warmUpTracing();

    struct sigaction action{};
    action.sa_flags = SA_SIGINFO | SA_RESETHAND | SA_NODEFER;
    action.sa_sigaction = onCrash;
    sigemptyset(&action.sa_mask);
    for (const int signal_number : kCrashSignals)
    {
        if (::sigaction(signal_number, &action, nullptr) != 0)
        {
            return std::unexpected(std::error_code{errno, std::system_category()});
        }
    }
#endif
    return {};
}

std::filesystem::path besideThisProgram(std::string_view name)
{
    std::error_code error;
    const auto program = std::filesystem::read_symlink("/proc/self/exe", error);
    if (error)
    {
        return std::filesystem::path{name};
    }
    return program.parent_path() / name;
}
} // namespace Pbox

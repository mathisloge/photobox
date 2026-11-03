// SPDX-FileCopyrightText: 2026 Mathis Logemann <mathis.opensource@tuta.io>
//
// SPDX-License-Identifier: GPL-3.0-or-later

#include "Pbox/CrashHandler/CrashHandler.hpp"
#include <array>
#include <cerrno>
#include <csignal>
#include <cstddef>
#include <cstdlib>
#include <cstring>
#include <span>
#include <string_view>
#include <cpptrace/basic.hpp>
#include <cpptrace/utils.hpp>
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

// The handler must not allocate, so the path is kept here from the start.
std::array<char, PATH_MAX> tracer_path{};

void writeToLog(std::string_view text) noexcept
{
    // Nothing is left to do about a failed write while crashing.
    [[maybe_unused]] const auto written = ::write(STDERR_FILENO, text.data(), text.size());
}

[[noreturn]] void becomeTracer(int input) noexcept
{
    ::dup2(input, STDIN_FILENO);
    std::array<char *, 2> arguments{tracer_path.data(), nullptr};
    ::execv(tracer_path.data(), arguments.data());
    writeToLog("The stack trace is missing, because this tracer could not start: ");
    writeToLog(tracer_path.data());
    writeToLog("\n");
    ::_exit(EXIT_FAILURE);
}

void sendFrames(int output, std::span<const cpptrace::frame_ptr> frames) noexcept
{
    for (const auto frame : frames)
    {
        cpptrace::safe_object_frame object_frame{};
        cpptrace::get_safe_object_frame(frame, &object_frame);
        if (::write(output, &object_frame, sizeof(object_frame)) < 0)
        {
            return;
        }
    }
}

// Only calls that are safe in a signal handler are allowed here.
void onCrash(int signal_number, siginfo_t * /*info*/, void * /*context*/) noexcept
{
    writeToLog("The photobox crashed.\n");
    // A tracer that is gone must not end this before the signal below names the real reason.
    ::signal(SIGPIPE, SIG_IGN);
    std::array<cpptrace::frame_ptr, kMaxFrames> frames{};
    const auto count = cpptrace::safe_generate_raw_trace(frames.data(), frames.size());

    std::array<int, 2> pipe_ends{};
    if (::pipe(pipe_ends.data()) == 0)
    {
        const pid_t tracer = ::fork();
        if (tracer == 0)
        {
            // The tracer reads until the end of its input, so it must not hold the writing end itself.
            ::close(pipe_ends[1]);
            becomeTracer(pipe_ends[0]);
        }
        ::close(pipe_ends[0]);
        if (tracer > 0)
        {
            sendFrames(pipe_ends[1], std::span{frames.data(), count});
        }
        ::close(pipe_ends[1]);
        if (tracer > 0)
        {
            ::waitpid(tracer, nullptr, 0);
        }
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

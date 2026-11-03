// SPDX-FileCopyrightText: 2026 Mathis Logemann <mathis.opensource@tuta.io>
//
// SPDX-License-Identifier: GPL-3.0-or-later

#include <cstdio>
#include <cstdlib>
#include <print>
#include <stdexcept>
#include <string_view>
#include <thread>
#include <Pbox/CrashHandler/CrashHandler.hpp>

namespace
{
[[gnu::noinline]] void deliberateCrash(std::string_view mode)
{
    if (mode == "abort")
    {
        std::abort();
    }
    if (mode == "throw")
    {
        throw std::runtime_error{"the probe threw this"};
    }
    volatile int *volatile nowhere{nullptr};
    *nowhere = 1;
}
} // namespace

// Crashes on purpose, so ExpectCrashTrace.cmake can look at what is left.
int main(int argc, char *argv[])
{
    if (argc != 3)
    {
        std::println(stderr, "usage: CrashProbe <segv|abort|throw|thread> <tracer>");
        return EXIT_FAILURE;
    }
    if (const auto installed = Pbox::installCrashHandler(argv[2]); not installed)
    {
        std::println(stderr, "no crash handler: {}", installed.error().message());
        return EXIT_FAILURE;
    }
    const std::string_view mode{argv[1]};
    if (mode == "thread")
    {
        std::jthread crashing{[] { deliberateCrash("segv"); }};
    }
    else
    {
        deliberateCrash(mode);
    }
    return EXIT_SUCCESS;
}

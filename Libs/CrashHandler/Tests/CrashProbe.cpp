// SPDX-FileCopyrightText: 2026 Mathis Logemann <mathis.opensource@tuta.io>
//
// SPDX-License-Identifier: GPL-3.0-or-later

#include <cstddef>
#include <cstdio>
#include <cstdlib>
#include <latch>
#include <print>
#include <stdexcept>
#include <string_view>
#include <thread>
#include <Pbox/CrashHandler/CrashHandler.hpp>
#include <malloc.h>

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

// glibc notices the broken neighbour while it holds the heap's lock, and that lock stays taken during the crash.
// Blocks of this size skip the per-thread cache, which would take no lock.
[[gnu::noinline]] void crashWithHeapLocked()
{
    constexpr std::size_t kBlockSize{4096};
    auto *block = static_cast<char *>(std::malloc(kBlockSize));
    // Keeps the block from merging with the free memory behind it.
    static void *volatile neighbour;
    neighbour = std::malloc(kBlockSize);
    *reinterpret_cast<std::size_t *>(block + malloc_usable_size(block)) = 0;
    std::free(block);
}

void crashTogether()
{
    std::latch ready{2};
    std::jthread segv{[&] {
        ready.arrive_and_wait();
        deliberateCrash("segv");
    }};
    std::jthread abort{[&] {
        ready.arrive_and_wait();
        deliberateCrash("abort");
    }};
}
} // namespace

// Crashes on purpose, so ExpectCrashTrace.cmake can look at what is left.
int main(int argc, char *argv[])
{
    if (argc != 3)
    {
        std::println(stderr, "usage: CrashProbe <segv|abort|throw|thread|heap|together> <tracer>");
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
    else if (mode == "heap")
    {
        // glibc only takes the heap's lock once a second thread exists.
        std::jthread crashing{crashWithHeapLocked};
    }
    else if (mode == "together")
    {
        crashTogether();
    }
    else
    {
        deliberateCrash(mode);
    }
    return EXIT_SUCCESS;
}

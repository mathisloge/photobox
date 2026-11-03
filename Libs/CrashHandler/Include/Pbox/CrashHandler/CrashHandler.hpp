// SPDX-FileCopyrightText: 2026 Mathis Logemann <mathis.opensource@tuta.io>
//
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once
#include <expected>
#include <filesystem>
#include <string_view>
#include <system_error>

namespace Pbox
{
/**
 * Prints a stack trace to stderr when the program crashes, then lets it die of the same signal.
 *
 * An uncaught exception ends in a crash too, after the standard library printed its message.
 * When the trace hangs, the program dies of SIGALRM within seconds instead, because a box that hangs helps no guest.
 * Under a sanitizer this does nothing, because the sanitizer's own report says more.
 *
 * @param tracer The PhotoboxSignalTracer program, which turns the addresses into names.
 * @return Why no handler could be installed. The program runs fine without one.
 */
[[nodiscard]] std::expected<void, std::error_code> installCrashHandler(const std::filesystem::path &tracer);

/**
 * The path of a file next to the running program.
 *
 * The box may be started from any folder, so the current folder says nothing.
 *
 * @param name The file's name.
 * @return The path, or just the name when the program cannot find itself.
 */
[[nodiscard]] std::filesystem::path besideThisProgram(std::string_view name);
} // namespace Pbox
